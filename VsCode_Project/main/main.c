#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "OLED.h"
#include "wifista.h"
#include "nvs_flash.h"
#include "ntp.h"

TaskHandle_t NTP_TimeSync_Handler;

void NTP_TimeSync(void *pvParameters);

void app_main(void)
{
    nvs_flash_init();
    OLED_Init();
    led_init();
    WIFI_STA_Init();
    xTaskCreate((TaskFunction_t)NTP_TimeSync,"NTP_TimeSync",3072,NULL,2,&NTP_TimeSync_Handler);
    while (1)
    {
        vTaskDelay(10);
    }
    
}

void NTP_TimeSync(void *pvParameters){
    uint8_t NTP_SyncStatus=0;
    uint8_t NTP_Status=0;
    while(1){
        if(timer >= 1600000000){
            NTP_SyncStatus++;
        }
            if(WIFI_Status==0){
                vTaskDelay(1000);
            }
            else{
                if(NTP_Status==0){
                    NTP_Init();
                    NTP_Status=1;
                }
                NTP_Get_Time();
                vTaskDelay(50);
            }
        }  
    
}