#include "temp_sensor.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"

/* =========================================================================
 * TEMP_SENSOR 组合传感器模块实现 (AHT20 + BMP280)
 *   - AHT20 : 温湿度传感器, I2C 地址 0x38
 *   - BMP280: 气压传感器 , I2C 地址 0x77
 * ========================================================================= */

static const char *TAG = "TEMP_SENSOR";

/* ------------------------- 内部状态 ------------------------- */
static i2c_master_bus_handle_t  s_bus    = NULL;
static i2c_master_dev_handle_t  s_aht20  = NULL;
static i2c_master_dev_handle_t  s_bmp280 = NULL;
static bool s_bus_ready = false;

/* ------------------------- BMP280 校准参数 ------------------------- */
typedef struct {
    uint16_t dig_T1;
    int16_t  dig_T2;
    int16_t  dig_T3;
    uint16_t dig_P1;
    int16_t  dig_P2;
    int16_t  dig_P3;
    int16_t  dig_P4;
    int16_t  dig_P5;
    int16_t  dig_P6;
    int16_t  dig_P7;
    int16_t  dig_P8;
    int16_t  dig_P9;
} bmp280_calib_t;

static bmp280_calib_t s_calib;
static int32_t        s_t_fine;
static bool           s_calib_valid = false;

/* ------------------------- 全局数据存储 ------------------------- */
temp_sensor_data_t Temp_Sensor_Data = {0};

/* ------------------------- BMP280 寄存器读写辅助 ------------------------- */
static esp_err_t bmp280_write_reg(uint8_t reg, uint8_t data)
{
    uint8_t buf[2] = {reg, data};
    return i2c_master_transmit(s_bmp280, buf, sizeof(buf), 1000);
}

static esp_err_t bmp280_read_regs(uint8_t reg, uint8_t *buf, uint8_t len)
{
    return i2c_master_transmit_receive(s_bmp280, &reg, 1, buf, len, 1000);
}

/* =========================================================================
 * 初始化配置
 * ========================================================================= */

/* AHT20 单独初始化: 标准初始化命令 0xBE 0x08 0x00 (使能校准) */
esp_err_t aht20_init(void)
{
    if (!s_aht20) return ESP_ERR_INVALID_STATE;

    vTaskDelay(pdMS_TO_TICKS(100));                    /* 上电稳定延时 */

    uint8_t init_cmd[3] = {0xBE, 0x08, 0x00};
    esp_err_t ret = i2c_master_transmit(s_aht20, init_cmd, sizeof(init_cmd), 1000);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(10));

    /* 读 1 字节状态寄存器确认设备在线 */
    uint8_t status = 0;
    ret = i2c_master_receive(s_aht20, &status, 1, 1000);
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "AHT20 init OK (status=0x%02X)", status);
    return ESP_OK;
}

/* BMP280 单独初始化: 复位 -> 配置工作模式 -> 读取出厂校准参数 */
esp_err_t bmp280_init(void)
{
    if (!s_bmp280) return ESP_ERR_INVALID_STATE;

    esp_err_t ret;
    vTaskDelay(pdMS_TO_TICKS(20));

    /* 1. 软件复位 */
    ret = bmp280_write_reg(0xE0, 0xB6);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(20));

    /* 2. 工作模式: osrs_t=x1, osrs_p=x1, Normal 模式 */
    ret = bmp280_write_reg(0xF4, 0x27);
    if (ret != ESP_OK) return ret;
    /* config: 待机 0.5ms, 关闭滤波器 */
    ret = bmp280_write_reg(0xF5, 0x00);
    if (ret != ESP_OK) return ret;
    vTaskDelay(pdMS_TO_TICKS(20));

    /* 3. 读取出厂校准参数 (0x88 起 24 字节, 每颗芯片不同, 补偿必需) */
    uint8_t buf[24] = {0};
    ret = bmp280_read_regs(0x88, buf, 24);
    if (ret != ESP_OK) return ret;

    s_calib.dig_T1 = (uint16_t)((buf[1] << 8) | buf[0]);
    s_calib.dig_T2 = (int16_t)((buf[3] << 8) | buf[2]);
    s_calib.dig_T3 = (int16_t)((buf[5] << 8) | buf[4]);
    s_calib.dig_P1 = (uint16_t)((buf[7] << 8) | buf[6]);
    s_calib.dig_P2 = (int16_t)((buf[9] << 8) | buf[8]);
    s_calib.dig_P3 = (int16_t)((buf[11] << 8) | buf[10]);
    s_calib.dig_P4 = (int16_t)((buf[13] << 8) | buf[12]);
    s_calib.dig_P5 = (int16_t)((buf[15] << 8) | buf[14]);
    s_calib.dig_P6 = (int16_t)((buf[17] << 8) | buf[16]);
    s_calib.dig_P7 = (int16_t)((buf[19] << 8) | buf[18]);
    s_calib.dig_P8 = (int16_t)((buf[21] << 8) | buf[20]);
    s_calib.dig_P9 = (int16_t)((buf[23] << 8) | buf[22]);

    /* 简单校验: 校准数据不可能为 0 或全 1 */
    if (s_calib.dig_T1 == 0 || s_calib.dig_T1 == 0xFFFF) {
        ESP_LOGE(TAG, "BMP280 calibration data invalid");
        return ESP_ERR_INVALID_RESPONSE;
    }
    s_calib_valid = true;
    ESP_LOGI(TAG, "BMP280 init OK (addr=0x%02X)", BMP280_I2C_ADDR);
    return ESP_OK;
}

/* 全部初始化: I2C 总线 + 两个传感器 (可重复调用) */
esp_err_t temp_sensor_init(void)
{
    /* 1. 初始化 I2C 总线 (只做一次) */
    if (!s_bus_ready) {
        i2c_master_bus_config_t bus_cfg = {
            .i2c_port            = TEMP_SENSOR_I2C_PORT,
            .sda_io_num          = TEMP_SENSOR_I2C_SDA,
            .scl_io_num          = TEMP_SENSOR_I2C_SCL,
            .clk_source          = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt   = 7,
            .flags.enable_internal_pullup = true,  /* 模块无上拉时可开启; 建议外接 4.7kΩ */
        };
        esp_err_t ret = i2c_new_master_bus(&bus_cfg, &s_bus);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2C bus init failed: %s", esp_err_to_name(ret));
            return ret;
        }
        s_bus_ready = true;

        /* 2. 添加 AHT20 / BMP280 设备到总线 */
        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .scl_speed_hz    = TEMP_SENSOR_I2C_FREQ_HZ,
        };

        dev_cfg.device_address = AHT20_I2C_ADDR;
        ret = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_aht20);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "add AHT20 failed: %s", esp_err_to_name(ret));
            return ret;
        }

        dev_cfg.device_address = BMP280_I2C_ADDR;
        ret = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_bmp280);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "add BMP280 failed: %s", esp_err_to_name(ret));
            return ret;
        }
    }

    /* 3. 配置两个传感器 (各自独立, 错误分开上报) */
    esp_err_t ret_a = aht20_init();
    esp_err_t ret_b = bmp280_init();
    if (ret_a != ESP_OK) ESP_LOGE(TAG, "AHT20 init failed: %s", esp_err_to_name(ret_a));
    if (ret_b != ESP_OK) ESP_LOGE(TAG, "BMP280 init failed: %s", esp_err_to_name(ret_b));
    if (ret_a != ESP_OK) return ret_a;
    if (ret_b != ESP_OK) return ret_b;
    return ESP_OK;
}

/* =========================================================================
 * 数据获取
 * ========================================================================= */

/* AHT20 数据获取: 触发测量 -> 轮询忙位 -> 解析湿度/温度 */
esp_err_t aht20_read(float *humidity, float *temperature)
{
    if (!humidity || !temperature) return ESP_ERR_INVALID_ARG;
    if (!s_aht20)                  return ESP_ERR_INVALID_STATE;

    uint8_t trigger[3] = {0xAC, 0x33, 0x00};   /* 触发一次测量 */
    esp_err_t ret = i2c_master_transmit(s_aht20, trigger, sizeof(trigger), 1000);
    if (ret != ESP_OK) return ret;

    /* 轮询忙位(bit7): 每 10ms 查一次, 最多约 120ms, 替代固定延时 80ms */
    uint8_t buf[6] = {0};
    bool done = false;
    for (uint8_t i = 0; i < 12; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
        ret = i2c_master_receive(s_aht20, buf, sizeof(buf), 1000);
        if (ret != ESP_OK) return ret;
        if ((buf[0] & 0x80) == 0) { done = true; break; }   /* bit7=0 表示测量完成 */
    }
    if (!done) {
        ESP_LOGW(TAG, "AHT20 measure timeout");
        return ESP_ERR_TIMEOUT;
    }

    /* 解析 6 字节: 状态1字节 + 湿度20bit + 温度20bit (芯片规格固定) */
    uint32_t raw_h = ((uint32_t)buf[1] << 12) | ((uint32_t)buf[2] << 4) | ((uint32_t)buf[3] >> 4);
    uint32_t raw_t = (((uint32_t)buf[3] & 0x0F) << 16) | ((uint32_t)buf[4] << 8) | (uint32_t)buf[5];

    *humidity    = (float)raw_h / 1048576.0f * 100.0f;          /* %RH */
    *temperature = (float)raw_t / 1048576.0f * 200.0f - 50.0f;  /* 摄氏度 */
    return ESP_OK;
}

/* BMP280 数据获取: 读 0xF7 起 6 字节 -> Bosch 补偿 -> 温度/气压 */
esp_err_t bmp280_read(float *temperature, float *pressure_hpa)
{
    if (!temperature || !pressure_hpa) return ESP_ERR_INVALID_ARG;
    if (!s_bmp280 || !s_calib_valid)   return ESP_ERR_INVALID_STATE;

    /* 从 0xF7 连续读 6 字节: adc_P(20bit) + adc_T(20bit) */
    uint8_t buf[6] = {0};
    esp_err_t ret = bmp280_read_regs(0xF7, buf, 6);
    if (ret != ESP_OK) return ret;

    int32_t adc_P = ((int32_t)buf[0] << 12) | ((int32_t)buf[1] << 4) | ((int32_t)buf[2] >> 4);
    int32_t adc_T = ((int32_t)buf[3] << 12) | ((int32_t)buf[4] << 4) | ((int32_t)buf[5] >> 4);
    if (adc_P == 0 || adc_T == 0) return ESP_ERR_INVALID_RESPONSE;

    /* ---- Bosch 温度补偿: 得到 t_fine ---- */
    int32_t var1 = ((((adc_T >> 3) - ((int32_t)s_calib.dig_T1 << 1))) * ((int32_t)s_calib.dig_T2)) >> 11;
    int32_t var2 = (((((adc_T >> 4) - ((int32_t)s_calib.dig_T1)) *
                      ((adc_T >> 4) - ((int32_t)s_calib.dig_T1))) >> 12) *
                    ((int32_t)s_calib.dig_T3)) >> 14;
    s_t_fine = var1 + var2;

    *temperature = (float)((s_t_fine * 5 + 128) >> 8) / 100.0f;   /* 0.01℃ 单位 -> ℃ */

    /* ---- Bosch 气压补偿: 结果为 Pa, 再转 hPa ---- */
    int64_t p_var1 = ((int64_t)s_t_fine) - 128000;
    int64_t p_var2 = p_var1 * p_var1 * (int64_t)s_calib.dig_P6;
    p_var2 = p_var2 + ((p_var1 * (int64_t)s_calib.dig_P5) << 17);
    p_var2 = p_var2 + (((int64_t)s_calib.dig_P4) << 35);
    p_var1 = ((p_var1 * p_var1 * (int64_t)s_calib.dig_P3) >> 8) +
             ((p_var1 * (int64_t)s_calib.dig_P2) << 12);
    p_var1 = (((((int64_t)1) << 47) + p_var1)) * ((int64_t)s_calib.dig_P1) >> 33;
    if (p_var1 == 0) return ESP_ERR_INVALID_RESPONSE;

    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - p_var2) * 3125) / p_var1;
    p_var1 = (((int64_t)s_calib.dig_P9) * (p >> 13) * (p >> 13)) >> 25;
    p_var2 = (((int64_t)s_calib.dig_P8) * p) >> 19;
    p = ((p + p_var1 + p_var2) >> 8) + (((int64_t)s_calib.dig_P7) << 4);

    *pressure_hpa = (float)p / 256.0f / 100.0f;   /* Pa -> hPa */
    return ESP_OK;
}

/* 组合读取: 一次调用读两个传感器, 结果写入 out 结构体 */
esp_err_t temp_sensor_read(temp_sensor_data_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;

    float hum = 0.0f, temp_aht = 0.0f;   /* AHT20: 湿度/温度 */
    float temp_bmp = 0.0f, press = 0.0f; /* BMP280: 温度/气压 */

    esp_err_t ret_a = aht20_read(&hum, &temp_aht);
    esp_err_t ret_b = bmp280_read(&temp_bmp, &press);

    /* 温度以 AHT20 为准 (与 STM32 验证工程一致) */
    out->temperature = temp_aht;
    out->humidity    = hum;
    out->pressure    = press;
    out->is_valid    = (ret_a == ESP_OK) && (ret_b == ESP_OK);

    if (ret_a != ESP_OK) ESP_LOGW(TAG, "AHT20 read failed: %s", esp_err_to_name(ret_a));
    if (ret_b != ESP_OK) ESP_LOGW(TAG, "BMP280 read failed: %s", esp_err_to_name(ret_b));

    if (out->is_valid) {
        out->update_us = esp_timer_get_time();
    }
    return out->is_valid ? ESP_OK : (ret_a != ESP_OK ? ret_a : ret_b);
}

/* =========================================================================
 * 数据获取 + 数据存储
 * ========================================================================= */

/* 读取一次并存入全局 Temp_Sensor_Data */
esp_err_t temp_sensor_store(void)
{
    return temp_sensor_read(&Temp_Sensor_Data);
}

/* 返回全局数据存储指针 (恒非空) */
const temp_sensor_data_t *temp_sensor_get_data(void)
{
    return &Temp_Sensor_Data;
}
