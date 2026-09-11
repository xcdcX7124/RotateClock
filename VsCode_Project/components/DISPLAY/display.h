#ifndef __DISPLAY_H_
#define __DISPLAY_H_

#include <stdint.h>

#define DISPLAY_RST(x) x ? gpio_set_level(GPIO_NUM_21,1) : gpio_set_level(GPIO_NUM_21,0)  //三目运算符，冒号内数值为1执行冒号前语句否则执行冒号后语句
#define DISPLAY_DC(x) x ? gpio_set_level(GPIO_NUM_47,1) : gpio_set_level(GPIO_NUM_47,0)  
#define DISPLAY_CS(x) x ? gpio_set_level(GPIO_NUM_48,1) : gpio_set_level(GPIO_NUM_48,0)
#define DISPLAY_LED(x) x ? gpio_set_level(GPIO_NUM_40,1) : gpio_set_level(GPIO_NUM_40,0)  //背光控制

void Address_set(int16_t x1,int16_t y1,int16_t x2,int16_t y2);
void Display_write_pixels(const uint8_t *data, uint32_t byte_len);
void Display_Init(void);

#endif
