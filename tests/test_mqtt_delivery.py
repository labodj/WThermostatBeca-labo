"""MQTT commands, packet limits and state publication."""
import unittest

import native_support as native
from native_support import NETWORK, ROOT, method

MQTT = ROOT / "lib/WAdapter/WAdapter/WAdapterMqtt.h"


class MqttDeliveryTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_invalid_frames_never_reach_stream_or_callback(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    for (const auto& frame : std::vector<std::vector<byte>>{
            {0x30,5,0,2,'t',0,'v'}, {0x30,4,0,1,'+','v'}, {0x30,4,0,1,'#','v'},
            {0x32,6,0,1,'t',0,0,'v'}, {0x38,4,0,1,'t','v'}, {0x30,5,0,1,'t','v'},
            {0xd1,0}, {0xd0,1,1}, {0xd0,128,0}, {0x91,3,0,2,0}}) {
        Client transport, stream;
        WAdapterMqtt mqtt(false, transport, 128);
        transport.data = {0x20,2,0,0};
        assert(mqtt.connect("room"));
        mqtt.setStream(stream);
        mqtt.setCallback([](char*,char*,unsigned,bool){ assert(false); });
        transport.data.insert(transport.data.end(),frame.begin(),frame.end());
        testMillis = ULONG_MAX - 1000;
        assert(!mqtt.loop() && !mqtt.connected() && stream.sent.empty());
        transport.data = {0x20,2,0,0}; transport.pos = 0;
        assert(mqtt.connect("room"));
    }
}
''', 'mqtt_reject_frames')

    def test_mqtt_logging(self):
        source = (
            r"""
        #include "Arduino.h"
        #include "Stream.h"
        #include "lib/WAdapter/WAdapter/WProperty.h"
        #include "lib/WAdapter/WAdapter/WLog.h"
        #include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
        struct WDevice : WWritePolicy{
         bool propertyReplyPending=false;unsigned long lastStateNotify=1;
         bool isDeviceStateComplete(){return true;}bool acceptsCommands(){return true;}
         WProperty power{"deviceOn","Power",BOOLEAN};
         WDevice(){power.setBoolean(false);}
         WProperty*getPropertyById(const char*id){return !strcmp(id,"deviceOn")?&power:nullptr;}
         const char*getId(){return "thermostat";}const char*getName(){return "Thermostat";}
         bool isMqttRetain(){return true;}
         void handleUnknownMqttCallback(const String&,const String&,const String&,unsigned){}
        };
        #include "lib/WAdapter/WAdapter/WJsonParser.h"
        const char* MQTT_CMND="cmnd",*MQTT_STAT="stat";
        struct Probe{
         Print output;WLog logger;WLog*wlog=&logger;WAdapterMqtt*mqttClient;WDevice device;
         bool logging=false;
         Probe(WAdapterMqtt*m,int level):logger(0,level,&output),mqttClient(m){
          logger.setOnLogCommand([this](int,const char* message){
           if(logging)return;logging=true;
           const String line=String("notice: ")+message;
           publishMqtt("home/room/tele/log",line.c_str());logging=false;
          });
         }
         const char* getMqttTopic(){return "home/room";}const char*getMqttServer(){return "broker";}
         WDevice*getDeviceById(const char* id){return !strcmp(id,"thermostat")?&device:nullptr;}
         bool isMqttConnected(){return mqttClient->connected();}
         void disconnectMqtt(){mqttClient->disconnect();}
         void requestHassDiscovery(){}
        """
            + method(NETWORK, "publishMqtt")
            + method(NETWORK, "mqttStatePrefix")
            + method(NETWORK, "mqttCallback")
            + r"""
        };
        int main(){
         for(bool single:{false,true})for(int level:{0,4,5,6})
         for(bool retained:{false,true})for(bool qos:{false,true}){
          Client client;client.data={0x20,2,0,0};WAdapterMqtt mqtt(false,client,3096);assert(mqtt.connect("probe"));
          Probe p(&mqtt,level);mqtt.setCallback([&](char*t,char*b,unsigned n,bool replay){p.mqttCallback(t,b,n,replay);});
          std::string topic="home/room/cmnd/things/thermostat/properties";if(single)topic+="/deviceOn";
          std::string body=single?"true":"{\"deviceOn\":true}";
          size_t n=topic.size()+2+body.size()+2*qos;assert(n<128);client.data.push_back(0x30+2*qos+retained);client.data.push_back(n);
          client.data.push_back(topic.size()>>8);client.data.push_back(topic.size()&255);
          client.data.insert(client.data.end(),topic.begin(),topic.end());
          if(qos)client.data.insert(client.data.end(),{0x12,0x34});
          client.data.insert(client.data.end(),body.begin(),body.end());client.sent.clear();
          assert(mqtt.loop());bool applied=p.device.power.getBoolean();
          printf("%s loglevel=%d applied=%d\n",single?"single":"JSON",level,applied);
          assert(applied==!retained);
          assert(p.device.propertyReplyPending==(single&&!retained));
          assert(p.device.lastStateNotify==retained);
          if(retained&&qos)assert((client.sent==std::vector<byte>{0x40,2,0x12,0x34}));
          if(retained&&!qos)assert(client.sent.empty());
         }
        }
        """
        )
        self.compile_run(source, "mqtt_logging")

    def test_packet_write_owns_buffer_and_skips_sys_context(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
struct PausingClient : Client {
    std::function<void()> duringWrite;
    size_t write(const uint8_t* bytes, size_t size) override {
        if (duringWrite) {
            const auto hook = std::move(duringWrite);
            hook(); // ESP8266 holds the supplied pointer while it waits for TCP space.
        }
        return Client::write(bytes, size);
    }
};
int main() {
    PausingClient client;
    WAdapterMqtt mqtt(false, client, 128);
    client.data = {0x20, 2, 0, 0};
    assert(mqtt.connect("fixture")); client.sent.clear();
    client.duringWrite = [&]() {
        assert(mqtt.isPacketBusy() && !mqtt.publish("log", "busy"));
        assert(!mqtt.subscribe("#") && !mqtt.beginPublish("topic", 1, false));
    };
    assert(mqtt.publish("out", "first"));
    assert((client.sent == std::vector<uint8_t>{0x30,10,0,3,'o','u','t','f','i','r','s','t'}));
    assert(mqtt.publish("log", "later") && mqtt.connected());
    testCanYield = false;
    const auto before = client.sent;
    assert(!mqtt.publish("log", "http") && client.sent == before && mqtt.connected());
    mqtt.abort();
    assert(client.live && !mqtt.connected());
    testCanYield = true;
    mqtt.servicePendingStop();
    assert(!client.live);
}
''', 'mqtt_write_context')

    def test_serial_service_between_network_waits(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    Client client;
    WAdapterMqtt mqtt(false, client, 128);
    client.data = {0x20, 2, 0, 0};
    assert(mqtt.connect("fixture")); client.sent.clear();
    unsigned serviced=0;
    static int window=0;
    testMillis=ULONG_MAX-399;
    mqtt.setIdleCallback([&]() {
        assert(mqtt.isPacketBusy() && !mqtt.publish("log","nested"));
        if (++serviced==800) window=3;
    }, [](){return window;});
    // 800 full-window waits, then one service for each of the four chunks.
    assert(mqtt.publish("out","first") && serviced==804 && testMillis==400);
    assert((client.sent == std::vector<uint8_t>{0x30,10,0,3,'o','u','t','f','i','r','s','t'}));

    // Even occasional progress must not keep an incomplete packet alive forever.
    const unsigned long start=testMillis=ULONG_MAX-99;
    client.sent.clear(); window=0; serviced=0;
    mqtt.setIdleCallback([&]() { window=++serviced%450==0 ? 1 : 0; }, [](){return window;});
    assert(!mqtt.publish("out","second")&&!client.live&&!mqtt.isPacketBusy());
    assert(testMillis-start==MQTT_SOCKET_TIMEOUT*1000UL && client.sent.size()==4);
    client.sent.clear();client.pos=0; window=128;
    assert(mqtt.connect("fixture"));client.sent.clear();
    window=0;
    mqtt.setIdleCallback([&](){mqtt.abort();},[](){return window;});
    assert(!mqtt.publish("out","third") && client.sent.empty() && !client.live);
}
''', 'mqtt_write_deadline')

    def test_packet_buffer_failure_can_retry_without_sending(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
static bool lowMemory = true;
static unsigned attempts = 0;
void* operator new[](size_t size, const std::nothrow_t&) noexcept {
    if (size == 513) {
        ++attempts;
        if (lowMemory) return nullptr;
    }
    return ::operator new[](size);
}
int main() {
    Client client;
    WAdapterMqtt mqtt(false, client, 512);
    mqtt.disconnect();
    assert(attempts == 0 && client.sent.empty());
    assert(!mqtt.connect("room") && attempts == 1 && !client.connected());
    assert(!mqtt.publish("room/state", "unavailable") && client.sent.empty());
    lowMemory = false;
    client.data = {0x20, 2, 0, 0};
    assert(mqtt.connect("room") && attempts == 2);
    mqtt.disconnect();
    client.pos = 0;
    assert(mqtt.connect("room") && attempts == 2);
}
''', "mqtt_packet_allocation")

    def test_mqtt_eof_is_not_a_valid_ff_byte(self):
        source = r'''
#include "Arduino.h"
#include <functional>
const int MQTT_CONNECTION_TIMEOUT=-4,MQTT_CONNECTION_LOST=-3,MQTT_DISCONNECTED=-1,MQTT_SOCKET_TIMEOUT=2;
struct Client{int value=-1;bool stopped=false;bool connected(){return !stopped;}int available(){return 1;}int read(){return value;}void stop(){stopped=true;}};
struct Probe{Client client;Client*_client=&client;int _state=0;bool stopPending=false;unsigned long packetStarted=0;std::function<void()>onIdle;
'''+native.method(MQTT, 'readByte')+r'''
};
int main(){
 for(int value:{-1,0,255}){Probe p;p.client.value=value;uint8_t byte=42;
  assert(p.readByte(&byte)==(value>=0));
  if(value<0){assert(p.client.stopped&&p._state==MQTT_CONNECTION_LOST&&byte==42);}
  else{assert(!p.client.stopped&&byte==value);}
 }
 puts("PASS MQTT distinguishes EOF, zero and 0xff");
}
'''
        self.compile_run(source, 'mqtt_eof')

    def test_streaming_mqtt_rejects_oversize_before_writing(self):
        source = r'''
#include "properties.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
#include "lib/WAdapter/WAdapter/WStringProperty.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
#include <type_traits>
static_assert(!std::is_copy_constructible<WProperty>::value&&!std::is_copy_assignable<WProperty>::value);
static_assert(!std::is_copy_constructible<WStringStream>::value&&!std::is_copy_assignable<WStringStream>::value);
static_assert(!std::is_copy_constructible<WSettings>::value&&!std::is_copy_assignable<WSettings>::value);
static_assert(!std::is_copy_constructible<WAdapterMqtt>::value&&!std::is_copy_assignable<WAdapterMqtt>::value);
int main(){
 Client client;client.data={0x20,2,0,0};WAdapterMqtt mqtt(false,client,64);assert(mqtt.connect("test"));client.sent.clear();
 const std::string oversizedTopic(58,'x');
 for(const char*topic:{static_cast<const char*>(nullptr),"",oversizedTopic.c_str()}){
  assert(!mqtt.beginPublish(topic,0,false));assert(client.sent.empty());
  assert(!mqtt.publish(topic,"value")&&!mqtt.unsubscribe(topic)&&client.sent.empty());
 }
 assert(!mqtt.publish("x",nullptr)&&!mqtt.publish("x",nullptr,1,true)&&client.sent.empty());
 assert(mqtt.publish("x",nullptr,0,true));
 assert((client.sent==std::vector<uint8_t>{0x31,3,0,1,'x'}));
 client.sent.clear();
 assert(!mqtt.beginPublish("x",UINT_MAX,false)&&client.sent.empty());
 assert(!mqtt.beginPublish("x",65533,false)&&client.sent.empty());
 assert(mqtt.beginPublish("x",65532,false));
 assert((client.sent==std::vector<uint8_t>{0x30,0xff,0xff,0x03,0,1,'x'}));
 client.sent.clear();assert(mqtt.beginPublish("x",1,true));assert(mqtt.write(uint8_t('a'))==1);
 assert((client.sent==std::vector<uint8_t>{0x31,4,0,1,'x','a'}));
 WProperty sensor("temperature","Temperature",DOUBLE);
 String formatted;
 assert(sensor.mqttValue(formatted)==nullptr);
 sensor.setOnValueRequest([](WProperty* current){current->setDouble(0);});
 assert(!strcmp(sensor.mqttValue(formatted),String(0.0).c_str()));
 WSettingItem item;assert(item.value==nullptr&&item.address==0&&item.next==nullptr);
 puts("PASS ownership traits and streaming MQTT capacity/16-bit length limits");
}
'''
        self.compile_run(source, 'mqtt_streaming')

    def test_state_publish_failure_retains_retry_and_success_marks_delivery(self):
        source = r'''
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WProperty.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
const char*PROP_IDX="idx";
struct WDevice{unsigned long lastStateNotify=123;uint32_t lastStateFailure=0;bool stateRetryPending=false;WProperty value{"v","V",BOOLEAN};WProperty*firstProperty=&value;
 WDevice*next=nullptr;WDevice(){value.setBoolean(true);value.setUnChanged();}
 bool isDeviceStateComplete(){return true;}bool isMainDevice(){return false;}
 bool oversized=false;
 void toJsonValues(WJson*j,int){if(oversized)j->propertyString("data",std::string(180,'x').c_str());else j->propertyBoolean("v",true);}bool isMqttRetain(){return true;}
 bool isVisible(int){return true;}bool isMqttSendChangedValues(){return true;}};
struct Log{template<class...T>void notice(T...){}template<class...T>void verbose(T...){}template<class...T>void warning(T...){}};
struct Mqtt{bool succeeds=false;unsigned calls=0;WDevice* concurrent=nullptr;
 bool isPacketBusy(){return false;}bool publish(const char*,const char*,bool){
 ++calls;if(concurrent)concurrent->lastStateNotify=0;return succeeds;}int state(){return 0;}};
struct Ip{String toString(){return "ip";}};
struct Probe{Log logger;Log*wlog=&logger;Mqtt mqtt;Mqtt*mqttClient=&mqtt;String firmwareVersion="test";WStringStream stream{100};bool connected=true;
 bool isMqttConnected(){return connected;}void disconnectMqtt(){connected=false;}
 bool isSupportingMqtt(){return true;}bool isSupportingMqttSingleValues(){return true;}
 const char*getMqttServer(){return "broker";}const char*getIdx(){return "idx";}Ip getDeviceIp(){return {};}
 WStringStream*getMQTTResponseStream(){stream.flush();return &stream;}
 WDevice* firstDevice=nullptr;std::function<void()>onNotify;
''' + method(NETWORK, 'publishMqtt') + method(NETWORK, 'notify') + method(NETWORK, 'mqttSendDeviceState') + r'''
};int main(){testMillis=1000;Probe p;WDevice d;p.mqttSendDeviceState("state",&d);
 assert(p.mqtt.calls==1&&d.lastStateNotify==0&&d.stateRetryPending&&d.lastStateFailure==1000&&!p.connected&&!d.value.isChanged());
 p.mqttSendDeviceState("state",&d);assert(p.mqtt.calls==1);
 p.connected=true;p.mqtt.succeeds=true;testMillis=2000;p.mqttSendDeviceState("state",&d);
 assert(p.mqtt.calls==2&&d.lastStateNotify==2000&&!d.stateRetryPending&&!d.value.isChanged());
 p.firstDevice=&d;p.notify(false);assert(!d.value.isChanged()&&d.lastStateNotify==2000);
 p.notify(true);assert(d.value.isChanged()&&!d.lastStateNotify);
 d.oversized=true;p.mqttSendDeviceState("state",&d);
 assert(p.mqtt.calls==2&&d.lastStateNotify==0&&d.stateRetryPending&&d.lastStateFailure==2000&&p.connected);
 d.oversized=false;p.mqttSendDeviceState("state",&d);assert(p.mqtt.calls==3&&d.lastStateNotify==2000);
 p.mqtt.concurrent=&d;p.mqttSendDeviceState("state",&d);assert(!d.lastStateNotify);
 p.mqtt.concurrent=nullptr;testMillis=0;p.mqttSendDeviceState("state",&d);assert(d.lastStateNotify);}
'''
        self.compile_run(source, 'state_publish_retry')

    def test_periodic_state_uses_time_after_device_loop_and_handles_wrap(self):
        loop = method(NETWORK, 'loop')
        start = loop.index('device->loop(wMillis());')
        end = loop.index('device = device->next;', start)
        body = loop[start:end]
        source = r'''
#include "Arduino.h"
#include <cstdint>
struct Device{uint32_t lastStateNotify=0,stateNotifyInterval=60000,lastStateFailure=0;bool stateRetryPending=false;bool isDeviceStateComplete(){return true;}void loop(unsigned long){}};
struct Log{template<class...T>void notice(T...){}};
struct Probe{Log logger;Log*wlog=&logger;unsigned sends=0;
 bool isMqttConnected(){return true;}bool isSupportingMqtt(){return true;}
 void handleDeviceStateChange(Device*){++sends;}
 void tick(uint32_t now,Device*device){
''' + body + r'''
}};int main(){Probe p;Device d;d.lastStateNotify=1001;testMillis=1001;p.tick(1000,&d);assert(!p.sends);
 d.lastStateNotify=0;p.tick(1000,&d);assert(p.sends==1);
 d.lastStateNotify=UINT32_MAX-1000;testMillis=120000;p.tick(119999,&d);assert(p.sends==2);
 d.lastStateNotify=120000;testMillis=120001;p.tick(119999,&d);assert(p.sends==2);
 d.lastStateNotify=0; d.stateRetryPending=true; d.lastStateFailure=UINT32_MAX-499;
 for(unsigned elapsed=0;elapsed<1000;++elapsed){
     testMillis=uint32_t(d.lastStateFailure+elapsed);p.tick(testMillis,&d);
 }
 assert(p.sends==2);
 Device healthy;p.tick(testMillis,&healthy);assert(p.sends==3);
 testMillis=500;p.tick(testMillis,&d);assert(p.sends==4);}
'''
        self.compile_run(source, 'fresh_state_timer')

    def test_single_property_failure_keeps_pending_update(self):
        source = r'''
        #include "Arduino.h"
        #include "Stream.h"
        #include "lib/WAdapter/WAdapter/WProperty.h"
        const char* MQTT_STAT="stat";
        struct WDevice{WDevice*next=nullptr;WProperty*firstProperty=nullptr;bool visible=true,single=true,retain=true;
         bool confirmed=false,propertyReplyPending=false;bool isDeviceStateComplete(){return confirmed;}
         bool isVisible(int){return visible;}bool isMqttSendChangedValues(){return single;}bool isMqttRetain(){return retain;}const char*getId(){return "thermostat";}};
        struct Probe{WDevice*firstDevice=nullptr;bool connected=true,support=true;unsigned sends=0;bool succeed=false;
         bool isMqttConnected(){return connected;}bool isSupportingMqttSingleValues(){return support;}
         const char*getMqttTopic(){return "home/room";}
         WProperty* concurrent=nullptr;
         bool cleared=false;unsigned failAt=0;
         bool publishMqtt(const char*,const char*body,bool retain){cleared=retain&&!*body;++sends;if(!succeed||sends==failAt)connected=false;
          if(concurrent)concurrent->setChanged();return connected;}
        '''+method(NETWORK,'mqttStatePrefix')+method(NETWORK,'publishProperty')+method(NETWORK,'handleDevicesChangedPropertiesMQTT')+r'''
        };
        int main(){Probe p;WDevice d;WProperty value("deviceOn","Power",BOOLEAN);value.setBoolean(true);value.setVisibility(MQTT);value.setChanged();d.firstProperty=&value;p.firstDevice=&d;
         p.handleDevicesChangedPropertiesMQTT();assert(!p.sends&&value.isChanged());d.confirmed=true;
         p.handleDevicesChangedPropertiesMQTT();printf("after_failed_send calls=%u changed=%d connected=%d\n",p.sends,value.isChanged(),p.connected);
         assert(p.sends==1&&value.isChanged()&&!p.connected);
         p.connected=true;p.succeed=true;p.handleDevicesChangedPropertiesMQTT();printf("after_reconnect calls=%u changed=%d\n",p.sends,value.isChanged());assert(p.sends==2&&!value.isChanged());
         value.setChanged();p.concurrent=&value;p.handleDevicesChangedPropertiesMQTT();
         assert(p.sends==3&&value.isChanged());
         p.concurrent=nullptr;p.handleDevicesChangedPropertiesMQTT();assert(p.sends==4&&!value.isChanged());
         WProperty temperature("t","Target",DOUBLE);temperature.setDouble(21);temperature.setNull();
         d.firstProperty=&temperature;p.handleDevicesChangedPropertiesMQTT();
         assert(p.sends==6&&!temperature.isChanged()&&p.cleared);
         p.handleDevicesChangedPropertiesMQTT();assert(p.sends==6);
         p.support=false;d.propertyReplyPending=true;temperature.setMqttReplyPending(true);
         temperature.setDouble(18);p.failAt=8;p.handleDevicesChangedPropertiesMQTT();
         assert(!p.connected&&temperature.hasMqttReply()&&temperature.isChanged());
         p.connected=true;p.concurrent=&temperature;p.handleDevicesChangedPropertiesMQTT();
         assert(p.sends==9&&temperature.hasMqttReply()&&temperature.isChanged());
         p.concurrent=nullptr;p.handleDevicesChangedPropertiesMQTT();p.handleDevicesChangedPropertiesMQTT();
         assert(p.sends==11&&!temperature.hasMqttReply()&&!d.propertyReplyPending);
        }
        '''
        self.compile_run(source, "single_property_retry")

    def test_fragmented_command_survives_log_during_receive(self):
        source = r'''
#include "Arduino.h"
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
struct Log{template<class...T>void verbose(T...){}template<class...T>void notice(T...){}template<class...T>void warning(T...){};};
struct Probe{Log logger;Log*wlog=&logger;WAdapterMqtt*mqttClient;
 bool isMqttConnected(){return mqttClient->connected();}
 const char*getMqttServer(){return "broker";}
 void disconnectMqtt(){mqttClient->disconnect();}
''' + method(NETWORK, 'publishMqtt') + r'''
};
int main(){
 Client client;client.data={0x20,2,0,0};WAdapterMqtt mqtt(false,client,512);assert(mqtt.connect("probe"));
 Probe probe{{},nullptr,&mqtt};probe.wlog=&probe.logger;
 const std::string topic="home/room/cmnd/things/thermostat/properties/deviceOn",body="true";
 std::vector<uint8_t> packet={0x30,static_cast<uint8_t>(2+topic.size()+body.size()),0,static_cast<uint8_t>(topic.size())};
 packet.insert(packet.end(),topic.begin(),topic.end());packet.insert(packet.end(),body.begin(),body.end());
 client.data.insert(client.data.end(),packet.begin(),packet.begin()+15);
 unsigned callbacks=0;std::string actualTopic,actualBody;
 mqtt.setCallback([&](char*t,char*p,unsigned n,bool){++callbacks;actualTopic=t;actualBody.assign(p,n);});
 bool deferred=false;
 mqtt.setIdleCallback([&](){assert(!deferred);deferred=true;
  assert(!probe.publishMqtt("home/room/tele/log","MCU state"));
  client.data.insert(client.data.end(),packet.begin()+15,packet.end());
 });
 assert(mqtt.loop()&&mqtt.connected()&&deferred&&callbacks==1);
 assert(actualTopic==topic&&actualBody==body);
}
'''
        self.compile_run(source, "mqtt_fragmented_log")

    def test_abort_during_receive_discards_late_packet(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    for (unsigned phase : {0,1,2}) {
        Client client, stream;
        WAdapterMqtt mqtt(false, client, 128);
        mqtt.setStream(stream);
        mqtt.setCallback([](char*,char*,unsigned,bool){assert(false);});
        if (phase) {
            client.data = {0x20,2,0,0};
            assert(mqtt.connect("room"));
            client.data.push_back(phase == 1 ? 0x30 : 0x90);
        }
        mqtt.setIdleCallback([&]{
            testCanYield=false; mqtt.abort(); testCanYield=true;
            if (phase == 0) client.data={0x20,2,0,0};
            if (phase == 1) client.data.insert(client.data.end(),{4,0,1,'t','v'});
            if (phase == 2) client.data.insert(client.data.end(),{3,0,2,0});
        });
        if (phase == 0) assert(!mqtt.connect("room"));
        if (phase == 1) assert(!mqtt.loop());
        if (phase == 2) assert(!mqtt.subscribeConfirmed("room/#"));
        assert(!mqtt.connected() && stream.sent.empty());
        mqtt.servicePendingStop(); assert(!client.live);
        client.data={0x20,2,0,0};client.pos=0;
        assert(mqtt.connect("room"));
    }
}
''', "mqtt_abort_in_flight")

    def test_suback_acceptance_and_refusal(self):
        source = r'''
#include "Arduino.h"
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main(){
 for(uint8_t result:{uint8_t(0),uint8_t(1),uint8_t(0x80)}){
  Client client;client.data={0x20,2,0,0,0x90,3,0,2,0,0xb0,2,0,3,0x90,3,0,4,result};
  WAdapterMqtt mqtt(false,client,512);assert(mqtt.connect("probe"));
  assert(mqtt.subscribe("devices/#"));assert(mqtt.unsubscribe("devices/#"));
  const bool accepted=mqtt.subscribeConfirmed("home/room/cmnd/#");
  assert(accepted==(result==0));
  if(!accepted){mqtt.abort();assert(!mqtt.connected());}
 }
}
'''
        self.compile_run(source, "mqtt_suback")

    def test_keepalive_requires_ping_response_despite_other_traffic(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    for (bool reply : {false, true}) {
        Client client;
        client.data = {0x20, 2, 0, 0};
        WAdapterMqtt mqtt(false, client, 512);
        testMillis = ULONG_MAX - 20000;
        assert(mqtt.connect("room"));
        testMillis += 15001;
        assert(mqtt.loop());
        assert(client.sent[client.sent.size() - 2] == 0xc0);
        for (unsigned i = 0; i < 3; ++i) {
            testMillis += 4000;
            client.data.insert(client.data.end(), {0x30, 4, 0, 1, 't', '1'});
            assert(mqtt.publish("room/state", "ok") && mqtt.loop());
        }
        if (reply) {
            client.data.insert(client.data.end(), {0xd0, 0});
            assert(mqtt.loop());
        }
        testMillis += 4000;
        assert(mqtt.loop() == reply);
        if (!reply) assert(mqtt.state() == MQTT_CONNECTION_TIMEOUT);
    }
}
''', "mqtt_keepalive")

    def test_counter_step_with_an_outstanding_ping(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    for (bool reply : {false, true}) {
        wCounter = {};
        testMillis = ULONG_MAX - 20000;
        testRtc = 0xffff1000;
        Client transport;
        transport.data = {0x20, 2, 0, 0};
        WAdapterMqtt client(false, transport, 512);
        assert(client.connect("room"));
        testMillis += 15001;
        assert(client.loop() && transport.sent[transport.sent.size()-2] == 0xc0);
        wCounter.begin(24576);
        testMillis += 3758096+50;
        testRtc += 8333;
        if (reply) transport.data.insert(transport.data.end(), {0xd0, 0});
        assert(client.loop() && !transport.available());
        assert(client.publish("room/state", "ok"));
        testMillis += 14950;
        testRtc += 2491667;
        assert(client.loop() == reply);
        if (!reply) assert(client.state() == MQTT_CONNECTION_TIMEOUT);
    }
}
''', "mqtt_counter_step")

    def test_mqtt_connect_flags_and_disabled_keepalive(self):
        self.compile_run(r'''
#define MQTT_KEEPALIVE 0
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    Client unused;
    WAdapterMqtt invalid(false, unused, -1);
    assert(invalid.getMaxPacketSize() == 0 && !invalid.connect("room"));
    for (unsigned qos = 0; qos <= UINT8_MAX; ++qos) {
        Client transport; transport.data = {0x20, 2, 0, 0};
        WAdapterMqtt mqtt(false, transport, 256);
        const bool ok = mqtt.connect("room", "user", "pass", "status", qos, true, "offline", true);
        assert(ok == (qos <= 2));
        if (!ok) { assert(transport.sent.empty()); continue; }
        assert(transport.sent[9] == (0xe6U | (qos << 3)));
        assert(transport.sent[10] == 0 && transport.sent[11] == 0);
        const auto size = transport.sent.size();
        for (unsigned count = 0; count < 3; ++count) {
            testMillis += 60000;
            assert(mqtt.loop() && transport.sent.size() == size);
        }
    }
}
''', 'mqtt_connect_fields')

    def test_big_endian_packet_ids_and_qos_one_without_callback(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    Client transport; transport.data = {0x20, 2, 0, 0};
    WAdapterMqtt mqtt(false, transport, 512);
    assert(mqtt.connect("room"));
    for (unsigned sequence = 2; sequence <= 65537; ++sequence) {
        transport.sent.clear();
        unsigned id = sequence > UINT16_MAX ? sequence - UINT16_MAX : sequence;
        assert(mqtt.subscribe("t", 1));
        assert(transport.sent[2] == id / 256 && transport.sent[3] == id % 256);
    }
    for (unsigned id : {1U, 255U, 256U, 32767U, 32768U, 65535U}) {
        byte high = id / 256, low = id % 256;
        transport.data.insert(transport.data.end(), {0x32, 6, 0, 1, 't', high, low, 'v'});
        transport.sent.clear();
        assert(mqtt.loop());
        assert((transport.sent == std::vector<byte>{0x40, 2, high, low}));
    }
}
''', 'mqtt_packet_ids')

    def test_stream_topic_lengths_and_maximum_keepalive(self):
        self.compile_run(r'''
#define MQTT_KEEPALIVE 65535
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    Client transport, payloadStream;
    transport.data = {0x20, 2, 0, 0};
    WAdapterMqtt mqtt(false, transport, UINT16_MAX - 5);
    testMillis = ULONG_MAX - 500;
    assert(mqtt.connect("room"));
    assert(transport.sent[10] == 255 && transport.sent[11] == 255);
    mqtt.setStream(payloadStream);
    for (unsigned length : {1U, 127U, 128U, 255U, 256U, 16384U, 65521U}) {
        const std::string topic(length, 't');
        std::vector<byte> packet{0x32};
        unsigned remaining = length + 5; // topic prefix, packet ID and a single payload byte
        do {
            byte digit = remaining % 128; remaining /= 128;
            packet.push_back(digit + (remaining ? 128 : 0));
        } while (remaining);
        packet.push_back(length / 256); packet.push_back(length % 256);
        packet.insert(packet.end(), topic.begin(), topic.end());
        packet.insert(packet.end(), {0xff, 0xff, 0xa5});
        transport.data.insert(transport.data.end(), packet.begin(), packet.end());
        bool delivered = false;
        mqtt.setCallback([&](char* name, char* payload, unsigned size, bool) {
            assert(topic == name && size == 1 && static_cast<byte>(payload[0]) == 0xa5);
            delivered = true;
        });
        payloadStream.sent.clear();
        assert(mqtt.loop() && delivered && payloadStream.sent == std::vector<byte>{0xa5});
    }
    transport.sent.clear(); testMillis += 65535000UL - 1;
    assert(mqtt.loop() && transport.sent.empty());
    ++testMillis;
    assert(mqtt.loop() && (transport.sent == std::vector<byte>{0xc0,0}));
}
''', 'mqtt_wire_limits')

    def test_incoming_capacity_includes_fixed_header_before_stream_delivery(self):
        self.compile_run(r'''
#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"
int main() {
    for (unsigned body : {127U, 128U, 16383U, 16384U}) {
        std::vector<byte> packet{0x32};
        for (unsigned n = body; ; n /= 128U) {
            packet.push_back(static_cast<byte>((n % 128U) + (n >= 128U ? 128U : 0U)));
            if (n < 128U) break;
        }
        const auto header = packet.size();
        packet.insert(packet.end(), {0, 1, 't', 0x80, 0});
        packet.resize(header + body, 'x');
        for (unsigned excess = 0; excess <= header; ++excess) {
            Client transport, stream;
            transport.data = {0x20, 2, 0, 0};
            WAdapterMqtt mqtt(false, transport, static_cast<int>(packet.size() - excess));
            assert(mqtt.connect("room"));
            transport.sent.clear();
            mqtt.setStream(stream);
            unsigned calls = 0;
            mqtt.setCallback([&](char*, char*, unsigned size, bool) { ++calls; assert(size == body - 5); });
            transport.data.insert(transport.data.end(), packet.begin(), packet.end());
            if (excess == 0) {
                assert(mqtt.loop() && calls == 1 && stream.sent.size() == body - 5);
                assert((transport.sent == std::vector<byte>{0x40, 2, 0x80, 0}));
            } else {
                assert(!mqtt.loop() && !mqtt.connected() && !calls && stream.sent.empty());
                assert(transport.sent.empty() && transport.pos == 4 + header);
                transport.data = {0x20, 2, 0, 0}; transport.pos = 0;
                assert(mqtt.connect("room") && mqtt.publish("t", "ok"));
            }
        }
    }
}
''', 'mqtt_incoming_capacity')

    def test_socket_timeout_must_fit_the_device_millisecond_counter(self):
        import subprocess

        for seconds, valid in ((-1, False), (0, False), (1, True), (4294967, True), (4294968, False)):
            with self.subTest(seconds=seconds):
                result = subprocess.run(
                    native.compiler() + ["-std=c++17", "-DESP8266", f"-DMQTT_SOCKET_TIMEOUT={seconds}",
                                         "-I", str(ROOT / "tests/native"), "-I", str(ROOT),
                                         "-x", "c++", "-fsyntax-only", "-"],
                    input='#include "lib/WAdapter/WAdapter/WAdapterMqtt.h"\n',
                    capture_output=True, text=True, check=False,
                )
                if valid:
                    self.assertEqual(result.returncode, 0, result.stderr)
                else:
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("MQTT socket timeout must fit", result.stderr)
