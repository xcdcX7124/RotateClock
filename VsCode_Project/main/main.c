#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "OLED.h"
#include "wifista.h"
#include "nvs_flash.h"
#include "ntp.h"
#include "weather.h"

weather_storage_t Weather_Storage = {0};  //定义天气数据存储结构体
uint8_t NTP_SyncStatus=0;  //定义NTP同步状态标志位

TaskHandle_t NTP_TimeSync_Handler;
TaskHandle_t Weather_GetInfo_Handler;

weather_config_t Weather_config = {
        .api_key = "d0c616d3efbc44ac9b5c9b45a22058b2",  //配置和风天气的API KEY
        .api_host = "kg6aq28y79.re.qweatherapi.com",    // 和风天气需要配置host
        .city = NULL, // city为NULL自动根据IP地址获取位置,
        .type = WEATHER_HEFENG
    };

void Task_NTP_TimeSync(void *pvParameters);
void Task_Weather_GetInfo(void *pvParameters);

void app_main(void)
{
    nvs_flash_init();
    OLED_Init();
    led_init();
    WIFI_STA_Init();
    xTaskCreate((TaskFunction_t)Task_NTP_TimeSync,"NTP_TimeSync",3072,NULL,2,&NTP_TimeSync_Handler);
    xTaskCreate((TaskFunction_t)Task_Weather_GetInfo,"NTP_TimeSync",6144,NULL,2,&Weather_GetInfo_Handler);
    while (1)
    {
        vTaskDelay(10);
    }
    
}

void Task_NTP_TimeSync(void *pvParameters){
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

void Task_Weather_GetInfo(void *pvParameters){
    while(1){
        if(NTP_SyncStatus==0){
            vTaskDelay(500);
        }
        else
        {
            weather_info_t *info = weather_get(&Weather_config);  //获取天气信息
            if (info)
            {
                weather_print_info(info); // 打印天气信息
                weather_InfoStorage(info,&Weather_Storage);  //将数据转存到存储结构体里

                OLED_ShowFloatNum(0,48,Weather_Storage.temp,2,1,OLED_8X16);
                OLED_ShowFloatNum(40,48,Weather_Storage.feels_like,2,1,OLED_8X16);

                weather_info_free(info);  //释放天气数据
            }
            vTaskDelay(pdTICKS_TO_MS(1800000));  //延时30分钟
        }
    }


}
