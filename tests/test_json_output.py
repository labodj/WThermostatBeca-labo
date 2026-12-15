"""JSON formatting and container boundaries."""
import unittest
import native_support as native


class JsonOutputTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_empty_and_nested_json_containers_keep_separators(self):
        self.compile_run(r'''
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
struct Sink:Print{std::string text;size_t write(uint8_t c)override{text+=char(c);return 1;}};
int main(){
 {Sink s;WJson j(&s);j.beginObject();j.beginArray("items");j.endArray();j.propertyInteger("count",0);j.endObject();assert(s.text=="{\"items\":[],\"count\":0}");}
 {Sink s;WJson j(&s);j.beginArray();j.beginArray();j.endArray();j.beginObject();j.endObject();j.numberInteger(1);j.endArray();assert(s.text=="[[],{},1]");}
 {Sink s;WJson j(&s);j.beginObject();j.beginArray("items");j.beginArray();j.endArray();j.endArray();j.beginObject("next");j.endObject();j.propertyBoolean("ok",true);j.endObject();assert(s.text=="{\"items\":[[]],\"next\":{},\"ok\":true}");}
 {Sink s;WJson j(&s);j.beginArray();j.endArray();assert(s.text=="[]");}
}
''', 'empty_json_containers')

    def test_json_keeps_signed_longs_and_full_unsigned_range(self):
        source = r'''
#include "Arduino.h"
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
#include "lib/WAdapter/WAdapter/WStringStream.h"
int main(){
 WStringStream stream(512);
 for(long value:{LONG_MIN,-2147483647L-1,-1L,0L,2147483647L,LONG_MAX}){
  stream.flush();WJson json(&stream);json.beginObject();json.propertyLong("value",value);json.endObject();
  assert(String(stream.c_str())==String("{\"value\":")+String(value)+"}");
 }
 for(unsigned long value:{0UL,2147483648UL,4294967295UL,ULONG_MAX}){
  stream.flush();WJson json(&stream);json.beginObject();json.propertyUnsignedLong("value",value);json.endObject();
  assert(String(stream.c_str())==String("{\"value\":")+String(value)+"}");
 }
 puts("PASS JSON signed LONG_MIN/-1/LONG_MAX and unsigned full range");}
'''
        self.compile_run(source, 'json_signed_long')

    def test_unicode_and_exceptional_numbers(self):
        self.compile_run(r'''
#include "Stream.h"
#include "lib/WAdapter/WAdapter/WJson.h"
#include "lib/WAdapter/WAdapter/WProperty.h"
struct WDevice : WWritePolicy {
    WProperty p{"p","",BOOLEAN};
    WProperty* getPropertyById(const char* key){return !strcmp(key,"p") ? &p : nullptr;}
};
#include "lib/WAdapter/WAdapter/WJsonParser.h"
#include <limits>
struct Sink : Print {
    std::string text;
    size_t write(uint8_t c) override {text += static_cast<char>(c); return 1;}
};
int main() {
    WJsonParser parser;
    for (const char* sequence : {"\xc2\x80", "\xdf\xbf", "\xe0\xa0\x80", "\xed\x9f\xbf",
                                 "\xef\xbf\xbf", "\xf0\x90\x80\x80", "\xf4\x8f\xbf\xbf"}) {
        unsigned calls = 0; Sink sink; WJson json(&sink); json.string(sequence);
        const std::string input = "{\"x\":" + sink.text + "}";
        assert(parser.parse(input.c_str(), [&](const char*,const char* s){++calls;assert(!strcmp(s,sequence));}));
        assert(calls == 1);
    }
    for (const char* sequence : {"\x80", "\xc0\x80","\xe0\x90\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xc2","\xf0\x90\x80"}) {
        unsigned calls = 0;
        std::string input = std::string("{\"a\":1,\"b\":\"") + sequence + "\"}";
        assert(!parser.parse(input.c_str(), [&](const char*,const char*){++calls;})); assert(!calls);
        Sink sink; WJson json(&sink); json.string(sequence);
        input = "{\"x\":" + sink.text + "}";
        assert(parser.parse(input.c_str(), [&](const char*,const char* s){assert(strstr(s,"\xef\xbf\xbd"));}));
    }
    WDevice device; device.p.setBoolean(false);
    for (const char* input : {"{\"p\":true,\"extra\":null}","{\"p\":null,\"p\":true}"}) {
        assert(!parser.parse(input,&device,&device.p));assert(!device.p.getBoolean());
    }
    using Limits = std::numeric_limits<double>;
    {
        Sink sink; WJson json(&sink); WProperty floor("floor","",DOUBLE);
        floor.setDouble(24.5);floor.setNull();
        WProperty action("action","",STRING);
        json.beginObject();floor.toJsonValue(&json);action.toJsonValue(&json);json.propertyInteger("n",2);json.endObject();
        assert(sink.text==R"({"floor":null,"action":null,"n":2})");
    }
    for (double v : {Limits::infinity(), -Limits::infinity(), Limits::quiet_NaN(), Limits::max(), -Limits::max(), 1e24}) {
        Sink sink; WJson json(&sink); json.beginArray(); json.numberDouble(v); json.numberInteger(7); json.endArray();
        WProperty p("v","",DOUBLE); p.setDouble(v); String formatted = p.toString();
        if (!std::isfinite(v)) {assert(sink.text=="[null,7]" && formatted=="null");continue;}
        char* end; assert(strtod(sink.text.c_str()+1,&end)==v && !strcmp(end,",7]"));
        assert(strtod(formatted.c_str(),&end)==v && !*end);
    }
}
''', 'json_unicode_numbers')
