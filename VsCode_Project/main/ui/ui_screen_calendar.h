#ifndef __UI_SCREEN_CALENDAR_H_
#define __UI_SCREEN_CALENDAR_H_

/* =========================================================================
 * 日历页 (第 3 页, 竖屏 240x320, 0° 旋转)
 * 布局: 状态栏(共享组件) -> 日期卡(年月 / 大字日期 / 星期 / 农历)
 *       -> 节假日行(2 列暗蓝卡) -> 倒数行(2 列普通卡)
 * 含子页栈: 上滑进入"计时"层 (见 ui_screen_timer.h)
 *
 * 数据接入: 页面为单例, 由 ui_data 层在 LVGL 任务中调用 update 接口;
 *           不再需要外部传入 lv_obj_t*。
 *   - 年月日/星期: 来自本地时间 (struct tm)
 *   - 农历: 由 ui_lunar 模块换算 (纯查表, 1900~2100)
 *   - 节假日倒计时: 由 ui_calendar_marks 查表 (2026 固定节日)
 * ========================================================================= */

#include <time.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *ui_screen_calendar_create(void);   /* 创建并返回日历页(含计时子页栈)屏幕对象 */

/* 翻回本面时恢复上次子页 (0=日历, 1=计时) */
void ui_screen_calendar_restore_sub(void);

/* 数据刷新: 年月日 / 星期(周末置红) / 农历 / 节假日两卡 */
void ui_screen_calendar_update(const struct tm *t);

#ifdef __cplusplus
}
#endif

#endif /* __UI_SCREEN_CALENDAR_H_ */