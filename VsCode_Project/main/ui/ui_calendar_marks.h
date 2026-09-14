#ifndef __UI_CALENDAR_MARKS_H_
#define __UI_CALENDAR_MARKS_H_

#include <stdint.h>

/* =========================================================================
 * 固定节假日标记数据 (2026 年)
 * 只追踪"节日当天": 不含假期区间、不含调休上班日
 * 一年更新一次本数据文件即可 (ui_calendar_marks.c 里的 s_holidays 表)
 * ========================================================================= */

typedef struct {
    const char *name;      /* 节日名, 如 "中秋"        */
    uint16_t days_until;   /* 距节日天数; 0 = 今天就是该节日 */
} cal_holiday_item_t;

/* 传入当前公历日期, 返回接下来(含今天)最多 2 个固定节日; 返回值 = 条数 */
uint8_t cal_marks_get(uint8_t month, uint8_t day, cal_holiday_item_t out[2]);

#endif /* __UI_CALENDAR_MARKS_H_ */