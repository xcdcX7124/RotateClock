#ifndef __UI_SCREEN_ENV_H_
#define __UI_SCREEN_ENV_H_

#include "lvgl.h"

/* =========================================================================
 * 环境页 (横屏 320x240, 立方体第三页, 由显示层旋转 270° 保持正立)
 * 布局: 状态栏 -> 顶部三卡(室内温度/室内湿度/气压 hPa)
 *       -> 近24小时趋势图卡(温度/湿度双折线 + 室外对比/温差 + 图例/时间刻度)
 * 数据暂未接入, 全部为静态演示; 更新入口已预留 ui_screen_env_update_data()
 * ========================================================================= */

lv_obj_t *ui_screen_env_create(void);          /* 创建并返回环境页屏幕对象 */
void ui_screen_env_update_data(lv_obj_t *scr); /* 数据刷新入口 (接入 Temp_Sensor/Weather 后调用) */

#endif /* __UI_SCREEN_ENV_H_ */