"""MCU handshake, UART frames and model-specific status handling."""
import re
import unittest

import native_support as native
import native_support as regressions
from native_support import BECA, ROOT, method


class McuProtocolTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_enum_storage_fits_every_profile_option(self):
        source = BECA.read_text()
        strings = dict(re.findall(r'const char\* (\w+)\s+PROGMEM = "([^"]*)";', source))
        sizes = dict(re.findall(r'this->(\w+) = new WProperty\([^;]+?, STRING, (\d+)\);', source))
        options = re.findall(r'this->(\w+)->addEnumString\((\w+)\);', source)
        self.assertTrue(options)
        # Every selectable BAC fan speed must have a physical command. "none"
        # is only a fallback for models without a fan.
        self.assertCountEqual([strings[key] for field, key in options if field == "fanMode"],
                              ["auto", "high", "medium", "low"])
        for field, literal in options:
            with self.subTest(field=field, literal=literal):
                self.assertLessEqual(len(strings[literal].encode()), int(sizes[field]))

    def test_saved_model_takes_effect_when_properties_are_rebuilt(self):
        text = BECA.read_text()
        start = text.index("this->thermostatModel = network->getSettings()->setByte(")
        end = text.index("this->targetTemperature = new", start)
        source = r"""
#include "properties.h"
constexpr byte MODEL_BHT_002_GBLW=0, MODEL_BAC_002_ALW=1, STATE_COMPLETE=6;
const char* PROP_THERMOSTATMODEL = "thermostatModel";
struct Settings {
    WProperty model{PROP_THERMOSTATMODEL, nullptr, BYTE};
    WProperty* setByte(const char*, byte) { return &model; }
    bool existsSetting(const char*) { return false; }
    byte getByte(const char*) { return 0; }
};
struct Network {
    Settings settings;
    Settings* getSettings() { return &settings; }
    Settings* getSettingsOld() { return nullptr; }
};
struct Profile {
    WProperty* thermostatModel;
    byte activeThermostatModel;
    bool receivedStates[STATE_COMPLETE + 2]{true,true,true,true,true,true};
    explicit Profile(Network* network) {
""" + text[start:end] + "}\n" + method(BECA, "getThermostatModel") + method(BECA, "receivedRequiredReports") + r"""
};
int main() {
    for (byte from : {MODEL_BHT_002_GBLW, MODEL_BAC_002_ALW}) {
        Network network;
        network.settings.model.setByte(from);
        Profile running(&network);
        byte to = from == MODEL_BHT_002_GBLW ? MODEL_BAC_002_ALW : MODEL_BHT_002_GBLW;
        network.settings.model.setByte(to);
        assert(running.getThermostatModel() == from);
        assert(running.receivedRequiredReports() == (from == MODEL_BHT_002_GBLW));
        Profile rebooted(&network);
        assert(rebooted.getThermostatModel() == to);
        assert(rebooted.receivedRequiredReports() == (to == MODEL_BHT_002_GBLW));
        network.settings.model.setByte(from);
        assert(running.getThermostatModel() == from);
    }
}
"""
        self.compile_run(source, "mcu_model_lifetime")

    def test_mcu_handshake_readiness_and_numeric_protocol(self):
        clock = ROOT / "WThermostat/WClock.h"
        source = r"""
#include "properties.h"
#include "WThermostat/WClockTypes.h"
#define STATE_COMPLETE 6
constexpr int MODEL_BAC_002_ALW=1;
#define SECONDS_DIVIDER 1
struct Clock {
    bool valid=false;bool isValidTime(){return valid;}
    // 2023-12-31 23:30:30 UTC, already Monday in UTC+1.
    unsigned long getEpochTime(){return 1704065430UL;}
    unsigned long getEpochTimeLocal(){return getEpochTime()+3600;}
""" + method(clock, "BreakTime") + r"""
};
struct Log{template<class...T>void notice(T...){}template<class...T>void warning(T...){}template<class...T>void trace(T...){}bool isEnabled(int){return false;}};
struct Net{Log value;Log*log(){return &value;}bool isDebug(){return false;}
 const char*getMqttTopic(){return "unit";}bool healthy=true,disconnected=false;String availability;
 bool publishMqtt(const char* topic,const char* payload,bool retain){
  assert(!strcmp(topic,"unit/tele/mcu")&&retain);availability=payload;return healthy;
 }
 void disconnectMqtt(){disconnected=true;}};
const int LOG_LEVEL_NOTICE=4, LOG_LEVEL_TRACE=5;
struct Probe{
    Net net;Net*network=&net;Clock clock;Clock*wClock=&clock;
    bool mcuInitialized=false,receivingDataFromMcu=false,receivedStates[STATE_COMPLETE + 2]{};
    int mcuInitializeState=0;unsigned long lastMcuAttempt=0,lastMcuReceived=0,lastTimeSent=0;
    int lastMcuAvailability=1;
    byte schedulesDataPoint=0x65;int currentSchedulePeriod=18;unsigned long lastScheduleNotify=1;
    unsigned mcuRetryCount=0;
    bool timeIsRequested=false,timeIsRequestedLocaltime=false,timeIsRequestedSendZeroSecs=false;
    unsigned char receivedCommand[1024];double targetTemperatureManualMode=35;float factor=10;
    int getThermostatModel(){return 0;}
    float getTemperatureFactor(){return factor;}byte dayOffset=0;byte getSchedulesDayOffset(){return dayOffset;}
    void updateTargetTemperature(){}void updateModeAndAction(){}
"""
        for name in ["getCommandAsString", "commandCharsToSerial", "queryAllDPs", "publishMcuAvailability", "refreshMqttState", "startMcuInitialize",
                     "mcuInitialize", "receivedRequiredReports", "controllerReady", "isDeviceStateComplete", "decodeMcuValue", "targetTemperatureManualModeToMcu",
                     "sendActualTimeToBecaRequested", "sendActualTimeToBeca"]:
            source += method(BECA, name) + "\n"
        source += r"""
};
int main(){
    Probe p;testMillis=1;p.startMcuInitialize();
    assert(!p.schedulesDataPoint && p.currentSchedulePeriod==-1 && !p.lastScheduleNotify);
    p.mcuInitialize();
    assert(p.mcuInitializeState==2&&Serial.output.size()==7);
    testMillis=2000;p.mcuInitialize();assert(Serial.output.size()==7);
    testMillis=4001;p.mcuInitialize();assert(Serial.output.size()==14);
    p.mcuInitializeState=5;p.mcuInitialize();assert(p.mcuInitializeState==6&&Serial.output.size()==21);
    p.lastScheduleNotify=42;p.refreshMqttState();
    assert(p.lastMcuAvailability==0&&p.net.availability=="Offline"&&!p.lastScheduleNotify&&Serial.output.size()==28);
    p.net.healthy=false;p.refreshMqttState();assert(p.net.disconnected&&p.lastMcuAvailability==-1);
    p.mcuInitialized=true;p.lastMcuReceived=millis();assert(!p.isDeviceStateComplete());
    for(bool& state:p.receivedStates)state=true;
    assert(p.isDeviceStateComplete());testMillis+=60001;assert(!p.isDeviceStateComplete());
    p.startMcuInitialize();for(bool state:p.receivedStates)assert(!state);
    byte positive[]={0,0,0,128},negative[]={255,255,255,246},large[]={0,0,1,94};
    assert(p.decodeMcuValue(positive)==128);assert(p.decodeMcuValue(negative)==-10);assert(p.decodeMcuValue(large)==350);
    Serial.output.clear();p.targetTemperatureManualModeToMcu();assert(Serial.output.size()==15);
    assert(Serial.output[10]==0&&Serial.output[11]==0&&Serial.output[12]==1&&Serial.output[13]==94);
    byte checksum=0;for(unsigned i=0;i<14;++i)checksum+=Serial.output[i];assert(checksum==Serial.output[14]);
    Serial.output.clear();p.sendActualTimeToBeca(true);assert(Serial.output.empty()&&p.timeIsRequested);
    p.clock.valid=true;
    auto expectTime=[&](bool local,byte year,byte month,byte day,byte hour,byte seconds,byte weekday){
        Serial.output.clear();p.sendActualTimeToBeca(local);
        const byte size=local?8:7;
        const byte expected[]={0x55,0xaa,0,static_cast<byte>(local?0x1c:0x0c),0,size,1,year,month,day,hour,30,seconds,weekday};
        assert(Serial.output.size()==6+size+1);
        byte crc=0;
        for(size_t i=0;i<6+size;++i){assert(Serial.output[i]==expected[i]);crc+=expected[i];}
        assert(Serial.output.back()==crc);
    };
    expectTime(true,24,1,1,0,30/SECONDS_DIVIDER,1);
    expectTime(false,23,12,31,23,30,7);
    p.dayOffset=1;
    // Neither the user's workweek nor the panel's seconds workaround affects UTC.
    expectTime(false,23,12,31,23,30,7);
    expectTime(true,24,1,2,0,30/SECONDS_DIVIDER,2);
    p.timeIsRequestedSendZeroSecs=true;
    expectTime(true,24,1,2,0,0,2);
    expectTime(false,23,12,31,23,30,7);
    puts("PASS MCU retry/readiness, full-width signed values, setpoint encoding, checksum and deferred time");
}
"""
        self.compile_run(source, "mcu")
        self.compile_run(source.replace("#define SECONDS_DIVIDER 1", "#define SECONDS_DIVIDER 4"), "mcu_divisor4")

    def test_mcu_idle_and_unknown_initialization_states(self):
        source = r'''
#include "Arduino.h"
struct Log{template<class...T>void notice(T...){};};struct Net{Log value;Log*log(){return &value;}};
struct Probe{Net net;Net*network=&net;bool mcuInitialized=false,receivingDataFromMcu=false;
 unsigned mcuInitializeState=0,mcuRetryCount=0,commands=0,updates=0;unsigned long lastMcuAttempt=0;
 void commandCharsToSerial(int,const unsigned char*){++commands;}void queryAllDPs(){++commands;}
 void updateTargetTemperature(){++updates;}void updateModeAndAction(){++updates;}
'''+method(BECA, 'mcuInitialize')+r'''
};
int main(){
    for(unsigned state=0;state<256;++state){
        Probe p;p.mcuInitializeState=state;testMillis=0;p.mcuInitialize();
        assert(p.commands==((state==1||state==3||state==5)?1U:0U));
        const unsigned expected=state==1?2:state==3?5:state==5?6:state==7?0:state;
        assert(p.mcuInitializeState==expected&&p.mcuInitialized==(state==7)&&p.updates==(state==7?2U:0U));
    }
    puts("PASS idle, waiting, known and all unsupported MCU initialization states");
}
'''
        self.compile_run(source, 'medium_mcu_init')

    def test_unknown_mcu_values_preserve_protocol_behavior(self):
        source = r"""
#include "properties.h"
#include <random>
const int MODEL_BHT_002_GBLW=0,MODEL_BAC_002_ALW=1,STATE_COMPLETE=6;
const byte COMMAND_START[]={0x55,0xaa};
const int LOG_LEVEL_NOTICE=1,LOG_LEVEL_TRACE=2,LOG_LEVEL_VERBOSE=3,LOG_LEVEL_WARNING=4;
const char* SYSTEM_MODE_COOL="cool",*SYSTEM_MODE_HEAT="heat",*SYSTEM_MODE_FAN="fan";
const char* FAN_MODE_AUTO="auto",*FAN_MODE_HIGH="high",*FAN_MODE_MEDIUM="medium",*FAN_MODE_LOW="low";
const char* SCHEDULES_MODE_OFF="off",*SCHEDULES_MODE_AUTO="auto";
struct Log{template<class...T>void trace(T...){}template<class...T>void notice(T...){}};
struct Net{Log logger;Log*log(){return &logger;}};
struct Probe{
 Net net;Net*network=&net;int commandLength=-1,mcuInitializeState=0,receiveIndex=-1;
 unsigned long lastSerialByte=0;
 bool mcuInitialized=false,receivingDataFromMcu=false,receivedStates[STATE_COMPLETE + 2]{};
 byte receivedCommand[1024]{},schedules[54]{},schedulesDataPoint=0;
 double targetTemperatureManualMode=21.5;unsigned long lastTimeRequested=0,lastMcuReceived=0;
 unsigned unknown=0,notifications=0,commands=0;std::function<bool()>onConfigurationRequest,onPowerButtonOn;
 WProperty on{"on","",BOOLEAN},eco{"eco","",BOOLEAN},lock{"lock","",BOOLEAN},temp{"temp","",DOUBLE},floor{"floor","",DOUBLE},
   sys{"sys","",STRING},fan{"fan","",STRING},mode{"mode","",STRING},model{"model","",BYTE},id{"id","",STRING};
 WProperty*deviceOn=&on,*ecoMode=&eco,*locked=&lock,*actualTemperature=&temp,*actualFloorTemperature=&floor,
   *systemMode=&sys,*fanMode=&fan,*schedulesMode=&mode,*thermostatModel=&model,*mcuId=&id;
 Probe(){model.setByte(MODEL_BAC_002_ALW);sys.setString("heat");fan.setString("low");mode.setString("off");}
 const char*lastLog="";
 void logIncomingCommand(const char*text,int){lastLog=text;if(!strcmp(text,"unknown"))++unknown;}
 void notifyState(){++notifications;}void notifySchedules(){++notifications;}
 void updateTargetTemperature(){}void updateModeAndAction(){}void updateCurrentSchedulePeriod(){}void holdFromScheduler(){}
 void startMcuInitialize(){mcuInitialized=false;mcuInitializeState=1;}void sendActualTimeToBeca(bool){++commands;}
 void commandCharsToSerial(int,const unsigned char*){++commands;}
 double factor=2;double getTemperatureFactor(){return factor;}byte getThermostatModel(){return model.getByte();}
 void frame(byte type,byte dp,byte value){
  commandLength=type==7?5:1;receivedCommand[0]=0x55;receivedCommand[1]=0xaa;receivedCommand[2]=1;
  receivedCommand[3]=type;receivedCommand[4]=0;receivedCommand[5]=commandLength;receivedCommand[6]=dp;
  receivedCommand[7]=dp==4||dp==0x66||dp==0x67?4:dp==2||dp==3?2:1;
  receivedCommand[8]=0;receivedCommand[9]=1;receivedCommand[10]=value;processSerialCommand(1000);
 }
"""
        for name in ['getSystemModeAsByte','getFanModeAsByte','decodeMcuValue','receivedRequiredReports','validSchedulesOrder','applyDataPoint','processSerialCommand','resetAll','serviceSerial']:
            source += method(BECA,name)+'\n'
        source += r"""
};
// Same ten wire types as the BHT captures. Use synthetic values and programs.
void checkBhtStream(){
 std::vector<std::vector<byte>> units={
  {1,1,0,1,1}, {2,2,0,4,0,0,0,41}, {3,2,0,4,0,0,0,38}, {4,4,0,1,1},
  {5,1,0,1,0}, {6,1,0,1,1}, {0x66,2,0,4,0,0,0,42}, {0x67,4,0,1,1},
  {0x68,1,0,1,1}, {0x65,0,0,54}};
 for(byte i=0;i<18;++i)units.back().insert(units.back().end(),{0,byte(i%6*4),byte(32+i)});
 std::vector<byte> stream;
 for(const auto& dp:units){
  const size_t start=stream.size();
  stream.insert(stream.end(),{0x55,0xaa,1,7,0,byte(dp.size())});
  stream.insert(stream.end(),dp.begin(),dp.end());
  byte checksum=0;for(size_t i=start;i<stream.size();++i)checksum+=stream[i];
  stream.push_back(checksum);
 }
 for(size_t chunk:{1u,2u,7u,19u,48u,127u,512u,1024u}){
  Probe p;p.model.setByte(MODEL_BHT_002_GBLW);p.fanMode=nullptr;p.systemMode=nullptr;
  Serial.input.clear();Serial.position=0;
  for(size_t i=0;i<stream.size();i+=chunk){
   Serial.input.insert(Serial.input.end(),stream.begin()+i,stream.begin()+std::min(stream.size(),i+chunk));
   p.serviceSerial(1+i);
  }
  assert(p.receivedRequiredReports()&&!p.unknown&&!p.commands&&p.receiveIndex==-1);
  assert(p.on.getBoolean()&&p.lock.getBoolean()&&!p.eco.getBoolean()&&p.mode.equalsString("off"));
  assert(p.targetTemperatureManualMode==20.5&&p.temp.getDouble()==19&&p.floor.getDouble()==21);
  assert(p.schedulesDataPoint==0x65&&!memcmp(p.schedules,units.back().data()+4,54));
 }
 // Deterministic mutations can form different valid messages. Require parser
 // bounds and recovery after an idle gap, including across timer wrap.
 std::mt19937 random(20261212);Probe p;
 unsigned long now=ULONG_MAX-2000000;
 for(unsigned i=0;i<100000;++i){
  Serial.input=stream;Serial.position=0;
  Serial.input[random()%stream.size()]^=byte(1U<<(random()%8));
  Serial.input.resize(random()%stream.size());
  p.serviceSerial(now);
  assert(p.receiveIndex>=-1&&p.receiveIndex<1024&&!p.receivingDataFromMcu);
  now+=1001;
  Serial.input={0x55,0xaa,1,0,0,1,1,2};Serial.position=0;p.serviceSerial(now);
  assert(p.lastMcuReceived==now&&p.receiveIndex==-1&&!p.receivingDataFromMcu);
 }
}
int main(){
 checkBhtStream();
 // An echo of our own TX, alien frames and corrupt reports must not fake a live controller.
 {
  Probe p;
  Serial.input={0x55,0xaa,1,0,0,1,1,2};Serial.position=0;
  p.serviceSerial(1000);assert(p.lastMcuReceived==1000);
  for(byte command:{0,1,2,3,6,7,8,0x0c,0x1c,0xff}){
   byte size=command==3?1:command==0x0c?7:command==0x1c?8:0;
   Serial.input={0x55,0xaa,0,command,0,size};Serial.position=0;
   Serial.input.resize(6+size,0);Serial.input.push_back(byte(0xff+command+size));
   p.serviceSerial(60002);
   assert(p.lastMcuReceived==1000&&!p.commands);
  }
  for(byte command:{0x0c,0x1c}){
   p.receivedCommand[2]=3;p.receivedCommand[3]=command;p.commandLength=p.receivedCommand[5]=0;
   unsigned before=p.commands;p.processSerialCommand(60003);
   assert(p.commands==before+1 && p.lastTimeRequested==60003);
  }
 }
 // Tuya status reports can pack several typed DPs in one frame.
 {
  Probe p;
  const byte report[]={1,1,0,1,1, 0xf0,0,0,2,7,8, 6,1,0,1,1, 3,2,0,4,0,0,0,42};
  p.frame(7,1,0);
  memcpy(p.receivedCommand+6,report,sizeof(report));
  // Reject a truncated tail before applying even the first DP.
  p.commandLength=p.receivedCommand[5]=sizeof(report)-1;
  p.processSerialCommand(1001);
  assert(!p.on.getBoolean()&&!p.lock.getBoolean()&&!p.receivedStates[5]&&p.lastMcuReceived==1000);
  p.commandLength=p.receivedCommand[5]=sizeof(report);
  p.processSerialCommand(1002);
  assert(p.on.getBoolean()&&p.lock.getBoolean()&&p.temp.getDouble()==21);
  assert(p.receivedStates[0]&&p.receivedStates[4]&&p.receivedStates[5]);
  assert(p.notifications==1&&p.lastMcuReceived==1002);
  p.frame(7,6,1);
  p.receivedCommand[7]=4; // An enum with a boolean's width is still a different type.
  p.receivedCommand[10]=0;p.processSerialCommand(1003);
  assert(p.lock.getBoolean()&&p.lastMcuReceived==1000);
 }
 {
  Probe p;p.frame(7,6,0);
  // A large vendor-specific raw DP precedes the keypad report.
  p.commandLength=1017;p.receivedCommand[4]=3;p.receivedCommand[5]=249;
  byte* dp=p.receivedCommand+6;dp[0]=0xf0;dp[1]=0;dp[2]=3;dp[3]=240;
  const byte lock[]={6,1,0,1,1};memcpy(dp+1012,lock,sizeof(lock));
  p.processSerialCommand(1000);assert(p.lock.getBoolean());
 }
 {
  Probe p;p.mcuInitializeState=6;
  for(unsigned i=0;i<6;++i)p.receivedStates[i]=true;
  p.frame(7,0x66,0);assert(p.mcuInitializeState==6);
  p.frame(7,0x67,5);assert(p.mcuInitializeState==6);
  p.frame(7,0x67,3);assert(p.mcuInitializeState==7);
 }
 for(byte model:{byte(MODEL_BHT_002_GBLW),byte(MODEL_BAC_002_ALW)}) {
  for(unsigned factor:{1U,2U,10U}){
   const unsigned minimum=5U*factor,maximum=(model==MODEL_BHT_002_GBLW?45U:35U)*factor;
   for(uint32_t raw:{0U,minimum-1,minimum,maximum,maximum+1,UINT32_MAX}){
    Probe p;p.factor=factor;p.model.setByte(model);p.frame(7,2,0);p.commandLength=8;p.receivedCommand[5]=8;p.receivedCommand[9]=4;
    for(unsigned i=0;i<4;++i)p.receivedCommand[10+i]=static_cast<byte>(raw>>(24U-i*8U));
    p.processSerialCommand(1000);const bool valid=raw>=minimum && raw<=maximum;
    assert(p.receivedStates[1]==valid && p.targetTemperatureManualMode==(valid?double(raw)/factor:21.5));
   }
  }
 }
 for(int stage:{2,5,6,7}){
  Probe p;p.mcuInitializeState=stage;p.frame(0,1,0);assert(p.mcuInitializeState==stage);
  p.frame(0,0,0);assert(p.mcuInitializeState==1);
 }
 {
  Probe p;unsigned recoveries=0;
  p.onConfigurationRequest=[&]{++recoveries;return true;};
  for(byte command:{4,5})for(byte size:{0,1,2})for(byte mode:{0,1,2,255}){
   p.receivedCommand[0]=0x55;p.receivedCommand[1]=0xaa;p.receivedCommand[2]=1;
   p.receivedCommand[3]=command;p.commandLength=p.receivedCommand[5]=size;p.receivedCommand[6]=mode;
   unsigned before=recoveries;p.processSerialCommand(1001);
   assert(recoveries-before==((command==4&&size==0)||(command==5&&size==1&&mode<=1)));
   assert(p.commands==recoveries);
  }
 }
 for(unsigned value=0;value<256;++value){
  for(byte dp:{1,4,5,6}){
   Probe p;
   p.on.setBoolean(true);p.eco.setBoolean(true);p.lock.setBoolean(true);
   const int slot=dp==1?0:dp-2;
   for(bool& ready:p.receivedStates)ready=true;
   p.receivedStates[slot]=false;p.mcuInitializeState=6;
   p.frame(7,dp,value);
   const bool accepted=value<=1;
   assert(p.mcuInitializeState==(accepted?7:6)&&p.receivedStates[slot]==accepted);
   assert(p.on.getBoolean()==(dp!=1||value!=0));
   assert(p.mode.equalsString(dp==4&&value==0?"auto":"off"));
   assert(p.eco.getBoolean()==(dp!=5||value!=0)&&p.lock.getBoolean()==(dp!=6||value!=0));
   assert(p.notifications==(value==0?1U:0U));
  }
 }
 for(unsigned value=0;value<256;++value){
  Probe heartbeat;heartbeat.frame(0,value,0);assert(heartbeat.unknown==(value>1?1U:0U)&&!heartbeat.receivingDataFromMcu&&heartbeat.commands==0);
  Probe sys;sys.frame(7,0x66,value);const char*expected=value==0?"cool":value==1?"heat":value==2?"fan":"heat";
  assert(sys.sys.equalsString(expected)&&sys.unknown==(value>2));
  assert(sys.notifications==(value==0||value==2?1U:0U));
  Probe fan;fan.frame(7,0x67,value);expected=value==0?"auto":value==1?"high":value==2?"medium":"low";
  assert(fan.fan.equalsString(expected)&&fan.unknown==(value>3));
  assert(!strcmp(fan.lastLog,value>3?"unknown":"fanSpeed_x67"));
  assert(fan.notifications==(value<3?1U:0U));
  Probe heater;heater.fanMode=nullptr;heater.systemMode=nullptr;
  heater.frame(7,0x66,value);heater.frame(7,0x67,value);assert(heater.notifications==0);
  assert(!strcmp(heater.lastLog,"enum_x67"));
  heater.frame(7,0x68,value);
  assert(!strcmp(heater.lastLog,value<=1?"boolean_x68":"unknown"));
  assert(heater.notifications==0&&heater.commands==0);
  if((value>=1&&value<=6)||value==0x65||value==0x66||value==0x67||value==0x68)continue;
  Probe dp;dp.frame(7,value,1);assert(dp.unknown==1&&dp.notifications==0&&dp.commands==0);
  assert(dp.sys.equalsString("heat")&&dp.fan.equalsString("low")&&dp.targetTemperatureManualMode==21.5);
  for(bool received:dp.receivedStates)assert(!received);
 }
 for(byte model:{byte(MODEL_BHT_002_GBLW),byte(MODEL_BAC_002_ALW)})for(unsigned raw=0;raw<256;++raw){
  Probe p;p.model.setByte(model);p.commandLength=58;
  p.receivedCommand[0]=0x55;p.receivedCommand[1]=0xaa;p.receivedCommand[2]=1;
  p.receivedCommand[3]=7;p.receivedCommand[5]=58;p.receivedCommand[6]=model==MODEL_BAC_002_ALW?0x68:0x65;p.receivedCommand[9]=54;
  for(unsigned i=0;i<54;i+=3){p.receivedCommand[i+11]=i/3%6+1;p.receivedCommand[i+12]=40;}
  p.receivedCommand[12]=raw;p.processSerialCommand(1000);
  const bool valid=raw>=10U&&raw<=(model==MODEL_BHT_002_GBLW?90U:70U);
  assert((p.schedulesDataPoint!=0)==valid);
  assert(p.notifications==(valid?1U:0U));
  if(valid){
   assert(p.schedules[2]==raw);p.processSerialCommand(1001);assert(p.notifications==1);
   ++p.receivedCommand[63];p.processSerialCommand(1002);
   assert(p.notifications==2&&p.schedules[53]==41);
   // A reordered report must preserve all three groups of the confirmed program.
   byte confirmed[54];memcpy(confirmed,p.schedules,sizeof(confirmed));
   p.receivedCommand[14]=0;p.receivedCommand[12]=64;p.processSerialCommand(1003);
   assert(!memcmp(p.schedules,confirmed,sizeof(confirmed))&&p.notifications==2);
  }else for(byte value:p.schedules)assert(value==0);
 }
 puts("PASS all byte values for heartbeat, data points, system mode and fan mode preserve legacy behavior");
}
"""
        self.compile_run(source,'medium_mcu_protocol')

    def test_serial_index_bounds_and_temperature_precision(self):
        source = r'''
#include "properties.h"
struct DelayedSerial : TestSerial {
    bool gap=false;
    int read(){if(gap){gap=false;return -1;}return TestSerial::read();}
} delayedSerial;
#define Serial delayedSerial
const unsigned BECABITS1_TEMP_01=4U, BECABITS1_TEMP_10=8U;
const unsigned char COMMAND_START[]={0x55,0xaa};
struct Probe {
    unsigned char receivedCommand[1024]{};
    int receiveIndex=-1,commandLength=-1,handled=0;
    unsigned long lastSerialByte=0,lastMcuReceived=0;
    WProperty precision{"precision","Precision",DOUBLE};WProperty*temperaturePrecision=&precision;
    void processSerialCommand(unsigned long){++handled;}
'''
        for name in ["resetAll", "serviceSerial", "temperatureStepFromBits", "getTemperatureFactor", "getTemperaturePrecision", "decodeMcuValue"]:
            source += regressions.method(ROOT / "WThermostat/WBecaDevice.h", name) + "\n"
        source += r'''
};
int main(){
    for(int index:{INT_MIN,-2,-1,0,1022,1023,INT_MAX}){
        Probe p;p.receiveIndex=index;p.lastSerialByte=1;
        Serial.position=0;Serial.input={0x55,0x55,0xaa,0,0,0,0,0xff};p.serviceSerial(1);
        assert(p.handled==1&&p.receiveIndex==-1);
    }
    Probe p;
    Serial.position=0;Serial.input={0x55,0xaa,0,0,0,0};
    p.serviceSerial(2);assert(p.handled==0 && p.receiveIndex==5);
    Serial.input.push_back(0xff);Serial.gap=true;p.serviceSerial(2);
    assert(p.handled==0 && p.receiveIndex==5);
    p.serviceSerial(3);assert(p.handled==1 && p.receiveIndex==-1);
    // Lose the checksum or the last two bytes. The next frame starts without an idle gap.
    for(unsigned missing:{1U,2U}){
        Probe q;
        Serial.input={0x55,0xaa,1,0,0,1,1,2};Serial.input.resize(8-missing);Serial.position=0;
        q.serviceSerial(4);
        for(byte b:{0x55,0xaa,1,0,0,1,1,2}){
            Serial.input.push_back(b);q.serviceSerial(5);
        }
        assert(q.handled==1&&q.receiveIndex==-1);
    }
    for(unsigned flags : {0U,4U,8U,12U}){
        p.precision.setDouble(p.temperatureStepFromBits(flags));
        assert(p.getTemperatureFactor()==(flags&4U?10.0:flags&8U?1.0:2.0));
    }
    for(double step:{0.1,0.5,1.0}){
        p.precision.setDouble(step);assert(p.getTemperaturePrecision()==step);
        assert(fabs(1.0/p.getTemperatureFactor()-step)<1e-14);
        const byte bytes[]={0x7f,0xff,0xff,0xff};
        assert(fabs(p.decodeMcuValue(bytes)/p.getTemperatureFactor()-double(INT32_MAX)*step)<1e-7);
    }
    puts("PASS serial index guard, resync and double temperature precision");
}
'''
        self.compile_run(source, "maintenance_serial")

    def test_state_enum(self):
        text = BECA.read_text()
        const = text[
            text.index("#define COUNT_DEVICE_MODELS") : text.index("//typedef")
        ]
        start = text.index("\t\tthis->state = nullptr;")
        end = text.index("\n\t\tthis->addProperty(state);", start) + len(
            "\n\t\tthis->addProperty(state);"
        )
        s = (
            r"""
        #include "Arduino.h"
        #include "Stream.h"
        #include "lib/WAdapter/WAdapter/WProperty.h"
        #include "lib/WAdapter/WAdapter/WHeatingCoolingProperty.h"
        #include "lib/WAdapter/WAdapter/WStringStream.h"
        """
            + const
            + r"""
        struct Probe{WProperty*state=nullptr;int model;int getThermostatModel(){return model;}
         void addProperty(WProperty*){}void updateModeAndAction(){}
         Probe(int model):model(model){
        """
            + text[start:end]
            + r"""
         }~Probe(){delete state;}
        };
        int main(){for(int model:{MODEL_BHT_002_GBLW,MODEL_BAC_002_ALW}){
         Probe p(model);WStringStream stream(1024);WJson json(&stream);p.state->toJsonStructure(&json,"state","/things/thermostat");
         bool coolingListed=strstr(stream.c_str(),"\"cooling\"");
         printf("%s schema lists cooling=%d\n",model==MODEL_BAC_002_ALW?"BAC":"BHT",coolingListed);
         assert(coolingListed==(model==MODEL_BAC_002_ALW));
         }}
        """
        )
        self.compile_run(s, "state_enum")
