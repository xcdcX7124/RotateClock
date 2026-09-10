#include"touch.h"
#include"spi.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CMD_READ_X   0xD0
#define CMD_READ_Y   0x90
#define CMD_READ_Z1  0xB0

#define Z_THRESHOLD  100  // 按下阈值

uint16_t Touch_Read_ADC(uint8_t cmd)
{
    uint8_t tx_buf[3] = {cmd, 0x00, 0x00};
    uint8_t rx_buf[3] = {0, 0, 0};

    // 执行 3 字节的双向收发
    SPI_Touch_Transfer(tx_buf, rx_buf, 3);

    // 解析 XPT2046 12-bit 数据
    uint16_t raw_val = ((uint16_t)rx_buf[1] << 8) | rx_buf[2];
    return (raw_val >> 3) & 0x0FFF;
}

static uint16_t Touch_Map(uint16_t val, uint16_t in_min, uint16_t in_max, uint16_t out_max)
{
    if (val < in_min) val = in_min;
    if (val > in_max) val = in_max;
    return (uint32_t)(val - in_min) * out_max / (in_max - in_min);
}

bool Touch_Get_XY(Touch_Data_t *touch_data)
{
    uint16_t z1 = Touch_Read_ADC(CMD_READ_Z1);
    //printf("z1=%d",z1);

    // 未按下时直接退出
    if (z1 < Z_THRESHOLD) {
        touch_data->is_pressed = false;
        return false;
    }

    // 采样 4 次
    uint32_t x_sum = 0, y_sum = 0;
    for (uint8_t i = 0; i < 4; i++) {
        x_sum += Touch_Read_ADC(CMD_READ_X);
        y_sum += Touch_Read_ADC(CMD_READ_Y);
    }

    uint16_t raw_x = x_sum / 4;
    uint16_t raw_y = y_sum / 4;

    if (raw_x < 100 || raw_x > 3950 || raw_y < 100 || raw_y > 3950) {
        touch_data->is_pressed = false;
        return false;
    }

    touch_data->x = Touch_Map(raw_x, TOUCH_X_MIN, TOUCH_X_MAX, TOUCH_WIDTH);
    touch_data->y = Touch_Map(raw_y, TOUCH_Y_MIN, TOUCH_Y_MAX, TOUCH_HEIGHT);
    touch_data->is_pressed = true;

    return true;
}
