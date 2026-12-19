"""HTTP authentication, upload ownership and request isolation."""
import unittest

import native_support as native
from native_support import NETWORK, method


class HttpRequestsTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_pinned_server_response_before_and_after_dispatch(self):
        sdk = native.ROOT / ".pio/libdeps/wthermostat/ESPAsyncWebServer/src/WebRequest.cpp"
        self.compile_run(r'''
#include "Arduino.h"
#define async_ws_log_e(...) ((void)0)
const char* T_text_plain="text/plain";
namespace asyncsrv { const char* T_HTTP_503_HEAD="503"; }
struct AsyncWebServerRequest;
struct AsyncWebServerResponse {
    int status;
    AsyncWebServerResponse(int code):status(code){}
    bool _sourceValid(){return true;}
    void _respond(AsyncWebServerRequest*){}
};
struct AsyncBasicResponse : AsyncWebServerResponse {
    AsyncBasicResponse(int code,const char*,const char*):AsyncWebServerResponse(code){}
};
struct AsyncWebServerRequest {
    struct Client {void setRxTimeout(int){}} client;
    Client* _client=&client;
    bool _sent=false, _paused=false;
    AsyncWebServerResponse* _response=nullptr;
    ~AsyncWebServerRequest(){delete _response;}
    bool isSent() const{return _sent;}
    AsyncWebServerResponse* getResponse() const{return _response;}
    void sendRawResponse(const char*){_sent=true;}
    void send(int status,const char*,const char*){send(new AsyncWebServerResponse(status));}
    void send(AsyncWebServerResponse*);
    void _send();
};
''' + method(sdk, "AsyncWebServerRequest::send") + method(sdk, "AsyncWebServerRequest::_send")
            + method(NETWORK, "httpResponseStarted") + r'''
int main() {
    AsyncWebServerRequest request;
    assert(!httpResponseStarted(&request));
    request.send(new AsyncWebServerResponse(400));
    assert(!request.isSent() && request.getResponse()->status==400 && httpResponseStarted(&request));
    request._send();
    assert(request.isSent() && httpResponseStarted(&request) && request.getResponse()->status==400);
    AsyncWebServerRequest raw;raw.sendRawResponse("503");
    assert(raw.isSent() && !raw.getResponse() && httpResponseStarted(&raw));
}
''', "pinned_http_response_states")

    def test_http_authorization_and_request_isolation(self):
        source = r'''
#include "Arduino.h"
#include <map>
const int HTTP_GET=1,HTTP_POST=2,HTTP_PUT=4;
const char* CT_TEXT_PLAIN="text/plain",*URI_FIRMWARE="/firmware";
const size_t SIZE_JSON_PACKET=3096;
enum class wnWifiMode{WIFIMODE_AP,WIFIMODE_FALLBACK,WIFIMODE_STATION};
struct Parameter{String text;String value(){return text;}};
struct AsyncWebServerRequest{
    void*_tempObject=nullptr;bool sent=false,authenticated=true;int status=0,verb=HTTP_PUT;
    String path="/things/thermostat/properties",hostname="thermostat";
    std::map<std::string,Parameter>headers,params;
    ~AsyncWebServerRequest(){free(_tempObject);}
    void send_P(int code,const char*,const char*){send(code);}
    bool isSent() const{return sent;}
    const int* getResponse() const{return status&&!sent?&status:nullptr;}
    void send(int s,const char* =nullptr,const char* =nullptr){status=s;}
    bool hasHeader(const char*s){return headers.count(s);}Parameter*getHeader(const char*s){return &headers.at(s);}
    bool hasParam(const char*s,bool){return params.count(s);}Parameter*getParam(const char*s,bool){return &params.at(s);}
    String host(){return hostname;}String url(){return path;}int method(){return verb;}
    bool authenticate(const char*,const char*){return authenticated;}
    struct Client{int ip=1;int localIP(){return ip;}} connection;
    Client*client(){return &connection;}
    void requestAuthentication(const char*){send(401);}
};
struct Wifi{int softAPIP(){return 1;}} WiFi;
struct Probe{
    struct Auth { bool authenticate(AsyncWebServerRequest* r,const char*) {return r->authenticated;} } digestAuth;
    bool updating=false,restartFlag=false;AsyncWebServerRequest*updateRequest=nullptr;
    bool isUpdateRunning(){return updating;}
    bool localRecoveryActive=false;unsigned long localRecoveryStartedAt=0;
    void requestAdminLogin(AsyncWebServerRequest* r){r->requestAuthentication("WThermostat");}
    unsigned puts=0;void handleOnThings(AsyncWebServerRequest*r){++puts;r->send(200);}
    struct HttpBody{size_t capacity,received;char data[1];};
    String csrfToken="token",ssid="wifi",password="test-pass";bool ap=false,authRequired=true;
    bool isAuthenticationRequired(){return authRequired;}
    wnWifiMode wifiModeRunning=wnWifiMode::WIFIMODE_STATION;
    bool isSoftAP(){return ap;}const char*getSsid(){return ssid.c_str();}const char*getPassword(){return password.c_str();}
'''
        for name in ["httpResponseStarted", "settingsUnavailable", "isLocalRecoveryRequest", "authorize", "handlePutBody", "handlePutBodyDone"]:
            source += method(NETWORK, name) + "\n"
        source += r'''
};
Probe* wnetwork = nullptr;
''' + method(NETWORK, "httpResponseStarted") + method(NETWORK, "staticHandleOnPutThings") + r'''
int main(){
    Probe network;wnetwork=&network;uint8_t small[4]={'1','2','3','4'},large[24]{};
    AsyncWebServerRequest a,b;
    network.handlePutBody(&a,small,2,0,4);network.handlePutBody(&b,large,24,0,24);
    network.handlePutBody(&a,small+2,2,2,4);
    auto*one=static_cast<Probe::HttpBody*>(a._tempObject);auto*two=static_cast<Probe::HttpBody*>(b._tempObject);
    assert(one && two && one != two);
    assert(one->received == 4 && two->received == 24 && !strcmp(one->data,"1234"));
    staticHandleOnPutThings(&a);assert(network.puts==1&&!a._tempObject&&a.status==200);
    // Disconnect before dispatch, including after the last byte. The request
    // destructor owns the buffer until the normal completion handler runs.
    for (size_t received = 1; received <= sizeof(small); ++received) {
        AsyncWebServerRequest interrupted;
        network.handlePutBody(&interrupted, small, received, 0, sizeof(small));
        auto* body = static_cast<Probe::HttpBody*>(interrupted._tempObject);
        assert(body && body->received == received && !interrupted.getResponse());
    }
    assert(network.puts == 1 && b._tempObject == two && two->received == 24);
    AsyncWebServerRequest denied;denied.authenticated=false;network.handlePutBody(&denied,small,4,0,4);assert(denied.status==401&&!denied._tempObject);
    AsyncWebServerRequest huge;network.handlePutBody(&huge,small,4,0,3097);assert(huge.status==413&&!huge._tempObject);
    AsyncWebServerRequest order;network.handlePutBody(&order,small,2,0,4);network.handlePutBody(&order,small,2,1,4);assert(order.status==400);
    assert(!order.isSent()&&order.getResponse());
    network.handlePutBody(&order,small,2,2,4);staticHandleOnPutThings(&order);
    assert(!order._tempObject&&order.status==400&&network.puts==1);
    staticHandleOnPutThings(&denied);staticHandleOnPutThings(&huge);assert(denied.status==401&&huge.status==413);
    AsyncWebServerRequest oom;oom.sent=true;oom.status=503;
    network.handlePutBody(&oom,small,4,0,4);staticHandleOnPutThings(&oom);
    assert(!oom.getResponse()&&!oom._tempObject&&oom.status==503&&network.puts==1);
    AsyncWebServerRequest evil;evil.headers["Origin"]={"http://evil.example"};assert(!network.authorize(&evil,true)&&evil.status==403);
    AsyncWebServerRequest form;form.verb=HTTP_POST;form.path="/save_network";assert(!network.authorize(&form,true)&&form.status==403);
    form.status=0;form.params["csrf"]={"token"};assert(network.authorize(&form,true));
    AsyncWebServerRequest setup;setup.authenticated=false;network.ap=true;network.ssid="";assert(network.authorize(&setup));
    network.ssid="wifi";network.wifiModeRunning=wnWifiMode::WIFIMODE_FALLBACK;assert(!network.authorize(&setup)&&setup.status==401);
    setup.status=0;setup.authenticated=true;assert(network.authorize(&setup));
    network.localRecoveryActive=true;network.localRecoveryStartedAt=100;testMillis=100;
    setup.status=0;setup.authenticated=false;network.wifiModeRunning=wnWifiMode::WIFIMODE_AP;
    assert(network.authorize(&setup));
    setup.connection.ip=2;assert(!network.authorize(&setup)&&setup.status==401);
    setup.status=0;setup.connection.ip=1;testMillis=300100;assert(!network.authorize(&setup)&&setup.status==401);
    network.updating=true;network.updateRequest=&setup;setup.status=0;assert(network.authorize(&setup));
    AsyncWebServerRequest newcomer;newcomer.authenticated=false;assert(!network.authorize(&newcomer)&&newcomer.status==401);
    AsyncWebServerRequest tab;
    assert(network.authorize(&tab) && !network.authorize(&tab,true) && tab.status==409);
    assert(network.authorize(&setup,true));
    network.updating=false;network.updateRequest=nullptr;
    network.restartFlag=true;tab.status=0;
    assert(!network.authorize(&tab,true) && tab.status==409);
    network.restartFlag=false;
    testMillis=100;setup.status=0;setup.verb=HTTP_POST;assert(!network.authorize(&setup,true)&&setup.status==403);
    setup.status=0;setup.params["csrf"]={"token"};assert(network.authorize(&setup,true));
    network.localRecoveryActive=false;
    network.authRequired=false;network.ap=false;network.password="";
    AsyncWebServerRequest open;open.authenticated=false;assert(network.authorize(&open));
    open.verb=HTTP_POST;assert(!network.authorize(&open,true)&&open.status==403);
    open.status=0;open.params["csrf"]={"token"};assert(network.authorize(&open,true));
    AsyncWebServerRequest cross;cross.authenticated=false;cross.headers["Origin"]={"http://evil.example"};
    assert(!network.authorize(&cross,true)&&cross.status==403);
    puts("PASS authentication, CSRF, body size/order, concurrent requests and provisioning");
}
'''
        self.compile_run(source, "http")

    def test_network_form_runs_once_on_the_sketch_loop(self):
        self.compile_run(r'''
#include "Arduino.h"
#include <memory>
struct AsyncWebServerRequest : std::enable_shared_from_this<AsyncWebServerRequest> {
    int status = 0;
    bool allowed = true;
    std::weak_ptr<AsyncWebServerRequest> pause() { return shared_from_this(); }
    void send(int code) { assert(!status); status = code; }
};
struct Probe {
    std::weak_ptr<AsyncWebServerRequest> pendingNetworkSave;
    bool restartFlag = false, updateRunning = false;
    unsigned saves = 0;
    bool authorize(AsyncWebServerRequest* r, bool mutation) {
        assert(mutation);
        if (!r->allowed) r->send(403);
        return r->allowed;
    }
    void handleHttpSave(AsyncWebServerRequest* r) {
        auto concurrent = std::make_shared<AsyncWebServerRequest>();
        queueNetworkSave(concurrent.get()); assert(concurrent->status == 409);
        ++saves; r->send(200);
    }
''' + method(NETWORK, "queueNetworkSave") + method(NETWORK, "serviceNetworkSave") + r'''
};
int main() {
    Probe p;
    auto abandoned = std::make_shared<AsyncWebServerRequest>();
    p.queueNetworkSave(abandoned.get()); abandoned.reset(); p.serviceNetworkSave(); assert(!p.saves);
    auto saved = std::make_shared<AsyncWebServerRequest>();
    p.queueNetworkSave(saved.get());
    assert(!p.saves && !saved->status);
    p.serviceNetworkSave(); p.serviceNetworkSave(); assert(p.saves == 1 && saved->status == 200);
    auto denied = std::make_shared<AsyncWebServerRequest>(); p.queueNetworkSave(denied.get()); denied->allowed = false;
    p.serviceNetworkSave(); assert(denied->status == 403 && p.saves == 1);
    auto busy = std::make_shared<AsyncWebServerRequest>(); p.queueNetworkSave(busy.get()); p.updateRunning = true;
    p.serviceNetworkSave(); assert(busy->status == 409 && p.saves == 1);
}
''', "network_form_continuation")

    def test_ota_ownership_authorization_and_disconnect(self):
        source = r"""
#include "Arduino.h"
const char* CT_TEXT_PLAIN="text/plain";
struct AsyncWebServerRequest {
    int status=0;bool sent=false,allowed=true;std::function<void()>disconnect;
    String md5;
    const AsyncWebServerRequest* getHeader(const char* key) const {
        assert(!strcmp(key,"X-MD5"));return md5.length()?this:nullptr;
    }
    const String& value() const{return md5;}
    bool isSent() const{return sent;}
    const int* getResponse() const{return status&&!sent?&status:nullptr;}
    void send(int s,const char* =nullptr,const char* =nullptr){status=s;}
    void onDisconnect(std::function<void()>f){disconnect=f;}
};
struct ESPType{
    uint32_t space=512000,used=512000;
    uint32_t getFreeSketchSpace(){return space;}
    uint32_t getSketchSize(){return used;}
    uint32_t getFlashChipSize(){return 1048576;}
}ESP;
struct Updater{
    bool flushFailed=false;
    bool setMD5(const char* digest){return strlen(digest)==32;}
    bool running=false,error=false;unsigned written=0,ends=0,commits=0,capacity=0;uint8_t lastByte=0;
    void runAsync(bool){}bool begin(unsigned size){capacity=size;running=true;error=false;written=0;return true;}
    size_t size(){return capacity;}
    size_t write(uint8_t*data,size_t n){if(n>capacity-written){error=true;return 0;}written+=n;if(n)lastByte=data[n-1];return n;}bool hasError(){return error;}
    bool isRunning(){return running;}bool end(bool final){++ends;running=false;if(error||!written||(!final&&written!=capacity))return false;
        if(flushFailed){error=true;return true;}++commits;return true;}
}Update;
struct Probe{
    bool updateRunning=false,updateFileComplete=false,restarted=false;const __FlashStringHelper*firmwareUpdateError=nullptr;
    struct Pending{bool active=false;bool expired(){return !active;}}pendingNetworkSave;
    size_t updateReceived=0;bool updateGzip=false;uint32_t updateExpanded=0;
    AsyncWebServerRequest*updateRequest=nullptr;uint8_t updateLastByte=0;
    bool authorize(AsyncWebServerRequest*r,bool){if(httpResponseStarted(r))return false;if(!r->allowed){r->send(401);return false;}return true;}
    void disconnectMqtt(){}void setFirmwareUpdateError(const char*){Update.error=true;}
    void restart(AsyncWebServerRequest*r,const __FlashStringHelper*){restarted=true;r->send(200);}
"""
        for name in ["httpResponseStarted", "firmwareUploadCapacity", "handleHttpFirmwareUpdateProgress", "handleHttpFirmwareUpdateFinished"]:
            source += method(NETWORK, name) + "\n"
        source += r"""
};
int main(){
    uint8_t bytes[8]{};Probe network;
    AsyncWebServerRequest saving;network.pendingNetworkSave.active=true;
    network.handleHttpFirmwareUpdateProgress(&saving,"x",0,bytes,8,true);
    assert(saving.status==409&&!network.updateRunning);network.pendingNetworkSave.active=false;
    AsyncWebServerRequest denied;denied.allowed=false;
    network.handleHttpFirmwareUpdateProgress(&denied,"x",0,bytes,8,true);
    assert(denied.status==401&&Update.written==0&&!network.updateRunning);
    network.handleHttpFirmwareUpdateFinished(&denied);assert(!denied.isSent()&&denied.status==401);
    AsyncWebServerRequest noSpace;ESP.space=0;
    network.handleHttpFirmwareUpdateProgress(&noSpace,"x",0,bytes,8,true);
    network.handleHttpFirmwareUpdateFinished(&noSpace);
    assert(noSpace.status==507&&!network.updateRunning&&!network.restarted);
    ESP.used=0;ESP.space=1024000;assert(network.firmwareUploadCapacity()==0);
    ESP.used=512000;ESP.space=UINT32_MAX;assert(network.firmwareUploadCapacity()==0);
    ESP.space=4096;
    uint8_t sector[4096]{};sector[4095]=0xa7;
    AsyncWebServerRequest invalidDigest;invalidDigest.md5="wrong";
    network.handleHttpFirmwareUpdateProgress(&invalidDigest,"x",0,sector,sizeof(sector),true);
    network.handleHttpFirmwareUpdateFinished(&invalidDigest);
    assert(invalidDigest.status==400&&!network.restarted&&!Update.running&&!Update.written);
    AsyncWebServerRequest lateError;lateError.md5=std::string(32,'a');
    network.handleHttpFirmwareUpdateProgress(&lateError,"x",0,bytes,8,true);
    Update.flushFailed=true;network.handleHttpFirmwareUpdateFinished(&lateError);Update.flushFailed=false;
    assert(lateError.status==400&&!network.restarted&&!Update.running&&!Update.commits);
    AsyncWebServerRequest exact;network.handleHttpFirmwareUpdateProgress(&exact,"x",0,sector,sizeof(sector),true);
    assert(!Update.commits && Update.written==4095);
    network.handleHttpFirmwareUpdateFinished(&exact);
    assert(exact.status==200&&network.restarted&&Update.written==4096);
    network.restarted=false;
    AsyncWebServerRequest dropped;network.handleHttpFirmwareUpdateProgress(&dropped,"x",0,sector,sizeof(sector),false);
    dropped.disconnect();assert(!Update.running&&Update.commits==1);
    AsyncWebServerRequest lostAfterFile;
    network.handleHttpFirmwareUpdateProgress(&lostAfterFile,"x",0,sector,sizeof(sector),true);
    lostAfterFile.disconnect();assert(!network.updateRunning&&!Update.running&&Update.commits==1);
    AsyncWebServerRequest twoFiles;
    network.handleHttpFirmwareUpdateProgress(&twoFiles,"a",0,bytes,8,true);
    network.handleHttpFirmwareUpdateProgress(&twoFiles,"b",0,bytes,8,true);
    network.handleHttpFirmwareUpdateFinished(&twoFiles);
    assert(twoFiles.status==409&&!network.restarted&&!Update.running&&Update.commits==1);
    for (unsigned offset : {3U,5U}) {
        AsyncWebServerRequest wrongOffset;
        network.handleHttpFirmwareUpdateProgress(&wrongOffset,"x",0,bytes,4,false);
        network.handleHttpFirmwareUpdateProgress(&wrongOffset,"x",offset,bytes,4,true);
        network.handleHttpFirmwareUpdateFinished(&wrongOffset);
        assert(wrongOffset.status==400&&!network.restarted&&!Update.running&&Update.commits==1);
    }
    AsyncWebServerRequest split;network.handleHttpFirmwareUpdateProgress(&split,"x",0,sector,sizeof(sector),false);
    assert(Update.written==4095);
    network.handleHttpFirmwareUpdateProgress(&split,"x",4096,nullptr,0,true);
    network.handleHttpFirmwareUpdateFinished(&split);
    assert(split.status==200&&Update.commits==2&&Update.written==4096&&Update.lastByte==0xa7);
    network.restarted=false;
    AsyncWebServerRequest over;network.handleHttpFirmwareUpdateProgress(&over,"x",0,sector,sizeof(sector),false);
    network.handleHttpFirmwareUpdateProgress(&over,"x",4096,bytes,1,true);
    network.handleHttpFirmwareUpdateFinished(&over);
    assert(over.status==413&&!network.restarted&&Update.written==4095&&Update.commits==2);
    ESP.space=512000;
    AsyncWebServerRequest interrupted;network.handleHttpFirmwareUpdateProgress(&interrupted,"x",0,bytes,4,false);
    interrupted.send(413);network.handleHttpFirmwareUpdateProgress(&interrupted,"x",4,bytes,4,true);
    network.handleHttpFirmwareUpdateFinished(&interrupted);
    assert(interrupted.status==413&&!network.updateRunning&&!Update.running&&Update.written==4);
    AsyncWebServerRequest a,b;network.handleHttpFirmwareUpdateProgress(&a,"x",0,bytes,4,false);
    assert(network.updateRunning&&Update.written==4);
    network.handleHttpFirmwareUpdateProgress(&b,"x",0,bytes,8,true);
    assert(b.status==409&&Update.written==4);
    network.handleHttpFirmwareUpdateFinished(&b);assert(!network.restarted);
    a.disconnect();assert(!network.updateRunning&&!Update.running);
    AsyncWebServerRequest c;network.handleHttpFirmwareUpdateProgress(&c,"x",0,bytes,8,true);
    network.handleHttpFirmwareUpdateFinished(&c);assert(c.status==200&&network.restarted);
    network.restarted=false;
    AsyncWebServerRequest d;network.handleHttpFirmwareUpdateProgress(&d,"x",0,bytes,8,false);
    Update.error=true;network.handleHttpFirmwareUpdateFinished(&d);
    assert(d.status==400&&!network.restarted&&!Update.running);
    // ISIZE can straddle receive buffers. Even a small upload must not
    // instruct eboot to erase the first settings sector.
    for (uint32_t size : {0U,4119U,503344U,0xfa000U,0xfa001U,UINT32_MAX}) {
        uint8_t packed[28]={0x1f,0x8b};
        for (int i=0;i<4;i++) packed[24+i]=uint8_t(size>>(i*8));
        for (unsigned splitAt=24;splitAt<=28;++splitAt) {
            AsyncWebServerRequest gz;network.restarted=false;
            unsigned commits=Update.commits;
            network.handleHttpFirmwareUpdateProgress(&gz,"gz",0,packed,splitAt,false);
            for(unsigned i=splitAt;i<28;++i)
                network.handleHttpFirmwareUpdateProgress(&gz,"gz",i,packed+i,1,false);
            network.handleHttpFirmwareUpdateProgress(&gz,"gz",28,nullptr,0,true);
            network.handleHttpFirmwareUpdateFinished(&gz);
            const bool valid=size>=4120&&size<=0xfa000;
            assert(gz.status==(valid?200:400)&&network.restarted==valid&&Update.commits==commits+valid);
        }
    }
    puts("PASS OTA rejects unauthorized/concurrent requests and handles interruption/failure");
}
"""
        self.compile_run(source, "ota")

    def test_http_headers_remain_with_their_request_on_reentry(self):
        text = native.NETWORK.read_text()
        start = text.index('\ttemplate<class T, typename ... Args> WCheckedPrint * httpHeader')
        end = text.index('\n\ttemplate<class T, typename ... Args> WCheckedPrint * httpHeader', start + 1)
        source = r'''
#include "Arduino.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WCheckedPrint.h"
const char* CT_TEXT_HTML="text/html",*HTTP_HEAD_BEGIN="%s:%s;",*HTTP_HEAD_SCRIPT="script:%s;",*HTTP_HEAD_STYLE="style:%s;",*HTTP_HEAD_END="end;";
String htmlEscapedString(const char* value){return value;}
struct Chip{unsigned getMaxFreeBlockSize(){return 24000;}unsigned getFreeHeap(){return 24000;}}ESP;
#include "lib/WAdapter/WAdapter/WPageResponse.h"
std::function<void()> allocationHook;
void*operator new(size_t size,const std::nothrow_t&)noexcept{
 if(allocationHook){auto hook=std::move(allocationHook);allocationHook=nullptr;hook();}
 return ::operator new(size);
}
struct AsyncWebServerRequest{void removeHeaders(){}void send(int,const char*,const char*){assert(false);}};

struct Probe{String csrfToken="token";
 static void sendHttpPage(AsyncWebServerRequest*,WCheckedPrint*){assert(false);}
 bool isWebServerRunning(){return true;}const char*getIdx(){return "room";}String getFirmwareVersion(){return "test";}
'''+text[start:end]+r'''
};
std::string drain(WCheckedPrint*page){auto*r=static_cast<WPageResponse*>(page->getTarget());delete page;uint8_t data[256];std::string out;
 while(size_t size=r->_fillBuffer(data,sizeof(data)))out.append(reinterpret_cast<char*>(data),size);delete r;return out;}
int main(){Probe p;AsyncWebServerRequest first,second;WCheckedPrint*inner=nullptr;
 allocationHook=[&](){inner=p.httpHeader(&second,"second",nullptr);};
 auto*outer=p.httpHeader(&first,"first",nullptr);assert(outer&&inner&&outer->getTarget()!=inner->getTarget());
 const auto firstBody=drain(outer),secondBody=drain(inner);
 assert(firstBody.find("<h1>first</h1>")!=std::string::npos&&firstBody.find("second")==std::string::npos);
 assert(secondBody.find("<h1>second</h1>")!=std::string::npos&&secondBody.find("first")==std::string::npos);
 puts("PASS response headers remain request-local under reentry");}
'''
        self.compile_run(source, 'http_header_reentry')

    def test_webthings_optional_trailing_slash(self):
        source = r'''
#include "Arduino.h"
constexpr int HTTP_GET=1, HTTP_PUT=2, WEBTHING=1;
const char* URI_THINGS="/things", *URI_SEP="/", *URI_PROPERTIES="/properties";
struct AsyncWebServerRequest {
    String path; int verb=HTTP_GET, status=0;
    int method(){return verb;} String url(){return path;} void send(int code){status=code;}
};
struct WProperty {
    WProperty* next=nullptr;
    bool isVisible(int){return true;} const char* getId(){return "temperature";}
};
struct WDevice {
    WDevice* next=nullptr; WProperty prop; WProperty* firstProperty=&prop;
    bool ready=true;bool acceptsCommands(){return ready;}bool isDeviceStateComplete(){return ready;}
    const char* getId(){return "thermostat";}
};
struct Probe {
    WDevice device; WDevice* firstDevice=&device; bool allow=true;
    bool authorize(AsyncWebServerRequest*r,bool){if(!allow)r->send(401);return allow;}
    void handleUnknown(AsyncWebServerRequest*r){r->send(404);}
    void sendDevicesStructure(AsyncWebServerRequest*r){r->send(200);}
    void sendDeviceStructure(AsyncWebServerRequest*r,WDevice*){r->send(201);}
    void sendDeviceValues(AsyncWebServerRequest*r,WDevice*){r->send(202);}
    void getPropertyValue(AsyncWebServerRequest*r,WProperty*){r->send(203);}
    void setPropertyValue(AsyncWebServerRequest*r,WDevice*,WProperty* p=nullptr){r->send(p?205:204);}
''' + native.method(native.NETWORK, "handleOnThings") + r'''
};
int main(){
    Probe p;
    const char* paths[]={"/things","/things/thermostat","/things/thermostat/properties",
                          "/things/thermostat/properties/temperature","/things/unknown"};
    for(const char* slash:{"","/"})for(int n=0;n<5;++n){
        AsyncWebServerRequest r;r.path=String(paths[n])+slash;p.handleOnThings(&r);
        assert(r.status==(n==4?404:200+n));
        r.verb=HTTP_PUT;p.handleOnThings(&r);
        assert(r.status==(n<2?405:n==4?404:202+n));
        p.allow=false;p.handleOnThings(&r);assert(r.status==401);p.allow=true;
        if(n==2||n==3){
            p.device.ready=false;p.handleOnThings(&r);assert(r.status==503);
            r.verb=HTTP_GET;p.handleOnThings(&r);assert(r.status==503);p.device.ready=true;
        }
    }
}
'''
        self.compile_run(source, "webthings_trailing_slash")

    def test_http_dispatch_always_finishes_unsupported_methods(self):
        source = r'''
#include "Arduino.h"
const int HTTP_GET=1,HTTP_POST=2;
const char*URI_SAVE="/save_",*URI_RESET="/reset",*URI_THINGS="/things",*URI_CONFIG="/config",*URI_WIFI="/wifi",
 *URI_INFO="/info",*URI_FIRMWARE="/firmware",*URI_CSS="/css",*URI_JS="/js",*URI_FAVICON="/favicon",*ID_NETWORK="network";
const char*CT_TEXT_CSS="text/css",*CT_TEXT_JS="text/js",*CT_IMAGE_ICON="image/svg+xml",*DIAL_ICON="";
const uint8_t PAGE_JS_GZ[]={0},PAGE_CSS_GZ[]={0},HOME_JS_GZ[]={0},SCHEDULE_JS_GZ[]={0},WEBLOG_JS_GZ[]={0};
struct AsyncWebServerRequest{String path;int verb=HTTP_GET,status=0;bool authenticated=true,csrf=true;
 String url(){return path;}int method(){return verb;}void send(int code){assert(status==0);status=code;}
 void redirect(const char*){send(302);}};
struct WPage{WPage*next=nullptr;const char*id="page";const char*getId(){return id;}};
struct WDevice{WDevice*next=nullptr;WPage*firstPage=nullptr;const char*id="device";const char*getId(){return id;}
 bool submitHomeControl(AsyncWebServerRequest*r){r->send(303);return true;}};
struct Probe{WDevice*firstDevice=nullptr;bool mutation=false;unsigned submitted=0;
 bool authorize(AsyncWebServerRequest*r,bool value){mutation=value;if(!r->authenticated){r->send(401);return false;}if(value&&!r->csrf){r->send(403);return false;}return true;}
 void handleHttpDevicePageSubmitted(AsyncWebServerRequest*r,WDevice*,WPage*){++submitted;r->send(200);}
 bool checkAndLogWebAccess(AsyncWebServerRequest*){return true;}
 void handleUnknown(AsyncWebServerRequest*r){r->send(404);}
'''
        for name in ['handleHttpRootRequest', 'handleHttpNetworkConfiguration', 'queueNetworkSave',
                     'handleHttpInfo', 'handleHttpReset', 'handleHttpFirmwareUpdate', 'replyStatic',
                     'handleOnThings', 'handleHttpDeviceConfiguration', 'handleHttpSaveDeviceConfiguration',
                     'handleHttpDevicePage']:
            source += f'template<class...T>void {name}(AsyncWebServerRequest*r,T...){{r->send(200);}}\n'
        source += native.method(native.NETWORK, 'handleOnRoot')+r'''
};
int main(){
 for(int verb:{4,8,16,32,64}){Probe p;AsyncWebServerRequest r;r.path="/info";r.verb=verb;p.handleOnRoot(&r);assert(r.status==404);}
 for(int verb:{HTTP_GET,4,8,16,32,64}){Probe p;AsyncWebServerRequest r;r.path="/save_network";r.verb=verb;p.handleOnRoot(&r);assert(r.status==405);}
 for(int verb:{HTTP_GET,HTTP_POST}){Probe p;AsyncWebServerRequest r;r.path="/info";r.verb=verb;p.handleOnRoot(&r);assert(r.status==200);}
 {Probe p;AsyncWebServerRequest r;r.path="/therm-live.js";p.handleOnRoot(&r);assert(r.status==200&&!p.mutation);}
 Probe p;AsyncWebServerRequest r;r.path="/save_network";r.verb=HTTP_POST;p.handleOnRoot(&r);assert(r.status==200&&p.mutation);
 AsyncWebServerRequest denied;denied.path="/info";denied.authenticated=false;p.handleOnRoot(&denied);assert(denied.status==401);
 for(int verb:{HTTP_GET,HTTP_POST}){
  Probe p;WDevice device;WPage page;device.id="thermostat";page.id="reinit";
  device.firstPage=&page;p.firstDevice=&device;
  AsyncWebServerRequest preview;preview.path="/thermostat_reinit";preview.verb=verb;
  p.handleOnRoot(&preview);assert(preview.status==200&&!p.mutation&&!p.submitted);
 }
 for(int scenario=0;scenario<4;++scenario){
  Probe p;WDevice device;p.firstDevice=&device;AsyncWebServerRequest r;
  r.path="/save_control";r.verb=scenario==0?HTTP_GET:HTTP_POST;r.authenticated=scenario!=1;r.csrf=scenario!=2;
  p.handleOnRoot(&r);assert(r.status==(scenario==0?405:scenario==1?401:scenario==2?403:303));
 }
 for(int scenario=0;scenario<4;++scenario){
  Probe p;WDevice device;WPage page;device.id="thermostat";page.id="reinit";
  device.firstPage=&page;p.firstDevice=&device;
  AsyncWebServerRequest r;r.path="/save_thermostat_reinit";r.verb=scenario==0?HTTP_GET:HTTP_POST;
  r.authenticated=scenario!=1;r.csrf=scenario!=2;p.handleOnRoot(&r);
  assert(r.status==(scenario==0?405:scenario==1?401:scenario==2?403:200));
  assert(p.submitted==(scenario==3?1U:0U));
  if(scenario==3)assert(p.mutation);
 }
 puts("PASS root dispatcher completes all tested methods and preserves POST/auth guards");}
'''
        self.compile_run(source, 'http_dispatch')

    def test_single_property_put_rejects_other_keys_before_applying(self):
        source = r'''
#include "Arduino.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WProperty.h"
#include "lib/WAdapter/WAdapter/WJson.h"
struct WDevice : WWritePolicy {
 WProperty target{"targetTemperature","Target",DOUBLE}, power{"deviceOn","Power",BOOLEAN};
 bool confirmed=true;bool isDeviceStateComplete(){return confirmed;}
 WDevice(){target.setDouble(18.5);power.setBoolean(true);}
 WProperty*getPropertyById(const char*key){
  if(!strcmp(key,"targetTemperature"))return &target;
  if(!strcmp(key,"deviceOn"))return &power;
  return nullptr;
 }
};
#include "lib/WAdapter/WAdapter/WJsonParser.h"
const char*APPLICATION_JSON="application/json";
struct AsyncWebServerRequest{void*_tempObject=nullptr;int status=0;
 void send(int code,const char* =nullptr,const char* =nullptr){status=code;}
};
struct Probe{
 struct HttpBody{size_t capacity,received;char data[128];};
 template<class F>void sendJson(AsyncWebServerRequest*r,F f){Print out;WJson json(&out);f(json);r->status=200;}
''' + method(NETWORK, 'setPropertyValue') + r'''
};
void put(Probe&p,WDevice&d,const char*payload,WProperty*expected,int code){
 AsyncWebServerRequest request;Probe::HttpBody body{};
 strcpy(body.data,payload);body.capacity=body.received=strlen(payload);request._tempObject=&body;
 p.setPropertyValue(&request,&d,expected);assert(request.status==code);
}
int main(){Probe p;WDevice d;
 put(p,d,"{\"deviceOn\":false}",&d.target,400);
 put(p,d,"{\"targetTemperature\":20,\"deviceOn\":false}",&d.target,400);
 assert(d.power.getBoolean()&&d.target.getDouble()==18.5);
 put(p,d,"{\"targetTemperature\":20}",&d.target,200);
 assert(d.power.getBoolean()&&d.target.getDouble()==20);
 d.confirmed=false;put(p,d,"{\"targetTemperature\":20}",&d.target,202);d.confirmed=true;
 AsyncWebServerRequest truncated;Probe::HttpBody body{};
 const char invalid[]="{\"deviceOn\":false}\0{}";
 body.capacity=body.received=sizeof(invalid)-1;memcpy(body.data,invalid,body.received);
 truncated._tempObject=&body;p.setPropertyValue(&truncated,&d);
 assert(truncated.status==400&&d.power.getBoolean());
 put(p,d,"{\"deviceOn\":false}",nullptr,200);
 assert(!d.power.getBoolean());
}
'''
        self.compile_run(source, "http_single_property")
