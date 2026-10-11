#ifndef __UI_MANAGER_H_
#define __UI_MANAGER_H_

#include <stdint.h>
#include "ui_transition.h"      /* ui_trans_dir_t */

/* =========================================================================
 * 页面总管
 *   所有 LVGL 调用只允许发生在主循环任务 (与 lv_task_handler 同任务)
 *   页面 = 4 个物理面(主页/天气/环境/日历) + 设置叠加层
 *   切页 = 显示旋转 + 换屏, 由 ui_transition (方向感知的"转面揭示") 演出
 * ========================================================================= */

void ui_manager_init(void);          /* 初始化设计系统 + 创建页面 + 加载主页 */
void ui_manager_task(void);          /* 主循环每帧调用 (过渡推进/倾转切页) */

/* 切换到指定页面 (越界自动忽略); dir = 本次旋转方向, 决定扫过方向 */
void ui_manager_switch_to(uint8_t page, ui_trans_dir_t dir);

#endif /* __UI_MANAGER_H_ */
