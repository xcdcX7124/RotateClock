#include "ui_calendar_marks.h"
#include <stddef.h>   /* NULL */

/* =========================================================================
 * 2026 年国家法定节假日当天 (公历单日)
 * 春节=正月初一 2/17, 清明=节气日 4/5, 端午=五月初五 6/19, 中秋=八月十五 9/25
 * 只标记节日当天, 不做假期区间/第几天/调休
 * ========================================================================= */

typedef struct {
    uint8_t month;
    uint8_t day;
    const char *name;
} cal_fixed_t;

static const cal_fixed_t s_holidays[] = {
    { 1,  1, "元旦" },
    { 2, 17, "春节" },
    { 4,  5, "清明" },
    { 5,  1, "劳动节" },
    { 6, 19, "端午" },
    { 9, 25, "中秋" },
    { 10, 1, "国庆" },
};
#define HOLIDAY_N (sizeof(s_holidays) / sizeof(s_holidays[0]))

/* 非闰年每月首日累计天数 (1月1日 = 1) */
static const uint16_t s_month_doy[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };

static uint16_t day_of_year(uint8_t m, uint8_t d)
{
    if (m < 1 || m > 12) m = 1;
    return (uint16_t)(s_month_doy[m - 1] + d);
}

uint8_t cal_marks_get(uint8_t month, uint8_t day, cal_holiday_item_t out[2])
{
    if (out == NULL) return 0;
    uint8_t n = 0;
    int16_t cur_doy = (int16_t)day_of_year(month, day);

    /* 今天是不是节日当天 */
    for (uint8_t i = 0; i < HOLIDAY_N; i++) {
        if (s_holidays[i].month == month && s_holidays[i].day == day) {
            out[n].name       = s_holidays[i].name;
            out[n].days_until = 0;
            n++;
        }
    }

    /* 之后最近的两个节日 (今天之后; 今年已过则顺延到明年同日) */
    int16_t best1 = 0x7FFF, best2 = 0x7FFF;
    const cal_fixed_t *b1 = NULL, *b2 = NULL;
    for (uint8_t i = 0; i < HOLIDAY_N; i++) {
        int16_t doy  = (int16_t)day_of_year(s_holidays[i].month, s_holidays[i].day);
        int16_t diff = doy - cur_doy;
        if (diff <= 0) diff += 365;   /* 已过/今天, 视作明年的同一天 */
        if (diff == 0) continue;      /* 今天已单独处理 */
        if (diff < best1) {
            best2 = best1; b2 = b1;
            best1 = diff; b1 = &s_holidays[i];
        }
        else if (diff < best2) {
            best2 = diff; b2 = &s_holidays[i];
        }
    }
    if (b1 && n < 2) { out[n].name = b1->name; out[n].days_until = (uint16_t)best1; n++; }
    if (b2 && n < 2) { out[n].name = b2->name; out[n].days_until = (uint16_t)best2; n++; }
    return n;
}