"""NTP lifetime, expiry, timezones and seasonal transitions."""
import unittest

import native_support as native
from native_support import ROOT, method

# Drive the production loop with independent monotonic and network clocks.
SNTP = r"""
const int WL_CONNECTED = 1;
struct Wifi { bool connected = false; int status() { return connected; } } WiFi;
time_t networkEpoch = 0;
uint64_t elapsedUs = 0;
unsigned starts = 0, stops = 0;
bool socketAvailable = true;
bool sntp_enabled() { return socketAvailable; }
const char* configuredServer = nullptr;
void sntp_setservername(unsigned, const char* server) { configuredServer = server; }
void sntp_init() { ++starts; }
void sntp_stop() { ++stops; }
#define time(ptr) networkEpoch
#define micros64() elapsedUs
"""
CLOCK_FIELDS = r"""
unsigned long lastStateNotify = 0;
unsigned long lastRun = 0;
uint64_t lastSyncUs = 0;
uint32_t ntpTime = 0;
bool ntpRunning = false, syncPending = false;
void tick(uint64_t ms) {
    elapsedUs = ms * 1000;
    testMillis = static_cast<unsigned long>(ms);
    loop(static_cast<uint32_t>(wMillis()));
}
void synchronize(time_t epoch, uint64_t ms) {
    networkEpoch = epoch;
    syncPending = true;
    tick(ms);
}
"""


class ClockTests(unittest.TestCase):
    compile_run = native.NativeTests.compile_run

    def test_displaced_mac_alarm_requires_live_confirmation(self):
        self.compile_run(r"""
#include <cassert>
#include "WThermostat/WMacAlarm.h"
int main() {
    WMacAlarm alarm;
    // Field capture. The 3 s alarm was 753,363 us away before the
    // counter moved backwards. Hardware reset followed 6.084 s later.
    constexpr uint32_t due = 991963247, before = 991209884, after = 285575627;
    static_assert(due - before == 753363 && due - after == 706387620);
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due));
    assert(alarm.displaced(286082979, due));
    // Even if the SDK cannot rearm it, never retry on every loop.
    for (uint32_t t = 286132979; t < 292000000; t += 50000)
        assert(!alarm.displaced(t, due));

    // Real wraps, a deliberate SDK change to a 70 s timeout, a past
    // alarm, a stalled timer and a transient all leave the watchdog alone.
    constexpr uint64_t word = 1ULL << 32;
    const uint64_t nearWrap = word - 100000;
    for (uint32_t dt = 0; dt <= 3000000; dt += 50000)
        assert(!alarm.displaced(nearWrap + dt, nearWrap + 3000000));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(before + 1, before + 70000000));
    assert(!alarm.displaced(before + 50000, before + 70000000));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(due + 10, due));
    assert(!alarm.displaced(due + 50010, due));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(after + 50000, due));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(before + 50000, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(after + 1000000, due));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(after + 50000, due + 1));
    // Both the low word of the deadline and the new counter can be zero.
    WMacAlarm cold;
    assert(!cold.displaced(after, due));
    assert(!cold.displaced(after + 50000, due));
    assert(!cold.displaced(word - 3000000, word));
    assert(!cold.displaced(word - 5050000, word));
    assert(cold.displaced(word - 5000000, word));
    assert(!cold.displaced(7000000, 8000000));
    assert(!cold.displaced(0, 8000000));
    assert(cold.displaced(50000, 8000000));
    // Ambiguous past deadline and a small change below the threshold.
    const uint64_t rejected[] = {1ULL << 63, 4999999U};
    for (uint64_t lead : rejected) {
        assert(!cold.displaced(before, due));
        assert(!cold.displaced(due - lead, due));
        assert(!cold.displaced(due - lead + 50000, due));
    }
    // A low-word wrap during confirmation should not reject a real event.
    assert(!alarm.displaced(word + 7500000, word + 8000000));
    assert(!alarm.displaced(word - 21, word + 8000000));
    assert(alarm.displaced(word + 49979, word + 8000000));
}
""", "mac_alarm")

    def test_full_alarm_tracks_counter_and_deadline_high_words(self):
        self.compile_run(r"""
#include <cassert>
#include "WThermostat/WMacAlarm.h"
int main() {
    constexpr uint64_t word = 1ULL << 32;
    constexpr uint64_t before = 31 * word - 200000;
    constexpr uint64_t due = before + 1200000;
    // A single low word can look overdue (bit 31) or entirely normal
    // (bit 32). In both cases the unchanged deadline is out of reach.
    const uint64_t lost[] = {word / 2, word, word + 268435456, 8 * word};
    for (uint64_t amount : lost) {
        WMacAlarm alarm;
        const uint64_t after = before + 50000 - amount;
        assert(!alarm.displaced(before, due));
        assert(!alarm.displaced(after, due));
        assert(alarm.displaced(after + 50000, due));
        assert(!alarm.displaced(after + 100000, due));
    }

    WMacAlarm alarm;
    constexpr uint64_t after = before - 210713047;
    // Ignore a different alarm with identical low bits, and a second
    // counter discontinuity that mimics a 50 ms tick in the low word.
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due + word));
    assert(!alarm.displaced(after + 50000, due + word));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(after + 50000, due + word));
    assert(!alarm.displaced(before, due));
    assert(!alarm.displaced(after, due));
    assert(!alarm.displaced(after + 50000 - word, due));
}
""", "mac_alarm_high")

    def test_calendar_matches_utc_for_every_representable_day(self):
        clock = ROOT / "WThermostat/WClock.h"
        source = r'''
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64
#include <ctime>
#include "Arduino.h"
#include "WThermostat/WClockTypes.h"
''' + method(clock, "BreakTime") + r'''
void check(uint32_t epoch) {
    time_t seconds = epoch;
    struct tm reference;
    assert(gmtime_r(&seconds, &reference));
    TIME_T actual;
    BreakTime(epoch, actual);
    assert(actual.year == reference.tm_year + 1900 && actual.month == reference.tm_mon + 1);
    assert(actual.day_of_month == reference.tm_mday && actual.day_of_week == reference.tm_wday + 1);
    assert(actual.hour == reference.tm_hour && actual.minute == reference.tm_min && actual.second == reference.tm_sec);
}
int main() {
    for (uint64_t start = 0; start <= UINT32_MAX; start += SECS_PER_DAY) {
        check(start);
        if (start + SECS_PER_DAY - 1 <= UINT32_MAX) check(start + SECS_PER_DAY - 1);
    }
    check(UINT32_MAX);
}
'''
        self.compile_run(source, "full_utc_calendar")

    @staticmethod
    def clock_probe():
        clock = ROOT / "WThermostat/WClock.h"
        text = clock.read_text()
        defaults = "\n".join(line for line in text.splitlines() if line.startswith("const static char* DEFAULT_"))
        source = '#include "properties.h"\n'
        source += '#include "WThermostat/WClockTypes.h"\n'
        source += defaults + SNTP + r"""
struct Log{template<class...T>void trace(T...){}template<class...T>void notice(T...){}template<class...T>void error(T...){}template<class...T>void warning(T...){}};
struct Net{Log value;Log*log(){return &value;}template<class...T>void logHeap(T...){}};
struct Probe{
    RTC Rtc;TIME_T RtcTime{};TimeRule timeRuleDst{},timeRuleStd{};
    int16_t timezone_hours=99,timezone_minutes=0;
""" + CLOCK_FIELDS + r"""
    int64_t lastDiff=0;unsigned notifications=0;
    WProperty validity{"valid","Valid",BOOLEAN},off{"offset","Offset",INTEGER},server{"server","Server",STRING};
    WProperty*validTime=&validity,*offset=&off,*ntpServer=&server;
    Net net;Net*network=&net;
    void notifyOnTimeUpdate(){++notifications;}
"""
        for name in ["resetTimeRule", "parseTimeRule", "parseTimeZone", "parseTimeZoneComponents", "getTimeZoneIntegerToString",
                     "BreakTime", "MakeTime", "RuleToTime", "isValidTime", "secondsSinceSync", "getEpochTime", "getUptime", "loop"]:
            source += method(clock, name) + "\n"
        return source + "};\n"

    def test_counter_discontinuity_across_rtc_and_millis_rollovers(self):
        self.compile_run('#include <ctime>\n' + self.clock_probe() + r"""
#include "WThermostat/WMcuWrites.h"
int main() {
    // Field trace: about 3,794 s of reported uptime in 35.923 s.
    constexpr uint32_t first = UINT32_MAX-400, rtc = UINT32_MAX-100;
    constexpr uint32_t jump = 3758096;
    testMillis=first; testRtc=rtc;
    wCounter.begin(24576); // 6 us/RTC tick, fixed-point Q12
    WMcuWrites pending;
    pending.sent({2,2}, uint32_t(wMillis()));
    testMillis = first+50+jump; testRtc = rtc+8333;
    assert(uint32_t(wMillis()) == first+50 && wCounter.takeStep());
    testMillis = first+1499+jump; testRtc = rtc+249833;
    assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::None);
    ++testMillis; testRtc += 167;
    assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::Read);
    testMillis = first+1550; testRtc += 8333;
    assert(uint32_t(wMillis()) == first+1550 && wCounter.takeStep());
    testMillis = first+4499; testRtc += 491500;
    assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::None);
    ++testMillis; testRtc += 167;
    assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::Resync);
    testMillis += 60000; testRtc += 10000000;
    assert(wMillis()==testMillis && !wCounter.takeStep()); // real minute
    testMillis += 1200; testRtc += 200000;
    assert(wMillis()==testMillis && !wCounter.takeStep()); // genuine network wait
    const auto prior = testMillis;
    testMillis += 2000;
    assert(wMillis()==prior && wCounter.takeStep()); // still the same RTC tick
    testMillis -= 1950; testRtc += 8333;
    assert(wMillis()==prior+50 && wCounter.takeStep());
    for (uint32_t bad : {0U, 4096U, UINT32_MAX}) {
        wCounter.begin(bad);
        testMillis += jump; testRtc += 8333;
        assert(wMillis()==testMillis && !wCounter.takeStep());
    }
    wCounter.begin(24576);
    testMillis += jump;
    assert(wMillis()==testMillis && !wCounter.takeStep()); // stalled RTC

    Probe p;
    WiFi.connected = true;
    p.timezone_hours = 1;
    constexpr uint64_t base = 133721000;
    constexpr time_t epoch = 1797606584;
    wCounter = {};
    p.synchronize(epoch, base);
    p.tick(base+35873);
    wCounter.begin(24576);
    p.syncPending = true;
    p.lastStateNotify = base;
    networkEpoch = epoch+jump/1000;
    testRtc += 8333;
    p.tick(base+35923+jump);
    assert(p.getEpochTime() == epoch+35 && p.isValidTime() && !p.syncPending);
    assert(p.getUptime()==137515U); // keep the raw counter observable
    assert(!p.lastStateNotify);
    p.lastStateNotify = base+35923;
    testRtc += 679500;
    p.tick(base+40000+jump);
    assert(p.getEpochTime() == epoch+40 && stops == 1 && starts == 2);
    assert(p.lastStateNotify == base+35923); // only one early publication
    testRtc += 16667;
    p.tick(base+40100);
    assert(p.getEpochTime() == epoch+40);
    testRtc += 4000000;
    p.tick(base+172800000);
    assert(!p.isValidTime());
}
""", "counter_step")

    def test_counter_step_within_one_millisecond_of_an_ack_timer_and_sync(self):
        self.compile_run('#include <ctime>\n' + self.clock_probe() + r"""
#include "WThermostat/WMcuWrites.h"
int main() {
    WiFi.connected = true;
    constexpr time_t epoch = 1797671990;
    constexpr uint32_t base = 52276590;
    for (int32_t shift : {4273997, -4294967, 3758096, 3472883, -1}) {
        for (unsigned ticks : {0U, 17U}) {
            wCounter = {};
            Probe p;
            p.timezone_hours = 1;
            testRtc = 0xfffff000;
            p.synchronize(epoch, base - 50);
            wCounter.begin(24576);
            testRtc += 8333;
            p.tick(base);
            // Only 102 us have elapsed, but the millisecond just changed.
            testRtc += 17;
            p.synchronize(epoch, base + 1);
            WMcuWrites pending;
            pending.sent({2,2}, uint32_t(wMillis()));
            testRtc += ticks;
            // Even a jump and a return in one RTC tick must not precede the
            // just-issued write and turn its unsigned age into a long timeout.
            p.tick(base + 1 + shift);
            assert(wMillis() == base + 1 && p.getEpochTime() == epoch && p.isValidTime());
            assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::None);
            p.tick(base + 1);
            // A forward tick of 1 ms is ordinary elapsed time.
            const uint32_t advanced = shift == -1 ? 1U : 0U;
            assert(wMillis() == base + 1 + advanced && p.getEpochTime() == epoch && p.isValidTime());
            testRtc += (1499 - advanced) * 1000 / 6;
            p.tick(base + 1500 - advanced);
            assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::None);
            testRtc += 167;
            p.tick(base + 1501 - advanced);
            assert(pending.service(uint32_t(wMillis())) == WMcuWrites::Recovery::Read);
        }
    }
}
""", "counter_fresh_sample")

    def test_recovered_relay_release_with_two_independent_counter_steps(self):
        self.compile_run('#include <ctime>\n' + self.clock_probe() + r"""
#include "WThermostat/WMacAlarm.h"
int main() {
    // Field capture with recovery. The absolute MAC deadline was replaced
    // before the first readback, so replay the measured leads at a fixed origin.
    WMacAlarm alarm;
    constexpr uint32_t due = 1600000000U;
    constexpr uint32_t before = due - 1235523U, after = due - 211948570U;
    static_assert(after - before == 4084254249U);
    assert(!alarm.displaced(before, due));

    WiFi.connected = true;
    Probe p;
    p.timezone_hours = 1;
    constexpr time_t epoch = 1797684884;
    testRtc = 0xfffff000;
    p.synchronize(epoch, 5873127);
    wCounter.begin(27174);
    testRtc += 7496;
    p.tick(9899709);
    assert(wMillis() == 5873177 && p.isValidTime() && p.getEpochTime() == epoch);
    assert(!alarm.displaced(after, due));

    // The device rearmed after 58 ms. At first readback the new deadline
    // was 2,535,266 us ahead. Repeated samples must not retrigger recovery.
    constexpr uint32_t confirmed = after + 58000U;
    assert(alarm.displaced(confirmed, due));
    constexpr uint32_t renewed = confirmed + 3000000U;
    assert(!alarm.displaced(renewed - 2535266U, renewed));
    assert(!alarm.displaced(renewed - 1105757U, renewed));
    testRtc += 150733;
    p.tick(9900709);
    assert(wMillis() == 5874177 && p.isValidTime() && p.getEpochTime() == epoch + 1);
}
""", "recovered_release")

    def test_sntp_between_two_counter_steps_at_relay_release(self):
        self.compile_run('#include <ctime>\n' + self.clock_probe() + r"""
int main() {
    // Field sequence in raw milliseconds. A backward step of about 21 s
    // first looks like a microsecond wrap. The extra carry disappears
    // when the raw counter catches up with the core's previous sample.
    WiFi.connected = true;
    Probe p;
    p.timezone_hours = 1;
    constexpr time_t epoch = 1797671990;
    testRtc = 0xfffff000;
    p.synchronize(epoch, 52276590);
    wCounter.begin(27177); // measured boot calibration, Q12
    testRtc += 7477;
    p.tick(56550637);
    assert(wMillis() == 52276640 && p.isValidTime() && p.getEpochTime() == epoch);

    // SNTP can accept a new sample during this apparent wrap. Subtracting
    // that raw timestamp after the second step used to underflow the age.
    testRtc += 81687;
    p.synchronize(epoch + 1, 56551179);
    testRtc += 1840994;
    p.tick(56563394);
    assert(p.getEpochTime() == epoch + 13);
    testRtc += 7536;
    p.tick(52268477);
    assert(wMillis() == 52289447 && p.getUptime() == 52268);
    assert(p.isValidTime() && p.getEpochTime() == epoch + 13);
    testRtc += 150716;
    p.tick(52269477);
    assert(p.isValidTime() && p.getEpochTime() == epoch + 14);
    assert(stops == 2 && starts == 3);
}
""", "counter_carry_sntp")

    def test_calendar_rollover_with_rome_transitions(self):
        source = "#define _TIME_BITS 64\n#define _FILE_OFFSET_BITS 64\n#include <ctime>\n"
        source += self.clock_probe() + r"""
int main() {
    assert(!setenv("TZ","Europe/Rome",1));
    tzset();
    Probe p;
    WiFi.connected=true;
    assert(p.parseTimeRule(DEFAULT_TIME_DST,&p.timeRuleDst));
    assert(p.parseTimeRule(DEFAULT_TIME_STD,&p.timeRuleStd));
    const time_t begin=1797292800, end=2175984000; // 15 Dec 2026 to 15 Dec 2038 UTC
    uint32_t previous=0;
    unsigned wraps=0,transitions=0;
    int lastTz=0;
    for (time_t t=begin;t<end;t+=60) {
        const uint64_t ms=(t-begin)*1000ULL+10000;
        if (uint32_t(ms)<previous) ++wraps;
        previous=ms;
        if ((t-begin)%21600==0) p.synchronize(t,ms);
        else p.tick(ms);
        struct tm r;
        assert(localtime_r(&t,&r));
        assert(p.isValidTime() && p.getEpochTime()==t && p.getUptime()==ms/1000);
        assert(p.RtcTime.hour==r.tm_hour && p.RtcTime.minute==r.tm_min);
        assert(p.RtcTime.day_of_week==r.tm_wday+1 && p.RtcTime.day_of_month==r.tm_mday);
        assert(p.RtcTime.year==r.tm_year+1900 && p.RtcTime.month==r.tm_mon+1);
        assert(p.Rtc.time_timezone==r.tm_gmtoff);
        if (lastTz && lastTz!=p.Rtc.time_timezone) ++transitions;
        lastTz=p.Rtc.time_timezone;
    }
    assert(wraps==88 && transitions==24);
}
"""
        self.compile_run(source, "rome_clock")

    def test_clock_rules_timezones_and_sync_expiry(self):
        source = self.clock_probe() + r"""
int main(){
    Probe p;int16_t hour,minute;TimeRule rule;
    auto legacyZone=&Probe::parseTimeZone;assert((p.*legacyZone)("+00:00",&hour,&minute)&&hour==0&&minute==0);
    assert(p.parseTimeZone("99",&hour,&minute)&&hour==99);
    assert(p.parseTimeZone("-00:30",&hour,&minute)&&hour==0&&minute==-30);
    assert(p.getTimeZoneIntegerToString(hour,minute)=="-00:30");
    assert(p.parseTimeZone(" -0:30",&hour,&minute)&&hour==0&&minute==-30);
    assert(p.parseTimeZone("+14:00",&hour,&minute)&&hour==14);
    for(const char* invalid:{":","abc","15:00","-14:30","2:99","2:","2junk"})assert(!p.parseTimeZone(invalid,&hour,&minute));
    assert(p.parseTimeRule(DEFAULT_TIME_DST,&p.timeRuleDst));
    assert(p.parseTimeRule(DEFAULT_TIME_STD,&p.timeRuleStd));
    assert(p.timeRuleDst.dow==1&&p.RuleToTime(p.timeRuleDst,2026)==1774749600);
    assert(!p.parseTimeRule("0,13,0,2,120",&rule));assert(!p.parseTimeRule("garbage",&rule));
    TIME_T leap{};leap.year=2024;leap.month=2;leap.day_of_month=29;leap.hour=12;
    TIME_T roundtrip{};p.BreakTime(p.MakeTime(leap),roundtrip);
    assert(roundtrip.year==2024&&roundtrip.month==2&&roundtrip.day_of_month==29&&roundtrip.hour==12);
    for(unsigned year:{2000,2023,2024,2026}) {
        TIME_T end{};end.year=year;end.month=12;end.day_of_month=31;end.hour=23;end.minute=59;end.second=59;
        p.BreakTime(p.MakeTime(end),roundtrip);
        assert(roundtrip.year==year&&roundtrip.month==12&&roundtrip.day_of_month==31&&roundtrip.hour==23);
    }
    p.server.setString("a-long-custom-ntp.example.org");
    p.tick(1);assert(!p.isValidTime() && !starts);
    WiFi.connected=true;socketAvailable=false;p.tick(1000);p.tick(1200);
    assert(starts==1 && !p.ntpRunning);
    socketAvailable=true;p.tick(2000);
    assert(starts==2 && p.ntpRunning && configuredServer==p.ntpServer->c_str() && !p.isValidTime());
    const uint32_t epoch=1767225600;
    p.synchronize(epoch,21000);
    assert(p.isValidTime() && p.Rtc.time_timezone==3600 && p.notifications==1);
    // An invalid server sample cannot overwrite the accepted clock.
    p.synchronize(42,23000);
    assert(p.getEpochTime()==epoch+2 && p.isValidTime() && p.notifications==1);
    WiFi.connected=false;p.tick(24000);p.tick(25000);assert(stops==1);
    p.tick(21000ULL+48ULL*3600000);assert(!p.isValidTime());
    const uint64_t afterWrap=(1ULL<<32)+22000;
    p.tick(afterWrap);
    assert(!p.isValidTime() && p.getEpochTime()==epoch+(afterWrap-21000)/1000);
    WiFi.connected=true;p.tick(afterWrap+1000);assert(starts==3 && !p.isValidTime());
    p.synchronize(epoch+4295000,afterWrap+1100);assert(p.isValidTime());
    // Sydney's southern-hemisphere rules must keep summer in January.
    Probe south;assert(south.parseTimeRule("1,10,1,2,660",&south.timeRuleDst));
    assert(south.parseTimeRule("1,4,1,3,600",&south.timeRuleStd));
    south.synchronize(1767225600,1);
    assert(south.Rtc.time_timezone==660*60);
    Probe winter;south.timeRuleDst.initialized=true;
    winter.timeRuleDst=south.timeRuleDst;winter.timeRuleStd=south.timeRuleStd;
    winter.synchronize(1782864000,1);assert(winter.Rtc.time_timezone==600*60);
    Probe west;
    assert(west.parseTimeZone(" -0:30",&west.timezone_hours,&west.timezone_minutes));
    west.synchronize(epoch,100);assert(west.Rtc.time_timezone==-1800&&west.offset->getInteger()==-1800);
    for(const char* zone:{"-14:00","-05:30","-00:30","+00:00","+05:45","+14:00"}){
        Probe fixed;assert(fixed.parseTimeZone(zone,&fixed.timezone_hours,&fixed.timezone_minutes));
        const long expected=fixed.timezone_hours*3600L+fixed.timezone_minutes*60L*(fixed.timezone_hours<0?-1:1);
        fixed.synchronize(epoch,100);assert(fixed.Rtc.time_timezone==expected);
        fixed.synchronize(epoch+293,300101);assert(fixed.lastDiff==-7);
    }
    Probe wrap;wrap.timezone_hours=0;wrap.synchronize(epoch,(1ULL<<32)-16);
    WiFi.connected=false;wrap.tick((1ULL<<32)+4096);
    assert(wrap.isValidTime() && wrap.getEpochTime()==epoch+4);
    puts("PASS timezone input, signed offsets/delta, DST rules, leap day, NTP expiry and millis wrap");
}
"""
        self.compile_run(source, "clock")

    def test_clock_transition(self):
        clock = ROOT / "WThermostat/WClock.h"
        s = '#include "properties.h"\n'
        s += '#include "WThermostat/WClockTypes.h"\n'
        s += SNTP + r"""
        struct Log{template<class...T>void error(T...){}template<class...T>void trace(T...){}template<class...T>void notice(T...){}template<class...T>void warning(T...){} };
        struct Net{Log logger;Log*log(){return &logger;}void logHeap(const char*){}};
        struct Probe{
         Net net;Net*network=&net;int64_t lastDiff=0;
""" + CLOCK_FIELDS + r"""
         WProperty valid{"valid","Valid",BOOLEAN},off{"offset","Offset",INTEGER},server{"server","Server",STRING};
         WProperty*validTime=&valid,*offset=&off,*ntpServer=&server;unsigned notifications=0;
         RTC Rtc;TIME_T RtcTime;TimeRule timeRuleStd,timeRuleDst;int16_t timezone_hours=99,timezone_minutes=0;
         Probe(){valid.setBoolean(true);off.setInteger(0);server.setString("example");parseTimeRule("0,3,0,1,60",&timeRuleDst);parseTimeRule("0,10,0,2,0",&timeRuleStd);Rtc.daylight_saving_time=RuleToTime(timeRuleDst,2026);Rtc.standard_time=RuleToTime(timeRuleStd,2026);}
         void notifyOnTimeUpdate(){++notifications;}
        """
        for name in [
            "loop",
            "secondsSinceSync",
            "getEpochTime",
            "isValidTime",
            "getOffset",
            "getUptime",
            "resetTimeRule",
            "parseTimeRule",
            "getTimeZoneIntegerToString",
            "getTimeRuleToString",
            "BreakTime",
            "MakeTime",
            "RuleToTime",
        ]:
            s += method(clock, name) + "\n"
        s += r"""
        };
        int main(){
         Probe p;p.synchronize(1774745999UL,10000);assert(p.Rtc.time_timezone==0);
         p.tick(12000);
         printf("London spring transition: UTC=01:00:01 actual_offset=%d expected=3600\n",p.Rtc.time_timezone);
         assert(p.Rtc.time_timezone==3600);
         p.tick(3611000);
         printf("Next local whole hour: offset=%d\n",p.Rtc.time_timezone);assert(p.Rtc.time_timezone==3600);
        }
        """
        self.compile_run(s, "clock_transition")

    def test_client_name_limit(self):
        source = r'''
#include "properties.h"
struct Esp {unsigned getChipId(){return 123456;}} ESP;
struct NameProbe {
    String applicationName;
'''+method(ROOT / "lib/WAdapter/WAdapter/WNetwork.h", "getClientName")+r'''
};
int main(){
    NameProbe name;name.applicationName="WThermostat";
    assert(name.getClientName(false)=="WThermostat-123456");
    assert(name.getClientName(true)=="wthermostat-123456");
    name.applicationName="";assert(name.getClientName(false)=="ESP-123456");
    name.applicationName=String(std::string(80,'A'));
    const String client=name.getClientName(true);
    assert(client.length()==32&&client.endsWith("-123456"));
    puts("PASS bounded stable client names");
}
'''
        self.compile_run(source, "warning_lifetimes")

    def test_epoch_property_after_2038(self):
        text = (ROOT / "WThermostat/WClock.h").read_text()
        start = text.index("        this->epochTime = ")
        block = text[start:text.index("        this->epochTimeLocalFormatted =", start)]
        source = r'''
#include "properties.h"
#include "lib/WAdapter/WAdapter/WLongProperty.h"
const char* PROP_EPOCHTIME="epochTime";
struct Probe {
    WProperty* epochTime=nullptr;
    unsigned long now=0;
    unsigned long getEpochTime(){return now;}
    void addProperty(WProperty*){}
    void init(){
'''+block+r'''
    }
    ~Probe(){delete epochTime;}
};
int main(){
    Probe p;p.init();
    assert(p.epochTime->getType()==UNSIGNED_LONG);
    assert(p.epochTime->isReadOnly()&&!strcmp(p.epochTime->getAtType(),ATTYPE_LONG));
    for(unsigned long epoch:{0UL,2147483647UL,2147483648UL,2208988800UL,4294967295UL}){
        p.now=epoch;assert(p.epochTime->toString()==String(epoch));
    }
    puts("PASS epoch property retains unsigned 32-bit range and public metadata");
}
'''
        self.compile_run(source, "warning_epoch")
