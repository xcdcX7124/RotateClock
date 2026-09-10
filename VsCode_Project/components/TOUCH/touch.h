#ifndef __TOUCH_H_
#define __TOUCH_H_

#include <stdint.h>
#include <stdbool.h>
#include "driver/gpio.h"

// 屏幕与触摸参数定义
#define TOUCH_WIDTH       240
#define TOUCH_HEIGHT      320

// 触摸芯片 ADC 校准校准值 (根据实际情况调整)
#define TOUCH_X_MIN       200
#define TOUCH_X_MAX       3800
#define TOUCH_Y_MIN       200
#define TOUCH_Y_MAX       3800

// 触摸坐标数据结构体
typedef struct {
    uint16_t x;
    uint16_t y;
    bool is_pressed;
} Touch_Data_t;

bool Touch_Get_XY(Touch_Data_t *touch_data);


#endif
