#include "display.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

/*暂时设定显示屏 SCL为IO12，SDA（MOSI）为IO11，MISO为IO13，DC（命令/数据选择引脚）为IO47，CS片选引脚为IO45，背光控制LED为IO40，复位引脚RES为IO21
功能开发完成跑通了再考虑移动针脚或是删去一些没有用到的针脚
触控模块  CS片选为IO38，其他针脚（MISO，MOSI和SCL）和显示屏共用
*/

spi_device_handle_t Display_handler;
spi_device_handle_t Touch_handler;

void SPI_Init(void){

    spi_bus_config_t spi_cfg_Structure ={  //配置SPI结构体
        .flags=SPICOMMON_BUSFLAG_MASTER,
        .intr_flags=0,
        .isr_cpu_id=ESP_INTR_CPU_AFFINITY_AUTO,
        .max_transfer_sz=240*320*2,
        .miso_io_num=GPIO_NUM_13,
        .mosi_io_num=GPIO_NUM_11,
        .sclk_io_num=GPIO_NUM_12,
        .quadhd_io_num=-1,
        .quadwp_io_num=-1,
    };

    spi_bus_initialize(SPI2_HOST,&spi_cfg_Structure,SPI_DMA_CH_AUTO);  //初始化SPI总线

    spi_device_interface_config_t spi_display_cfg ={
        .clock_source=SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz=60000000,
        .mode=0,
        .queue_size=7,
        .spics_io_num=GPIO_NUM_45,
    };

    spi_device_interface_config_t spi_touch_cfg ={
        .clock_source=SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz=1000000,
        .mode=0,
        .queue_size=1,
        .spics_io_num=GPIO_NUM_38,
    };

    spi_bus_add_device(SPI2_HOST,&spi_display_cfg,&Display_handler);
    spi_bus_add_device(SPI2_HOST,&spi_touch_cfg,&Touch_handler);
}

void SPI_Display_Write_Data(uint8_t *data,uint32_t len){

    spi_transaction_t  Trans_Structure={0};
    Trans_Structure.length=len * 8 ;
    Trans_Structure.tx_buffer=data;
    spi_device_polling_transmit(Display_handler,&Trans_Structure);

}

void SPI_Touch_Transfer(uint8_t *tx_data, uint8_t *rx_data, uint32_t len){
    spi_transaction_t Trans_Structure = {0};
    Trans_Structure.length = len * 8;
    Trans_Structure.tx_buffer = tx_data;
    Trans_Structure.rx_buffer = rx_data; // 必须指定接收缓冲区
    spi_device_polling_transmit(Touch_handler, &Trans_Structure);
}
