#include "display.h"
#include "spi.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


void Display_write_cmd(uint8_t cmd){
    DISPLAY_DC(0);
    SPI_Display_Write_Data(&cmd,1);
}

void Display_write_data(uint8_t data){
    DISPLAY_DC(1);
    SPI_Display_Write_Data(&data,1);
}

void Display_write_RGB(uint16_t data){
    uint8_t databuf[2]={0,0};
    databuf[0] = data>> 8;
    databuf[1] = data & 0xFF;
    DISPLAY_DC(1);
    SPI_Display_Write_Data(databuf,2);
}

void Display_write_tons_data(uint8_t *data,uint16_t length){
    DISPLAY_DC(1);
    SPI_Display_Write_Data(data,length);
}

void Display_hard_reset(void){
    DISPLAY_RST(0);
    vTaskDelay(pdMS_TO_TICKS(100));
    DISPLAY_RST(1);
    vTaskDelay(pdMS_TO_TICKS(100));
}

void Display_Backlight_on(void){
    DISPLAY_LED(1);
    vTaskDelay(pdMS_TO_TICKS(10));
}

void Display_Backlight_off(void){
    DISPLAY_LED(0);
    vTaskDelay(pdMS_TO_TICKS(10));
}

/* -------------------------------------------------------------------------
 * 设置显示窗口
 * 优化: 原实现每个字节各发一次 SPI 事务 (命令1 + 参数4 + 命令1 + 参数4 +
 *       命令1 = 11 次阻塞轮询), 而每次 flush 都要调用本函数, 分块刷新时
 *       开销被放大数十倍。
 *       这里把 4 个单字节参数合并为 1 次 4 字节传输 (ILI9341 的 0x2A/0x2B
 *       本就是 4 字节参数), 事务数 11 -> 5。
 * 注意: DC 引脚需在命令/参数之间切换, 故命令与参数必须分成两次传输,
 *       无法进一步合并为单次; 本函数保持与原来相同的事务边界语义。
 * ------------------------------------------------------------------------- */
void Address_set(int16_t x1,int16_t y1,int16_t x2,int16_t y2)
{
    /* 0x2A 列地址(X): 先发命令(DC=0), 再发 4 字节参数(DC=1) */
    uint8_t col[4] = {
        (uint8_t)(x1 >> 8), (uint8_t)x1,
        (uint8_t)(x2 >> 8), (uint8_t)x2,
    };
    uint8_t cmd = 0x2a;
    DISPLAY_DC(0);
    SPI_Display_Write_Data(&cmd, 1);
    DISPLAY_DC(1);
    SPI_Display_Write_Data(col, 4);

    /* 0x2B 页地址(Y) */
    uint8_t row[4] = {
        (uint8_t)(y1 >> 8), (uint8_t)y1,
        (uint8_t)(y2 >> 8), (uint8_t)y2,
    };
    cmd = 0x2b;
    DISPLAY_DC(0);
    SPI_Display_Write_Data(&cmd, 1);
    DISPLAY_DC(1);
    SPI_Display_Write_Data(row, 4);

    /* 0x2C 开始写显存 (后续像素数据由调用方以 DMA 发出) */
    cmd = 0x2c;
    DISPLAY_DC(0);
    SPI_Display_Write_Data(&cmd, 1);
}

void LCD_Clear(uint16_t color) 
{	
    // 1. 设置全屏显示窗口 (0x2A/0x2B)，并发送 0x2C 开始写 SRAM
    // （注意：此处需补全设置 Window 的逻辑，否则无法连续写入）
    Address_set(0, 0, 239, 319); 

    // 2. 将 16 位颜色转为 SPI 需要的大端字节序 (High byte first)
    uint8_t color_buf[2] = { (uint8_t)(color >> 8), (uint8_t)(color & 0xFF) };

    // 3. 申请一行（240像素 = 480字节）的 DMA 内存缓冲区
    // 使用 heap_caps_malloc 确保内存支持 DMA
    uint8_t *line_buf = (uint8_t *)heap_caps_malloc(240 * 2, MALLOC_CAP_DMA);
    if (!line_buf) return;

    // 填充这一行的像素数据
    for (int i = 0; i < 240; i++) {
        line_buf[i * 2]     = color_buf[0];
        line_buf[i * 2 + 1] = color_buf[1];
    }

    DISPLAY_DC(1); // 批量发数据，拉高 DC

    // 4. 循环 320 行，每次传输整行数据（只需 320 次 SPI 事务，取代原本的 76800 次）
    spi_transaction_t t = {0};
    t.length = 240 * 2 * 8; // 单位：bit
    t.tx_buffer = line_buf;

    for (int y = 0; y < 320; y++) {
        spi_device_polling_transmit(Display_handler, &t);
    }

    free(line_buf); // 释放内存
}



/* MADCTL 0x36 旋转表 (均含 BGR=1, 对齐 ILI9341 标准旋转值, 参考 Adafruit_ILI9341):
 *   0: 竖屏 0°   0x48 (MX|BGR)
 *   1: 横屏 90°  0x28 (MV|BGR)          <- 注意: 不要保留竖屏的 MX 位, 否则横屏会镜像!
 *   2: 竖屏 180° 0x88 (MY|BGR)
 *   3: 横屏 270° 0xE8 (MX|MY|MV|BGR)
 */
static const uint8_t s_madctl_tbl[4] = {0x48, 0x28, 0x88, 0xE8};

void DISPLAY_Set_Rotation(display_rotation_t rot)
{
    if (rot > DISPLAY_ROT_270) rot = DISPLAY_ROT_0;
    Display_write_cmd(0x36);
    Display_write_data(s_madctl_tbl[rot]);
}

void Display_Init(void){
    SPI_Init();

    gpio_config_t GPIO_cfg_Structure={0};

    GPIO_cfg_Structure.intr_type=GPIO_INTR_DISABLE;
    GPIO_cfg_Structure.mode=GPIO_MODE_OUTPUT;
    GPIO_cfg_Structure.pin_bit_mask=1ull << GPIO_NUM_21;
    GPIO_cfg_Structure.pull_down_en=GPIO_PULLDOWN_DISABLE;
    GPIO_cfg_Structure.pull_up_en=GPIO_PULLUP_ENABLE;
    gpio_config(&GPIO_cfg_Structure);

    GPIO_cfg_Structure.intr_type=GPIO_INTR_DISABLE;
    GPIO_cfg_Structure.mode=GPIO_MODE_OUTPUT;
    GPIO_cfg_Structure.pin_bit_mask=1ull << GPIO_NUM_47;
    GPIO_cfg_Structure.pull_down_en=GPIO_PULLDOWN_DISABLE;
    GPIO_cfg_Structure.pull_up_en=GPIO_PULLUP_ENABLE;
    gpio_config(&GPIO_cfg_Structure);

    GPIO_cfg_Structure.intr_type=GPIO_INTR_DISABLE;
    GPIO_cfg_Structure.mode=GPIO_MODE_OUTPUT;
    GPIO_cfg_Structure.pin_bit_mask=1ull << GPIO_NUM_40;
    GPIO_cfg_Structure.pull_down_en=GPIO_PULLDOWN_ENABLE;
    GPIO_cfg_Structure.pull_up_en=GPIO_PULLUP_DISABLE;
    gpio_config(&GPIO_cfg_Structure);


    DISPLAY_RST(1);
    vTaskDelay(pdMS_TO_TICKS(5));
    DISPLAY_RST(0);
    vTaskDelay(pdMS_TO_TICKS(15));
    DISPLAY_RST(1);
    vTaskDelay(pdMS_TO_TICKS(15));

    Display_Backlight_on();

    Display_write_cmd(0xCB);  

    Display_write_data(0x39); 

    Display_write_data(0x2C); 

    Display_write_data(0x00); 

    Display_write_data(0x34); 

    Display_write_data(0x02); 



    Display_write_cmd(0xCF);  

    Display_write_data(0x00); 

    Display_write_data(0XC1); 

    Display_write_data(0X30); 



    Display_write_cmd(0xE8);  

    Display_write_data(0x85); 

    Display_write_data(0x00); 

    Display_write_data(0x78); 



    Display_write_cmd(0xEA);  

    Display_write_data(0x00); 

    Display_write_data(0x00); 

 

    Display_write_cmd(0xED);  

    Display_write_data(0x64); 

    Display_write_data(0x03); 

    Display_write_data(0X12); 

    Display_write_data(0X81); 



    Display_write_cmd(0xF7);  

    Display_write_data(0x20); 

  

    Display_write_cmd(0xC0);    //Power control 

    Display_write_data(0x23);   //VRH[5:0] 

 

    Display_write_cmd(0xC1);    //Power control 

    Display_write_data(0x10);   //SAP[2:0];BT[3:0] 



    Display_write_cmd(0xC5);    //VCM control 

    Display_write_data(0x3e);   //Contrast

    Display_write_data(0x28); 

 

    Display_write_cmd(0xC7);    //VCM control2 

    Display_write_data(0x86);   //--

 

    Display_write_cmd(0x36);    // Memory Access Control 

    Display_write_data(0x48);   



    Display_write_cmd(0x3A);    

    Display_write_data(0x55); 



    Display_write_cmd(0xB1);    

    Display_write_data(0x00);  

    Display_write_data(0x18); 

 

    Display_write_cmd(0xB6);    // Display Function Control 

    Display_write_data(0x08); 

    Display_write_data(0x82);

    Display_write_data(0x27);  



    Display_write_cmd(0x11);    //Exit Sleep 

    vTaskDelay(pdMS_TO_TICKS(120));


    Display_write_cmd(0x29);    //Display on 

    Display_write_cmd(0x2c); 
}

/**
 * @brief 专门供 LVGL 刷屏调用的批量数据发送函数
 * @param data 颜色缓冲区指针 (RGB565)
 * @param byte_len 传输的总字节数 (像素数 * 2)
 */
void Display_write_pixels(const uint8_t *data, uint32_t byte_len)
{
    if (byte_len == 0 || data == NULL) return;

    // 1. 拉高 DC 引脚，代表接下来发送的是数据 (Data)
    DISPLAY_DC(1);

    // 2. ESP32-S3 的 SPI 驱动 (GDMA 链表) 支持大块单次传输，
    //    SPI 总线初始化时 max_transfer_sz 已配置为 240*320*2 (整帧大小)，
    //    因此这里无需像 ESP32 经典款那样按 4092 字节分包发送，
    //    一次完整发送可显著减少 SPI 事务次数与协议开销。
    SPI_Display_Write_Data((uint8_t *)data, byte_len);
}



