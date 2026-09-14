#ifndef __DISPLAY_H_
#define __DISPLAY_H_

#include <stdint.h>

/* 屏幕旋转 (配合 MADCTL 0x36, 对齐 ILI9341 标准旋转值)。
 * 上机校准: 若上下颠倒 -> 90 与 270 互换; 若镜像 -> 说明又混入了不该有的 MX/MY 位 */
typedef enum {
    DISPLAY_ROT_0   = 0,   /* 竖屏 0°   : MADCTL 0x48 (MX|BGR) 出厂默认竖屏 */
    DISPLAY_ROT_90  = 1,   /* 横屏 90°  : 0x28 (MV|BGR)                  */
    DISPLAY_ROT_180 = 2,   /* 竖屏 180° : 0x88 (MY|BGR)                  */
    DISPLAY_ROT_270 = 3    /* 横屏 270° : 0xE8 (MX|MY|MV|BGR)            */
} display_rotation_t;

#define DISPLAY_RST(x) x ? gpio_set_level(GPIO_NUM_21,1) : gpio_set_level(GPIO_NUM_21,0)  //三目运算符，冒号内数值为1执行冒号前语句否则执行冒号后语句
#define DISPLAY_DC(x) x ? gpio_set_level(GPIO_NUM_47,1) : gpio_set_level(GPIO_NUM_47,0)  
#define DISPLAY_CS(x) x ? gpio_set_level(GPIO_NUM_48,1) : gpio_set_level(GPIO_NUM_48,0)
#define DISPLAY_LED(x) x ? gpio_set_level(GPIO_NUM_40,1) : gpio_set_level(GPIO_NUM_40,0)  //背光控制

void Address_set(int16_t x1,int16_t y1,int16_t x2,int16_t y2);
void Display_write_pixels(const uint8_t *data, uint32_t byte_len);
void Display_Init(void);
void DISPLAY_Set_Rotation(display_rotation_t rot);   /* 切换显示方向 */

#endif


