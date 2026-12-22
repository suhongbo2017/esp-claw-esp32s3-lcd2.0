/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdio.h>
#include <time.h>

#include "esp_check.h"
#include "esp_log.h"

/* Solar -> Chinese lunar conversion, valid for 1900-2100.
 * Table layout follows the widely used "lunarInfo" encoding:
 *   bits 0..3   leap month (0 = none)
 *   bit  16     30 days in leap month
 *   bits 15..4  month lengths, 1 = 30 days (bit 15 = month 1) */
#define LUNAR_YEAR_MIN 1900
#define LUNAR_YEAR_MAX 2100
#define LUNAR_BASE_YEAR 1900

static const uint32_t s_lunar_info[] = {
    19416, 19168, 42352, 21717, 53856, 55632, 91476, 22176, 39632, 21970,
    19168, 42422, 42192, 53840, 119381, 46400, 54944, 44450, 38320, 84343,
    18800, 42160, 46261, 27216, 27968, 109396, 11104, 38256, 21234, 18800,
    25958, 54432, 59984, 28309, 23248, 11104, 100067, 37600, 116951, 51536,
    54432, 120998, 46416, 22176, 107956, 9680, 37584, 53938, 43344, 46423,
    27808, 46416, 86869, 19872, 42416, 83315, 21168, 43432, 59728, 27296,
    44710, 43856, 19296, 43748, 42352, 21088, 62051, 55632, 23383, 22176,
    38608, 19925, 19152, 42192, 54484, 53840, 54616, 46400, 46752, 103846,
    38320, 18864, 43380, 42160, 45690, 27216, 27968, 44870, 43872, 38256,
    19189, 18800, 25776, 29859, 59984, 27480, 23232, 43872, 38613, 37600,
    51552, 55636, 54432, 55888, 30034, 22176, 43959, 9680, 37584, 51893,
    43344, 46240, 47780, 44368, 21977, 19360, 42416, 86390, 21168, 43312,
    31060, 27296, 44368, 23378, 19296, 42726, 42208, 53856, 60005, 54576,
    23200, 30371, 38608, 19195, 19152, 42192, 118966, 53840, 54560, 56645,
    46496, 22224, 21938, 18864, 42359, 42160, 43600, 111189, 27936, 44448,
    84835, 37744, 18936, 18800, 25776, 92326, 59984, 27424, 108228, 43744,
    37600, 53987, 51552, 54615, 54432, 55888, 23893, 22176, 42704, 21972,
    21200, 43448, 43344, 46240, 46758, 44368, 21920, 43940, 42416, 21168,
    45683, 26928, 29495, 27296, 44368, 84821, 19296, 42352, 21732, 53600,
    59752, 54560, 55968, 92838, 22224, 19168, 43476, 42192, 53584, 62034,
    54560,
};

static const char *const s_lunar_month_names[] = {
    "正", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊",
};

static const char *const s_lunar_day_names[] = {
    "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
    "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
    "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十",
};

#define LUNAR_INFO_COUNT ((int)(sizeof(s_lunar_info) / sizeof(s_lunar_info[0])))

static int lunar_leap_month(int year)
{
    int idx = year - LUNAR_BASE_YEAR;
    if (idx < 0 || idx >= LUNAR_INFO_COUNT) {
        return 0;
    }
    return (int)(s_lunar_info[idx] & 0xf);
}

static int lunar_month_days(int year, int month)
{
    int idx = year - LUNAR_BASE_YEAR;
    if (idx < 0 || idx >= LUNAR_INFO_COUNT || month < 1 || month > 12) {
        return 29;
    }
    return (s_lunar_info[idx] & (0x10000U >> month)) ? 30 : 29;
}

static int lunar_leap_days(int year)
{
    int idx = year - LUNAR_BASE_YEAR;
    if (idx < 0 || idx >= LUNAR_INFO_COUNT) {
        return 0;
    }
    if (lunar_leap_month(year) == 0) {
        return 0;
    }
    return (s_lunar_info[idx] & 0x10000U) ? 30 : 29;
}

static int lunar_year_days(int year)
{
    int sum = 348; /* 12 * 29 */
    int idx = year - LUNAR_BASE_YEAR;
    if (idx < 0 || idx >= LUNAR_INFO_COUNT) {
        return sum;
    }
    for (int bit = 0x8000; bit > 0x8; bit >>= 1) {
        if (s_lunar_info[idx] & (uint32_t)bit) {
            sum++;
        }
    }
    return sum + lunar_leap_days(year);
}

esp_err_t system_ui_lunar_from_solar(int year, int month, int day,
                                     int *out_month, int *out_day, bool *out_leap)
{
    ESP_RETURN_ON_FALSE(year >= LUNAR_YEAR_MIN && year <= LUNAR_YEAR_MAX, ESP_ERR_INVALID_ARG,
                        SYSTEM_UI_TAG, "lunar year out of range");
    ESP_RETURN_ON_FALSE(out_month && out_day && out_leap, ESP_ERR_INVALID_ARG,
                        SYSTEM_UI_TAG, "lunar output missing");

    /* Days elapsed since 1900-01-31 (lunar 1900-01-01), counted in the solar calendar. */
    static const int solar_month_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int offset = day - 31;
    for (int m = 1; m < month; m++) {
        offset += solar_month_days[m - 1];
        bool feb = (m == 2) && (((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0));
        if (feb) {
            offset++;
        }
    }
    for (int y = LUNAR_YEAR_MIN; y < year; y++) {
        bool leap_solar = (((y % 4 == 0) && (y % 100 != 0)) || (y % 400 == 0));
        offset += leap_solar ? 366 : 365;
    }

    int lunar_year = LUNAR_YEAR_MIN;
    while (lunar_year <= LUNAR_YEAR_MAX) {
        int days = lunar_year_days(lunar_year);
        if (offset < days) {
            break;
        }
        offset -= days;
        lunar_year++;
    }

    int leap = lunar_leap_month(lunar_year);
    int m = 1;
    bool is_leap = false;
    bool leap_used = false;
    while (m <= 12) {
        int days = is_leap ? lunar_leap_days(lunar_year) : lunar_month_days(lunar_year, m);
        if (offset < days) {
            break;
        }
        offset -= days;
        if (is_leap) {
            /* leap slot consumed: advance past the regular month it follows */
            is_leap = false;
            m++;
        } else if (leap > 0 && !leap_used && m == leap) {
            /* next slot is the leap month that follows month `leap` */
            is_leap = true;
            leap_used = true;
        } else {
            m++;
        }
    }

    *out_month = (m < 1) ? 1 : (m > 12 ? 12 : m);
    *out_day = offset + 1;
    *out_leap = is_leap;
    return ESP_OK;
}

void system_ui_lunar_format(int year, int month, int day, char *out, size_t out_size)
{
    int lmonth = 1;
    int lday = 1;
    bool leap = false;

    ESP_RETURN_VOID_ON_FALSE(out && out_size > 0, SYSTEM_UI_TAG, "lunar buffer missing");
    if (system_ui_lunar_from_solar(year, month, day, &lmonth, &lday, &leap) != ESP_OK) {
        snprintf(out, out_size, "农历 --");
        return;
    }
    if (lday < 1 || lday > 30) {
        lday = 1;
    }
    const char *mname = s_lunar_month_names[(lmonth >= 1 && lmonth <= 12) ? lmonth - 1 : 0];
    snprintf(out, out_size, "%s%s月%s", leap ? "闰" : "", mname, s_lunar_day_names[lday - 1]);
}
