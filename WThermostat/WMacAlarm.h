#ifndef W_MAC_ALARM_H
#define W_MAC_ALARM_H

#include <stdint.h>

// NONOS 3.0.5 schedules watchdog service at an absolute MAC timer deadline.
// If the counter moves backwards the unchanged alarm may now be minutes
// away. Require a previously normal alarm and two live loop passes before
// asking the SDK to schedule it again. Never compensate for a late loop.
class WMacAlarm {
public:
    bool displaced(uint64_t counter, uint64_t alarm) {
        const uint64_t lead = alarm - counter;
        if (lead <= 3000000U) {
            expected = alarm;
            phase = Phase::Tracking;
            return false;
        }

        const Phase prior = phase;
        phase = Phase::Idle;
        // A new alarm can be intentional (e.g. power management). Compare
        // the complete timer and reject past or ambiguous deadlines.
        if (alarm != expected || static_cast<int64_t>(lead) < 5000000) return false;
        if (prior == Phase::Tracking) {
            first = counter;
            phase = Phase::Confirm;
        }
        // A frozen timer, a second jump or a stalled loop must still reset.
        return prior == Phase::Confirm && counter != first && counter - first < 1000000U;
    }

private:
    enum class Phase : uint8_t { Idle, Tracking, Confirm };
    uint64_t expected = 0, first = 0;
    Phase phase = Phase::Idle;
};

#endif
