#include "info_push.h"
#include "ntp.h"
#include "ui_data.h"
#include "temp_sensor.h"
#include "weather.h"
#include "weather_storage.h"
#include "wifista.h"

ui_sync_t WIFI_Sync_Status=UI_SYNC_NONE;

void Info_Push_Sync(void){

    NTP_Get_Time();
    ui_data_post_time(local_time);
    ui_data_post_env(&Temp_Sensor_Data);
    ui_data_post_weather(&Weather_Storage);
    ui_data_post_alert(&Weather_Alert_Storage);
    ui_data_post_forecast(&forecast_info);

    if(WIFI_Status==0){
        WIFI_Sync_Status=UI_SYNC_NONE;
        ui_data_post_sync(WIFI_Sync_Status);
    }
    else if (WIFI_Status==1 && Weather_Storage.is_valid==1)
    {
        WIFI_Sync_Status=UI_SYNC_OK;
        ui_data_post_sync(WIFI_Sync_Status);
    }
    else if (WIFI_Status==1 && Weather_Storage.is_valid==0){
        WIFI_Sync_Status=UI_SYNC_WIFI_ONLY;
        ui_data_post_sync(WIFI_Sync_Status);
    }
    
}


void Info_push_Init(void){
    
}
