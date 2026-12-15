#pragma once

#include <stdint.h>

// The MCU stores three groups of six [minute, hour, temperature] records.
// Keep the panel's byte offsets so the controller and Home use the same slot.
namespace WSchedule {
using Program = uint8_t[54];

struct Time {
    unsigned day;    // Sunday = 0, after the configured day offset.
    unsigned minute; // Minutes since local midnight.
};

struct Next {
    int period = -1;
    uint8_t days = 0;
    unsigned minute = 0;
};

constexpr int groupStart(unsigned day) {
    return day == 0 ? 36 : (day == 6 ? 18 : 0);
}

inline int schedulePeriodAt(const Program& program, Time at, unsigned* nextStart = nullptr) {
    const int group = groupStart(at.day);
    int active = groupStart((at.day + 6) % 7) + 15;
    if (nextStart) *nextStart = 1440;
    for (int i = group; i < group + 18; i += 3) {
        const unsigned start = 60U * program[i + 1] + program[i];
        // A terminal midnight after a nonzero start means end of day. Equal
        // starts, including six zeroes, select the last matching record.
        if (i == group + 15 && start == 0 && (program[i - 3] || program[i - 2])) break;
        if (start > at.minute) {
            if (nextStart) *nextStart = start;
            break;
        }
        active = i;
    }
    return active;
}

inline Next followingPeriod(const Program& program, Time at) {
    int current = -1;
    for (uint8_t days = 0; days <= 7; ++days) {
        unsigned next;
        const int period = schedulePeriodAt(program, at, &next);
        if (!days) current = period;
        if (period != current) return {period, days, at.minute};
        if (next < 1440) {
            const int following = schedulePeriodAt(program, {at.day, next});
            if (following != current) return {following, days, next};
            // All starts coincide and resolve to the same carried period.
        }
        at = {(at.day + 1) % 7, 0};
    }
    return {};
}
} // namespace WSchedule
