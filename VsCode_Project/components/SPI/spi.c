#include "display.h"
#include "spi.h"
#include "driver/gpio.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"
#include "driver/spi_master.h"

/*暂时设定显示屏 SCL为IO12，SDA（MOSI）为IO11，MISO为IO13，DC（命令/数据选择引脚）为IO47，CS片选引脚为IO45，背光控制LED为IO40，复位引脚RES为IO21
功能开发完成跑通了再考虑移动针脚或是删去一些没有用到的针脚
触控模块  CS片选为IO38，其他针脚（MISO，MOSI和SCL）和显示屏共用
*/

spi_device_handle_t Display_handler;
spi_device_handle_t Touch_handler;

/* 传输完成回调 (定义在下方; 需在 SPI_Init 中注册到显示屏设备) */
static void spi_display_post_cb(spi_transaction_t *trans);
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
        .post_cb=spi_display_post_cb,   /* 事务完成回调: 用于 DMA 异步通知 (见文件末尾) */
        .spics_io_num=GPIO_NUM_45,
    };

    spi_device_interface_config_t spi_touch_cfg ={
        .clock_source=SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz=2000000,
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

/* =========================================================================
 * 异步 DMA 显示发送
 * -------------------------------------------------------------------------
 * 用 spi_device_queue_trans() 提交后立即返回, 由 DMA 后台搬运数据;
 * 传输完成后在中断里回调上层(通知 LVGL 缓冲已可复用) —— 这是双缓冲
 * 实现"边画边发"的关键。
 *
 * IDF 5.x 说明: 事务级 completion_callback 已被移除, 完成通知改为
 * 设备级 post_cb (见 spi_device_interface_config_t.post_cb), 已在
 * SPI_Init() 中为显示屏设备注册。post_cb 会对该设备的每个事务触发,
 * 因此用 trans->user 区分: 仅我们提交的 DMA 事务携带槽位指针, 其余
 * (命令/触摸等轮询事务, user 为 NULL) 直接忽略。
 * ========================================================================= */

#define SPI_DMA_TX_POOL_SIZE  4

typedef struct {
    spi_transaction_t  trans;     /* 描述符 (在途期间必须保持有效) */
    spi_disp_done_cb_t cb;        /* 完成回调 */
    void              *cb_arg;    /* 回调参数 */
    volatile bool      in_use;
} spi_tx_slot_t;

static spi_tx_slot_t s_tx_pool[SPI_DMA_TX_POOL_SIZE];

/* 传输完成中断 (ISR): 释放槽位并通知上层 */
static void spi_display_post_cb(spi_transaction_t *trans)
{
    if (trans == NULL) return;

    spi_tx_slot_t *slot = (spi_tx_slot_t *)trans->user;
    if (slot == NULL) return;          /* 非 DMA 事务(命令/触摸), 无需处理 */

    spi_disp_done_cb_t cb = slot->cb;
    void *arg = slot->cb_arg;

    /* 先释放槽位, 允许后续提交立即复用 */
    slot->cb     = NULL;
    slot->cb_arg = NULL;
    slot->in_use = false;

    if (cb != NULL) cb(arg);
}

esp_err_t SPI_Display_Write_Pixels_DMA(const uint8_t *data, uint32_t len,
                                       spi_disp_done_cb_t cb, void *arg)
{
    if (data == NULL || len == 0) return ESP_ERR_INVALID_ARG;

    /* 回收一个已完成的事务结果, 避免返回队列被填满 (未设置
     * SPI_DEVICE_NO_RETURN_RESULT, 描述符需由主机取回)。
     * LVGL 会等待 flush 完成才提交下一块, 故这里最多只需回收 1 个。 */
    spi_transaction_t *done = NULL;
    (void)spi_device_get_trans_result(Display_handler, &done, 0);

    /* 取空闲槽位 */
    spi_tx_slot_t *slot = NULL;
    for (int i = 0; i < SPI_DMA_TX_POOL_SIZE; i++) {
        if (!s_tx_pool[i].in_use) { slot = &s_tx_pool[i]; break; }
    }
    if (slot == NULL) return ESP_ERR_NO_MEM;

    slot->cb     = cb;
    slot->cb_arg = arg;
    slot->in_use = true;

    memset(&slot->trans, 0, sizeof(slot->trans));
    slot->trans.length    = len * 8;   /* 单位: bit */
    slot->trans.tx_buffer = data;
    slot->trans.user      = slot;      /* ISR 中据此识别为本层事务 */

    esp_err_t err = spi_device_queue_trans(Display_handler, &slot->trans,
                                           pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        slot->in_use = false;
        slot->cb     = NULL;
        slot->cb_arg = NULL;
    }
    return err;
}