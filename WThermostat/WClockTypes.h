#ifndef W_CLOCK_TYPES_H
#define W_CLOCK_TYPES_H

#include <stdint.h>

struct TimeRule {
    bool initialized = false;
    uint16_t week = 0;   // bits 1 - 3   = 0=Last week of the month, 1=First, 2=Second, 3=Third, 4=Fourth
    uint16_t month = 0;  // bits 4 - 7   = 1=Jan, 2=Feb, ... 12=Dec
    uint16_t dow = 0;    // bits 8 - 10  = day of week, 1=Sun, 2=Mon, ... 7=Sat
    uint16_t hour = 0;   // bits 11 - 15 = 0-23
    int16_t offset = 0;
};

struct TIME_T {
    uint8_t second = 0;
    uint8_t minute = 0;
    uint8_t hour = 0;
    uint8_t day_of_week = 0;  // sunday is day 1
    uint8_t day_of_month = 0;
    uint8_t month = 0;
    uint16_t year = 0;
};

struct RTC {
    uint32_t utc_time = 0;
    uint32_t local_time = 0;
    uint32_t daylight_saving_time = 0;
    uint32_t standard_time = 0;
    uint16_t transitionYear = 0;
    int32_t time_timezone = 0;
};

#define LEAP_YEAR(Y) ((( Y) > 0) && !((Y) % 4) && (((Y) % 100) || !((Y) % 400)))

static constexpr uint32_t SECS_PER_MIN = 60;
static constexpr uint32_t SECS_PER_HOUR = 3600;
static constexpr uint32_t SECS_PER_DAY = 86400;
static const uint8_t kDaysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};  // API starts months from 1, this array starts from 0
const uint32_t START_VALID_TIME = 1451602800;  // Time is synced and after 2016-01-01

#endif
