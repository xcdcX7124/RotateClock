#ifndef __UI_SCREEN_SETTINGS_H_
#define __UI_SCREEN_SETTINGS_H_

#include "lvgl.h"
#include "ui_data.h"     /* ui_settings_data_t / ui_action_type_t */

/* =========================================================================
 * 设置页 (横屏 320x240, 与主页同方向 90° 旋转)
 * - 从主页"右转-左转 / 左转-右转"手势进入 (手势逻辑在 ui_manager)
 *
 * 数据接入 (与其他页同一约定):
 *   页面为单例, 由 ui_data 层在 LVGL 任务中调用 ui_screen_settings_update()
 *   下发显示值 (亮度/自动亮度/24小时制/静音/天气刷新/WiFi/IP);
 *   用户操作经 ui_data_post_action() 沿既有操作通道回传中间层。
 *
 *   注意: 本页显示值以中间层投递的 ui_settings_data_t 为准, 页面不做本地权威
 *         状态; 中间层未投递前保持占位 "--"。
 * ========================================================================= */

lv_obj_t *ui_screen_settings_create(void);   /* 创建并返回设置页屏幕对象 */

/* 刷新全部设置项 (s == NULL 表示本次不更新)
 *   brightness  : 亮度 0~100
 *   auto_bright : 自动亮度
 *   hour24      : true=24 小时制, false=12 小时制
 *   mute        : 静音
 *   refresh_min : 天气刷新周期 (分钟); 0 显示占位
 *   wifi_ok     : WiFi 是否已连接
 *   ip          : IP 文本, 空字符串显示占位 */
void ui_screen_settings_update(const ui_settings_data_t *s);

#endif /* __UI_SCREEN_SETTINGS_H_ */