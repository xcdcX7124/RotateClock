#ifndef __WEATHER_STORAGE_H_
#define __WEATHER_STORAGE_H_

#include "weather.h"

extern weather_storage_t Weather_Storage;  //定义当日天气数据存储结构体
extern weather_alert_storage_t Weather_Alert_Storage;  //定义天气预警数据存储结构体
extern weather_daily_forecast_t forecast_info;  //定义天气预报数据存储结构体

#endif
