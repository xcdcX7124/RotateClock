#ifndef __WEATHER_H_
#define __WEATHER_H_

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

/*                    下面为原组件库外新创建的结构体                            */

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
} weather_storage_t;  //定义天气信息存储结构体



// 单条预警详细信息
typedef struct {
    char *id;           // 预警ID
    char *sender_name;  // 发布机构
    char *headline;     // 标题
    char *description;  // 详情
    char *instruction;  // 防御指南
    char *severity;     // 严重程度
    char *color_code;   // 预警颜色代码
    char *pub_time;     // 发布时间
    struct {
        char *name;     // 预警事件名称（如：暴雨）
        char *code;     // 预警事件代码
    } event_type;
} weather_alert_item_t;

// 预警集合结构体
typedef struct {
    int count;                     // 预警条数
    weather_alert_item_t *items;   // 预警项目数组
    location_info_t *location_info;// 位置信息
} weather_alert_info_t;

// 定义单项预警存储结构体
typedef struct {
    char id[32];          // 预警ID
    char headline[128];   // 预警标题（保留核心概要）
    char event_name[32];  // 预警事件名称（如：暴雨、大风）
    char severity[16];    // 严重程度（minor, severe 等）
    char color_code[16];  // 颜色代码（yellow, red 等）
    char pub_time[32];    // 发布时间
} weather_alert_item_storage_t;

// 预警信息存储结构体（最多支持同时存储 5 条活跃预警）
#define MAX_ALERT_STORAGE_COUNT 5

typedef struct {
    uint8_t count;                                              // 当前存储的预警条数
    weather_alert_item_storage_t items[MAX_ALERT_STORAGE_COUNT];// 预警数据静态数组
    char city[32];                                              // 当前城市名称
    bool is_valid;                                              // 数据有效标识
} weather_alert_storage_t;

// 安全释放宏
#ifndef SAFE_FREE
#define SAFE_FREE(ptr) do { if (ptr) { free(ptr); (ptr) = NULL; } } while(0)
#endif

// 天气预报结构体（只存储第二天/明天的预报数据，完全独立于预警结构体）
typedef struct {
    bool is_valid;
    char fx_date[16];        // 预报日期
    char temp_max[8];        // 最高温度
    char temp_min[8];        // 最低温度
    char text_day[32];       // 白天天气现象
    char text_night[32];     // 夜间天气现象
    char precip[16];         // 降水量 (mm)
    char pop[8];             // 降水概率 (%)
    char sunrise[16];        // 日出时间
    char sunset[16];         // 日落时间
    char moonrise[16];       // 月升时间
    char moonset[16];        // 月落时间
} weather_daily_forecast_t;

/*                    上面为原组件库外新创建的结构体                            */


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


/*                    下面为原组件库外新创建的函数声明                            */

void weather_alert_free(weather_alert_info_t *alert_info);

weather_alert_info_t* weather_get_alert(weather_config_t *config);
void weather_print_alert_info(const weather_alert_info_t *alert_info);

//转存收集到的天气信息到存储结构体中方便调用并节省数据
void weather_InfoStorage(const weather_info_t *InfoSource, weather_storage_t *Storage);
void weather_AlertStorage(const weather_alert_info_t *InfoSource, weather_alert_storage_t *Storage);

weather_alert_info_t* weather_get_alert(weather_config_t *config);
weather_alert_info_t* weather_get_alert_and_forecast(weather_config_t *config, weather_daily_forecast_t *out_forecast);
void weather_print_forecast_info(const weather_daily_forecast_t *forecast);


/*                    上面为原组件库外新创建的函数声明                            */

#ifdef __cplusplus
}
#endif

#endif  /* __WEATHER_H_ */ 