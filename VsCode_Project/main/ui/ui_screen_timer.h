#ifndef __UI_SCREEN_TIMER_H_
#define __UI_SCREEN_TIMER_H_

#include <time.h>
#include "lvgl.h"
#include "ui_data.h"     /* ui_timer_data_t */

/* =========================================================================
 * 计时页 (日历面子页, 竖屏 240x320, 0° 旋转)
 * - 作为日历页垂直栈的第 2 层: 日历页上滑进入 / 下滑返回
 * - 页内三模式 (闹钟 / 倒计时 / 番茄钟) 左右滑动切换
 *
 * 数据接入: 由 ui_data 层在 LVGL 任务中调用 ui_screen_timer_update();
 *           计时本身由中间层负责, 本页只显示, 用户操作经 ui_action 回传。
 * ========================================================================= */

lv_obj_t *ui_screen_timer_create_pane(lv_obj_t *parent);  /* 在给定父容器内创建计时层 */

/* 刷新三模式显示
 *   td -> 计时数据 (可为 NULL, 表示本次不更新计时相关控件)
 *   t  -> 当前本地时间 (可为 NULL; 闹钟模式用它算"还有多久") */
void ui_screen_timer_update(const ui_timer_data_t *td, const struct tm *t);

/* 为"响铃提示层"生成闹钟文案 (由 ui_data 层在消费 UI_EVENT_ALARM_RING 时调用)
 *   alarm_index : 闹钟索引 (取自事件 arg0)
 *   time_out    : 输出大字文本, 如 "07 : 30"; 索引无效时输出 "-- : --"
 *   sub_out     : 输出副文本, 即重复方式, 如 "工作日" / "每天" / "单次"
 * 说明: 复用计时页内部的格式化逻辑 (与卡片列表显示完全一致),
 *       避免在别处重复实现重复掩码的文案规则。 */
void ui_screen_timer_format_alarm_prompt(int32_t alarm_index,
                                         char *time_out, uint32_t time_size,
                                         char *sub_out,  uint32_t sub_size);

#endif /* __UI_SCREEN_TIMER_H_ */