#include "info_push.h"
#include "ntp.h"
#include "ui_data.h"
#include "temp_sensor.h"
#include "weather.h"
#include "weather_storage.h"
#include "wifista.h"

ui_sync_t WIFI_Sync_Status=UI_SYNC_NONE;
ui_trend_point_t UI_Trend_Buffer[24]={0};
uint8_t Trend_Pointer=0;
uint8_t Last_Hour=25;
uint8_t UI_Trend_Data_Counter=0;
uint8_t Offline_HourCounter=0;

void Info_Push_Sync(void){

    NTP_Get_Time();
    ui_data_post_time(local_time);
    ui_data_post_env(&Temp_Sensor_Data); //传感器传递


    const bool time_synced = (timer >= 1600000000);
    const bool sensor_ok   = Temp_Sensor_Data.is_valid;

    if (time_synced && sensor_ok && Last_Hour != local_time->tm_hour)
    { // 环境页趋势曲线数据传递
        Last_Hour = local_time->tm_hour;

        UI_Trend_Buffer[Trend_Pointer].temp = Temp_Sensor_Data.temperature;
        UI_Trend_Buffer[Trend_Pointer].hum = Temp_Sensor_Data.humidity;
        UI_Trend_Buffer[Trend_Pointer].hour = (uint8_t)local_time->tm_hour;
        UI_Trend_Buffer[Trend_Pointer].valid = true;
        Trend_Pointer = (Trend_Pointer + 1) % 24;
        if (UI_Trend_Data_Counter < 24)
            UI_Trend_Data_Counter++;

        ui_trend_point_t out[24];
        for (uint8_t i = 0; i < UI_Trend_Data_Counter; i++)
        {
            uint8_t idx = (uint8_t)((Trend_Pointer + 24 - UI_Trend_Data_Counter + i) % 24);
            out[i] = UI_Trend_Buffer[idx];
        }

        ui_data_post_trend(out, UI_Trend_Data_Counter);
    }

    if(WIFI_Status==0){  //连接状态传递
        WIFI_Sync_Status=UI_SYNC_NONE;
        ui_data_post_sync(WIFI_Sync_Status);
    }
    else if (WIFI_Status==1 && Weather_Storage.is_valid==1)
    {
        WIFI_Sync_Status=UI_SYNC_OK;
        Offline_HourCounter=0;
        ui_data_post_sync(WIFI_Sync_Status);
    }
    else if (WIFI_Status==1 && Weather_Storage.is_valid==0){
        WIFI_Sync_Status=UI_SYNC_WIFI_ONLY;
        ui_data_post_sync(WIFI_Sync_Status);
    }
    

}

void Info_Push_Weather(void){

    if(WIFI_Sync_Status!=UI_SYNC_OK && Last_Hour != local_time->tm_hour){
        Offline_HourCounter++;
    }

    if(Offline_HourCounter>=24){  //断网超过24h清除预报和预警数据

        Weather_Storage.is_valid=false;
        Weather_Alert_Storage.is_valid=false;
        forecast_info.is_valid=false;
        ui_data_post_weather(&Weather_Storage);
        ui_data_post_alert(&Weather_Alert_Storage);
        ui_data_post_forecast(&forecast_info);
        
    }else if(Offline_HourCounter>=6){  //断网超过六小时清除今日天气数据
        
        Weather_Storage.is_valid=false;
        ui_data_post_weather(&Weather_Storage);

    }else{  //如果有网则正常传数据

        ui_data_post_weather(&Weather_Storage);
        ui_data_post_alert(&Weather_Alert_Storage);
        ui_data_post_forecast(&forecast_info);

    }

}

void Info_push_Init(void){
    
}
