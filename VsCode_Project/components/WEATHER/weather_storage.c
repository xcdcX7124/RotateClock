#include "weather_storage.h"
#include "weather.h"

weather_storage_t Weather_Storage = {0};  //定义当日天气数据存储结构体
weather_alert_storage_t Weather_Alert_Storage = {0};  //定义天气预警数据存储结构体
weather_daily_forecast_t forecast_info ={0};  //定义天气预报数据存储结构体