#ifndef __SPI_H_
#define __SPI_H_

#include<stdint.h>
#include"driver/spi_master.h"

extern spi_device_handle_t SPI2_handler;

void SPI_Init(void);
void SPI_Write_Data(uint8_t *Data,uint32_t len);


#endif
