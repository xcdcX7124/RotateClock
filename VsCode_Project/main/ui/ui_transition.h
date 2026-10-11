#ifndef __UI_TRANSITION_H_
#define __UI_TRANSITION_H_

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

/* =========================================================================
 * 页面过渡层 —— 方向感知的"转面揭示"
 * -------------------------------------------------------------------------
 * 立方体每转 90°(一个侧面转向用户)切一页, 同时显示旋转也要跟着切; 本层负责
 * 在这两个硬切之间插入过渡, 让画面读起来像"旧面转走、新面转过来":
 *
 *   ① 擦除: 一块不透明"面"从本次旋转的来向进入, 把旧页逐段扫掉;
 *   ② 翻转那一帧: 切换显示旋转 + 载入新屏 (与原来的瞬时切页等价);
 *   ③ 揭示: "面"继续同向扫过, 把新页逐段露出来。
 *
 * 为什么不做整屏旋转/滑动 (工程依据: lv_conf.h 与 lv_refr.c):
 *   - 全屏 90° 真旋转要走 TRANSFORM 图层, 全屏图层约 150KB, 而 LVGL 堆只有
 *     80KB (LV_MEM_SIZE), 且 LV_COLOR_SCREEN_TRANSP=0 会让带 alpha 的图层
 *     直接失败;
 *   - 整屏重绘一帧的下限 = 240*320*2 / 7.5MBps ≈ 20.5ms, 且 rotated=90/270 时
 *     LVGL 把渲染与 DMA 发送串行化 (lv_refr.c: "Rotation forces legacy behavior
 *     where rendering and flushing are done serially"), 整屏动画只能到 30~40fps;
 *   - 本层每帧只让"扫过的那条窄带"失效, 整屏重绘只发生在第 ② 帧。
 *
 * 调用约定: 所有接口只在主循环(LVGL 任务)内调用。
 * ========================================================================= */

/* 扫过方向 = 本次物理旋转方向 (对应 tilt_dir_t 的 CW/CCW) */
typedef enum {
    UI_TRANS_DIR_CW = 0,   /* 顺时针 (0->1->2->3) */
    UI_TRANS_DIR_CCW       /* 逆时针 (0->3->2->1) */
} ui_trans_dir_t;

/* 初始化: 建立顶层"面"/前缘/吞触摸层 (必须在创建页面之前调用一次)
 * on_applied: 翻转帧回调 (显示旋转已切、新屏已载), 供上层通知数据层;
 *             回传的 page/in_settings 是本次请求登记时的页面标记  */
void ui_transition_init(void (*on_applied)(uint8_t page, bool in_settings));

/* 请求过渡到 target_scr: 目标显示旋转 rot, 扫过方向 dir
 * (page/in_settings 仅用于翻转帧回调时上报数据层)
 * - 空闲: 立即开始
 * - 忙碌: 记为待处理请求(最新一次覆盖前一次), 当前过渡播完后接续 */
void ui_transition_start(lv_obj_t *target_scr, lv_disp_rot_t rot, ui_trans_dir_t dir,
                         uint8_t page, bool in_settings);

/* 主循环每次调用 (每 2ms): 推进过渡 */
void ui_transition_update(void);

#endif /* __UI_TRANSITION_H_ */
