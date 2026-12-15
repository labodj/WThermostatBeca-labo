"""Controller-dependent data stays unavailable until its first valid report."""
import re
import unittest
import native_support as native
from native_support import BECA, NETWORK, method


class McuStartupTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_optional_fan_and_schedule_storage_start_initialized(self):
        text = BECA.read_text()
        fields = '\n'.join(re.search(pattern, text, re.M).group() for pattern in
                           (r'^\s*WProperty\* fanMode[^\n]*', r'^\s*byte schedules\[54\][^\n]*'))
        source = r'''
#include "properties.h"
#include <new>
const char* FAN_MODE_AUTO="auto",*FAN_MODE_HIGH="high",*FAN_MODE_MEDIUM="medium",*FAN_MODE_LOW="low";
struct Probe{
''' + fields + method(BECA, 'getFanModeAsByte') + r'''
};
// Default initialization must initialize every field, even on recycled storage.
constexpr Probe initialized;
static_assert(initialized.fanMode==nullptr&&initialized.schedules[0]==0);
int main(){alignas(Probe) unsigned char storage[sizeof(Probe)];memset(storage,0xa5,sizeof(storage));
 Probe*p=new(storage) Probe;
 assert(p->fanMode==nullptr&&p->getFanModeAsByte()==0xff);
 for(byte value:p->schedules)assert(value==0);p->~Probe();}
'''
        self.compile_run(source, 'mcu_initial_storage')

    def test_schedule_responses_wait_for_controller(self):
        source = r'''
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
const char* APPLICATION_JSON="application/json",*MQTT_STAT="stat";
const String SCHEDULES="schedules";const char SCHEDULES_DAYS[]="wau",SCHEDULES_PERIODS[]="123456",VERSION[]="test";
#include "lib/WAdapter/WAdapter/WCheckedPrint.h"
struct AsyncResponseStream : Print {
 size_t limit; std::string body; std::function<void()> onWrite;
 size_t write(uint8_t value) override {return write(&value,1);}
 size_t write(const uint8_t* data,size_t size) override {
  const size_t accepted=std::min(size,limit-body.size());
  body.append(reinterpret_cast<const char*>(data),accepted);
  if(onWrite){auto hook=std::move(onWrite);hook();}
  return accepted;
 }
};
struct Request {
 int status=0; String body; bool allocationFails=false; size_t limit=8192; std::function<void()> onWrite;
 AsyncResponseStream* beginResponseStream(const char* type){
  assert(!strcmp(type, APPLICATION_JSON));
  if(allocationFails)return nullptr;
  auto* response=new AsyncResponseStream;response->limit=limit;response->onWrite=std::move(onWrite);return response;
 }
 void send(int code){status=code;}
 void send(int code,const char*,const char* value){status=code;body=value;}
 void send(AsyncResponseStream* response){status=200;body=response->body;delete response;}
};
using AsyncWebServerRequest=Request;
struct Net{
 unsigned publishes=0;WStringStream stream{3096};std::function<void()> onPublish;
 WStringStream*getMQTTResponseStream(){stream.flush();return &stream;}
 const char*getMqttTopic(){return "room";}
 bool publishMqtt(const char* topic,WStringStream* payload){
  assert(!strcmp(topic,"room/stat/things/thermostat/schedules"));
  if (onPublish) {auto hook=std::move(onPublish);hook();}
  return !payload->overflowed() && ++publishes>1;
 }
''' + method(NETWORK, 'mqttStatePrefix') + r'''
 template<class Serializer>
''' + method(NETWORK, 'sendJson') + r'''
};
struct Probe{Net net;Net*network=&net;bool ready=false;byte schedules[54]{};
 bool receivedSchedules(){return ready;}double getTemperatureFactor(){return 2;}
 const char*getId(){return "thermostat";}
''' + ''.join(method(BECA, name) for name in ('toJsonSchedules', 'writeSchedulesJson', 'sendSchedules', 'sendSchedulesToMqtt')) + r'''
};
int main(){Probe p;Request unavailable;p.sendSchedules(&unavailable);
 assert(unavailable.status==503&&unavailable.body.indexOf("not available")>=0);
 p.sendSchedulesToMqtt();assert(p.net.publishes==0);
 p.ready=true;Request available;p.sendSchedules(&available);assert(available.status==200);
 assert(available.body.indexOf("w1h")>=0&&available.body.indexOf("u6t")>=0);
 Request small;small.limit=8;p.sendSchedules(&small);assert(small.status==503&&small.body.empty());
 Request allocation;allocation.allocationFails=true;p.sendSchedules(&allocation);assert(allocation.status==503);

 // One MQTT publish and two GETs overlap, each with a different active schedule.
 assert(!p.sendSchedulesToMqtt());
 const std::string mqttBytes=p.net.stream.c_str();
 assert(available.body==mqttBytes);
 p.net.onPublish=[&](){
  Probe outer,inner;outer.network=inner.network=&p.net;outer.ready=inner.ready=true;
  outer.schedules[2]=40;inner.schedules[2]=42;
  Request firstExpected,secondExpected;
  outer.sendSchedules(&firstExpected);inner.sendSchedules(&secondExpected);
  assert(firstExpected.body!=secondExpected.body && firstExpected.body!=mqttBytes);
  Request first,second;
  first.onWrite=[&](){inner.sendSchedules(&second);};
  outer.sendSchedules(&first);
  assert(first.status==200 && second.status==200);
  assert(first.body==firstExpected.body && second.body==secondExpected.body);
  assert(mqttBytes==p.net.stream.c_str());
 };
 assert(p.sendSchedulesToMqtt());assert(p.net.publishes==2);}

'''
        self.compile_run(source, 'schedule_readiness')

    def test_schedule_failure_retries_once_per_second_and_recovers(self):
        loop = method(BECA, 'loop')
        # Exercise the actual periodic block, including the placement of the publish attempt.
        periodic = loop[loop.index('if (now - lastLongLoop'):loop.index('if ((HEARTBEAT_INTERVAL')]
        source = r'''
#include "Arduino.h"
constexpr unsigned MINIMUM_INTERVAL = 2000;
struct Probe {
    Probe* network = this;
    uint32_t lastLongLoop = 0, lastScheduleNotify = 0, lastMcuAttempt = 0;
    bool mcuInitialized = false;
    unsigned queries = 0;
    void queryAllDPs() { ++queries; }
    unsigned attempts = 0, updates = 0, availabilityAttempts = 0;
    int lastMcuAvailability = -1;
    bool acceptsCommands() { return ready; }
    const char* getMqttTopic() { return "test"; }
    bool publishMqtt(const char*, const char*, bool) { ++availabilityAttempts; return succeeds; }
    bool connected = true, ready = false, succeeds = false;
    bool isMqttConnected() { return connected; }
    bool receivedSchedules() { return ready; }
    bool sendSchedulesToMqtt() { ++attempts; return succeeds; }
    void updateCurrentSchedulePeriod(unsigned long) { ++updates; }
''' + method(BECA, 'publishMcuAvailability') + r'''
    void tick(uint32_t now) {
''' + periodic + r'''
    }
};
int main() {
    Probe p;
    for (unsigned now = 0; now < 3000; ++now) p.tick(now);
    assert(p.updates == 2 && !p.attempts && p.availabilityAttempts == 2);
    p.ready = true;
    for (unsigned now = 3000; now < 6000; ++now) p.tick(now);
    assert(p.attempts == 3 && !p.lastScheduleNotify);
    p.connected = false;
    p.tick(6000);
    assert(p.attempts == 3);
    p.connected = p.succeeds = true;
    p.tick(7000); p.tick(8000);
    assert(p.attempts == 4 && p.lastScheduleNotify == 7000);
    assert(p.availabilityAttempts == 6 && p.lastMcuAvailability == 1);
    Probe missing;
    missing.connected = false;
    missing.tick(60000);
    assert(missing.queries == 0);
    missing.mcuInitialized = true;
    missing.lastMcuAttempt = UINT32_MAX - 29999;
    missing.lastLongLoop = 28000;
    missing.tick(29000);
    assert(missing.queries == 0);
    missing.tick(30000);
    missing.tick(89000);
    assert(missing.queries == 1 && !missing.attempts);
    missing.tick(90000);
    assert(missing.queries == 2);
    missing.ready = true;
    missing.tick(150000);
    assert(missing.queries == 2);
}
'''
        self.compile_run(source, 'schedule_retry_rate')

    def test_schedule_page_does_not_offer_empty_programs_before_first_report(self):
        from render_ui import render_pages
        pages = render_pages(schedules_ready=False)
        for route in ('/thermostat_schedules', '/schedules-fine', '/schedules-whole'):
            self.assertIn('Schedules are not available yet', pages[route])
            self.assertNotIn('name="w1h"', pages[route])
            self.assertNotIn('/save_thermostat_schedules', pages[route])

    def test_schedule_writes_wait_for_controller_on_http_and_mqtt(self):
        text = BECA.read_text()
        start = text.index('schedulePage->setSubmittedPage(')
        callback = text[start:text.index('this->addPage(schedulePage);', start)]
        source = r'''
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WProperty.h"
struct WDevice : WWritePolicy{WProperty*getPropertyById(const char*){return nullptr;}};
#include "lib/WAdapter/WAdapter/WJsonParser.h"
struct AsyncWebServerRequest;
#include "lib/WAdapter/WAdapter/WPage.h"
const char SCHEDULES_DAYS[]="wau",SCHEDULES_PERIODS[]="123456",VERSION[]="test";
const String SCHEDULES="schedules",MCUCOMMAND="mcucommand";const int MODEL_BAC_002_ALW=1;
struct AsyncWebServerRequest{String baseline;bool edit=false;};
String getValueOrEmpty(AsyncWebServerRequest*r,const char*key){
 if(!strcmp(key,"baseline"))return r->baseline;
 if(r->edit && !strcmp(key,"w2t"))return "22";
 return key[2]=='h'?"06:00":"20";}
struct Log{template<class...T>void notice(T...){}template<class...T>void warning(T...){}};
struct Net{Log logger;Log*log(){return &logger;}int status=200;void setPageStatus(WCheckedPrint*,int code){status=code;}unsigned stationRequests=0;void setDesiredModeAp(){}void setDesiredModeFallback(){}void setDesiredModeStation(){++stationRequests;}};
struct Probe{Net net;Net*network=&net;bool ready=false,schedulesChanged=false;byte schedules[54]{};
 unsigned writes=0,replies=0;WPage page{"schedules","Schedules"};
 byte offset=0;byte getSchedulesDayOffset(){return offset;}
 bool receivedSchedules(){return ready;}int getThermostatModel(){return 0;}double getTemperatureFactor(){return 2;}
 bool controllerReady(){return ready;}
 void schedulesToMcu(){++writes;}void sendSchedulesToMqtt(){++replies;}void commandHexStrToSerial(String){assert(false);}
 void install(){WPage*schedulePage=&page;
''' + callback + '\n}\n' + ''.join(method(BECA, name) for name in (
            'scheduleBaseline', 'printScheduleConflict', 'getSchedulesValue', 'getSchedulesPeriod', 'getSchedulesStartAddress', 'validSchedulesKeyValue',
            'validSchedulesOrder', 'processSchedulesKeyValue', 'handleUnknownMqttCallback')) + r'''
};
struct Capture : Print {
 std::string html;
 size_t write(const uint8_t*data,size_t size)override{html.append(reinterpret_cast<const char*>(data),size);return size;}
};
int main(){Probe p;p.install();AsyncWebServerRequest request;Capture sink;WCheckedPrint output(&sink);
 p.page.submittedPage(&request,&output);
 assert(p.net.status==503);
 p.handleUnknownMqttCallback("reply","schedules/","{\"w1t\":21}",10);
 assert(p.writes==0&&p.replies==0);for(byte value:p.schedules)assert(value==0);
 p.ready=true;p.page.submittedPage(&request,&output);assert(p.writes==0&&p.net.status==409); // Missing baseline
 char baseline[115];p.scheduleBaseline(baseline);request.baseline=baseline;
 p.page.submittedPage(&request,&output);assert(p.writes==1&&p.schedules[2]==40);
 p.scheduleBaseline(baseline);request.baseline=baseline; // Browser now edits this version
 p.handleUnknownMqttCallback("reply","schedules/","{\"w1t\":21}",10);
 assert(p.writes==2&&p.replies==0&&p.schedules[2]==42);
 for(const char* other:{"schedules2","schedules/workday"})p.handleUnknownMqttCallback("reply",other,"",0);
 assert(p.replies==0 && p.writes==2);
 p.handleUnknownMqttCallback("reply","schedules","",0);assert(p.replies==1 && p.writes==2);
 for(const char* topic:{"wifistation","wfistation"})p.handleUnknownMqttCallback("reply",topic,"",0);
 assert(p.net.stationRequests==2);
 request.edit=true;sink.html.clear();p.net.status=200;
 p.page.submittedPage(&request,&output);assert(p.writes==2&&p.schedules[2]==42&&p.schedules[5]==40);
 assert(p.net.status==409 && sink.html.find("06:00 / 22</td><td>06:00 / 20.0")!=std::string::npos);
 assert(sink.html.find("06:00 / 20</td><td>06:00 / 21.0")!=std::string::npos);
 p.scheduleBaseline(baseline);request.baseline=baseline;++p.offset;
 p.page.submittedPage(&request,&output);assert(p.writes==2&&p.schedules[2]==42);
}
'''
        self.compile_run(source, 'schedule_write_readiness')

    def test_server_initialization_registers_the_schedule_get_route(self):
        source = r'''
#include "Arduino.h"
const int HTTP_GET=1;const String SCHEDULES="schedules";
struct AsyncWebServerRequest{};
struct AsyncWebServer{String path;int verb=0;std::function<void(AsyncWebServerRequest*)>handler;
 void on(const char*route,int method,std::function<void(AsyncWebServerRequest*)>callback){path=route;verb=method;handler=callback;}};
struct WDevice{WDevice*next=nullptr;unsigned reads=0,hooks=0;const char*getId(){return "thermostat";}
 void sendSchedules(AsyncWebServerRequest*){++reads;}
 void webserverInitHook(AsyncWebServer*){++hooks;}
''' + method(BECA, 'bindWebServerCalls') + r'''
};
struct Probe{WDevice*firstDevice;
''' + method(NETWORK, 'initWebserverInitHooks') + r'''
};
int main(){WDevice device;Probe p{&device};AsyncWebServer server;p.initWebserverInitHooks(&server);
 assert(server.path=="/things/thermostat/schedules"&&server.verb==HTTP_GET&&server.handler&&device.hooks==1);
 AsyncWebServerRequest request;server.handler(&request);assert(device.reads==1);}
'''
        self.compile_run(source, 'registered_schedule_route')
