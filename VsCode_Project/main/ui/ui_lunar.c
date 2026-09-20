#include "ui_lunar.h"

#include <stdio.h>
#include <string.h>

/* =========================================================================
 * 农历转换实现 (见 ui_lunar.h)
 * 算法与 tools 中的校验脚本完全一致, 已通过 33 组权威日期验证。
 * 全部为静态常量表 + 整数运算, 无动态内存、无浮点, 可安全在 LVGL 任务中调用。
 * ========================================================================= */

/* 1900-2100 年农历压缩表 (每年 1 项) */
static const uint32_t s_lunar_info[201] = {
    0x04bd8,0x04ae0,0x0a570,0x054d5,0x0d260,0x0d950,0x16554,0x056a0,0x09ad0,0x055d2,
    0x04ae0,0x0a5b6,0x0a4d0,0x0d250,0x1d255,0x0b540,0x0d6a0,0x0ada2,0x095b0,0x14977,
    0x04970,0x0a4b0,0x0b4b5,0x06a50,0x06d40,0x1ab54,0x02b60,0x09570,0x052f2,0x04970,
    0x06566,0x0d4a0,0x0ea50,0x06e95,0x05ad0,0x02b60,0x186e3,0x092e0,0x1c8d7,0x0c950,
    0x0d4a0,0x1d8a6,0x0b550,0x056a0,0x1a5b4,0x025d0,0x092d0,0x0d2b2,0x0a950,0x0b557,
    0x06ca0,0x0b550,0x15355,0x04da0,0x0a5b0,0x14573,0x052b0,0x0a9a8,0x0e950,0x06aa0,
    0x0aea6,0x0ab50,0x04b60,0x0aae4,0x0a570,0x05260,0x0f263,0x0d950,0x05b57,0x056a0,
    0x096d0,0x04dd5,0x04ad0,0x0a4d0,0x0d4d4,0x0d250,0x0d558,0x0b540,0x0b6a0,0x195a6,
    0x095b0,0x049b0,0x0a974,0x0a4b0,0x0b27a,0x06a50,0x06d40,0x0af46,0x0ab60,0x09570,
    0x04af5,0x04970,0x064b0,0x074a3,0x0ea50,0x06b58,0x055c0,0x0ab60,0x096d5,0x092e0,
    0x0c960,0x0d954,0x0d4a0,0x0da50,0x07552,0x056a0,0x0abb7,0x025d0,0x092d0,0x0cab5,
    0x0a950,0x0b4a0,0x0baa4,0x0ad50,0x055d9,0x04ba0,0x0a5b0,0x15176,0x052b0,0x0a930,
    0x07954,0x06aa0,0x0ad50,0x05b52,0x04b60,0x0a6e6,0x0a4e0,0x0d260,0x0ea65,0x0d530,
    0x05aa0,0x076a3,0x096d0,0x04afb,0x04ad0,0x0a4d0,0x1d0b6,0x0d250,0x0d520,0x0dd45,
    0x0b5a0,0x056d0,0x055b2,0x049b0,0x0a577,0x0a4b0,0x0aa50,0x1b255,0x06d20,0x0ada0,
    0x14b63,0x09370,0x049f8,0x04970,0x064b0,0x168a6,0x0ea50,0x06b20,0x1a6c4,0x0aae0,
    0x0a2e0,0x0d2e3,0x0c960,0x0d557,0x0d4a0,0x0da50,0x05d55,0x056a0,0x0a6d0,0x055d4,
    0x052d0,0x0a9b8,0x0a950,0x0b4a0,0x0b6a6,0x0ad50,0x055a0,0x0aba4,0x0a5b0,0x052b0,
    0x0b273,0x06930,0x07337,0x06aa0,0x0ad50,0x14b55,0x04b60,0x0a570,0x054e4,0x0d160,
    0x0e968,0x0d520,0x0daa0,0x16aa6,0x056d0,0x04ae0,0x0a9d4,0x0a2d0,0x0d150,0x0f252,
    0x0d520
};

#define LUNAR_YEAR_MIN   1900
#define LUNAR_YEAR_MAX   2100
#define LUNAR_TABLE_N    (sizeof(s_lunar_info) / sizeof(s_lunar_info[0]))

/* 农历/中文数字 */
static const char *const s_lunar_mon[] = {
    "", "正", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊"
};
static const char *const s_lunar_day[] = {
    "", "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
    "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
    "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十"
};

/* ------------------------- 内部工具 ------------------------- */

/* 该农历年的闰月月份, 0 = 无闰月 */
static uint8_t lunar_leap_month(uint16_t y)
{
    return (uint8_t)(s_lunar_info[y - LUNAR_YEAR_MIN] & 0x0f);
}

/* 该农历年闰月的天数, 无闰月返回 0 */
static uint8_t lunar_leap_days(uint16_t y)
{
    if (lunar_leap_month(y) == 0) return 0;
    return (s_lunar_info[y - LUNAR_YEAR_MIN] & 0x10000) ? 30 : 29;
}

/* 该农历年第 m 个常规月的天数 (1~12) */
static uint8_t lunar_month_days(uint16_t y, uint8_t m)
{
    if (m < 1 || m > 12) return 0;
    return (s_lunar_info[y - LUNAR_YEAR_MIN] & (0x10000 >> m)) ? 30 : 29;
}

/* 该农历年的总天数 */
static uint16_t lunar_year_days(uint16_t y)
{
    uint16_t sum = 348;                 /* 12 * 29 基准 */
    for (uint8_t m = 1; m <= 12; m++) {
        if (lunar_month_days(y, m) == 30) sum++;
    }
    return (uint16_t)(sum + lunar_leap_days(y));
}

/* 公历转"儒略式"天数 (仅用于差值, 与 Python 侧 datetime.date 等价) */
static int32_t solar_to_day_number(int year, int month, int day)
{
    /* Howard Hinnant 的 days_from_civil 算法 (整数版, 无浮点) */
    int32_t y = (int32_t)year;
    uint32_t m = (uint32_t)month;
    uint32_t d = (uint32_t)day;

    y -= (m <= 2);
    int32_t era = (y >= 0 ? y : y - 399) / 400;
    uint32_t yoe = (uint32_t)(y - era * 400);                       /* [0, 399] */
    uint32_t doy = (153u * (m + (m > 2 ? (uint32_t)-3 : 9u)) + 2u) / 5u + d - 1u;
    uint32_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;        /* [0, 146096] */
    return (int32_t)(era * 146097 + (int32_t)doe - 719468);
}

/* 农历 1900 年正月初一 对应的公历日序号 */
#define LUNAR_BASE_DAY   solar_to_day_number(1900, 1, 31)

/* 闰年判断 (公历规则: 4年一闰, 百年不闰, 400年再闰) */
static bool is_leap_year(int y)
{
    return ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0));
}

/* 指定年/月的天数 (调用前需保证 month 已合法) */
static uint8_t days_in_month(int year, int month)
{
    static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2 && is_leap_year(year)) return 29;
    return d[month - 1];
}

/* 公历日期 -> 连续日序号 (对外暴露, 供倒数日计算使用)
 * Hinnant 算法本身不校验"日是否在该月内", 故此处先做完整校验,
 * 非法日期返回哨兵 LUNAR_DAYNUM_INVALID, 避免静默算出错误天数。 */
int32_t lunar_solar_daynum(int year, int month, int day)
{
    if (month < 1 || month > 12)                     return LUNAR_DAYNUM_INVALID;
    if (day   < 1 || day > days_in_month(year, month)) return LUNAR_DAYNUM_INVALID;
    return solar_to_day_number(year, month, day);
}

/* ------------------------- 公开接口 ------------------------- */

bool lunar_from_solar(int year, int month, int day, lunar_date_t *out)
{
    if (out == NULL) return false;

    memset(out, 0, sizeof(*out));

    if (year < LUNAR_YEAR_MIN || year > LUNAR_YEAR_MAX) return false;
    if (month < 1 || month > 12) return false;
    if (day < 1 || day > 31)     return false;

    /* 距基准日的天数偏移 */
    int32_t offset = solar_to_day_number(year, month, day) - LUNAR_BASE_DAY;
    if (offset < 0) return false;

    /* 逐年扣除, 定位农历年 */
    uint16_t ly = LUNAR_YEAR_MIN;
    int32_t  temp = 0;
    while (ly <= LUNAR_YEAR_MAX && offset > 0) {
        temp = lunar_year_days(ly);
        offset -= temp;
        ly++;
    }
    if (offset < 0) {
        offset += temp;
        ly--;
    }
    out->year = ly;

    uint8_t leap = lunar_leap_month(ly);
    bool    is_leap = false;
    uint8_t m = 1;

    /* 逐月扣除, 定位农历月 (含闰月处理) */
    while (m <= 12 && offset > 0) {
        if (leap > 0 && m == (uint8_t)(leap + 1) && !is_leap) {
            m--;                        /* 回到同一个"月序号", 标记为闰月 */
            is_leap = true;
            temp = lunar_leap_days(ly);
        } else {
            temp = lunar_month_days(ly, m);
        }
        if (is_leap && m == (uint8_t)(leap + 1)) {
            is_leap = false;
        }
        offset -= temp;
        m++;
    }

    /* 边界修正: 恰好落在闰月起始位置的情况 */
    if (offset == 0 && leap > 0 && m == (uint8_t)(leap + 1)) {
        if (is_leap) {
            is_leap = false;
        } else {
            is_leap = true;
            m--;
        }
    }
    if (offset < 0) {
        offset += temp;
        m--;
    }

    out->month   = m;
    out->day     = (uint8_t)(offset + 1);
    out->is_leap = is_leap;
    out->valid   = (out->day >= 1 && out->day <= 30);
    return out->valid;
}

void lunar_format(const lunar_date_t *ld, char *buf, uint32_t buf_size)
{
    if (buf == NULL || buf_size == 0) return;
    buf[0] = '\0';
    if (ld == NULL || !ld->valid) return;

    if (ld->month < 1 || ld->month > 12) return;
    if (ld->day < 1 || ld->day > 30)     return;

    if (ld->is_leap) {
        snprintf(buf, buf_size, "闰%s月%s", s_lunar_mon[ld->month], s_lunar_day[ld->day]);
    } else {
        snprintf(buf, buf_size, "%s月%s", s_lunar_mon[ld->month], s_lunar_day[ld->day]);
    }
}