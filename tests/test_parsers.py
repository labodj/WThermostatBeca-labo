"""JSON batches and scalar command validation."""
import unittest
import test_temperature_commands as temperature
import native_support as native


class ParsersTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_json_properties_mqtt_and_stream(self):
        self.compile_run(None, "parsers")

    def test_group_order_is_immaterial(self):
        source = temperature.TemperatureCommandTests().source() + r'''
#include "lib/WAdapter/WAdapter/WJsonParser.h"
#include <tuple>

auto apply(const std::string& command, bool bac, bool powered, bool automatic, bool eco) {
    Probe p;
    if (bac) p.model = MODEL_BAC_002_ALW;
    p.schedule.setString(automatic ? "auto" : "off");
    p.power.setBoolean(powered);
    p.updateModeAndAction();
    // Cache the old preset. A panel report can change ECO between two reads.
    p.presetValue.c_str();
    p.eco.setBoolean(eco);
    p.writes = {};
    Serial.output.clear();

    WJsonParser parser;
    bool ok = parser.parse(command.c_str(), &p);
    if (!ok && !Serial.output.empty())
        fprintf(stderr, "partial effects: %s (%d %d %d %d)\n", command.c_str(), bac, powered, automatic, eco);
    assert(ok || Serial.output.empty());
    auto sent = frames();
    std::sort(sent.begin(), sent.end());
    for (size_t i = 1; i < sent.size(); ++i)
        assert(sent[i][6] != sent[i-1][6]);
    return std::make_tuple(ok, p.power.getBoolean(), p.eco.getBoolean(), p.targetTemperatureManualMode,
                           std::string(p.schedule.c_str()), std::string(p.sys.c_str()), sent);
}
int main() {
    unsigned cases = 0;
    for (bool bac : {false,true}) {
        std::vector<std::string> fields = {
            R"("mode":"off")", R"("mode":"heat")",
            R"("schedulesMode":"off")", R"("schedulesMode":"auto")",
            R"("deviceOn":false)", R"("deviceOn":true)", R"("ecoMode":false)", R"("ecoMode":true)",
            R"("holdState":"manual")", R"("holdState":"scheduler")", R"("holdState":"eco")", R"("holdState":"off")",
            R"("preset":"away")", R"("preset":"none")", R"("targetTemperature":20)", R"("targetTemperature":23)"
        };
        if (bac) {
            fields.insert(fields.end(), {R"("mode":"cool")", R"("mode":"fan_only")", R"("preset":"scheduler")",
                          R"("systemMode":"heat")", R"("systemMode":"cool")", R"("systemMode":"fan_only")"});
        } else fields.push_back(R"("mode":"auto")");
        for (bool power : {false,true}) for (bool automatic : {false,true}) for (bool eco : {false,true})
        for (const auto& a : fields) for (const auto& b : fields) {
            if (a > b) continue;
            const auto one = apply("{"+a+","+b+"}",bac,power,automatic,eco);
            const auto two = apply("{"+b+","+a+"}",bac,power,automatic,eco);
            if (one != two)
                fprintf(stderr, "order matters: %s %s (%d %d %d %d)\n", a.c_str(), b.c_str(), bac,power,automatic,eco);
            assert(one == two);
            ++cases;
        }
    }
    printf("PASS %u pairs in both orders\n", cases);
}
'''
        self.compile_run(source, 'group_order')

    def test_state_batch(self):
        s = (
            temperature.TemperatureCommandTests()
            .source()
            + r"""
        #include "lib/WAdapter/WAdapter/WJsonParser.h"
        int main(){
         WJsonParser parser;
         for(const char* input:{
            R"({"ecoMode":false,"targetTemperature":999})",
            R"({"mode":"off","mode":"heat"})", R"({"mode":"off","\u006dode":"heat"})",
            R"({"mode":"auto","targetTemperature":21})", R"({"targetTemperature":21,"mode":"auto"})",
            R"({"mode":"heat","schedulesMode":"auto"})", R"({"holdState":"scheduler","targetTemperature":22})",
            R"({"mode":"off","deviceOn":true})", R"({"deviceOn":false,"mode":"heat"})",
            R"({"preset":"away","targetTemperature":21})", R"({"ecoMode":true,"targetTemperature":21})",
            R"({"ecoMode":false,"unknown":true})", R"({"mode":"off","deviceOn":null})",
            R"({"ecoMode":false,"holdState":"eco"})", R"({"targetTemperature":22})"}){
           Probe p;p.eco.parse("true");assert(p.eco.getBoolean()&&p.target.isReadOnly());
           Serial.output.clear();
           assert(!parser.parse(input,&p) && !parser.isValid());
           assert(p.eco.getBoolean()&&p.power.getBoolean()&&Serial.output.empty());
         }
         for(const char* input:{R"({"mode":"auto","targetTemperature":21})",
                               R"({"targetTemperature":21,"mode":"auto"})"}){
           Probe p;Serial.output.clear();assert(!parser.parse(input,&p)&&Serial.output.empty());
         }
         for(const char* input:{R"({"ecoMode":false,"targetTemperature":21})",
                               R"({"targetTemperature":21,"ecoMode":false})"}){
           Probe p;p.eco.parse("true");Serial.output.clear();
           assert(parser.parse(input,&p)==p.targetTemperature);
           assert(!p.eco.getBoolean()&&p.target.getDouble()==21&&p.schedule.equalsString("off"));
           auto sent=frames();assert(sent.size()==3&&sent[0][6]==5&&sent[1][6]==4);expectSetpoint(sent[2],42);
         }
         for(int model:{MODEL_BAC_002_ALW, MODEL_BHT_002_GBLW}){
           Probe off;off.model=model;off.updateModeAndAction();Serial.output.clear();
           assert(parser.parse(R"({"mode":"off"})",&off));
           assert(!off.power.getBoolean()&&off.schedule.equalsString("auto"));
           auto sent=frames();assert(sent.size()==1&&sent[0][6]==1);
           for(const char* input:{R"({"preset":"none","targetTemperature":21})",
                                 R"({"targetTemperature":21,"preset":"none"})"}){
             Probe q;q.model=model;q.schedule.setString("off");
             assert(!strcmp(q.presetValue.c_str(),"none"));
             q.eco.setBoolean(true);Serial.output.clear();
             assert(parser.parse(input,&q)==q.targetTemperature);
             assert(!q.eco.getBoolean()&&q.target.equalsDouble(21));
             sent=frames();assert(sent.size()==2&&sent[0][6]==5);expectSetpoint(sent[1],42);
           }
         }
         Probe p;p.model=MODEL_BAC_002_ALW;Serial.output.clear();
         assert(!parser.parse(R"({"systemMode":"heat","mode":"cool"})",&p));
         assert(!parser.parse(R"({"preset":"scheduler","targetTemperature":21})",&p));
         assert(Serial.output.empty());
         int calls=0;
         assert(!parser.parse(R"({"w1t":20,"w1t":19})",[&](const char*,const char*){++calls;}));
         assert(!calls);
        }
        """
        )
        self.compile_run(s, "state_batch")
