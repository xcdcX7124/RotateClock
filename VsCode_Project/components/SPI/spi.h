#ifndef __SPI_H_
#define __SPI_H_

#include<stdint.h>
#include"driver/spi_master.h"

extern spi_device_handle_t Display_handler;
extern spi_device_handle_t Touch_handler;

void SPI_Init(void);
void SPI_Display_Write_Data(uint8_t *Data,uint32_t len);
void SPI_Touch_Transfer(uint8_t *tx_data, uint8_t *rx_data, uint32_t len);

#endif
