#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "OLED.h"
#include "wifista.h"
#include "nvs_flash.h"
#include "ntp.h"

void app_main(void)
{
    nvs_flash_init();
    OLED_Init();
    led_init();
    WIFI_STA_Init();
    NTP_Init();
    while (1)
    {
        NTP_Get_Time();
        vTaskDelay(50);
    }
}