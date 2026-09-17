#ifndef __UI_SCREEN_ENV_H_
#define __UI_SCREEN_ENV_H_

/* =========================================================================
 * 环境页 (第 2 页, 横屏 320x240, 由显示层旋转 270° 保持正立)
 * 布局: 状态栏(共享组件) -> 顶部三卡(室内温度/室内湿度/气压 hPa)
 *       -> 近24小时趋势卡(头部: 标题+室外对比/温差; 中部: 温度/湿度双折线;
 *          底部: 图例+时间刻度)
 *
 * 数据接入: 页面为单例, 由 ui_data 层在 LVGL 任务中调用下面的接口;
 *           不再需要外部传入 lv_obj_t*。
 *   室内数据来自 Temp_Sensor_Data (温度/湿度/气压, 体感由公式推算)
 *   室外对比来自 Weather_Storage (温度/现象), 温差 = 室外 - 室内
 *   曲线来自 ui_data 的趋势快照 (ui_trend_point_t, 由中间层累积投递)
 * ========================================================================= */

#include "lvgl.h"
#include "weather.h"        /* weather_storage_t */
#include "temp_sensor.h"    /* temp_sensor_data_t */

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *ui_screen_env_create(void);   /* 创建并返回环境页屏幕对象 */

/* 刷新全部: 三卡(室内) + 头部(室外对比/温差) + 趋势曲线
 *   env -> 室内传感器数据 (可为 NULL, 表示本次不更新室内)
 *   wx  -> 室外天气数据 (可为 NULL, 表示本次不更新室外对比)
 * 曲线数据由本函数内部通过 ui_data_get_trend() 拉取 (仅 LVGL 任务可调) */
void ui_screen_env_update(const temp_sensor_data_t *env, const weather_storage_t *wx);

#ifdef __cplusplus
}
#endif

#endif /* __UI_SCREEN_ENV_H_ */