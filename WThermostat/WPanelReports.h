#pragma once

#include <stdint.h>
#include <string.h>

// The same DP numbers have different meanings on BAC and BHT. Keep raw
// observations separate from sensor readings and from the user's options.
struct WPanelReports {
    int32_t temperature = INT32_MIN;
    int32_t floor = INT32_MIN;
    int16_t sensor = -1;
    int8_t floorFlag = -1;
    bool knownBht = false;

    void identify(const char* product, bool heating) {
        knownBht = heating && strncmp(product, "IAYz2WK1th0cMLmL", 16) == 0;
    }

    bool valid(int32_t raw, bool external) const {
        // The published ranges for this product are in wire units. A panel
        // without an NTC sent 138 for DP 3 and 242 for DP 102. Other products
        // may legitimately report signed values or different limits.
        return !knownBht || (raw >= 0 && raw <= (external ? 198 : 100));
    }
};
