#ifndef W_JSON_ENCODING_H
#define W_JSON_ENCODING_H

#include <cmath>
#include <cstdlib>

// newlib exports gcvt but hides its declaration under newer POSIX profiles.
#if defined(__NEWLIB__) && !(__XSI_VISIBLE >= 4 && __POSIX_VISIBLE < 200112)
extern "C" char* gcvt(double, int, char*);
#endif

namespace WJsonEncoding {
// Returns zero for invalid or truncated UTF-8. Each continuation is checked
// before advancing, so the terminating NUL also bounds the read.
inline unsigned utf8Length(const unsigned char* p) {
    const unsigned lead = p[0];
    if (lead < 0x80U) return 1;
    if (lead < 0xc2U || lead > 0xf4U) return 0;
    const unsigned count = lead < 0xe0U ? 2 : lead < 0xf0U ? 3 : 4;
    for (unsigned i = 1; i < count; ++i) {
        if (p[i] < 0x80U || p[i] > 0xbfU) return 0;
    }
    if ((lead == 0xe0U && p[1] < 0xa0U) || (lead == 0xedU && p[1] >= 0xa0U) ||
        (lead == 0xf0U && p[1] < 0x90U) || (lead == 0xf4U && p[1] >= 0x90U)) return 0;
    return count;
}

// The ESP8266 String and Print fixed-point formatters have small buffers.
// Keep their normal two-decimal output and use scientific notation for large values.
inline const char* exceptionalDouble(double value, char (&text)[32]) {
    if (!std::isfinite(value)) return "null";
    if (std::fabs(value) < 1e24) return nullptr;
    const bool negative = value < 0;
    if (negative) text[0] = '-';
    // newlib counts a leading minus towards gcvt's significant-digit budget.
    return gcvt(std::fabs(value), 17, text + negative) ? text : "null";
}

}

#endif
