#ifndef __UI_SCREEN_HOME_H_
#define __UI_SCREEN_HOME_H_

#include "lvgl.h"

/* =========================================================================
 * 主界面 (横屏 320x240)
 * 布局: 顶部预警(可选) -> 左侧三框(时间/日期/天气) + 右侧三窄卡
 * 数据暂未接入, 显示占位文本; 更新入口已预留
 * ========================================================================= */

lv_obj_t *ui_screen_home_create(void);   /* 创建并返回主界面屏幕对象 */

void ui_screen_home_set_time(lv_obj_t *scr, uint8_t h, uint8_t m, uint8_t s); /* 等权重 HH:MM:SS */
void ui_screen_home_show_alert(lv_obj_t *scr, const char *event); /* NULL=隐藏(不占位); 文本=显示 */

#endif /* __UI_SCREEN_HOME_H_ */
