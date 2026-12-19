"""Render production UI methods with fake device data, without a thermostat.

This preview never forwards requests to a device. POST requests are rejected.
"""
import argparse
import atexit
import configparser
import json
import re
import subprocess
import tempfile
from functools import cache
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

from native_support import BECA, NETWORK, ROOT, compiler, method


def raw_asset(path, name):
    match = re.search(re.escape(name) + r'\[\].*?R"=====\((.*?)\)=====";', path.read_text(), re.DOTALL)
    if not match:
        raise ValueError(f"Missing production asset {name}")
    return match.group(1)


@cache
def build_preview(cxx, version):
    beca = BECA.read_text()
    network = NETWORK.read_text()
    log = ROOT / "WThermostat/WLogDevice.h"
    clock = ROOT / "WThermostat/WClock.h"
    source = r'''
#define VERSION PREVIEW_VERSION
#include "Arduino.h"
#include "WThermostat/WMcuWrites.h"
#include "WThermostat/WPanelReports.h"
#include "WThermostat/WSchedule.h"
#include "Stream.h"
#include <map>
#include <new>
unsigned heapBudget, maxBlock, freeHeap, demoImage;
bool failResponse, failHeaderWrite, schedulesReady;
size_t allocationBudget=SIZE_MAX;
struct Chip{unsigned getChipId(){return 12345;}unsigned getFlashChipId(){return 123;}
unsigned getFlashChipSize(){return 1048576;}unsigned getFlashChipRealSize(){return 1048576;}
    unsigned getSketchSize(){return demoImage ? demoImage : 472112;}
    unsigned getFreeSketchSpace(){return 0xfa000U-((getSketchSize()+4095U)&~4095U);}
String getResetReason(){return "Software/System restart";}String getResetInfo(){return "No exception";}unsigned getFreeHeap(){return freeHeap - (heapBudget ? heapBudget-allocationBudget : 0);}unsigned getMaxFreeBlockSize(){return maxBlock;}unsigned getHeapFragmentation(){return 3;}}ESP;

#include "lib/WAdapter/WAdapter/WPageResponse.h"
void*operator new(size_t size,const std::nothrow_t&)noexcept{
    if(failResponse || size>maxBlock || size>allocationBudget || (failHeaderWrite && size>200))return nullptr;
    allocationBudget-=size;return ::operator new(size);
}
enum WebRequestMethod{HTTP_GET=1,HTTP_POST=2};
struct AsyncWebServerRequest{
    struct Parameter {String text;const String&value(){return text;}} confirmation;
    int verb=HTTP_GET;bool confirmed=false,controls=false;
    int method(){return verb;}
    bool hasParam(const char*name,bool body){return body ? confirmed&&!strcmp(name,"confirm") : controls&&!strcmp(name,"controls");}
    Parameter*getParam(const char*name,bool body){return hasParam(name,body)?&confirmation:nullptr;}
    void removeHeaders(){}
    struct Client{int localIP(){return 1;}};Client*client(){return nullptr;}
    std::string body;int status=0;
    AsyncWebServerRequest(){allocationBudget=heapBudget?heapBudget:SIZE_MAX;}
    void send(WPageResponse*r){
        assert(r->_sourceValid());r->startForTest();uint8_t data[536];
        while(size_t size=r->_fillBuffer(data,sizeof(data)))body.append(reinterpret_cast<char*>(data),size);
        assert(body.size()==r->contentLength());status=200;delete r;
    }
    void send(int code){status=code;body.clear();}
    void send(int code,const char*,const char*){send(code);}
    void send_P(int code,const char*,const char*){send(code);}
};
#include "lib/WAdapter/WAdapter/WHtmlPages.h"
#include "lib/WAdapter/WAdapter/WPage.h"
struct Ip{bool isSet()const{return true;}String toString()const{return "192.0.2.10";}};
using IPAddress=Ip;
struct Wifi{int softAPIP(){return 1;}Ip localIP(){return {};}Ip subnetMask(){return {};}Ip gatewayIP(){return {};}Ip dnsIP(int){return {};}
String macAddress(){return "AA:BB:CC:DD:EE:FF";}String BSSIDstr(){return "02:11:22:33:44:55";}int RSSI(){return -62;}}WiFi;
struct Log{template<class...T>void notice(T...){}};
enum class wnWifiMode{WIFIMODE_STATION,WIFIMODE_FALLBACK};using wnWifiMode_t=wnWifiMode;
const char*CT_TEXT_HTML="text/html",*CT_TEXT_PLAIN="text/plain",*ID_NETWORK="network";
const char*FORM_PW_NOCHANGE="___NOCHANGE___";
struct WDevice{
    WDevice*next=nullptr;WPage*firstPage=nullptr;const char*id;const char*name;
    WDevice(const char*i,const char*n):id(i),name(n){}
    std::function<void(WCheckedPrint*)>info,home;
    void printHomeControls(WCheckedPrint*p){if(home)home(p);}
    std::function<void(AsyncWebServerRequest*,WCheckedPrint*)>config;
    bool isProvidingConfigPage(){return true;}bool hasInfoPage(){return static_cast<bool>(info);}
    const char*getId(){return id;}const char*getName(){return name;}
    void printInfoPage(WCheckedPrint*p){if(info)info(p);}
    void printConfigPage(AsyncWebServerRequest*r,WCheckedPrint*p){if(config)config(r,p);}
};
constexpr int MQTT_CONNECT_BAD_CREDENTIALS=4, MQTT_CONNECT_UNAUTHORIZED=5;
struct Net{
    struct Mqtt { int result=0; int state(){return result;} } client;
    Mqtt* mqttClient=&client;
    bool isMqttConnected(){return client.state()==0;}
    Log logger;Log*wlog=&logger;WDevice*firstDevice=nullptr;
    String applicationName="WThermostatBeca",firmwareVersion=PREVIEW_VERSION,csrfToken="preview-token",address;
    bool debug=false,enabled=true,staticEnabled=false,bssidLocked=false;const char*restartFlag=nullptr;
    unsigned long apStartedAt=0;wnWifiMode wifiModeRunning=wnWifiMode::WIFIMODE_STATION;
    Log*log(){return &logger;}bool isWebServerRunning(){return true;}
    const char*getIdx(){return "Living-room";}String getFirmwareVersion(){return firmwareVersion;}
    bool isSupportingMqtt(){return enabled;}bool isSupportingMqttHASS(){return true;}
    bool isSupportingMqttSingleValues(){return false;}bool isSupportingApFallback(){return true;}
    bool isAuthenticationRequired(){return true;}
    bool isStaticIpEnabled(){return staticEnabled;}bool isSoftAP(){return false;}
    bool recoveryApActive=false;unsigned long recoveryApStartedAt=0;
    const char*getSsid(){return "Example Wi-Fi";}const char*getPassword(){return "fake-password";}
    bool ensureNetworkStrings(){return true;}String getBssid(){return bssidLocked ? "02:11:22:33:44:55" : "";}bool isWifiConnected(){return true;}
    const char*getStaticIp(){return address.c_str();}const char*getSubnetMask(){return "255.255.255.0";}
    const char*getGateway(){return demoImage ? "192.0.2.1" : "";}
    const char*getDns1(){return getGateway();}const char*getDns2(){return demoImage ? "192.0.2.2" : "";}
    const char*getMqttServer(){return "mqtt.example.test";}const char*getMqttPort(){return "1883";}
    const char*getMqttUser(){return "thermostat";}const char*getMqttPassword(){return "fake-password";}
    const char*getMqttTopic(){return "thermostat/living-room";}Ip getDeviceIp(){return {};}
};
'''
    # Add the real header/footer and handlers to the mock network class.
    start = network.index("\ttemplate<class T, typename ... Args> WCheckedPrint * httpHeader")
    end = network.index("\n\tString getClientName", start)
    methods = method(NETWORK, "getCsrfToken") + method(NETWORK, "printHttpButton") + method(NETWORK, "printHttpCaption") + network[start:end]
    for name in ("settingsUnavailable", "mqttLoginRejected", "handleHttpRootRequest", "handleHttpDeviceConfiguration", "handleHttpDevicePage", "handleHttpDevicePageSubmitted", "webReturnStatusPage", "ipToStr", "handleHttpNetworkConfiguration", "firmwareUploadCapacity", "handleHttpFirmwareUpdate", "handleHttpInfo"):
        methods += method(NETWORK, name)
    source = source.removesuffix("};\n") + methods + "\n};\n"
    source += beca[beca.index("const static char HTTP_CONFIG_SCHTAB_HEAD"):beca.index("class WBecaDevice:")]
    source += '\nconst char HTTP_TEXT_CLOCK_HOWTO[]=' + json.dumps(raw_asset(clock, "HTTP_TEXT_CLOCK_HOWTO")) + ';\n'
    source += "\n".join(line for line in (NETWORK.parent / "WLog.h").read_text().splitlines()
                        if line.startswith("#define LOG_LEVEL_")) + "\n"
    log_source = log.read_text()
    source += log_source[log_source.index("const char* ID_LOGDEVICE"):log_source.index("AsyncWebSocket wslog")]
    source += r'''
struct Value{
    String text;bool flag=true,missing=false;double reading=20;
    Value(const char*s=""):text(s){}bool equalsString(const char*s){return text==s;}
    bool isNull(){return missing;}bool getBoolean(){return flag;}byte getByte(){return 1;}
    double getDouble(){return missing?0:reading;}int getInteger(){return 60;}const char*c_str(){return text.c_str();}
};
struct PreviewChoice { const char* text; PreviewChoice*next; const char*c_str(){return text;} };
struct ControlValue : Value {
    const char* id; PreviewChoice* choices;
    ControlValue(const char*id,const char*current,PreviewChoice* choices=nullptr):Value(current),id(id),choices(choices){}
    const char*getTitle(){return !strcmp(id,"mode")?"Mode":!strcmp(id,"preset")?"Preset":"Fan";}
    const char*getId(){return id;}
    int getType(){return choices ? 6 : 1;}bool isReadOnly(){return !flag;}
    PreviewChoice*enumValues(){return choices;}
};
using WProperty=ControlValue;
enum{DOUBLE=1};
struct PanelClock{bool isValidTime(){return true;}int getWeekDay(){return 2;}int getHours(){return 12;}int getMinutes(){return 34;}};
struct Beca{
    WMcuWrites writes;
    WPanelReports panel{37,42,1,1,true};
    WPage*reinitPage=nullptr;unsigned resyncs=0;
    ~Beca(){delete reinitPage;}
    void addPage(WPage*page){reinitPage=page;}
    void startMcuInitialize(){++resyncs;}
    Net*network;Value value;Value*deadzoneTemp=&value;
    ControlValue resume{"switchBackToAuto","true"},lock{"locked","true"};
    WProperty*switchBackToAuto=&resume,*locked=&lock;
    bool floorConfigured=true;
    Value sensor{"Fake <MCU> & sensor"},modeValue{"heat"},schedule{"off"},hold{"manual"},activity{"heating"},eco,measured,power;
    Value*mcuId=&sensor,*schedulesMode=&schedule,*holdState=&hold,*systemMode=nullptr,*action=&activity,*state=&activity;
    Value*deviceOn=&power,*actualTemperature=&measured,*actualFloorTemperature=&value,*ecoMode=&eco;
    PanelClock clock;PanelClock*wClock=&clock;
    PreviewChoice fanOnly{"fan_only",nullptr},cool{"cool",&fanOnly},heat{"heat",nullptr},automatic{"auto",&heat},off{"off",&automatic};
    PreviewChoice scheduler{"scheduler",nullptr},away{"away",nullptr},none{"none",&away};
    PreviewChoice high{"high",nullptr},medium{"medium",&high},low{"low",&medium},automaticFan{"auto",&low};
    ControlValue modeControl{"mode","heat",&off},target{"targetTemperature","20"},presetControl{"preset","none",&none},fan{"fanMode","low",&automaticFan};
    WProperty*mode=&modeControl,*preset=&presetControl,*fanMode=nullptr,*targetTemperature=&target;
    bool ready=true;bool controllerReady(){return ready;}float getTemperaturePrecision(){return 1/factor;}
    unsigned long lastHeartBeat=0,lastMcuReceived=0,lastTimeRequested=0,lastTimeSent=0;
    int model=MODEL_BHT_002_GBLW;float factor=2;
    Beca(Net*n):network(n){eco.flag=false;measured.reading=18.5;loadProgram(2);}
    void loadProgram(int scale){
        factor=scale;
        const byte hours[]={6,8,12,14,17,22},temps[]={20,17,19,17,21,16};
        for(unsigned i=0;i<18;i++){
            schedules[3*i]=i%6==0?30:0;schedules[3*i+1]=hours[i%6]+(i>=6 && i%6==0);
            schedules[3*i+2]=temps[i%6]*scale;
        }
    }
    void setProfile(int selected, bool floorEnabled=true) {
        model=selected;
        floorConfigured=floorEnabled;
        actualFloorTemperature=(model==MODEL_BHT_002_GBLW && floorEnabled) ? &value : nullptr;
        systemMode=(model==MODEL_BAC_002_ALW) ? &modeValue : nullptr;
        fanMode=systemMode ? &fan : nullptr;heat.next=systemMode ? &cool : nullptr;
        off.next=systemMode ? &heat : &automatic;away.next=systemMode ? &scheduler : nullptr;
    }
    const char*getId(){return "thermostat";}
    bool isMcuInitialized(){return true;}bool receivedSchedules(){return schedulesReady;}
    int getThermostatModel(){return model;}double getTemperatureFactor(){return factor;}
    bool isSupportingHeatingRelay(){return !systemMode;}bool isSupportingCoolingRelay(){return false;}
    int currentSchedulePeriod=6;byte schedules[54]{};byte getSchedulesDayOffset(){return 0;}
    String getValueOrEmpty(AsyncWebServerRequest*,const char*key) {
        if(!strcmp(key,"w4t"))return "19.5";
        if(!strcmp(key,"w5h"))return "18:00";
        return getSchedulesValue(key);
    }
''' + ''.join(method(BECA, name) for name in (
        "getSchedulesPeriod", "getSchedulesStartAddress", "getSchedulesValue", "scheduleBaseline", "printConfigPage",
        "printInfoPage", "printApply", "scheduleTime", "nextResumePeriod", "printHomeToggle", "printResumeHint",
        "printHomeControls", "printScheduleConflict"))
    schedule = beca.split("schedulePage->setPrintPage(", 1)[1].split("schedulePage->setSubmittedPage(", 1)[0]
    schedule = schedule[schedule.index("{") + 1:schedule.rindex("});")]
    source += '\nvoid printSchedules(AsyncWebServerRequest*request,WCheckedPrint*page){WPage item("schedules","Schedules");WPage*schedulePage=&item;' + schedule + "}\n"
    reinit = beca[beca.index("WPage * reinitPage="):beca.index("this->addPage(reinitPage);") + len("this->addPage(reinitPage);")]
    source += "void installResyncPage(){" + reinit + "}\n};\n"
    source += r'''
struct Clock{
    Net*network;Value server{"pool.ntp.org"},zone{"99"},dst{"0,3,0,2,120"},standard{"0,10,0,3,60"};
    Value*ntpServer=&server,*timeZoneConfig=&zone,*timeDST=&dst,*timeSTD=&standard;
    Value formatted{"2026-10-27 12:34:56"},offsetValue;Value*epochTimeLocalFormatted=&formatted,*offset=&offsetValue;
    bool ntpRunning=true;uint64_t lastSyncUs=0;uint32_t ntpTime=0;int lastDiff=0;bool isValidTime(){return true;}
    Clock(Net*n):network(n){}const char*getId(){return "clock";}
'''+method(clock, "printConfigPage")+method(clock, "secondsSinceSync")+method(clock, "printInfoPage")+"\n};\n"
    source += r'''
struct Logging{
    Net*network;Logging(Net*n):network(n){}const char*getId(){return "logging";}
    int getlogLevelByte(){return 3;}int getlogLevelWebByte(){return 5;}
'''+method(log, "printConfigPage")+r'''
};
void emit(const char*name,AsyncWebServerRequest&r){printf("%s\n%s\x1e",name,r.body.c_str());}
int main(int argc, char** argv){
    assert(argc==8);
    heapBudget=std::stoul(argv[1]);
    maxBlock=std::stoul(argv[2]);
    failResponse=std::stoi(argv[3]);
    failHeaderWrite=std::stoi(argv[4]);
    schedulesReady=std::stoi(argv[5]);
    freeHeap=std::stoul(argv[6]);
    demoImage=std::stoul(argv[7]);
    Net net;Beca beca(&net);Clock clock(&net);Logging logging(&net);
    // Sample hardware for the guide. Keep the escaping and low-memory fixtures
    // unchanged when the renderer is used by regression tests.
    if(demoImage){
        testMillis=7654000;
        beca.sensor.text="IAYz2WK1th0cMLmL1.0.0";
        beca.lock.flag=false;
        beca.lastHeartBeat=testMillis-4000;
        beca.lastMcuReceived=testMillis-3500;
        beca.lastTimeSent=testMillis-72000;
        beca.value.reading=21;
        clock.ntpTime=1793100000;
        clock.lastSyncUs=micros64()-72000000;
    }
    WDevice therm("thermostat","Thermostat"),time("clock","Clock"),logs("logging","Logging");
    WPage schedules("schedules","Configure schedules"),weblog(ID_PAGE_LIVEWEBLOG,TITLE_PAGE_LIVEWEBLOG);
    beca.installResyncPage();
    therm.home=[&](WCheckedPrint*p){beca.printHomeControls(p);};
    therm.info=[&](WCheckedPrint*p){beca.printInfoPage(p);};time.info=[&](WCheckedPrint*p){clock.printInfoPage(p);};
    therm.config=[&](AsyncWebServerRequest*r,WCheckedPrint*p){beca.printConfigPage(r,p);};
    time.config=[&](AsyncWebServerRequest*r,WCheckedPrint*p){clock.printConfigPage(r,p);};
    logs.config=[&](AsyncWebServerRequest*r,WCheckedPrint*p){logging.printConfigPage(r,p);};
    therm.next=&time;time.next=&logs;therm.firstPage=&schedules;schedules.next=beca.reinitPage;logs.firstPage=&weblog;net.firstDevice=&therm;
    schedules.setPrintPage([&](AsyncWebServerRequest*r,WCheckedPrint*p){beca.printSchedules(r,p);});
    unsigned submitted=0;
    schedules.setSubmittedPage([&](AsyncWebServerRequest*r,WCheckedPrint*p){
        ++submitted;
        if(demoImage)beca.printScheduleConflict(r,p);
        else p->print("Submitted preview");
    });
    {AsyncWebServerRequest r;net.handleHttpRootRequest(&r);emit("/config",r);}
    {AsyncWebServerRequest r;r.controls=true;net.handleHttpRootRequest(&r);emit("/controls-preview",r);}
    {AsyncWebServerRequest r;beca.ready=false;net.handleHttpRootRequest(&r);emit("/home-wait",r);beca.ready=true;}
    {AsyncWebServerRequest r;beca.measured.missing=true;net.handleHttpRootRequest(&r);
     emit("/home-sensor",r);beca.measured.missing=false;}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BAC_002_ALW);
     if(demoImage){
        beca.modeControl.text="cool";beca.activity.text="cooling";beca.fan.text="medium";
        beca.measured.reading=25.5;beca.target.reading=23;
     }
     net.handleHttpRootRequest(&r);emit("/home-bac",r);beca.setProfile(MODEL_BHT_002_GBLW);
     beca.modeControl.text="heat";beca.activity.text="heating";beca.measured.reading=18.5;beca.target.reading=20;}
    {AsyncWebServerRequest r;beca.target.reading=45;
     net.handleHttpRootRequest(&r);emit("/home-high",r);beca.target.reading=20;}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BAC_002_ALW);
     beca.target.reading=5;beca.activity.text="cooling";beca.modeControl.text="cool";
     net.handleHttpRootRequest(&r);emit("/home-low",r);
     beca.setProfile(MODEL_BHT_002_GBLW);beca.activity.text="heating";beca.modeControl.text="heat";beca.target.reading=20;}
    {AsyncWebServerRequest r;beca.target.flag=false;beca.target.missing=beca.eco.flag=true;beca.presetControl.text="away";
     net.handleHttpRootRequest(&r);emit("/home-eco",r);beca.target.flag=true;beca.target.missing=beca.eco.flag=false;beca.presetControl.text="none";}
    {AsyncWebServerRequest r;beca.writes.sent({6,1},1);net.handleHttpRootRequest(&r);emit("/home-pending",r);beca.writes={};}
    {AsyncWebServerRequest r;beca.target.missing=true;net.handleHttpRootRequest(&r);emit("/home-unknown",r);beca.target.missing=false;}
    {AsyncWebServerRequest r;beca.modeControl.text=beca.schedule.text="auto";net.handleHttpRootRequest(&r);
     emit("/home-auto",r);beca.modeControl.text="heat";beca.schedule.text="off";}
    {AsyncWebServerRequest r;beca.power.flag=false;beca.modeControl.text=beca.activity.text="off";net.handleHttpRootRequest(&r);
     emit("/home-off",r);beca.modeControl.text="heat";beca.activity.text="heating";beca.power.flag=true;}
    {AsyncWebServerRequest r;net.handleHttpNetworkConfiguration(&r);emit("/wifi",r);}
    {AsyncWebServerRequest r;net.enabled=false;net.handleHttpNetworkConfiguration(&r);emit("/wifi-off",r);net.enabled=true;}
    {AsyncWebServerRequest r;net.staticEnabled=true;
     if(demoImage){net.address="192.0.2.10";net.bssidLocked=true;}
     net.handleHttpNetworkConfiguration(&r);emit("/wifi-static",r);net.staticEnabled=net.bssidLocked=false;}
    {AsyncWebServerRequest r;net.address="<IP>'&";net.handleHttpNetworkConfiguration(&r);emit("/wifi-escaped",r);net.address="";}
    {AsyncWebServerRequest r;net.handleHttpDeviceConfiguration(&r,&therm);emit("/thermostat",r);}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BAC_002_ALW,!demoImage);net.handleHttpDeviceConfiguration(&r,&therm);emit("/thermostat-bac",r);beca.setProfile(MODEL_BHT_002_GBLW);}
    {AsyncWebServerRequest r;beca.factor=10;net.handleHttpDeviceConfiguration(&r,&therm);emit("/thermostat-fine",r);beca.factor=2;}
    {AsyncWebServerRequest r;net.handleHttpDeviceConfiguration(&r,&time);emit("/clock",r);}
    {AsyncWebServerRequest r;net.handleHttpDeviceConfiguration(&r,&logs);emit("/logging",r);}
    {AsyncWebServerRequest r;net.handleHttpDevicePage(&r,&therm,&schedules);emit("/thermostat_schedules",r);}
    {AsyncWebServerRequest r;net.handleHttpDevicePageSubmitted(&r,&therm,&schedules);emit("/submitted-preview",r);}
    assert(submitted==(failResponse || failHeaderWrite || maxBlock<1024U ? 0U : 1U));
    {AsyncWebServerRequest r;net.webReturnStatusPage(&r,demoImage ? F("Update successful.") : F("Saved preview"),
         demoImage ? "ESP reboots now..." : "");emit("/saved-preview",r);}
    {AsyncWebServerRequest r;net.restartFlag="Preview status";net.handleHttpRootRequest(&r);emit("/restart-status-preview",r);net.restartFlag=nullptr;}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BAC_002_ALW);net.handleHttpDevicePage(&r,&therm,&schedules);emit("/schedules-bac",r);beca.setProfile(MODEL_BHT_002_GBLW);}
    {AsyncWebServerRequest r;beca.loadProgram(10);net.handleHttpDevicePage(&r,&therm,&schedules);emit("/schedules-fine",r);}
    {AsyncWebServerRequest r;beca.loadProgram(1);net.handleHttpDevicePage(&r,&therm,&schedules);emit("/schedules-whole",r);beca.loadProgram(2);}
    {AsyncWebServerRequest r;beca.schedules[2]=85;net.handleHttpDevicePage(&r,&therm,&schedules);emit("/schedules-high",r);}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BAC_002_ALW);beca.schedules[2]=15;
     net.handleHttpDevicePage(&r,&therm,&schedules);emit("/schedules-low",r);
     beca.setProfile(MODEL_BHT_002_GBLW);beca.loadProgram(2);}
    {AsyncWebServerRequest r;auto*p=net.httpHeader(&r,TITLE_PAGE_LIVEWEBLOG);if(p){net.printHttpCaption(p);p->print(FPSTR(HTTP_WEBLOG));p->print(FPSTR(HTTP_HOME_BUTTON));net.httpFooter(p);net.sendHttpPage(&r,p);}emit("/logging_weblog",r);}
    {AsyncWebServerRequest r;net.handleHttpDevicePage(&r,&therm,beca.reinitPage);emit("/thermostat_reinit",r);assert(beca.resyncs==0);}
    {AsyncWebServerRequest r;net.handleHttpFirmwareUpdate(&r);emit("/firmware",r);}
    {AsyncWebServerRequest r;net.handleHttpInfo(&r);emit("/info",r);}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BHT_002_GBLW,false);net.handleHttpInfo(&r);emit("/info-no-floor",r);beca.setProfile(MODEL_BHT_002_GBLW);}
    {AsyncWebServerRequest r;net.client.result=5;net.handleHttpInfo(&r);emit("/info-login-rejected",r);net.client.result=0;}
    {AsyncWebServerRequest r;beca.setProfile(MODEL_BAC_002_ALW);net.handleHttpInfo(&r);emit("/info-bac",r);}
}
'''
    directory = tempfile.TemporaryDirectory(prefix="wthermostat-ui-native-")
    atexit.register(directory.cleanup)
    cpp = Path(directory.name) / "preview.cpp"
    binary = cpp.with_suffix("")
    cpp.write_text('#define PREVIEW_VERSION ' + json.dumps(version) + '\n' + source)
    subprocess.run([*cxx, "-std=c++17", "-I", str(ROOT / "tests/native"),
                    "-I", str(ROOT), "-fsanitize=undefined", "-fno-sanitize-recover=all",
                    str(cpp), "-o", str(binary)], check=True)
    return binary


def configured_version():
    config = configparser.ConfigParser(interpolation=None)
    config.read([ROOT / "platformio.ini", ROOT / "platformio_override.ini"])
    return config["common"]["appversion"]


def render_pages(response_heap_budget=0, largest_heap_block=24000, response_allocation_fails=False,
                 fail_header_write=False, schedules_ready=True, free_heap=33000, *, demo_image=0):
    binary = build_preview(tuple(compiler()), configured_version())
    # Each scenario starts a fresh process, including its fake heap and device state.
    args = (response_heap_budget, largest_heap_block, response_allocation_fails, fail_header_write,
            schedules_ready, free_heap, demo_image)
    result = subprocess.check_output([binary, *(str(int(value)) for value in args)], text=True, timeout=30)
    pages = dict(record.split("\n", 1) for record in result.split("\x1e") if record)
    pages["/css"] = (ROOT / "ui/style.css").read_text()
    pages["/js"] = (ROOT / "ui/common.js").read_text() + (ROOT / "ui/admin.js").read_text()
    return pages


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "build_output/ui-preview")
    parser.add_argument("--serve", action="store_true")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    pages = render_pages()
    args.output.mkdir(parents=True, exist_ok=True)
    for route, scripts, css in (("/home.js", ["dial.js", "home.js"], "home.css"),
                                ("/program.js", ["schedules.js"], "editor.css")):
        pages[route] = "\n".join((ROOT / "ui" / script).read_text() for script in scripts)
        pages[route] += "\ndocument.head.appendChild(document.createElement('style')).textContent=" + json.dumps((ROOT / "ui" / css).read_text()) + ";"
    pages["/therm-live.js"] = (ROOT / "ui/weblog.js").read_text()
    for route, content in pages.items():
        suffix = ".css" if route == "/css" else ".js" if route == "/js" else ".html"
        (args.output / (route[1:] if route.endswith(".js") else route[1:] + suffix)).write_text(content)
    print(json.dumps({"pages": len(pages) - 2, "css_bytes": len(pages["/css"].encode()),
                      "js_bytes": len(pages["/js"].encode()), "output": str(args.output)}), flush=True)
    if args.serve:
        class Preview(BaseHTTPRequestHandler):
            def do_GET(self):
                path = urlsplit(self.path).path
                if path == "/":
                    path = "/config"
                if path not in pages:
                    self.send_error(404)
                    return
                data = pages[path].encode()
                self.send_response(200)
                self.send_header("Content-Type", "text/css" if path == "/css" else "text/javascript" if path == "/js" or path.endswith(".js") else "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_POST(self):
                self.send_error(405, "Read-only preview: no device is connected")

        ThreadingHTTPServer(("127.0.0.1", args.port), Preview).serve_forever()


if __name__ == "__main__":
    main()
