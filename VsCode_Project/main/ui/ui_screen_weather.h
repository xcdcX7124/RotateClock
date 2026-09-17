#ifndef __UI_SCREEN_WEATHER_H_
#define __UI_SCREEN_WEATHER_H_

/* =========================================================================
 * 天气页 (第 1 页, 竖屏 240x320)
 * 布局: 状态栏(共享组件) -> 城市/现象 -> 温度/体感两卡 -> 2x2 指标
 *       -> 明日预报卡 -> 预警卡(跑马灯)
 *
 * 数据接入: 页面为单例, 由 ui_data 层在 LVGL 任务中调用下列 update_* 接口;
 *           不再需要外部传入 lv_obj_t*。
 * ========================================================================= */

#include "lvgl.h"
#include "weather.h"        /* weather_storage_t / weather_daily_forecast_t / weather_alert_storage_t */

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *ui_screen_weather_create(void);   /* 创建并返回天气页屏幕对象 */

/* 实时天气: 城市 / 现象 / 温度 / 体感 / 湿度 / 风力 / 气压 / 降水 */
void ui_screen_weather_update_weather(const weather_storage_t *wx);

/* 明日预报: 日期 / 高低温 / 现象 / 降水概率 / 日出日落 */
void ui_screen_weather_update_forecast(const weather_daily_forecast_t *fc);

/* 预警卡: 0 条 => 隐藏且不占位 */
void ui_screen_weather_update_alert(const weather_alert_storage_t *al);

#ifdef __cplusplus
}
#endif

#endif /* __UI_SCREEN_WEATHER_H_ */