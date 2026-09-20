#include "Brightness_Sensor.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"     /* 仅使用 vTaskDelay 做时序等待, 本模块不创建任务 */
#include "esp_timer.h"
#include "esp_log.h"

/* =========================================================================
 * BRIGHTNESS_SENSOR 实现 (BH1750FVI 数字光照强度传感器) —— 裸机函数式
 *   - 与 AHT20/BMP280 共用 temp_sensor_init() 建立的 I2C 总线 (SCL/SDA 并联)
 *   - On() : 上电(0x01) -> 连续H分辨率模式(0x10), 之后器件自行周期测量
 *   - Store()/Read() : 阻塞式读 2 字节, 由调用方决定何时调用
 *   - Off() : 掉电(0x00)
 *   - 内部不创建任务, 不参与调度, 全部为普通阻塞函数
 * ========================================================================= */

static const char *TAG = "BRIGHTNESS_SENSOR";

/* ------------------------- 内部状态 ------------------------- */
static i2c_master_bus_handle_t s_bus      = NULL;   /* 复用的 I2C 总线 (temp_sensor 已建好) */
static i2c_master_dev_handle_t s_dev      = NULL;   /* BH1750 设备句柄 */
static uint8_t                 s_dev_addr = 0;      /* 探测到的 7 位地址 */
static bool                    s_on       = false;  /* 传感器开关状态 */

/* ------------------------- 全局数据存储 ------------------------- */
brightness_sensor_data_t Brightness_Sensor_Data = {0};

/* ------------------------- 内部辅助 ------------------------- */

/* 写一个命令字节 (BH1750 的所有命令都是单字节写) */
static esp_err_t bh1750_write_cmd(uint8_t cmd)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    return i2c_master_transmit(s_dev, &cmd, 1, BRIGHTNESS_SENSOR_XFER_TIMEOUT_MS);
}

/* 读一次原始值: 连续模式下直接读 2 字节(MSB 在前), 不需要寄存器地址 */
static esp_err_t bh1750_read_raw(uint16_t *raw)
{
    if (!raw)   return ESP_ERR_INVALID_ARG;
    if (!s_dev) return ESP_ERR_INVALID_STATE;

    uint8_t buf[2] = {0};
    esp_err_t ret = i2c_master_receive(s_dev, buf, sizeof(buf), BRIGHTNESS_SENSOR_XFER_TIMEOUT_MS);
    if (ret != ESP_OK) return ret;

    *raw = ((uint16_t)buf[0] << 8) | (uint16_t)buf[1];
    return ESP_OK;
}

/* =========================================================================
 * 初始化配置
 * ========================================================================= */

/* 复用温湿度传感器的 I2C 总线, 自动探测 BH1750 地址并注册设备 (可重复调用) */
esp_err_t Brightness_Sensor_Init(void)
{
    if (s_dev) return ESP_OK;   /* 已初始化 */

    /* 1. 取 temp_sensor_init() 建好的总线句柄 (SCL/SDA 与温湿度传感器并联) */
    esp_err_t ret = i2c_master_get_bus_handle(BRIGHTNESS_SENSOR_I2C_PORT, &s_bus);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "get I2C bus failed: %s (请先调用 temp_sensor_init())", esp_err_to_name(ret));
        s_bus = NULL;
        return ret;
    }

    /* 2. 自动探测地址: ADDR 接 GND = 0x23, 接 VCC = 0x5C (不写死, 避免猜错) */
    uint8_t addr = 0;
    if (i2c_master_probe(s_bus, BRIGHTNESS_SENSOR_ADDR_LOW,
                         BRIGHTNESS_SENSOR_XFER_TIMEOUT_MS) == ESP_OK) {
        addr = BRIGHTNESS_SENSOR_ADDR_LOW;
    } else if (i2c_master_probe(s_bus, BRIGHTNESS_SENSOR_ADDR_HIGH,
                                BRIGHTNESS_SENSOR_XFER_TIMEOUT_MS) == ESP_OK) {
        addr = BRIGHTNESS_SENSOR_ADDR_HIGH;
    } else {
        ESP_LOGE(TAG, "BH1750 not found on I2C bus (已探测 0x%02X / 0x%02X)",
                 BRIGHTNESS_SENSOR_ADDR_LOW, BRIGHTNESS_SENSOR_ADDR_HIGH);
        return ESP_ERR_NOT_FOUND;
    }

    /* 3. 把 BH1750 挂到同一路总线 */
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = addr,
        .scl_speed_hz    = BRIGHTNESS_SENSOR_I2C_FREQ_HZ,
        .scl_wait_us     = 0,
    };
    ret = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "add BH1750 failed: %s", esp_err_to_name(ret));
        s_dev = NULL;
        return ret;
    }

    s_dev_addr = addr;
    ESP_LOGI(TAG, "BH1750 init OK (addr=0x%02X)", addr);
    return ESP_OK;
}

uint8_t Brightness_Sensor_GetAddr(void)
{
    return s_dev_addr;
}

/* =========================================================================
 * 开关控制 (裸机函数, 不创建任务)
 * ========================================================================= */

/* 开启: 上电 -> 连续 H 分辨率模式 (重复调用无副作用) */
esp_err_t Brightness_Sensor_On(void)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    if (s_on)   return ESP_OK;

    /* 1. 上电 */
    esp_err_t ret = bh1750_write_cmd(BH1750_CMD_POWER_ON);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "power on failed: %s", esp_err_to_name(ret));
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(BRIGHTNESS_SENSOR_POWER_ON_MS));

    /* 2. 连续 H 分辨率模式: 器件自行周期测量(120ms典型/180ms最大), 之后直接读即可 */
    ret = bh1750_write_cmd(BH1750_CMD_CONT_H_RES);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "set continuous H-res mode failed: %s", esp_err_to_name(ret));
        bh1750_write_cmd(BH1750_CMD_POWER_DOWN);
        return ret;
    }

    /* 3. 等首帧测量完成, 保证调用方第一次 Read()/Store() 就能拿到有效值 */
    vTaskDelay(pdMS_TO_TICKS(BRIGHTNESS_SENSOR_STARTUP_MS));

    s_on = true;
    ESP_LOGI(TAG, "BH1750 ON");
    return ESP_OK;
}

/* 关闭: 器件掉电 (重复调用无副作用) */
esp_err_t Brightness_Sensor_Off(void)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    if (!s_on)  return ESP_OK;

    s_on = false;

    esp_err_t ret = bh1750_write_cmd(BH1750_CMD_POWER_DOWN);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "power down failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "BH1750 OFF");
    return ESP_OK;
}

bool Brightness_Sensor_IsOn(void)
{
    return s_on;
}

/* =========================================================================
 * 数据获取 (阻塞式单次读取, 由调用方决定调用时机)
 * ========================================================================= */

/* 读一次光照值 (需先 Brightness_Sensor_On) */
esp_err_t Brightness_Sensor_Read(float *lux)
{
    if (!lux)   return ESP_ERR_INVALID_ARG;
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    if (!s_on)  return ESP_ERR_INVALID_STATE;

    uint16_t raw = 0;
    esp_err_t ret = bh1750_read_raw(&raw);
    if (ret != ESP_OK) return ret;

    *lux = (float)raw / BH1750_COUNTS_PER_LUX;
    return ESP_OK;
}

/* =========================================================================
 * 数据获取 + 数据存储
 * ========================================================================= */

/* 读一次并存入全局 Brightness_Sensor_Data */
esp_err_t Brightness_Sensor_Store(void)
{
    if (!s_dev) return ESP_ERR_INVALID_STATE;
    if (!s_on)  return ESP_ERR_INVALID_STATE;   /* 未开启时不读取, 避免把掉电后的陈旧值当成有效数据 */

    uint16_t raw = 0;
    esp_err_t ret = bh1750_read_raw(&raw);
    if (ret == ESP_OK) {
        Brightness_Sensor_Data.raw       = raw;
        Brightness_Sensor_Data.lux       = (float)raw / BH1750_COUNTS_PER_LUX;
        Brightness_Sensor_Data.is_valid  = true;
        Brightness_Sensor_Data.update_us = esp_timer_get_time();
    } else {
        Brightness_Sensor_Data.is_valid  = false;
    }
    return ret;
}

/* 返回全局数据存储指针 (恒非空) */
const brightness_sensor_data_t *Brightness_Sensor_GetData(void)
{
    return &Brightness_Sensor_Data;
}
