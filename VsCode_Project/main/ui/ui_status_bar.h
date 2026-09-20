#ifndef __UI_STATUS_BAR_H_
#define __UI_STATUS_BAR_H_

/* =========================================================================
 * 公共状态栏组件
 * -------------------------------------------------------------------------
 * 各页面原先各自内联实现了一份"时间/城市 + 同步指示", 这里统一收敛:
 *   - 内部维护实例列表, set_* 一次调用刷新全部实例, 无需逐页传句柄
 *   - 实例为页面单例, 不做销毁回收 (页面常驻)
 * 两种用法:
 *   主页   -> UI_SB_LEFT_CITY (左: 城市)
 *   其它页 -> UI_SB_LEFT_TIME (左: 时间)
 * ========================================================================= */

#include <stdbool.h>
#include <time.h>
#include "lvgl.h"
#include "ui_data.h"     /* ui_sync_t */

#ifdef __cplusplus
extern "C" {
#endif

/* 全部实例的最大数量 (当前 5 个页面 + 余量) */
#define UI_STATUS_BAR_MAX  8

/* 左侧内容类型 */
typedef enum {
    UI_SB_LEFT_CITY = 0,   /* 显示城市名 (主页)              */
    UI_SB_LEFT_TIME        /* 显示 HH:MM:SS (天气/环境/日历/设置) */
} ui_sb_left_t;

/* 创建一个状态栏实例, 返回根容器 (已挂到 parent) */
lv_obj_t *ui_status_bar_create(lv_obj_t *parent, ui_sb_left_t left_mode);

/* 设置同步状态部分是否显示 (默认显示) */
void ui_status_bar_set_sync_visible(lv_obj_t *bar, bool visible);

/* 更新"时间型"实例 (UI_SB_LEFT_TIME)
 *   t : 本地时间
 * 显示制式由 ui_status_bar_set_hour24() 决定:
 *   24 小时制 -> "HH:MM:SS" (如 21:47:08)
 *   12 小时制 -> "H:MM:SS AM/PM" (如 9:47:08 PM)
 * 时间未就绪前保持占位 "--" */
void ui_status_bar_set_time(const struct tm *t);

/* 设置 12/24 小时制 (供 ui_data 层在设置变化时下发)
 *   hour24 : true = 24 小时制, false = 12 小时制
 * 只影响"时间型"实例的文本格式, 不改动数值本身。
 * 内部会立即用最近一次的时间重刷一次, 无需调用方再传 struct tm。 */
void ui_status_bar_set_hour24(bool hour24);

/* 更新"城市型"实例 (UI_SB_LEFT_CITY), NULL/空 => "--" */
void ui_status_bar_set_city(const char *city);

/* 更新全部实例的同步指示 (圆点颜色 + 文字) */
void ui_status_bar_set_sync(ui_sync_t st);

#ifdef __cplusplus
}
#endif

#endif /* __UI_STATUS_BAR_H_ */