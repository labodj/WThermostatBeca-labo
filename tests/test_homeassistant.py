"""Exercise the emitted discovery messages, not a copy of their JSON templates."""
from functools import lru_cache
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
import native_support as regressions
from native_support import compiler, BECA, NETWORK, ROOT, method
import re


@lru_cache(maxsize=1)
def discovery_records():
    text = BECA.read_text()
    constants = text[text.index("const static char HTTP_CONFIG_SCHTAB_HEAD"):text.index("class WBecaDevice:")]
    source = r'''
#include "Arduino.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
#define SIZE_JSON_PACKET 3096
struct Log{template<class...T>void notice(T...){}};
struct Ip{String toString(){return "192.0.2.1";}};
struct Net{
    Log value;bool success=true;unsigned scenario=0;
    WStringStream stream{1536};
    WStringStream* getMQTTResponseStream(){stream.flush();return &stream;}
    String id="room_A-1",topic="home/room_A-1",firmware="1.24-labo.1";
    Log*log(){return &value;}const char*getIdx(){return id.c_str();}
    String getMacAddress(){return "aa:bb:cc:dd:ee:ff";}
    String getApplicationName(){return "WThermostat";}String getFirmwareVersion(){return firmware;}
    Ip getDeviceIp(){return {};}const char*getMqttTopic(){return topic.c_str();}
    bool publishMqtt(const char*topic,const char*payload,bool retained){
        printf("%u\n%s\n%d\n%s\x1e",scenario,topic,retained,payload);return success;
    }
    bool publishMqtt(const char*topic,WStringStream*payload,bool retained){
        if (scenario < 12 || !strstr(topic,"/climate/")) assert(payload==&stream);
        if (scenario == 28 && strstr(topic,"/climate/")) assert(payload!=&stream);
        return publishMqtt(topic,payload->c_str(),retained);
    }
};
'''+constants+r'''
struct Probe{
    Net net;Net*network=&net;double step=0.5;bool floorConfigured=true;
    double getTemperaturePrecision(){return step;}
    int model=0,lastMcuAvailability=-1;bool complete=true;
    bool hasDevicesWithHassAutodiscoverSupport(){return true;}int getThermostatModel(){return model;}
    bool acceptsCommands(){return complete;}
'''
    if "String discoveryId(" in text:
        source += method(BECA, "discoveryId")
    source += method(BECA, "publishMcuAvailability") + method(BECA, "writeDiscoveryTemplate") + method(BECA, "sendMqttHassAutodiscover")
    source += r'''
};
int main(){
    Probe p;
    WStringStream tiny(3);
    assert(!p.writeDiscoveryTemplate(tiny,PSTR("%s"),{"1234"})&&tiny.overflowed());
    tiny.flush();assert(!p.writeDiscoveryTemplate(tiny,PSTR("%s"),{}));
    tiny.flush();assert(!p.writeDiscoveryTemplate(tiny,PSTR("x"),{"unused"}));
    tiny.flush();assert(!p.writeDiscoveryTemplate(tiny,PSTR("%s"),{nullptr}));
    for(int model=0;model<2;++model)for(double precision:{0.1,0.5,1.0})for(bool floor:{false,true})for(bool online:{false,true}){
        p.model=model;p.step=precision;p.floorConfigured=floor;p.complete=online;
        assert(p.sendMqttHassAutodiscover(false));++p.net.scenario;
    }
    for(const char* id:{"room_\"A","bad/name+#","","caff\xc3\xa8"}){
        p.net.id=id;assert(p.sendMqttHassAutodiscover(false));++p.net.scenario;
    }
    p.net.id=std::string(16,'"');p.net.topic=std::string(32,'"');p.net.firmware=std::string(60,'"');
    assert(p.sendMqttHassAutodiscover(false));++p.net.scenario;
    assert(p.sendMqttHassAutodiscover(true));++p.net.scenario;
    p.net.success=false;assert(!p.sendMqttHassAutodiscover(false));
}
'''
    with tempfile.TemporaryDirectory(prefix="wthermostat-discovery-") as directory:
        cpp = Path(directory) / "discovery.cpp"
        binary = Path(directory) / "discovery"
        cpp.write_text(source)
        subprocess.run(compiler() + ["-std=c++17", "-I", str(ROOT / "tests/native"),
                        "-I", str(ROOT), "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                        str(cpp), "-o", str(binary)], check=True)
        result = subprocess.run([str(binary)], capture_output=True, text=True, check=True, timeout=30)
    return [(int(case), topic, retained == "1", payload)
            for case, topic, retained, payload in
            (record.split("\n", 3) for record in result.stdout.split("\x1e") if record)]


class HomeAssistantTests(unittest.TestCase):
    compile_run = regressions.NativeTests.compile_run

    def test_payload_contract_and_legacy_ids(self):
        records = discovery_records()
        for case, topic, retained, payload in records:
            with self.subTest(case=case, topic=topic):
                self.assertTrue(retained)
                if not topic.startswith("homeassistant/"):
                    self.assertTrue(topic.endswith("/tele/mcu"))
                    self.assertIn(payload, ("Online", "Offline"))
                    continue
                self.assertRegex(topic, r"^homeassistant/(climate|sensor|switch|binary_sensor)/[a-zA-Z0-9_-]+/config$")
                if case == 29 or (topic.endswith("_floorsensor/config") and
                                  (case >= 12 or not (case // 2) % 2)):
                    self.assertEqual("", payload)
                    continue
                value = json.loads(payload)
                self.assertEqual(topic.split("/")[2], value["unique_id"])
                self.assertEqual(["aa:bb:cc:dd:ee:ff"], value["dev"]["ids"])
                self.assertEqual("WThermostatBeca", value["o"]["name"])
                if case < 24:
                    self.assertTrue(value["unique_id"].startswith("room_A-1_"))
                else:
                    self.assertTrue(value["unique_id"].startswith("aabbccddeeff_"))
                if "/climate/" in topic:
                    self.assertIsNone(value["name"])
                    self.assertEqual("C", value["temperature_unit"])
                    self.assertIsInstance(value["temp_step"], (int, float))
                    self.assertEqual(value["temp_step"], value["precision"])
                    self.assertEqual("all", value["avty_mode"])
                    self.assertEqual(2, len(value["avty"]))
                    self.assertNotIn("none", value["pr_modes"])
                    if "fan_mode_cmd_t" in value:
                        self.assertEqual(["auto", "low", "medium", "high"], value["fan_modes"])
                elif "/switch/" in topic:
                    resume = topic.endswith("_resume_schedule/config")
                    prop = "switchBackToAuto" if resume else "locked"
                    self.assertEqual("~/cmnd/things/thermostat/properties/" + prop, value["cmd_t"])
                    self.assertEqual(resume, value.get("entity_category") == "config")
                    self.assertEqual(("true", "false"), (value["pl_on"], value["pl_off"]))
                    self.assertEqual("all", value["avty_mode"])
                    self.assertFalse(value.get("retain", False))
                elif value.get("device_class") in ("temperature", "signal_strength"):
                    self.assertEqual("measurement", value["state_class"])
                diagnostic = topic.endswith(("_mcu/config", "_reset_reason/config", "_free_heap/config"))
                self.assertEqual(not diagnostic, value.get("enabled_by_default", True))
                if diagnostic:
                    self.assertEqual("diagnostic", value["entity_category"])
                    self.assertEqual("~/tele/LWT", value["avty_t"])
                    self.assertNotIn("cmd_t", value)
                if topic.endswith("_mcu/config"):
                    self.assertEqual("connectivity", value["device_class"])
                    self.assertEqual("~/tele/mcu", value["stat_t"])
                    self.assertEqual(("Online", "Offline"), (value["pl_on"], value["pl_off"]))
                if topic.endswith(("_rssi/config", "_ip/config", "_reset_reason/config", "_free_heap/config")):
                    self.assertEqual("diagnostic", value["entity_category"])
                    self.assertEqual("~/stat/things/network/properties", value["stat_t"])
        for case in range(24):
            group = [r for r in records if r[0] == case]
            self.assertEqual(11, len(group))
            self.assertEqual("Online" if case % 2 else "Offline", group[0][3])

    def test_reconnect_birth_retry_and_deferred_state(self):
        source = r'''
#include "Arduino.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
#include "lib/WAdapter/WAdapter/WProperty.h"
const char*MQTT_CMND="cmnd",*MQTT_STAT="stat",*MQTT_TELE="tele";
struct WDevice : WWritePolicy{
    bool ready=true,confirmed=true,propertyReplyPending=false;
    bool acceptsCommands(){return ready;}bool isDeviceStateComplete(){return ready&&confirmed;}
    bool isVisible(int){return true;}bool isMqttSendChangedValues(){return true;}
    WDevice*next=nullptr;unsigned long lastStateNotify=123;
    WProperty property{"mode","Mode",STRING};
    WProperty* firstProperty=&property;
    const char*getId(){return "thermostat";}const char*getName(){return "Thermostat";}
    bool isMqttRetain(){return true;}
    WProperty*getPropertyById(const char*name){return !strcmp(name,"mode")?&property:nullptr;}
    void handleUnknownMqttCallback(const String&,const String&,const String&,unsigned){}
};
#include "lib/WAdapter/WAdapter/WJsonParser.h"
struct Log{template<class...T>void notice(T...){}template<class...T>void trace(T...){}template<class...T>void warning(T...){}};
struct Ip{String toString(){return "192.0.2.1";}};
#include "IPAddress.h"
struct Radio {
    bool dns=true;
    unsigned elapsed=0;
    int hostByName(const char* host,IPAddress&,unsigned timeout) {
        assert(!strcmp(host,"test")&&timeout==800);
        testMillis+=elapsed;
        return dns;
    }
} WiFi;
struct Transport{unsigned getTimeout(){return 800;}} wifiClient;
unsigned jitter=0;unsigned os_random(){return jitter;}
struct Client{
    bool live=false,subscribeOk=true,commandsOk=true,metadataOk=true;unsigned connects=0;std::vector<std::string>subscriptions;
    bool refreshed=false;
    bool connected(){return live;}void setServer(IPAddress,int port){assert(port==1883);}
    template<class...T>bool connect(T...){++connects;live=true;refreshed=false;return true;}
    bool subscribe(const char*topic){subscriptions.emplace_back(topic);if(strstr(topic,"/cmnd/"))return commandsOk;return strcmp(topic,"homeassistant/status")||subscribeOk;}
    bool subscribeConfirmed(const char*topic){return subscribe(topic);}
    void unsubscribe(const char*){}void disconnect(){live=false;}void abort(){live=false;}int state(){return 0;}
    bool publish(const char* topic,const char*,bool=false){
        if(strstr(topic,"/tele/LWT")) assert(refreshed);
        return strncmp(topic,"devices/",8)!=0 || metadataOk;
    }
};
struct Probe{
    Client client;Client*mqttClient=&client;Log log;Log*wlog=&log;WDevice one,two;WDevice*firstDevice=&one;
    WStringStream stream{3096};bool enabled=true,discoveryOk=true;
    uint16_t hassDiscoveryDelay=1000;
    unsigned long hassDiscoveryRequestedAt=0;bool hassDiscoveryPending=false,hassStatePending=false;
    std::vector<std::pair<String, String>> replies;
    unsigned discoveries=0,sendTime=0;String base="home/room";
    Probe(){one.next=&two;}
    bool isSupportingMqtt(){return true;}bool isSupportingMqttHASS(){return enabled;}
    std::function<void()> onNetworkWait;
    bool online=true;
    bool ensureNetworkStrings(){return true;}bool isMqttConnected(){return client.live;}bool isWifiConnected(){return online;}
    bool sendMqttHassAutodiscover(bool remove){assert(!remove);++discoveries;testMillis+=sendTime;return discoveryOk;}
    const char*getMqttTopic(){return base.c_str();}const char*getMqttServer(){return "test";}
    const char*port="1883";
    const char*getMqttPort(){return port;}const char*getMqttUser(){return "";}const char*getMqttPassword(){return "";}
    String getClientName(bool){return "thermostat";}Ip getDeviceIp(){return {};}
    void logHeap(const char*){}void notify(bool){client.refreshed=true;}
    WStringStream*getMQTTResponseStream(){stream.flush();return &stream;}
    WDevice*getDeviceById(const char*id){return !strcmp(id,"thermostat")?&one:nullptr;}
    bool publishMqtt(const char* topic,const char* value,bool){replies.emplace_back(topic,value);return true;}
    bool isSupportingMqttSingleValues(){return false;}
'''
        for name in ("requestHassDiscovery", "serviceHassDiscovery", "mqttStatePrefix", "mqttCallback",
                     "publishProperty", "handleDevicesChangedPropertiesMQTT", "mqttReconnect"):
            source += method(NETWORK, name)
        source += r'''
};
int main(){
    Probe dns;
    std::vector<unsigned long> serviced;
    testMillis=ULONG_MAX-399;
    dns.onNetworkWait=[&](){serviced.push_back(testMillis);};
    WiFi.dns=false;WiFi.elapsed=800;
    assert(!dns.mqttReconnect()&&!dns.client.live&&!dns.client.connects);
    assert((serviced==std::vector<unsigned long>{ULONG_MAX-399,400}));
    WiFi.dns=true;
    dns.onNetworkWait=[&](){if(testMillis==1200)dns.online=false;};
    assert(!dns.mqttReconnect()&&!dns.client.connects);
    dns.online=true;dns.onNetworkWait=nullptr;
    for(auto invalid:{"","0","1883x","-1","65536","4294969179"}){
        dns.port=invalid;assert(!dns.mqttReconnect()&&!dns.client.connects);
    }
    dns.port="1883";assert(dns.mqttReconnect()&&dns.client.connects==1);
    WiFi.elapsed=0;
    Probe p;testMillis=100;
    assert(p.mqttReconnect()&&p.hassDiscoveryPending&&p.client.connects==1);
    assert(std::find(p.client.subscriptions.begin(),p.client.subscriptions.end(),"homeassistant/status")!=p.client.subscriptions.end());
    p.serviceHassDiscovery(1099);assert(p.discoveries==0);
    testMillis=1100;p.serviceHassDiscovery(1100);assert(p.discoveries==1&&p.hassStatePending&&!p.hassDiscoveryPending);
    p.serviceHassDiscovery(2099);assert(p.one.lastStateNotify==123);
    p.serviceHassDiscovery(2100);assert(!p.hassStatePending&&p.one.lastStateNotify==0&&p.two.lastStateNotify==0);
    p.serviceHassDiscovery(9000);assert(p.discoveries==1&&testMillis==1100);
    p.client.live=false;testMillis=10000;assert(p.mqttReconnect());
    p.serviceHassDiscovery(11000);assert(p.discoveries==2);
    p.hassStatePending=false;char birth[]="homeassistant/status",online[]="online",offline[]="offline",wrong[]="other/status";
    p.mqttCallback(birth,offline,7);p.mqttCallback(wrong,online,6);assert(!p.hassDiscoveryPending);
    testMillis=20000;p.mqttCallback(birth,online,6,true);assert(p.hassDiscoveryPending&&!p.one.propertyReplyPending);
    p.discoveryOk=false;testMillis=21000;p.serviceHassDiscovery(21000);assert(p.hassDiscoveryPending&&!p.hassStatePending&&p.discoveries==3);
    p.serviceHassDiscovery(21500);assert(p.discoveries==3);
    p.serviceHassDiscovery(22999);assert(p.discoveries==3);
    p.discoveryOk=true;p.serviceHassDiscovery(23000);assert(p.hassStatePending&&p.discoveries==4);
    testMillis=23000;p.mqttCallback(birth,online,6);p.mqttCallback(birth,online,6);
    assert(p.hassDiscoveryPending&&!p.hassStatePending);p.serviceHassDiscovery(24000);assert(p.discoveries==5);
    p.hassDiscoveryPending=false;p.hassStatePending=false;
    char embedded[]={'o','n',0,'i','n','e',0};p.mqttCallback(birth,embedded,6);p.mqttCallback(birth,online,5);
    assert(!p.hassDiscoveryPending);
    p.enabled=false;p.mqttCallback(birth,online,6);assert(!p.hassDiscoveryPending);
    Probe metadata;metadata.client.metadataOk=false;
    assert(!metadata.mqttReconnect()&&!metadata.client.live&&metadata.client.subscriptions.empty());
    metadata.client.metadataOk=true;assert(metadata.mqttReconnect()&&metadata.client.live);
    Probe disabled;disabled.enabled=false;assert(disabled.mqttReconnect());
    assert(!disabled.hassDiscoveryPending&&std::find(disabled.client.subscriptions.begin(),disabled.client.subscriptions.end(),"homeassistant/status")==disabled.client.subscriptions.end());
    Probe commandsDenied;commandsDenied.client.commandsOk=false;
    assert(!commandsDenied.mqttReconnect()&&!commandsDenied.client.live&&!commandsDenied.hassDiscoveryPending);
    commandsDenied.client.commandsOk=true;assert(commandsDenied.mqttReconnect()&&commandsDenied.client.connects==2);
    Probe denied;denied.client.subscribeOk=false;assert(!denied.mqttReconnect()&&!denied.client.live);
    p.enabled=true;testMillis=ULONG_MAX-500;p.requestHassDiscovery();p.serviceHassDiscovery(498);assert(p.discoveries==5);
    p.serviceHassDiscovery(499);assert(p.discoveries==6);
    Probe retries;jitter=2000;testMillis=0;assert(retries.mqttReconnect());retries.discoveryOk=false;
    unsigned long now=0;
    for(unsigned delay:{3000u,6000u,12000u,24000u,30000u,30000u}){
        const unsigned count=retries.discoveries;
        retries.serviceHassDiscovery(now+delay-1);assert(retries.discoveries==count);
        now+=delay;testMillis=now;retries.serviceHassDiscovery(now);assert(retries.discoveries==count+1);
        testMillis=now+1;retries.requestHassDiscovery();
    }
    // Drop a session during backoff. The next one must get its own jitter
    // and HA needs the full grace period after a slow discovery publish.
    retries.client.live=false;testMillis=now+60000;assert(retries.mqttReconnect());
    assert(retries.hassDiscoveryDelay==3000 && retries.hassDiscoveryRequestedAt==testMillis);
    retries.discoveryOk=true;retries.sendTime=2250;
    testMillis+=3000;retries.serviceHassDiscovery(testMillis);
    retries.serviceHassDiscovery(testMillis+999);assert(retries.hassStatePending);
    retries.serviceHassDiscovery(testMillis+1000);assert(!retries.hassStatePending);
    p.hassDiscoveryPending=false;p.hassStatePending=false;p.base="homeassistant";
    char command[]="homeassistant/cmnd/things/thermostat/properties/mode",heat[]="heat";
    char wrongBase[]="homeassistantX/cmnd/things/thermostat/properties/mode";
    char wrongCommand[]="homeassistant/cmndXthings/thermostat/properties/mode";
    p.client.live=true;p.one.lastStateNotify=123;
    p.mqttCallback(wrongBase,heat,4);p.mqttCallback(wrongCommand,heat,4);
    p.mqttCallback(command,heat,4,true);
    p.one.ready=false;p.mqttCallback(command,heat,4);p.one.ready=true;
    assert(p.one.lastStateNotify==123&&!p.one.propertyReplyPending&&p.one.property.isNull());
    // The MCU can return a different value. Neither topic may echo an unconfirmed request.
    p.one.confirmed=false;p.mqttCallback(command,heat,4);p.handleDevicesChangedPropertiesMQTT();
    assert(!p.one.lastStateNotify&&p.one.property.equalsString("heat")&&p.replies.empty());
    p.one.confirmed=true;p.one.property.setString("off");
    auto expect=[&](const char* value){
        p.handleDevicesChangedPropertiesMQTT();p.handleDevicesChangedPropertiesMQTT();
        assert(p.replies.size()==2&&!p.one.propertyReplyPending);
        for(const char* reply:{"homeassistant/stat/things/thermostat/properties/mode","homeassistant/stat/things/thermostat/mode"}){
            assert(std::count(p.replies.begin(),p.replies.end(),std::make_pair(String(reply),String(value)))==1);
        }
        p.replies.clear();
    };
    expect("off");
    char empty[]="";p.one.lastStateNotify=123;
    p.mqttCallback(command,empty,0);assert(!p.one.lastStateNotify);expect("off");
    p.one.property.setNull();p.mqttCallback(command,empty,0);expect("");
    p.one.property.setOnValueRequest([](WProperty* prop){prop->setString("");});
    p.mqttCallback(command,empty,0);expect("");
    puts("PASS reconnect, HA Birth, debounce, retry, deferred replay, disabled discovery and millis wrap");
}
'''
        self.compile_run(source, "ha_lifecycle")

    def test_thermostat_setting_saves_preserve_discovery(self):
        constants = '\n'.join(re.findall(r'^const byte BECABITS[^\n]+', BECA.read_text(), re.M))
        source = r'''
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WStringProperty.h"
#include "lib/WAdapter/WAdapter/WSettings.h"
const char*HTTP_TRUE="true",*CT_TEXT_PLAIN="text/plain";
struct AsyncWebServerRequest{int status=0;bool isSent() const{return false;}const int*getResponse() const{return status?&status:nullptr;}void send(int s,const char* =nullptr,const char* =nullptr){status=s;}};
const char *model="1",*relay="_",*precision="05",*floorField="",*deadzone="1",*offset="0";
String getValueOrEmpty(AsyncWebServerRequest*,const char*key){
 if(!strcmp(key,"tm"))return model;
 if(!strcmp(key,"ws"))return offset;
 if(!strcmp(key,"tp"))return precision;
 if(!strcmp(key,"rs"))return relay;
 if(!strcmp(key,"dz"))return deadzone;
 if(!strcmp(key,"fs"))return floorField;
 return "";
}
struct WDevice;
struct Net{Print output;WLog logger{0,0,&output};WLog*wlog=&logger;WSettings store{&logger,0xf1,false};WSettings*settings=&store;
 unsigned removals=0;bool restarted=false;WLog*log(){return &logger;}bool isWebServerRunning(){return true;}
 void sendMqttHassAutodiscover(bool remove){if(remove)++removals;}
 void restart(AsyncWebServerRequest*,const __FlashStringHelper*){restarted=true;}
 void webReturnStatusPage(AsyncWebServerRequest*r,const __FlashStringHelper*,const char*){r->send(200);}
 void handleHttpSaveDeviceConfiguration(AsyncWebServerRequest*,WDevice*);
};
''' + constants + r'''
struct WDevice{Net*network;bool main=true;WProperty *thermostatModel,*schedulesDayOffset,*becaBits1,*becaBits2,*deadzoneTemp;
 WDevice(Net*n):network(n){auto&settings=n->store;settings.reallyReadSettings=false;
 thermostatModel=settings.setByte("model",0);schedulesDayOffset=settings.setByte("offset",0);becaBits1=settings.setByte("bits1",0);becaBits2=settings.setByte("bits2",0);deadzoneTemp=settings.setByte("deadzone",1);assert(settings.save());}
 const char*getId(){return "thermostat";}bool isMainDevice(){return main;}bool isConfigNeedsReboot(){return true;}
''' + method(BECA, 'saveConfigPage') + r'''
};
''' + method(NETWORK, 'httpResponseStarted') + method(NETWORK, 'handleHttpSaveDeviceConfiguration').replace('void handleHttpSaveDeviceConfiguration', 'void Net::handleHttpSaveDeviceConfiguration', 1) + r'''
int main(){EEPROM.bytes.fill(0xff);Net n;WDevice d(&n);const auto before=EEPROM.bytes;
 EEPROM.failCommits=1;AsyncWebServerRequest failed;n.handleHttpSaveDeviceConfiguration(&failed,&d);
 assert(failed.status==500&&!n.restarted&&n.removals==0&&EEPROM.bytes==before&&d.thermostatModel->getByte()==0);
 n.store.writesEnabled=true;AsyncWebServerRequest good;n.handleHttpSaveDeviceConfiguration(&good,&d);
 assert(n.restarted&&n.removals==0&&d.thermostatModel->getByte()==1);
 n.restarted=false;d.main=false;AsyncWebServerRequest other;n.handleHttpSaveDeviceConfiguration(&other,&d);assert(n.restarted&&n.removals==0);
 const auto previous=EEPROM.bytes;
 for(auto item:{&model,&relay,&precision,&floorField,&deadzone,&offset}){
  const char* original=*item;*item="bad";n.restarted=false;
  AsyncWebServerRequest invalid;n.handleHttpSaveDeviceConfiguration(&invalid,&d);
  assert(invalid.status==400&&!n.restarted&&EEPROM.bytes==previous);
  *item=original;
 }
 model="0";relay="c";AsyncWebServerRequest cooling;n.handleHttpSaveDeviceConfiguration(&cooling,&d);
 assert(cooling.status==400&&!n.restarted&&EEPROM.bytes==previous);
 d.becaBits1->setByte(BECABITS1_SWITCHBACKOFF|0x80);d.becaBits2->setByte(0x55);
 for(const char*wire:{"h","c","_"})for(const char*scale:{"05","10","01"})for(const char*probe:{"","true"}){
  model=*wire=='c'?"1":"0";relay=wire;precision=scale;floorField=probe;offset="6";deadzone="5";
  AsyncWebServerRequest save;d.saveConfigPage(&save);
  assert(!save.status&&d.thermostatModel->getByte()==byte(*model-'0')&&d.schedulesDayOffset->getByte()==6);
  const unsigned flags=(*wire=='h'?1:*wire=='c'?2:0)|(scale[1]=='0'?8:scale[1]=='1'?4:0)|(*probe?32:0);
  assert(d.becaBits1->getByte()==(flags|0x90)&&d.becaBits2->getByte()==0x55&&d.deadzoneTemp->getByte()==5);
 }
}
'''
        self.compile_run(source, 'committed_thermostat_discovery')


if __name__ == "__main__":
    unittest.main()
