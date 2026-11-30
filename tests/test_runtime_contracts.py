"""Core stream, value, pin and object-lifetime contracts."""
import unittest
import native_support as native


class RuntimeContractsTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_publish_eeprom_stream_and_color(self):
        self.compile_run(None, "value_contracts")

    def test_callback_ownership_and_replacement_boundaries(self):
        self.compile_run(None, "lifetime_contracts")

    def test_string_stream_initializes_inherited_timeout_state(self):
        source = r'''
#include "Stream.h"
struct PoisonedStream:Stream{PoisonedStream(){_startMillis=0xdeadbeefUL;}};
#define Stream PoisonedStream
#include "lib/WAdapter/WAdapter/WStringStream.h"
#undef Stream
struct Probe:WStringStream{Probe():WStringStream(8){}unsigned long start()const{return _startMillis;}};
int main(){Probe p;assert(p.start()==0);p.print("test");assert(p.start()==0&&p.available()==4);
 puts("PASS production WStringStream initializes inherited timeout state even with a poisoned base field");}
'''
        self.compile_run(source, 'medium_stream_constructor')

    def test_led_initial_blink_and_virtual_device_destruction(self):
        source = r'''
#include "Arduino.h"
#include "Stream.h"
#include <type_traits>
#include "lib/WAdapter/WAdapter/WJson.h"
enum{INPUT,OUTPUT,INPUT_PULLUP,HIGH,LOW};int output=-1;
void pinMode(int,int){}void digitalWrite(int,int value){output=value;}
class AsyncWebServerRequest;class AsyncResponseStream;class AsyncWebServer;
#include "lib/WAdapter/WAdapter/WDevice.h"
static_assert(!std::is_copy_constructible<WDevice>::value&&!std::is_copy_assignable<WDevice>::value);
int main(){
 WProperty on("on","On",BOOLEAN);on.setBoolean(true);WLed led(4);led.setProperty(&on);
 assert(output==LOW);led.setOn(true,100);led.loop(1);assert(output==LOW);led.loop(102);assert(output==HIGH);
 bool destroyed=false;struct Device:WDevice{bool&flag;Device(bool&f):WDevice(nullptr,"id","name","root","type"),flag(f){}~Device()override{flag=true;}};
 WDevice*device=new Device(destroyed);assert(!strcmp(device->getFullName(),"root_name"));delete device;assert(destroyed);
 puts("PASS initialized LED, ownership traits and virtual device destruction");
}
'''
        self.compile_run(source, 'device_led_ownership')

    def test_relay_reads_configured_pin_and_disabled_pin_is_inactive(self):
        self.compile_run(r'''
#include "properties.h"
enum{INPUT,OUTPUT,INPUT_PULLUP,LOW,HIGH};
int readPin=-1,level=HIGH,reads=0;
void pinMode(int,int){}void digitalWrite(int,int){}
int digitalRead(int pin){readPin=pin;++reads;return level;}
#include "lib/WAdapter/WAdapter/WRelay.h"
int main(){for(bool highIsOn:{false,true}){WRelay relay(4,highIsOn);
 for(int value:{LOW,HIGH}){level=value;bool on=relay.isOn();assert(readPin==4&&on==(value==(highIsOn?HIGH:LOW)));}}
 int before=reads;WRelay disabled(-1,true);assert(!disabled.isOn()&&reads==before);}
''', 'relay_pin')


    def test_typed_property_reads_and_log_range(self):
        self.compile_run(r'''
#include "properties.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
#include "lib/WAdapter/WAdapter/WLog.h"
int main() {
    WProperty text("s", "", STRING, 12);
    text.setString("ready");
    unsigned requests = 0;
    text.setOnValueRequest([&](WProperty*) { ++requests; });
    assert(!text.getBoolean() && !text.getByte() && !text.getDouble() && !text.getInteger());
    assert(!text.getLong() && !text.getUnsignedLong() && requests == 0);
    assert(!text.equalsDouble(0) && !text.equalsInteger(0) && !text.equalsByte(0));
    assert(!text.equalsLong(0) && !text.equalsUnsignedLong(0));
    assert(!text.equalsString(nullptr) && text.equalsString("ready"));
    assert(!strcmp(text.c_str(), "ready") && requests == 1);

    WProperty number("i", "", INTEGER);
    number.setInteger(1);
    assert(!number.equalsString("x") && !*number.c_str());
    assert(number.equalsInteger(1) && number.getInteger() == 1);

    WStringStream stream(64);
    WLog log(LOG_LEVEL_VERBOSE, LOG_LEVEL_VERBOSE, &stream);
    unsigned messages = 0;
    log.setOnLogCommand([&](int, const char*) { ++messages; });
    for (int level : {INT_MIN, -1, 0, LOG_LEVEL_VERBOSE + 1, INT_MAX}) {
        assert(!log.isEnabled(level));
        log.printLevel(level, F("ignored"));
    }
    assert(!stream.length() && !messages);
    log.printLevel(LOG_LEVEL_VERBOSE, F("reported"));
    assert(messages == 1 && strstr(stream.c_str(), "V: reported"));
}
''', 'typed_property_log_ranges')


    def test_invalid_direct_color_strings_preserve_rgb_channels(self):
        self.compile_run(r'''
#include "properties.h"
#include "lib/WAdapter/WAdapter/WColorProperty.h"
int main() {
    WColorProperty color("color", "Color", 12, 34, 56);
    for (const char* bad : {"#", "#ff", "#00zz77", "wrong", "", static_cast<const char*>(nullptr)}) {
        color.setString(bad);
        assert(color.getRed() == 12 && color.getGreen() == 34 && color.getBlue() == 56);
        color.setRGB(12, 34, 56);
        assert(!strcmp(color.c_str(), "#0c2238"));
    }
    color.setString("#AbCdEf");
    assert(color.getRed() == 0xab && color.getGreen() == 0xcd && color.getBlue() == 0xef);
    color.setRGB(0xab, 0xcd, 0xef);
    assert(!strcmp(color.c_str(), "#AbCdEf"));
}
''', 'short_color_text')


    def test_network_device_name_waits_for_id_and_memory(self):
        self.compile_run(r'''
#include "Arduino.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
enum { INPUT, OUTPUT, INPUT_PULLUP, HIGH, LOW };
void pinMode(int,int){} void digitalWrite(int,int){}
class AsyncWebServerRequest; class AsyncResponseStream; class AsyncWebServer;
#include "lib/WAdapter/WAdapter/WDevice.h"
class WNetwork {
public:
    const char* root = "";
    unsigned reads = 0;
    const char* getIdx() { ++reads; return root; }
};
bool failNext = false;
unsigned allocations = 0;
void* operator new[](size_t size, const std::nothrow_t&) noexcept {
    ++allocations;
    if (failNext) { failNext = false; return nullptr; }
    return ::operator new[](size);
}
int main() {
    WNetwork network;
    WDevice device(&network, "id", "Thermostat", "type");
    assert(!network.reads && !allocations);
    assert(!strcmp(device.getFullName(), "Thermostat") && network.reads == 1 && !allocations);
    network.root = "recovered";
    failNext = true;
    assert(!strcmp(device.getFullName(), "Thermostat") && allocations == 1);
    assert(!strcmp(device.getFullName(), "recovered_Thermostat") && allocations == 2);
    const char* stable = device.getFullName();
    assert(stable == device.getFullName() && network.reads == 3 && allocations == 2);
    WDevice explicitEmpty(&network, "id", "Clock", "", "type");
    assert(!strcmp(explicitEmpty.getFullName(), "_Clock") && network.reads == 3);
    char supplied[] = "custom";
    WDevice explicitRoot(&network, "id", "Clock", supplied, "type");
    supplied[0] = 'x';
    assert(!strcmp(explicitRoot.getFullName(), "custom_Clock") && network.reads == 3);
}
''', 'network_device_name')
