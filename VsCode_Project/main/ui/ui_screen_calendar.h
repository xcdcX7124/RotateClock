#ifndef __UI_SCREEN_CALENDAR_H_
#define __UI_SCREEN_CALENDAR_H_

#include "lvgl.h"

/* =========================================================================
 * 日历页 (竖屏 240x320, 立方体第四页, 0° 旋转 -> 无软件旋转开销)
 * 大字日历: 月份 + 日期卡(大字日期/星期居中, 农历在卡内底部)
 *          + 节假日行(2列红卡) + 倒数行(2列普通卡), 底部两行紧贴
 * 数据暂为静态演示 (2026-09-14); 更新入口已预留
 * ========================================================================= */

lv_obj_t *ui_screen_calendar_create(void);          /* 创建并返回日历页(含计时子页栈)屏幕对象 */
void ui_screen_calendar_restore_sub(void); /* 翻回本面时恢复上次子页 (0=日历,1=计时) */
void ui_screen_calendar_update_data(lv_obj_t *scr); /* 数据刷新入口 (接入本地时间/农历后调用) */

#endif /* __UI_SCREEN_CALENDAR_H_ */
