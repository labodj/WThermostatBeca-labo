#pragma once

#include <stdint.h>

// Tuya 0x06 commands have no transaction ID. An accepted 0x07 report is the
// controller's state, even if it differs from the request. Keep no command
// bytes to replay. Two writes to the same DP may produce a late first echo,
// so require a fresh read in that case.
class WMcuWrites {
public:
    enum class Recovery : uint8_t { None, Read, Resync };
    struct DataPoint { uint8_t id, type; };

    void sent(DataPoint dp, uint32_t now) {
        const unsigned bit = mask(dp.id, dp.type);
        if (!bit) return;
        if (!waiting) {
            since = now;
            queried = false;
        }
        repeated = static_cast<uint16_t>(repeated | (waiting & bit));
        waiting = static_cast<uint16_t>(waiting | bit);
    }

    bool observe(uint8_t id, uint8_t type) {
        const unsigned bit = mask(id, type);
        if (!(waiting & bit) || (repeated & bit)) return false;
        waiting = static_cast<uint16_t>(waiting & ~bit);
        return true;
    }

    bool pending() const { return waiting || failed; }
    bool schedulePending() const { return (waiting & (BhtProgram | BacProgram)) || failed; }

    Recovery service(uint32_t now) {
        if (failed) return Recovery::Resync;
        if (!waiting || now - since < (queried ? 3000U : 1500U)) return Recovery::None;
        if (queried) return Recovery::Resync;
        since = now;
        repeated = 0;
        queried = true;
        return Recovery::Read;
    }

    bool failed = false;

private:
    static constexpr unsigned BhtProgram = 1U << 7U, BacProgram = 1U << 10U;
    static unsigned mask(uint8_t id, uint8_t type) {
        if (id == 2 && type == 2) return 1U << 2U;
        if (id == 4 && type == 4) return 1U << 4U;
        if (type == 1 && (id == 1 || id == 5 || id == 6)) return 1U << id;
        if (type == 0 && id == 0x65) return BhtProgram;
        if (type == 0 && id == 0x68) return BacProgram;
        if (type == 4 && (id == 0x66 || id == 0x67)) return 1U << (id - 0x66U + 8U);
        return 0;
    }

    bool queried = false;
    uint16_t waiting = 0;
    uint16_t repeated = 0;
    uint32_t since = 0;
};
