#ifndef __BRIGHTNESS_SENSOR_H_
#define __BRIGHTNESS_SENSOR_H_

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "temp_sensor.h"   /* 复用 TEMP_SENSOR_I2C_PORT: BH1750 与温湿度传感器在同一路 I2C 总线上 */

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * BRIGHTNESS_SENSOR 光照强度传感器模块 (BH1750FVI)   —— 裸机函数式, 内部不创建任务
 * -------------------------------------------------------------------------
 * 模块只提供普通阻塞函数, 不创建/管理任何 FreeRTOS 任务:
 *   - On()/Off() 只负责把器件切到(或退出)连续测量模式;
 *   - Store()/Read() 是阻塞式单次读取, 何时读、多久读一次由调用方的任务决定.
 *
 * 硬件接线:
 *   BH1750 : VCC-3V3  GND  SDA-IO8  SCL-IO9
 *            SCL/SDA 与 AHT20/BMP280 并接在同一路 I2C 总线上 (I2C_NUM_0),
 *            因此本模块不另建总线, 而是复用 temp_sensor_init() 建好的总线.
 *
 *   地址: 7 位地址由 ADDR 引脚决定, ADDR 接 GND = 0x23, 接 VCC = 0x5C
 *         (注: 0x46 是 0x23 的 8 位写地址, ESP-IDF 的 i2c_master 需要 7 位地址).
 *         上电时自动探测这两个地址(不写死), 探测结果可用 GetAddr() 查询.
 *
 * 典型用法 (调用方自己建任务控制采集节奏):
 *   temp_sensor_init();              // 1. 先建 I2C 总线(AHT20/BMP280)
 *   Brightness_Sensor_Init();        // 2. 把 BH1750 注册到同一路总线
 *   Brightness_Sensor_On();          // 3. 开启: 上电 + 连续H分辨率模式
 *
 *   // 4. 在你自己创建的任务里循环读取并存储:
 *   while (1) {
 *       Brightness_Sensor_Store();   // 读一次 + 存入 Brightness_Sensor_Data
 *       vTaskDelay(pdMS_TO_TICKS(200));
 *   }
 *
 *   Brightness_Sensor_Off();         // 5. 关闭: 器件掉电
 * ========================================================================= */

/* ------------------------- 硬件配置宏 ------------------------- */
#define BRIGHTNESS_SENSOR_I2C_PORT        TEMP_SENSOR_I2C_PORT /* 与温湿度传感器共用同一路 I2C */
#define BRIGHTNESS_SENSOR_I2C_FREQ_HZ     100000               /* 通信速率 100kHz */
#define BRIGHTNESS_SENSOR_ADDR_LOW        0x23                 /* ADDR 接 GND 时的 7 位地址 */
#define BRIGHTNESS_SENSOR_ADDR_HIGH       0x5C                 /* ADDR 接 VCC 时的 7 位地址 */
#define BRIGHTNESS_SENSOR_XFER_TIMEOUT_MS 1000                 /* 单次 I2C 传输超时 (ms) */

/* ------------------------- 时序参数 (可按实际微调) ------------------------- */
/* 上电后到下发测量模式命令之间的稳定等待 */
#define BRIGHTNESS_SENSOR_POWER_ON_MS     10
/* 进入连续H分辨率模式后, 首帧有效数据所需的等待: 手册测量时间典型 120ms / 最大 180ms */
#define BRIGHTNESS_SENSOR_STARTUP_MS      180

/* ------------------------- BH1750 命令 (均为单字节写) ------------------------- */
#define BH1750_CMD_POWER_DOWN             0x00  /* 掉电: 关闭传感器 */
#define BH1750_CMD_POWER_ON               0x01  /* 上电: 开启传感器 */
#define BH1750_CMD_CONT_H_RES             0x10  /* 连续 H 分辨率模式 (1lx, 测量时间 120ms典型/180ms最大) */

/* BH1750 连续 H 分辨率模式的换算系数: 1.2 count/lx, 故 lux = 原始值 / 1.2 */
#define BH1750_COUNTS_PER_LUX             1.2f

/* ------------------------- 数据存储结构体 ------------------------- */
typedef struct {
    float    lux;        /* 光照强度 (lx) = raw / 1.2 */
    uint16_t raw;        /* 最近一次原始读数 (0~65535), 便于调试 */
    bool     is_valid;   /* 最近一次读取是否成功 */
    int64_t  update_us;  /* 最近成功更新时间 (微秒, esp_timer_get_time()) */
} brightness_sensor_data_t;

/* 全局数据存储, 可直接读取 (与 Temp_Sensor_Data 用法一致) */
extern brightness_sensor_data_t Brightness_Sensor_Data;

/* ------------------------- 初始化配置 ------------------------- */
esp_err_t Brightness_Sensor_Init(void);    /* 复用 I2C 总线 + 自动探测地址 + 注册 BH1750 (可重复调用) */
uint8_t   Brightness_Sensor_GetAddr(void); /* 返回探测到的 7 位地址, 0 表示尚未探测到 */

/* ------------------------- 开关控制 ------------------------- */
esp_err_t Brightness_Sensor_On(void);      /* 开: 上电 -> 连续H分辨率模式 (含必要的稳定等待) */
esp_err_t Brightness_Sensor_Off(void);     /* 关: 器件掉电 */
bool      Brightness_Sensor_IsOn(void);    /* 当前是否处于开启状态 */

/* ------------------------- 数据获取 ------------------------- */
esp_err_t Brightness_Sensor_Read(float *lux);   /* 阻塞读一次光照值(不存储), 需先开启 */

/* ------------------------- 数据获取 + 数据存储 ------------------------- */
esp_err_t Brightness_Sensor_Store(void);        /* 阻塞读一次并存入全局 Brightness_Sensor_Data */

/* ------------------------- 数据存储 (读取) ------------------------- */
const brightness_sensor_data_t *Brightness_Sensor_GetData(void);  /* 返回全局数据指针, 恒非空 */

#ifdef __cplusplus
}
#endif

#endif /* __BRIGHTNESS_SENSOR_H_ */
