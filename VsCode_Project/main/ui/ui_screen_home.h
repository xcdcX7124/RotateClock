#ifndef __UI_SCREEN_HOME_H_
#define __UI_SCREEN_HOME_H_

/* =========================================================================
 * 主界面 (第 0 页, 横屏 320x240)
 * 布局: 状态栏(城市+同步) -> 顶部预警胶囊(可选) ->
 *       左侧三框(时间/日期+倒数/天气) + 右侧三窄卡(室内温度/湿度气压/明日)
 *
 * 数据接入: 页面为单例, 由 ui_data 层在 LVGL 任务中调用下列 update_*
 *           接口推送数据; 不再需要外部传入 lv_obj_t*。
 * ========================================================================= */

#include <time.h>
#include "lvgl.h"
#include "weather.h"        /* weather_storage_t / weather_daily_forecast_t / weather_alert_storage_t */
#include "temp_sensor.h"    /* temp_sensor_data_t */

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *ui_screen_home_create(void);   /* 创建并返回主界面屏幕对象 */

/* 时间 / 日期 / 周末红 / 节假日倒数 */
void ui_screen_home_update_time(const struct tm *t);

/* 天气框 (温度 / 现象 / 体感 / 风) */
void ui_screen_home_update_weather(const weather_storage_t *wx);

/* 右卡1/2: 室内温度 + 湿度·气压 */
void ui_screen_home_update_env(const temp_sensor_data_t *env);

/* 右卡3: 明日 (高低温 + 现象 + 降水概率) */
void ui_screen_home_update_forecast(const weather_daily_forecast_t *fc);

/* 顶部预警胶囊: 0 条 => 隐藏且不占位 */
void ui_screen_home_update_alert(const weather_alert_storage_t *al);

#ifdef __cplusplus
}
#endif

#endif /* __UI_SCREEN_HOME_H_ */