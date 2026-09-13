#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
// #include "OLED.h"
#include "wifista.h"
#include "nvs_flash.h"
#include "ntp.h"
#include "weather.h"
#include "display.h"
#include "touch.h"
#include "temp_sensor.h"
#include "tilt_switch.h"

#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "lv_tick.h"


weather_storage_t Weather_Storage = {0};  //定义天气数据存储结构体
weather_alert_storage_t Weather_Alert_Storage = {0};  //定义天气预警数据存储结构体
uint8_t NTP_SyncStatus=0;  //定义NTP同步状态标志位

TaskHandle_t NTP_TimeSync_Handler;
TaskHandle_t Weather_GetInfo_Handler;
TaskHandle_t TempSensor_GetData_Handler;

weather_config_t Weather_config = {
        .api_key = "d0c616d3efbc44ac9b5c9b45a22058b2",  //配置和风天气的API KEY
        .api_host = "kg6aq28y79.re.qweatherapi.com",    // 和风天气需要配置host
        .city = NULL, // city为NULL自动根据IP地址获取位置,
        .type = WEATHER_HEFENG
    };

void Task_NTP_TimeSync(void *pvParameters);
void Task_Weather_GetInfo(void *pvParameters);
void Task_Tilt_Test(void *pvParameters);

void app_main(void)
{
 
    lv_init();              /* 初始化LVGL图形库 */
    lvgl_tick_timer_init();  // 初始化 LVGL 时基
    lv_port_disp_init();    /* lvgl显示接口初始化,放在lv_init()的后面 */
    lv_port_indev_init();   /* lvgl输入接口初始化,放在lv_init()的后面 */
 
    /*在屏幕中间创建一个120*50大小的按钮*/
    lv_obj_t* switch_obj = lv_switch_create(lv_scr_act());
    lv_obj_set_size(switch_obj, 120, 50);
    lv_obj_align(switch_obj, LV_ALIGN_CENTER, 0, 0);

    /* ===== 临时: 倾倒开关状态机测试任务, 终端打印当前模式, 接LVGL后可删除 ===== */
    xTaskCreate((TaskFunction_t)Task_Tilt_Test, "Task_Tilt_Test", 3072, NULL, 3, NULL);
    /* ======================================================================== */

    // nvs_flash_init();
    // OLED_Init();
    // WIFI_STA_Init();
    // temp_sensor_init();
    // xTaskCreate((TaskFunction_t)Task_NTP_TimeSync,"NTP_TimeSync",3072,NULL,2,&NTP_TimeSync_Handler);
    // xTaskCreate((TaskFunction_t)Task_Weather_GetInfo,"NTP_TimeSync",6144,NULL,2,&Weather_GetInfo_Handler);
    // xTaskCreate((TaskFunction_t)TempSensor_GetData,"TempSensor_GetData",3072,NULL,2,&TempSensor_GetData_Handler);
    while (1)
    {
        // if(Touch_Get_XY(&Touch_data))printf("TouchData:X=%d,Y=%d\n",Touch_data.x,Touch_data.y);
        lv_task_handler();  // LVGL 任务管理
        vTaskDelay(2);    //主循环 2ms 调用一次 lv_task_handler,配合16ms刷新周期(约60FPS)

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
            weather_daily_forecast_t forecast_info ={0};
            weather_alert_info_t *alart_info = weather_get_alert_and_forecast(&Weather_config,&forecast_info);
            
            if (info)
            {
                weather_print_info(info); // 打印天气信息
                weather_InfoStorage(info,&Weather_Storage);  //将数据转存到存储结构体里

                weather_print_alert_info(alart_info);
                weather_AlertStorage(alart_info,&Weather_Alert_Storage);

                weather_print_forecast_info(&forecast_info);

                weather_alert_free(alart_info);

                //天气预警读取可用下面的代码遍历输出
                // for (uint8_t i = 0; i < Weather_Alert_Storage.count; i++)
                // {
                //     weather_alert_item_storage_t *item = &Weather_Alert_Storage.items[i];

                //     printf("[%d/%d] 预警名称: %s | 级别: %s | 颜色: %s | 时间: %s\n",
                //            i + 1,
                //            Weather_Alert_Storage.count,
                //            item->event_name, // 预警事件（如：暴雨预警）
                //            item->severity,   // 级别（如：Minor / Severe）
                //            item->color_code, // 颜色（如：Yellow / Red）
                //            item->pub_time);  // 发布时间
                //         OLED_ShowString(0,48,item->severity,OLED_8X16);
                //     printf("    标题: %s\n", item->headline);
                //     }

                    weather_info_free(info); // 释放天气数据
                }
            vTaskDelay(pdTICKS_TO_MS(1800000));  //延时30分钟
        }
    }


}

void TempSensor_GetData(void *pvParameters){
    uint8_t i=0;
    while (1){
        
        if(i<=25){
            i++;
        }
        else{
            i=0;
            temp_sensor_store();
            printf("Temp:%f,Hum:%f,QNH:%f\n",Temp_Sensor_Data.temperature,Temp_Sensor_Data.humidity,Temp_Sensor_Data.pressure);
        } 
    }
}

/* ===== 临时: 倾倒开关状态机测试任务, 演示 LVGL 预留接口, 接LVGL后可删除 ===== */
void Task_Tilt_Test(void *pvParameters){
    TILT_GPIO_Init();              // 初始化 4 个 GPIO
    printf("[TILT] task started, rotate cube to test\n");
    while(1){
        TILT_Update();             // 驱动状态机 (扫描+消抖+方向检测)
        if (TILT_StateChanged()) { // ==== LVGL 预留接口调用示范 ====
            printf("[UI ] page=%u raw=0x%02X dir=%-4s count=%u\n",
                   (unsigned)TILT_GetMode(), (unsigned)TILT_ReadRaw(),
                   TILT_DirName(TILT_GetDir()), (unsigned)TILT_GetChangeCount());
        }
        vTaskDelay(pdMS_TO_TICKS(TILT_POLL_MS));  // 20ms 轮询, 与消抖参数保持一致
    }
}
