#ifndef __UI_MANAGER_H_
#define __UI_MANAGER_H_

#include <stdint.h>

/* =========================================================================
 * 页面总管
 * - 所有 LVGL 调用只允许发生在主循环任务 (与 lv_task_handler 同任务)
 * - 当前: 主页(0) + 天气页(1); 由倾倒开关切换做显示预览
 *   (临时取模 2, 后续替换为 4 页 + 方向动画)
 * ========================================================================= */

void ui_manager_init(void);          /* 初始化设计系统 + 创建页面 + 加载主页 */
void ui_manager_task(void);          /* 主循环每帧调用 (倾转轮询/切页)       */
void ui_manager_switch_to(uint8_t page);  /* 切换到指定页面 (越界自动忽略)     */

#endif /* __UI_MANAGER_H_ */
