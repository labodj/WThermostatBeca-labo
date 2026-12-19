#ifndef W_COUNTER_GUARD_H
#define W_COUNTER_GUARD_H

#include <stdint.h>
#ifdef ARDUINO_ARCH_ESP8266
#include <Arduino.h>
#include <user_interface.h>
#endif

#ifndef MINIMAL
// Use one timebase for deadlines, including UART processing while MQTT waits.
// The ESP8266 SDK drives millis() and micros64() from the same counter. If it
// jumps, moving individual timestamps afterwards can also move a new report.
class WCounterGuard {
public:
    void begin(uint32_t calibration) {
        periodQ12 = calibration >= 4U * 4096 && calibration <= 10U * 4096 ? calibration : 0;
        lastMs = static_cast<uint32_t>(millis());
        lastRtc = system_get_rtc_time();
        sameTickLeft = 0;
    }

    unsigned long now() {
        const unsigned long raw = millis();
        sample(static_cast<uint32_t>(raw));
        return raw - static_cast<unsigned long>(offsetMs);
    }

    uint64_t elapsedUs(uint64_t rawUs) {
        // Keep the 64-bit clock anchor and the 32-bit deadlines aligned to
        // the same millisecond, including a step straddling a second boundary.
        const uint64_t ms = rawUs / 1000U;
        sample(static_cast<uint32_t>(ms));
        return (ms - offsetMs) * 1000U;
    }

    bool takeStep() {
        const bool changed = stepped;
        stepped = false;
        return changed;
    }

private:
    void sample(uint32_t ms) {
        const uint32_t elapsed = ms - lastMs;
        // Anchor every distinct millisecond. Rounding from an older anchor
        // can backdate a step by 1 ms and expire a write issued just before it.
        if (!elapsed || !periodQ12) return;
        const uint32_t rtc = system_get_rtc_time();
        const uint32_t ticks = rtc - lastRtc;
        lastMs = ms;
        lastRtc = rtc;
        // A bad reading and its return can both fit inside one RTC tick.
        // Only allow this pair after seeing the RTC advance.
        if (ticks) sameTickLeft = 2;
        else if (sameTickLeft) --sameTickLeft;
        else return;
        if (elapsed < 1000U || ticks > 500000U) return;
        // Drop three calibration bits to keep this product below 2^32 even
        // after a few seconds in a network wait. Leave ordinary delays alone.
        const uint32_t actual = ((ticks * (periodQ12 >> 3U) >> 9U) + 500U) / 1000U;
        if (elapsed <= actual + 500U) return;
        offsetMs += static_cast<uint64_t>(static_cast<int32_t>(elapsed - actual));
        stepped = true;
    }

    uint64_t offsetMs = 0;
    uint32_t periodQ12 = 0, lastMs = 0, lastRtc = 0;
    bool stepped = false;
    uint8_t sameTickLeft = 0;
};

inline WCounterGuard wCounter;
inline unsigned long wMillis() { return wCounter.now(); }
#else
inline unsigned long wMillis() { return millis(); }
#endif

#endif
