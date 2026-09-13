#ifndef __TEMP_SENSOR_H_
#define __TEMP_SENSOR_H_

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * TEMP_SENSOR 组合传感器模块 (AHT20 温湿度 + BMP280 气压)
 * -------------------------------------------------------------------------
 * 本模块包含: 初始化配置 / 数据获取 / 数据存储 三部分,
 * 其他文件 include "temp_sensor.h" 后即可直接调用下方的函数与数据结构.
 *
 * 硬件接线 (默认, 按实际修改宏即可):
 *   AHT20  : VCC-3V3  GND  SDA-IO8  SCL-IO9   (I2C 地址 0x38)
 *   BMP280 : VCC-3V3  GND  SDA-IO8  SCL-IO9   (I2C 地址 0x77, SDO 接 3V3)
 *            SDO 接地则地址为 0x76, 修改 BMP280_I2C_ADDR 即可
 * ========================================================================= */

/* ------------------------- 硬件配置宏 ------------------------- */
#define TEMP_SENSOR_I2C_PORT    I2C_NUM_0          /* I2C 外设编号 */
#define TEMP_SENSOR_I2C_SCL     GPIO_NUM_9         /* 时钟线引脚 */
#define TEMP_SENSOR_I2C_SDA     GPIO_NUM_8         /* 数据线引脚 */
#define TEMP_SENSOR_I2C_FREQ_HZ 100000             /* 通信速率 100kHz */

#define AHT20_I2C_ADDR          0x38               /* AHT20 7位地址 */
#define BMP280_I2C_ADDR         0x77               /* BMP280 7位地址 (SDO=1) */

/* ------------------------- 数据存储结构体 ------------------------- */
typedef struct {
    float   temperature;   /* 温度 (摄氏度) */
    float   humidity;      /* 湿度 (%RH) */
    float   pressure;      /* 气压 (hPa) */
    bool    is_valid;      /* 最近一次读取是否成功 */
    int64_t update_us;     /* 最近成功更新时间 (微秒, esp_timer_get_time()) */
} temp_sensor_data_t;

/* 全局数据存储, 可直接读取 (与 Weather_Storage 用法一致) */
extern temp_sensor_data_t Temp_Sensor_Data;

/* ------------------------- 初始化配置 ------------------------- */
esp_err_t temp_sensor_init(void);  /* I2C总线 + AHT20 + BMP280 全部初始化, 可重复调用 */
esp_err_t aht20_init(void);        /* 单独初始化 AHT20 (需先调用 temp_sensor_init) */
esp_err_t bmp280_init(void);       /* 单独初始化 BMP280 (需先调用 temp_sensor_init) */

/* ------------------------- 数据获取 ------------------------- */
esp_err_t aht20_read(float *humidity, float *temperature);      /* AHT20: 湿度 / 温度 */
esp_err_t bmp280_read(float *temperature, float *pressure_hpa); /* BMP280: 温度 / 气压 */
esp_err_t temp_sensor_read(temp_sensor_data_t *out);            /* 一次读取两个传感器 */

/* ------------------------- 数据获取 + 数据存储 ------------------------- */
esp_err_t temp_sensor_store(void);   /* 读取一次并存入全局 Temp_Sensor_Data */

/* ------------------------- 数据存储 (读取) ------------------------- */
const temp_sensor_data_t *temp_sensor_get_data(void);  /* 返回全局数据指针, 恒非空 */

#ifdef __cplusplus
}
#endif

#endif /* __TEMP_SENSOR_H_ */