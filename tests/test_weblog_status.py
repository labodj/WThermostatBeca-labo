"""WebLog connection status reflects the actual saved logging level."""
import unittest
import native_support as native


class WebLogStatusTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_silent_and_enabled_levels_report_their_actual_status(self):
        device = native.ROOT / "WThermostat/WLogDevice.h"
        handler = "\n".join(native.method(device, name) for name in ("wsOnEvent", "setMinLogLevel", "loop"))
        self.compile_run(r'''
#include "Arduino.h"
#include <cstdarg>
#include <cstdio>
constexpr unsigned LOG_LEVEL_SILENT=0;
constexpr int WS_CONNECTED=1;
enum AwsEventType {WS_EVT_CONNECT,WS_EVT_DATA,WS_EVT_DISCONNECT};
struct AsyncWebSocket {
    unsigned clients=0;
    unsigned count(){return clients;}
    void cleanupClients(){}
} wslog;
struct Network {
    int level=0;
    Network* log(){return this;}
    void setLevelNetwork(int n){level=n;}
};
struct AsyncWebSocketClient {
    int state=WS_CONNECTED;bool writable=true;unsigned pings=0;std::string wire;
    int status(){return state;} bool canSend(){return writable;} unsigned id(){return 7;}
    bool queued=true;
    bool text(const char* data, size_t count){
        if(!queued)return false;
        assert(wire.empty()&&count<96);wire.append(data,count);return true;
    }
    void ping(){++pings;}
};
struct Property {const char*value;const char*c_str(){return value;}};
struct Log {
    Network net;Network* network=&net;
    bool webClientsChanged=false;
    unsigned getlogLevelByte(){return 0;}
    unsigned level=0;Property property{"silent"};Property*logLevelWeb=&property;
    unsigned getlogLevelWebByte(){return level;}
''' + handler + r'''
};
int main(){
    const char*levels[]={"silent","fatal","error","warning","notice","trace","verbose"};
    for(unsigned level=0;level<7;++level){
        Log log;log.level=level;log.property.value=levels[level];AsyncWebSocketClient client;
        log.wsOnEvent(nullptr,&client,WS_EVT_CONNECT,nullptr,nullptr,0);
        assert(log.webClientsChanged);
        wslog.clients=2;log.loop(50);assert(!log.webClientsChanged && log.net.level==int(level));
        assert(client.wire.find("Hello WebSocket Client #7")!=std::string::npos);
        if(level==0){
            assert(client.wire.find("Web logging is disabled.")!=std::string::npos);
            assert(client.wire.find("Showing")==std::string::npos);
        }else{
            assert(client.wire.find(std::string("Showing ")+levels[level]+" logs and more severe messages.")!=std::string::npos);
            assert(client.wire.find("disabled")==std::string::npos);
        }
        assert(client.pings==1);auto greeting=client.wire;
        uint8_t heartbeat[]="heartbeat";
        for (bool writable : {true, false}) {
            client.writable = writable;
            log.wsOnEvent(nullptr,&client,WS_EVT_DATA,nullptr,heartbeat,sizeof(heartbeat)-1);
            assert(client.pings==1&&client.wire==greeting&&!log.webClientsChanged);
        }
        log.wsOnEvent(nullptr,&client,WS_EVT_DISCONNECT,nullptr,nullptr,0);assert(log.webClientsChanged);
        wslog.clients=1;log.loop(100);assert(log.net.level==int(level));
        log.wsOnEvent(nullptr,&client,WS_EVT_DISCONNECT,nullptr,nullptr,0);
        wslog.clients=0;log.loop(150);assert(log.net.level==0 && !log.webClientsChanged);
        log.wsOnEvent(nullptr,nullptr,WS_EVT_CONNECT,nullptr,nullptr,0);
        client.state=0;log.wsOnEvent(nullptr,&client,WS_EVT_CONNECT,nullptr,nullptr,0);
        assert(client.pings==1&&client.wire==greeting);
        client.state=WS_CONNECTED;client.writable=false;
        log.wsOnEvent(nullptr,&client,WS_EVT_CONNECT,nullptr,nullptr,0);
        assert(client.pings==1&&client.wire==greeting);
        client.writable=true;client.queued=false;
        log.wsOnEvent(nullptr,&client,WS_EVT_CONNECT,nullptr,nullptr,0);
        assert(client.pings==1&&client.wire==greeting);
    }
}
''', "weblog_status")
