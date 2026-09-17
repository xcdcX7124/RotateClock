/**
 * @file lv_port_disp_templ.c
 *
 */

/*Copy this file as "lv_port_disp.c" and set this value to "1" to enable content*/
#if 1

/*********************
 *      INCLUDES
 *********************/
#include "lv_port_disp.h"
#include "display.h"
#include <stdbool.h>
#include "spi.h"
#include "esp_attr.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/*********************
 *      DEFINES
 *********************/
#ifndef MY_DISP_HOR_RES
    #warning Please define or replace the macro MY_DISP_HOR_RES with the actual screen width, default value 320 is used for now.
    #define MY_DISP_HOR_RES    240   /* 物理分辨率: 原生竖屏列(宽) */
#endif

#ifndef MY_DISP_VER_RES
    #warning Please define or replace the macro MY_DISP_HOR_RES with the actual screen height, default value 240 is used for now.
    #define MY_DISP_VER_RES    320   /* 物理分辨率: 原生竖屏行(高) */
#endif

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void disp_init(void);
static void disp_wait_cb(lv_disp_drv_t * drv);

static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p);
//static void gpu_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
//        const lv_area_t * fill_area, lv_color_t color);

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void lv_port_disp_init(void)
{
    /*-------------------------
     * Initialize your display
     * -----------------------*/
    Display_Init();
    /* 屏幕安装在立方体侧面, 默认姿态为横屏 (逻辑 320x240)。
     * 上机校准: 若上下颠倒 -> 改成 DISPLAY_ROT_270 */
    DISPLAY_Set_Rotation(DISPLAY_ROT_0);   /* MADCTL 固定为面板原生姿态, 旋转交给 LVGL sw_rotate */

    /*-----------------------------
     * Create a buffer for drawing
     *----------------------------*/

    /**
     * LVGL requires a buffer where it internally draws the widgets.
     * Later this buffer will passed to your display driver's `flush_cb` to copy its content to your display.
     * The buffer has to be greater than 1 display row
     *
     * There are 3 buffering configurations:
     * 1. Create ONE buffer:
     *      LVGL will draw the display's content here and writes it to your display
     *
     * 2. Create TWO buffer:
     *      LVGL will draw the display's content to a buffer and writes it your display.
     *      You should use DMA to write the buffer's content to the display.
     *      It will enable LVGL to draw the next part of the screen to the other buffer while
     *      the data is being sent form the first buffer. It makes rendering and flushing parallel.
     *
     * 3. Double buffering
     *      Set 2 screens sized buffers and set disp_drv.full_refresh = 1.
     *      This way LVGL will always provide the whole rendered screen in `flush_cb`
     *      and you only need to change the frame buffer's address.
     */

    /* 双缓冲 + DMA: LVGL 用 buf_1 渲染时, buf_2 的内容正由 DMA 发送,
     * 两者并行 —— 这是提升帧率的关键 (见 lv_refr.c 的 partial double buffered 逻辑)。
     * 缓冲分配在静态区, 满足 DMA 可访问要求。 */
    static lv_disp_draw_buf_t draw_buf_dsc_1;
    static lv_color_t buf_1[MY_DISP_HOR_RES * 40];                          /*A buffer for 10 rows*/
    static lv_color_t buf_2[MY_DISP_HOR_RES * 40];                          /*An other buffer for 10 rows*/
    lv_disp_draw_buf_init(&draw_buf_dsc_1, buf_1, buf_2, MY_DISP_HOR_RES * 40);   /*Initialize the display buffer*/

    // /* Example for 2) */
    // static lv_disp_draw_buf_t draw_buf_dsc_2;
    // static lv_color_t buf_2_1[MY_DISP_HOR_RES * 10];                        /*A buffer for 10 rows*/
    // static lv_color_t buf_2_2[MY_DISP_HOR_RES * 10];                        /*An other buffer for 10 rows*/
    // lv_disp_draw_buf_init(&draw_buf_dsc_2, buf_2_1, buf_2_2, MY_DISP_HOR_RES * 10);   /*Initialize the display buffer*/

    // /* Example for 3) also set disp_drv.full_refresh = 1 below*/
    // static lv_disp_draw_buf_t draw_buf_dsc_3;
    // static lv_color_t buf_3_1[MY_DISP_HOR_RES * MY_DISP_VER_RES];            /*A screen sized buffer*/
    // static lv_color_t buf_3_2[MY_DISP_HOR_RES * MY_DISP_VER_RES];            /*Another screen sized buffer*/
    // lv_disp_draw_buf_init(&draw_buf_dsc_3, buf_3_1, buf_3_2,
    //                       MY_DISP_VER_RES * LV_VER_RES_MAX);   /*Initialize the display buffer*/

    /*-----------------------------------
     * Register the display in LVGL
     *----------------------------------*/

    static lv_disp_drv_t disp_drv;                         /*Descriptor of a display driver*/
        lv_disp_drv_init(&disp_drv);

    /* 旋转补偿: LVGL 刷新时旋转帧缓冲(sw_rotate), 页面索引对应的旋转由
     * ui_orientation_set() 在运行时更新 driver->rotated */
    disp_drv.sw_rotate = 1;
    disp_drv.rotated   = LV_DISP_ROT_90;   /* 主页(第0页): 物理竖屏 -> 逻辑横屏 320x240 */  /*Basic initialization*/

    /*Set up the functions to access to your display*/

    /*Set the resolution of the display*/
    disp_drv.hor_res = MY_DISP_HOR_RES;
    disp_drv.ver_res = MY_DISP_VER_RES;

    /*Used to copy the buffer's content to the display*/
    disp_drv.flush_cb = disp_flush;

    /* 等待回调: 避免双缓冲下 LVGL 的 while(flushing) 变成 CPU 空转自旋 */
    disp_drv.wait_cb = disp_wait_cb;

    /*Set a display buffer*/
    disp_drv.draw_buf = &draw_buf_dsc_1;

    /*Required for Example 3)*/
    //disp_drv.full_refresh = 1;

    /* Fill a memory array with a color if you have GPU.
     * Note that, in lv_conf.h you can enable GPUs that has built-in support in LVGL.
     * But if you have a different GPU you can use with this callback.*/
    //disp_drv.gpu_fill_cb = gpu_fill;

    /*Finally register the driver*/
    lv_disp_drv_register(&disp_drv);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/*Initialize your display and the required peripherals.*/
static void disp_init(void)
{
    Display_Init();
    /* 屏幕安装在立方体侧面, 默认姿态为横屏 (逻辑 320x240)。
     * 上机校准: 若上下颠倒 -> 改成 DISPLAY_ROT_270 */
    DISPLAY_Set_Rotation(DISPLAY_ROT_0);   /* MADCTL 固定为面板原生姿态, 旋转交给 LVGL sw_rotate */
    /*You code here*/
}

volatile bool disp_flush_enabled = true;

/* Enable updating the screen (the flushing process) when disp_flush() is called by LVGL
 */
void disp_enable_update(void)
{
    disp_flush_enabled = true;
}

/* Disable updating the screen (the flushing process) when disp_flush() is called by LVGL
 */
void disp_disable_update(void)
{
    disp_flush_enabled = false;
}

/* -------------------------------------------------------------------------
 * 等待回调: LVGL 在"等上一块 DMA 发完才能复用缓冲"时会循环调用本函数。
 * 若不提供, 该 while 循环体为空 => CPU 100% 自旋空转 (滑动重绘整屏时
 * 每帧要等 32 个分块, CPU 占用会飙高而帧率被拖低)。
 * 这里让出 CPU, 使网络/传感器等任务得以运行, DMA 完成中断也能及时响应。
 *
 * 说明: vTaskDelay 的最小粒度是 1 tick(本工程 HZ=1000, 即 1ms), 而单个
 *       分块的 DMA 传输仅约 0.7ms, 因此先做一次极短让出(taskYIELD)而非
 *       直接睡 1ms, 避免"等过头"造成额外延迟。
 * ------------------------------------------------------------------------- */
static void disp_wait_cb(lv_disp_drv_t * drv)
{
    (void)drv;
    taskYIELD();     /* 让出 CPU 给同优先级/更高优先级任务, 不引入 1ms 级延迟 */
}

/* -------------------------------------------------------------------------
 * DMA 传输完成回调 (ISR 上下文)
 * 数据已由 DMA 发完, 通知 LVGL "本块可以复用了" -> 触发缓冲区交换/下一块绘制。
 * ------------------------------------------------------------------------- */
static void disp_flush_done_cb(void *arg)
{
    lv_disp_drv_t *drv = (lv_disp_drv_t *)arg;
    lv_disp_flush_ready(drv);
}

/*Flush the content of the internal buffer the specific area on the display
 * 用 DMA 异步发送: 提交后立即返回, CPU 可继续渲染下一块(双缓冲并行)。
 * 注意: 必须在 DMA 真正完成后才调用 lv_disp_flush_ready(), 否则 LVGL 会在
 *       数据还在发送时就复用该缓冲, 导致花屏。*/
static void disp_flush(lv_disp_drv_t * disp_drv, const lv_area_t * area, lv_color_t * color_p)
{
    if(disp_flush_enabled) {
        uint32_t width  = (area->x2 - area->x1 + 1);
        uint32_t height = (area->y2 - area->y1 + 1);
        uint32_t size_in_bytes = width * height * 2;   /* RGB565: 2 字节/像素 */

        /* 设置 LCD 显示窗口 (命令+参数为短事务, 保持阻塞发送) */
        Address_set(area->x1, area->y1, area->x2, area->y2);

        /* 像素数据走 DMA 异步发送; 拉高 DC 表示后续为数据 */
        DISPLAY_DC(1);
        esp_err_t err = SPI_Display_Write_Pixels_DMA((const uint8_t *)color_p,
                                                     size_in_bytes,
                                                     disp_flush_done_cb,
                                                     (void *)disp_drv);
        if (err != ESP_OK) {
            /* 描述符池满等异常: 退化为阻塞发送, 保证画面不错乱 */
            Display_write_pixels((const uint8_t *)color_p, size_in_bytes);
            lv_disp_flush_ready(disp_drv);
        }
        /* 成功提交则等待 DMA 完成回调来调用 flush_ready */
        return;
    }

    /* 刷新被禁用: 直接告知完成, 避免 LVGL 卡住等待 */
    lv_disp_flush_ready(disp_drv);
}

    

/*OPTIONAL: GPU INTERFACE*/

/*If your MCU has hardware accelerator (GPU) then you can use it to fill a memory with a color*/
//static void gpu_fill(lv_disp_drv_t * disp_drv, lv_color_t * dest_buf, lv_coord_t dest_width,
//                    const lv_area_t * fill_area, lv_color_t color)
//{
//    /*It's an example code which should be done by your GPU*/
//    int32_t x, y;
//    dest_buf += dest_width * fill_area->y1; /*Go to the first line*/
//
//    for(y = fill_area->y1; y <= fill_area->y2; y++) {
//        for(x = fill_area->x1; x <= fill_area->x2; x++) {
//            dest_buf[x] = color;
//        }
//        dest_buf+=dest_width;    /*Go to the next line*/
//    }
//}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif




