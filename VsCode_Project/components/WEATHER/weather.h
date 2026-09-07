#ifndef __WEATHER_H_
#define __WEATHER_H

/* 

参考GitHub库ESP32 Weather Component https://github.com/NingZiXi/weather

2026.9.7 删减了和风天气以外的代码，同时新增了一个函数用于转存天气数据到一个静态存储结构体中方便内存管理和数据调用
         后期适配好其他功能后考虑删减掉串口输出天气信息的函数，进一步精简代码 ——xcdc 

*/

#include "esp_http_client.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WEATHER_HEFENG  // 和风天气
} weather_type_t;

// 位置信息字段
typedef struct {
    char *ip_address;      // IP地址
    char *province;        // 省份
    char *city;            // 城市
    char *isp;             // 运营商
} location_info_t;

// 天气信息结构体
typedef struct {
    char* weather;          // 天气现象
    float temperature;      // 温度
    float feels_like;       // 体感温度
    float humidity;         // 湿度
    char* wind_dir;         // 风向
    char* wind_scale;       // 风力等级
    float wind_speed;       // 风速(km/h)
    float precip;           // 降水量(mm)
    float pressure;         // 气压(hPa)
    float visibility;       // 能见度(km)
    float cloud;            // 云量(%)
    float dew_point;       // 露点温度
    char* update_time;     // 更新时间
    location_info_t* location_info; // 位置信息
} weather_info_t;

typedef struct {
    char *api_key;
    char *api_host;     // 使用和风天气时需要
    char *city;         // 可选，如果为NULL则自动获取位置
    weather_type_t type;
} weather_config_t;

typedef struct {
    float temp;          // 摄氏度 (float 精度完全覆盖天气需求)
    float feels_like;    // 体感温度
    float humidity;      // 湿度 (%)
    float wind_speed;    // 风速 (km/h)
    float pressure;      // 气压 (hPa)
    float precip;        // 降水量 (mm)
    char  text[32];      // 天气现象描述 (如 "多云")，定长数组避免堆分配
    char  city[32];      // 城市名称
    bool  is_valid;      // 数据有效性标志
} weather_storage_t;  //定义存储结构体

/**
 * @brief 获取天气信息
 * 
 * @param config    配置信息
 * @return weather_info_t*
 */
weather_info_t* weather_get(weather_config_t *config);

/**
 * @brief 获取城市信息
 * 
 * @param ip     IP地址如果为NULL则自动获取
 * @return location_info_t* 
 */
location_info_t* get_city_by_ip(const char *ip);

/**
 * @brief 打印天气信息
 * 
 * @param info  天气信息 weather_info_t*
 */
void weather_print_info(const weather_info_t *info);

/**
 * @brief 释放位置信息内存
 * 
 * @param location_info  位置信息 location_info_t*
 */
void location_info_free(location_info_t *location_info);

/**
 * @brief 释放天气信息内存
 * 
 * @param info  天气信息 weather_info_t*
 */
void weather_info_free(weather_info_t *info);

//转存收集到的天气信息到存储结构体中方便调用并节省数据
void weather_InfoStorage(const weather_info_t *InfoSource, weather_storage_t *Storage);

#ifdef __cplusplus
}
#endif

#endif  // __WEATHER_H__