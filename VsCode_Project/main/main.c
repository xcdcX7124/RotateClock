#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "wifista.h"
#include "nvs_flash.h"
#include "ntp.h"
#include "weather.h"
#include "weather_storage.h"
#include "display.h"
#include "brightness.h"
#include "touch.h"
#include "temp_sensor.h"
#include "tilt_switch.h"
#include "info_push.h"
#include "Brightness_Sensor.h"
#include "Buzzer.h"

#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "lv_tick.h"
#include "ui_manager.h"
#include "ui_data.h"

uint8_t NTP_SyncStatus=0;  //定义NTP同步状态标志位
uint8_t Weather_Update_Flag=1;
uint8_t Push_info_Ticker=0;

TaskHandle_t NTP_TimeSync_Handler;
TaskHandle_t Weather_GetInfo_Handler;
TaskHandle_t TempSensor_GetData_Handler;
TaskHandle_t LVGL_Info_Push_Handler;
TaskHandle_t Brightness_Ctrl_Handler;
TaskHandle_t Buzzer_Alarm_Handler;

weather_config_t Weather_config = {
        .api_key = "YOUR_QWEATHER_API_KEY",            //配置和风天气的API KEY (占位符, 请填入自己的 Key)
        .api_host = "YOUR_QWEATHER_API_HOST",          // 和风天气需要配置host (如 xxxxx.re.qweatherapi.com)
        .city = NULL, // city为NULL自动根据IP地址获取位置,
        .type = WEATHER_HEFENG
    };

void Task_NTP_TimeSync(void *pvParameters);
void Task_Weather_GetInfo(void *pvParameters);
void Task_TempSensor_GetData(void *pvParameters);
void Task_Tilt_Test(void *pvParameters);
void Task_LVGL_Info_Push(void *pvParameters);
void Task_Brightness_Ctrl(void *pvParameters);
void Task_Buzzer_Alarm(void *pvParameters);

void app_main(void)
{
 
    lv_init();              /* 初始化LVGL图形库 */
    lvgl_tick_timer_init();  // 初始化 LVGL 时基
    lv_port_disp_init();    /* lvgl显示接口初始化,放在lv_init()的后面 */
    lv_port_indev_init();   /* lvgl输入接口初始化,放在lv_init()的后面 */
 
    ui_data_init();     /* 初始化 UI 数据层 (快照/队列/锁), 必须在 ui_manager_init 之前 */
    ui_manager_init();  /* 创建设计系统 + 主界面并加载 */

    nvs_flash_init();
    WIFI_STA_Init();
    temp_sensor_init();
    Brightness_Ctrl_Init();
    Brightness_Sensor_Init();
    Buzzer_Init();

    xTaskCreate((TaskFunction_t)Task_NTP_TimeSync,"NTP_TimeSync",3072,NULL,3,&NTP_TimeSync_Handler);
    xTaskCreate((TaskFunction_t)Task_LVGL_Info_Push,"LVGL_Info_Push",3072,NULL,2,&LVGL_Info_Push_Handler);
    xTaskCreate((TaskFunction_t)Task_TempSensor_GetData,"TempSensor_GetData",3072,NULL,3,&TempSensor_GetData_Handler);
    xTaskCreate((TaskFunction_t)Task_Brightness_Ctrl,"Brightness_Ctrl",3072,NULL,3,&Brightness_Ctrl_Handler);
    xTaskCreate((TaskFunction_t)Task_Buzzer_Alarm,"Buzzer_Alarm",3072,NULL,3,&Buzzer_Alarm_Handler);
    xTaskCreate((TaskFunction_t)Task_Weather_GetInfo,"Weather_GetInfo",6144,NULL,4,&Weather_GetInfo_Handler);
    while (1)
    {
        ui_manager_task();  // UI 任务: 倾转切页 (内部 20ms 节流)
        ui_data_apply();    // 数据层: 消费脏标记刷新界面 + 分发事件
        lv_task_handler();  // LVGL 任务管理
        vTaskDelay(2);      // 主循环 2ms 一次, 配合16ms刷新周期(约60FPS)

    }
    
}

void Task_LVGL_Info_Push(void *pvParameters){
    while(1){
    if(Push_info_Ticker<50){
        Push_info_Ticker++;
        Info_Get_Action();
    }
    else{
        Push_info_Ticker=0;
        
        Info_Get_Action();
        Info_Push_Sync();

        if(Weather_Update_Flag>=1){
        Weather_Update_Flag=0;
        Info_Push_Weather();
    }
    }
    
    vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void Task_NTP_TimeSync(void *pvParameters){  //在成功连接网络后才触发NTP初始化完成授时，初始化完成后自删除
    uint8_t NTP_Status=0;
    while(1){
        if(timer >= 1600000000){
            NTP_SyncStatus++;
            vTaskDelete(NULL);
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
            weather_info_t *info = weather_get(&Weather_config);  //获取当日天气信息
            weather_alert_info_t *alart_info = weather_get_alert_and_forecast(&Weather_config,&forecast_info); //获取天气预警和预报信息
            
            if (info)
            {
                weather_InfoStorage(info,&Weather_Storage);  //将天气预报数据转存到存储结构体里
                weather_AlertStorage(alart_info,&Weather_Alert_Storage);  //将天气预警数据转存到存储结构体里

                weather_print_alert_info(alart_info);
                weather_print_info(info); // 打印天气信息
                weather_print_forecast_info(&forecast_info);

                weather_alert_free(alart_info);

                // 天气预警读取可用下面的代码遍历输出
                for (uint8_t i = 0; i < Weather_Alert_Storage.count; i++)
                {
                    weather_alert_item_storage_t *item = &Weather_Alert_Storage.items[i];

                    printf("[%d/%d] 预警名称: %s | 级别: %s | 颜色: %s | 时间: %s\n",
                           i + 1,
                           Weather_Alert_Storage.count,
                           item->event_name, // 预警事件（如：暴雨预警）
                           item->severity,   // 级别（如：Minor / Severe）
                           item->color_code, // 颜色（如：Yellow / Red）
                           item->pub_time);  // 发布时间
                    printf("    标题: %s\n", item->headline);
                    }
                    weather_info_free(info); // 释放天气数据
                }
                

            Weather_Update_Flag++;
            vTaskDelay(pdMS_TO_TICKS(1800000));  //延时30分钟

        }
    }


}

void Task_TempSensor_GetData(void *pvParameters){
    while (1){
        temp_sensor_store();
        // printf("%f,%f\n",Temp_Sensor_Data.temperature,Temp_Sensor_Data.humidity);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void Task_Brightness_Ctrl(void *pvParameters){
    while (1)
    {
        if (AutoBrightness_State == 0)
        {
            Brightness_duty_Set(Manual_Brightness);
        }
        else
        {
            Brightness_Sensor_Store();
            if (Brightness_Sensor_Data.is_valid == true)
            {
                float b=(Brightness_Sensor_Data.lux/300*100);
                if(b>=100)b=100;
                if(b<=1)b=1;
                Brightness_duty_Set(b);  
                printf("Brightness:%f\n", b);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void Task_Buzzer_Alarm(void *pvParameters){
    while (1)
    {   
        if(Buzzer_State==1){
            if (Buzzer_Once == 1)
            {
                Buzzer_Once = 0;
                Buzzer_Alarm();
            }
            if (Buzzer_Muti == 1)
            {
                Buzzer_Alarm();
            }
            
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
