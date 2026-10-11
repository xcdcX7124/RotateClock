#ifndef __UI_ORIENTATION_H_
#define __UI_ORIENTATION_H_

#include <stdint.h>
#include "lvgl.h"

/* =========================================================================
 * 显示旋转层: 页面索引 <-> LVGL 显示旋转 (0/90/180/270)
 *   表格 (上机校准值): 页面0->90°, 页面1->0°, 页面2->270°, 页面3->180°
 *   上机校准: 改 ui_orientation.c 里的 s_rot_tbl 即可, 但必须保持
 *             "相邻页相差 90°"的循环关系: C(k+1) = C(k) ± 90 (模 360)
 *   过渡层在"翻转帧"调用 ui_orientation_apply(), 旋转入口保持唯一
 * ========================================================================= */

lv_disp_rot_t ui_orientation_get(uint8_t page);  /* 页面索引 -> 旋转值 (越界按 0) */
void ui_orientation_apply(lv_disp_rot_t rot);    /* 应用某个旋转值 (未变化则不动作) */
void ui_orientation_set(uint8_t page);           /* 按页面索引设置显示旋转 */

#endif /* __UI_ORIENTATION_H_ */
