#ifndef __SPI_H_
#define __SPI_H_

#include<stdint.h>
#include"driver/spi_master.h"
#include"esp_err.h"

extern spi_device_handle_t Display_handler;
extern spi_device_handle_t Touch_handler;

void SPI_Init(void);
void SPI_Display_Write_Data(uint8_t *Data,uint32_t len);
void SPI_Touch_Transfer(uint8_t *tx_data, uint8_t *rx_data, uint32_t len);

/* -------------------------------------------------------------------------
 * 显示像素数据异步 DMA 发送
 *   提交后立即返回(不阻塞 CPU), 数据由 DMA 后台发出;
 *   发送完成时在中断上下文回调 cb(arg)。
 *   约束: data 必须常驻 DMA 可访问内存, 且在 cb 触发前不被改写
 * ------------------------------------------------------------------------- */
typedef void (*spi_disp_done_cb_t)(void *arg);
esp_err_t SPI_Display_Write_Pixels_DMA(const uint8_t *data, uint32_t len,
                                       spi_disp_done_cb_t cb, void *arg);
#endif
