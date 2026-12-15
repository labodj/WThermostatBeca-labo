"""Local controls use the live profile and the same value validation as MQTT."""
import unittest

from native_support import BECA, NativeTests, method
from render_ui import render_pages
from test_ui_rendering import Document


class LocalControlTests(unittest.TestCase):
    compile_run = NativeTests.compile_run

    def test_controls_render_for_the_active_profile_and_controller(self):
        pages = render_pages()
        for path, target, fan, step in (("/config", True, False, "0.5"),
                                        ("/home-bac", True, True, "0.5"),
                                        ("/home-eco", False, False, None)):
            page = Document(pages[path])
            fields = {attrs.get("name"): attrs for _, attrs, _ in page.fields}
            self.assertEqual("fanMode" in fields, fan)
            self.assertEqual("targetTemperature" in fields, target)
            self.assertIn('switchBackToAuto', fields)
            self.assertIn('Resume schedule at next period', pages[path])
            if target:
                self.assertEqual(fields["targetTemperature"]["min"], "10" if fan else "5")
                self.assertEqual(float(fields["targetTemperature"]["step"]), float(step))
            self.assertIn({"method": "post", "action": "/save_control", "autocomplete": "off"}, page.forms)
        self.assertNotIn("/save_control", pages["/home-wait"])
        self.assertIn("Waiting for the thermostat controller", pages["/home-wait"])
        self.assertIn("data-pending", pages["/home-pending"])
        self.assertNotIn("/save_control", pages["/home-pending"])
        self.assertIn("Target unavailable", pages["/home-unknown"])
        self.assertIn("--arc:0deg", pages["/home-sensor"])
        self.assertNotIn("18.5", pages["/home-sensor"])
        self.assertIn("Target 45.0", pages["/home-high"])
        self.assertIn("Target 5.0", pages["/home-low"])
        self.assertNotIn("name='preset'", pages["/home-off"])
        self.assertIn("data-when='14:00'", pages["/config"])
        self.assertIn("17.0 &deg;C", pages["/config"])
        self.assertIn("data-state='heating'", pages["/config"])
        self.assertIn("Est. heating", pages["/home-bac"])

    def test_control_post_changes_only_the_chosen_valid_property(self):
        self.compile_run(r'''
#include "properties.h"
#include "WThermostat/WMcuWrites.h"
#include "lib/WAdapter/WAdapter/WTargetTemperatureProperty.h"
const char *URI_CONFIG="/config", *CT_TEXT_PLAIN="text/plain";
struct Field{String data;const String&value(){return data;}};
struct AsyncWebServerRequest{
    Field command{"mode"}, input{"heat"};
    bool hasCommand=true,hasValue=true;int status=0;
    bool controls=false;bool hasParam(const char* key,bool body){return controls&&!body&&!strcmp(key,"controls");}
    Field*getParam(const char*key,bool body){
        assert(body);
        if (!strcmp(key,"apply")) return hasCommand ? &command : nullptr;
        return hasValue && command.data==key ? &input : nullptr;
    }
    void send(int code,const char* = nullptr,const char* = nullptr){status=code;}
    void send_P(int code,const char*,const char*){status=code;}
    void redirect(const char* path,int code){assert(!strcmp(path,"/config"));status=code;}
};
const char* PROP_SWITCHBACKTOAUTO="switchBackToAuto";
const byte BECABITS1_SWITCHBACKOFF = 16;
struct Settings {
 WProperty bits{"bits","Bits",BYTE};byte snapshot=0;
 bool ready=true,saved=true;unsigned writes=0;
 bool beginUpdate(){snapshot=bits.getByte();return ready;}
 bool endUpdate(){++writes;if(!saved)bits.setByte(snapshot);return saved;}
};
struct Network {Settings settings;Settings*getSettings(){return &settings;}};
struct Probe {
    WMcuWrites writes;
    Network net;Network*network=&net;
    WProperty back{"switchBackToAuto","Resume",BOOLEAN};WProperty*switchBackToAuto=&back;
    WProperty*becaBits1=&net.settings.bits;
    Probe(){becaBits1->setByte(BECABITS1_SWITCHBACKOFF);back.setBoolean(false);
        back.setOnChange([this](WProperty*p){saveSettings(p->getBoolean());});}
    bool ready=true;bool controllerReady(){return ready;}
    WTargetTemperatureProperty target{"targetTemperature","Target",10,35};
    WProperty modes{"mode","Mode",STRING}, presets{"preset","Preset",STRING};
    WProperty lock{"locked","Keypad lock",BOOLEAN};
    WProperty *locked=&lock,*targetTemperature=&target,*mode=&modes,*preset=&presets,*fanMode=nullptr;
''' + method(BECA, "saveSettings") + method(BECA, "submitHomeControl") + r'''
};
int main(){
    Probe p;AsyncWebServerRequest r;
    p.target.setMultipleOf(0.5);p.target.setDouble(18);p.modes.addEnumString("heat");p.modes.addEnumString("cool");
    auto submit=[&](const char*key,const char*value,int expected){
        r.status=0;r.command.data=key;r.input.data=value;p.submitHomeControl(&r);assert(r.status==expected);
    };
    p.ready=false;submit("mode","heat",503);p.ready=true;
    r.hasCommand=false;submit("mode","heat",400);r.hasCommand=true;
    r.hasValue=false;submit("mode","heat",400);r.hasValue=true;
    for(const char*key:{"unknown","fanMode","actualTemperature"})submit(key,"1",400);
    submit("locked","true",303);submit("locked","true",303);assert(p.lock.getBoolean());
    r.controls=true;submit("locked","true",202);r.controls=false;
    p.writes.sent({6,1},1);submit("locked","false",503);assert(p.lock.getBoolean());p.writes.observe(6,1);
    submit("locked","toggle",400);assert(p.lock.getBoolean());
    submit("locked","false",303);assert(!p.lock.getBoolean());
    p.back.setBoolean(false);
    submit("switchBackToAuto","toggle",400);
    p.net.settings.ready=false;submit("switchBackToAuto","true",503);assert(!p.back.getBoolean());
    p.net.settings.ready=true;p.net.settings.saved=false;submit("switchBackToAuto","true",500);assert(!p.back.getBoolean());
    p.net.settings.saved=true;submit("switchBackToAuto","true",303);unsigned writes=p.net.settings.writes;
    submit("switchBackToAuto","true",303);assert(p.back.getBoolean()&&p.net.settings.writes==writes);
    submit("switchBackToAuto","false",303);assert(!p.back.getBoolean());
    // MQTT calls parse directly. A failed save must be visible in the reply and a retry must work.
    p.net.settings.saved=false;assert(p.back.parse("true")&&!p.back.getBoolean());
    p.net.settings.saved=true;assert(p.back.parse("true")&&p.back.getBoolean());
    writes=p.net.settings.writes;assert(p.back.parse("true")&&p.net.settings.writes==writes);
    submit("mode","other",400);submit("mode","cool",303);assert(p.modes.equalsString("cool"));
    for(const char*value:{"9.5","35.5","16.25","","nan"})submit("targetTemperature",value,400);
    assert(p.target.getDouble()==18);
    p.target.setReadOnly(true);submit("targetTemperature","20",400);p.target.setReadOnly(false);
    submit("targetTemperature","20",303);assert(p.target.getDouble()==20&&p.modes.equalsString("cool"));
}
''', "home_controls")
