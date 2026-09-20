#include "info_push.h"
#include <string.h>
#include "ntp.h"
#include "ui_data.h"
#include "temp_sensor.h"
#include "weather.h"
#include "weather_storage.h"
#include "wifista.h"
#include "brightness.h"
#include "Brightness_Sensor.h"

ui_sync_t WIFI_Sync_Status=UI_SYNC_NONE;
ui_trend_point_t UI_Trend_Buffer[24]={0};
ui_alarm_item_t UI_Alarm_Buffer[3]={0};
ui_timer_data_t UI_Timer_Buffer={0};
ui_state_t UI_State_Buffer={0};
ui_action_t UI_Action_Buffer={0};
ui_event_t UI_Event_Buffer={0};
uint8_t Trend_Pointer=0;
uint8_t Last_Hour=25;
uint8_t UI_Trend_Data_Counter=0;
uint8_t Offline_HourCounter=0;
uint8_t BootUp_FirstSync=1;
uint8_t Manual_Brightness=50;
uint8_t AutoBrightness_State=0;
uint8_t Hour24_State=1;

bool time_synced=false;
uint16_t Snooze_Ticker=0;
uint16_t Snooze_State=0;
uint8_t Snooze_Alarm_index=0;
uint8_t LastRingAlarm_index=0;
int32_t LastRingAlarm_min=-1;
uint8_t Timer_TicktoSec_buf=0;
uint8_t Pomo_RestState=0;
uint8_t Buzzer_State=1;
uint8_t Buzzer_Once=0;
uint8_t Buzzer_Muti=0;
uint8_t last_mday = -1;


ui_settings_data_t UI_Settings_Buffer={
    .auto_bright=false,
    .brightness=50,
    .hour24=true,
    .mute=false,
};

void Info_Push_Countdown(void);
void Info_push_alarm(void);
void Info_Get_Action(void);
void Alarm_Snooze(int32_t SnoozeTime,int32_t Alarm_index);
void Info_Push_Sync(void){

    NTP_Get_Time();
    ui_data_post_time(local_time);
    ui_data_post_env(&Temp_Sensor_Data); //传感器传递
    Info_push_alarm(); //闹钟、倒计时、番茄钟信息传递

    if(timer >= 1600000000)time_synced =true ;
    const bool sensor_ok   = Temp_Sensor_Data.is_valid;

    if (time_synced && last_mday != local_time->tm_mday)  //番茄钟当天计数归零轮询
    {
        UI_Timer_Buffer.pomo_done = 0; /* 跨天归零 */
        last_mday = local_time->tm_mday;
    }

    if (time_synced && sensor_ok && Last_Hour != local_time->tm_hour)  //时间已同步且传感器初始化完毕（完全启动）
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

        if(BootUp_FirstSync>=1){  //初始化完成后的初始数据传递
            BootUp_FirstSync=0;

            UI_Alarm_Buffer[0] = (ui_alarm_item_t){
                .hour = 8,
                .minute = 15,
                .repeat = UI_ALARM_REP_WORKDAY,
                .valid = true,
                .enabled = true,
            };
            UI_Timer_Buffer.alarms[0] = UI_Alarm_Buffer[0];
            Info_Push_Countdown();
        }
    }

    if(WIFI_Status==0){  //连接状态传递
        WIFI_Sync_Status=UI_SYNC_NONE;
        ui_data_post_sync(WIFI_Sync_Status);
        UI_Settings_Buffer.wifi_ok=false;
        strcpy(UI_Settings_Buffer.ip,"0.0.0.0\0");
        ui_data_post_settings(&UI_Settings_Buffer);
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
        UI_Settings_Buffer.wifi_ok=true;
        strcpy(UI_Settings_Buffer.ip,IP_adr);
        ui_data_post_settings(&UI_Settings_Buffer);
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

void Info_Push_Countdown(void){
    ui_countdown_t UI_Countdown_Buffer[2] = {
        {
            .day = 25,
            .month = 4,
            .label = "生日",
            .repeat = UI_CD_REPEAT_YEARLY,
            .valid = true,
        },
        {
            .day = 8,
            .month = 4,
            .label = "发薪日",
            .repeat = UI_CD_REPEAT_MONTHLY,
            .valid = true,
        }
    };

    ui_data_set_countdown(UI_Countdown_Buffer);
}

void Info_push_alarm(void){
    ui_data_set_timer(&UI_Timer_Buffer);
}


void Info_Get_Action(void){
    if(Timer_TicktoSec_buf>=100){

        Alarm_Snooze(0,0);  //贪睡功能轮询

        if (UI_Timer_Buffer.cd_left_s > 0 && UI_Timer_Buffer.cd_running == true)   //倒计时部分计时和响铃触发
        {
            UI_Timer_Buffer.cd_left_s--;
            if (UI_Timer_Buffer.cd_left_s == 0)
            {
                UI_Timer_Buffer.cd_running = false;
                ui_data_post_event(UI_EVENT_COUNTDOWN_END, 0, 0, 0);
                Buzzer_Muti++; // 标志位用于调用蜂鸣器响起
            }
        }


        int32_t now_min = local_time->tm_hour * 60 + local_time->tm_min;  //闹铃部分轮询查询触发
        if (now_min != LastRingAlarm_min)
        {
            LastRingAlarm_min = now_min;
            for (uint8_t Alarm_index = 0; Alarm_index < UI_ALARM_MAX; Alarm_index++)
            {
                if (UI_Timer_Buffer.alarms[Alarm_index].hour == local_time->tm_hour && UI_Timer_Buffer.alarms[Alarm_index].valid == true && UI_Timer_Buffer.alarms[Alarm_index].enabled == true && time_synced == true)
                {
                    if (UI_Timer_Buffer.alarms[Alarm_index].minute == local_time->tm_min)
                    {
                        if (UI_Timer_Buffer.alarms[Alarm_index].repeat != 0U)
                        {
                            int8_t d = local_time->tm_wday - 1;
                            if (d < 0)
                                d = 6;
                            if (!(UI_Timer_Buffer.alarms[Alarm_index].repeat & (1U << d)))
                                continue;
                        }
                        ui_data_post_event(UI_EVENT_ALARM_RING, Alarm_index, 0, 0);
                        LastRingAlarm_index = Alarm_index;
                    }
                }
            }
        }



        if(UI_Timer_Buffer.pomo_running==true)//番茄钟部分计时和响铃触发
        {
            if(Pomo_RestState!=1){  //工作段
                if(UI_Timer_Buffer.pomo_left_s>0){
                    UI_Timer_Buffer.pomo_left_s--;
                }else{
                    UI_Timer_Buffer.pomo_left_s=UI_Timer_Buffer.pomo_rest_s;
                    Pomo_RestState++;
                    UI_Timer_Buffer.pomo_phase=1;
                    ui_data_post_event(UI_EVENT_POMO_PHASE,1,UI_Timer_Buffer.pomo_round,0);
                    Buzzer_Once++;
                }
            }else{  //休息段
                if(UI_Timer_Buffer.pomo_left_s>0){
                    UI_Timer_Buffer.pomo_left_s--;
                }else{
                    UI_Timer_Buffer.pomo_left_s=UI_Timer_Buffer.pomo_work_s;
                    UI_Timer_Buffer.pomo_round++;
                    Pomo_RestState=0;
                    if(UI_Timer_Buffer.pomo_round>UI_Timer_Buffer.pomo_rounds){
                        Buzzer_Muti++;
                        UI_Timer_Buffer.pomo_running=false;
                        UI_Timer_Buffer.pomo_done++;
                        Pomo_RestState=0;
                        UI_Timer_Buffer.pomo_work_s=0;
                        UI_Timer_Buffer.pomo_left_s=0;
                        UI_Timer_Buffer.pomo_rest_s=0;
                        UI_Timer_Buffer.pomo_rounds=0;
                        UI_Timer_Buffer.pomo_round=0;
                        UI_Timer_Buffer.pomo_phase=0;
                        ui_data_post_event(UI_EVENT_POMO_END,0,0,0);
                    }else{
                        Buzzer_Once++;
                        UI_Timer_Buffer.pomo_phase=0;
                        ui_data_post_event(UI_EVENT_POMO_PHASE,0,UI_Timer_Buffer.pomo_round,0);
                    }
                }
            }
        }

        Timer_TicktoSec_buf = 0;
    }
    else Timer_TicktoSec_buf++;

    if(ui_data_poll_action(&UI_Action_Buffer)){
        int32_t arg0=UI_Action_Buffer.arg0;
        int32_t arg1=UI_Action_Buffer.arg1;
        int32_t arg2=UI_Action_Buffer.arg2;

        switch (UI_Action_Buffer.type)
        {
        case UI_ACTION_ALARM_TOGGLE: //触发设定闹钟开关
            if (arg0 < 0 || arg0 >= UI_ALARM_MAX) break;
            UI_Alarm_Buffer[arg0].enabled=arg1;
            UI_Timer_Buffer.alarms[arg0] = UI_Alarm_Buffer[arg0];
            break;
        
        case UI_ACTION_ALARM_SET:  //新建闹钟
            if (arg1 < 0 || arg1 > 23 * 60 + 59) break;
            if(arg0 >=0 && arg0 <3){  
            UI_Alarm_Buffer[arg0].hour=arg1 / 60;
            UI_Alarm_Buffer[arg0].minute=arg1 % 60;
            UI_Alarm_Buffer[arg0].repeat=arg2;
            UI_Alarm_Buffer[arg0].valid=true;
            UI_Alarm_Buffer[arg0].enabled=true;
            UI_Timer_Buffer.alarms[arg0] = UI_Alarm_Buffer[arg0];
            }else if(arg0==-1){
                for(uint8_t i=0;i<UI_ALARM_MAX;i++){
                    if(UI_Alarm_Buffer[i].valid==false){
                        UI_Alarm_Buffer[i].hour = arg1 / 60;
                        UI_Alarm_Buffer[i].minute = arg1 % 60;
                        UI_Alarm_Buffer[i].repeat = arg2;
                        UI_Alarm_Buffer[i].valid = true;
                        UI_Alarm_Buffer[i].enabled = true;
                        UI_Timer_Buffer.alarms[i]=UI_Alarm_Buffer[i];
                        break;
                    }
                }
            }
            break;
        
        case UI_ACTION_ALARM_DELETE:  //删除闹钟
            if (arg0 < 0 || arg0 >= UI_ALARM_MAX) break;
            UI_Alarm_Buffer[arg0]=(ui_alarm_item_t){0};
            if(UI_Alarm_Buffer[0].valid!=true && UI_Alarm_Buffer[1].valid==true){
                UI_Alarm_Buffer[0]=UI_Alarm_Buffer[1];
                UI_Alarm_Buffer[1]=(ui_alarm_item_t){0};
            }
            if(UI_Alarm_Buffer[1].valid!=true && UI_Alarm_Buffer[2].valid==true){
                UI_Alarm_Buffer[1]=UI_Alarm_Buffer[2];
                UI_Alarm_Buffer[2]=(ui_alarm_item_t){0};
                if(UI_Alarm_Buffer[0].valid!=true && UI_Alarm_Buffer[1].valid==true){
                UI_Alarm_Buffer[0]=UI_Alarm_Buffer[1];
                UI_Alarm_Buffer[1]=(ui_alarm_item_t){0};
                }
            }
            UI_Timer_Buffer.alarms[0] = UI_Alarm_Buffer[0];
            UI_Timer_Buffer.alarms[1] = UI_Alarm_Buffer[1];
            UI_Timer_Buffer.alarms[2] = UI_Alarm_Buffer[2];
            break;

        case UI_ACTION_COUNTDOWN_SET:  //设定倒计时总秒数
            if (arg0 <= 0)break;
            UI_Timer_Buffer.cd_total_s = (uint32_t)arg0;
            UI_Timer_Buffer.cd_left_s = (uint32_t)arg0; 
            UI_Timer_Buffer.cd_running = false;
            break;

        case UI_ACTION_COUNTDOWN_START:
            if (UI_Timer_Buffer.cd_total_s == 0)
                break;                          
            if (UI_Timer_Buffer.cd_left_s == 0) 
                UI_Timer_Buffer.cd_left_s = UI_Timer_Buffer.cd_total_s;
            UI_Timer_Buffer.cd_running = true;
            ui_data_post_event(UI_EVENT_COUNTDOWN_START,UI_Timer_Buffer.cd_total_s,0,0);
            break;

        case UI_ACTION_COUNTDOWN_PAUSE:
            UI_Timer_Buffer.cd_running=false;
            break;

        case UI_ACTION_COUNTDOWN_RESET:
            UI_Timer_Buffer.cd_running=false;
            UI_Timer_Buffer.cd_left_s=UI_Timer_Buffer.cd_total_s;
            break;

        case UI_ACTION_COUNTDOWN_DISMISS:
            Buzzer_Muti=0;
            UI_Timer_Buffer.cd_left_s=0;
            break;

        case UI_ACTION_ALARM_STOP:
            if (arg0 < 0 || arg0 >= UI_ALARM_MAX) break;
            Buzzer_Muti = 0;
            if (UI_Timer_Buffer.alarms[arg0].repeat == 0)
            {
                UI_Timer_Buffer.alarms[arg0].enabled = false;
                UI_Alarm_Buffer[arg0].enabled = false;
            }
            break;

        case UI_ACTION_ALARM_SNOOZE:
            if (arg0 <= 0 || arg0 > 60) break; 
            Alarm_Snooze(arg0,LastRingAlarm_index);
            break;
        
        case UI_ACTION_POMO_START:
            if(arg0<=0)break;
            if(UI_Timer_Buffer.pomo_left_s > 0 && UI_Timer_Buffer.pomo_round > 0){
                UI_Timer_Buffer.pomo_running=true;
                break;
            }
            UI_Timer_Buffer.pomo_left_s=arg0;  
            UI_Timer_Buffer.pomo_work_s=arg0;
            UI_Timer_Buffer.pomo_rest_s=arg1;
            UI_Timer_Buffer.pomo_rounds=arg2;
            UI_Timer_Buffer.pomo_round=1;
            UI_Timer_Buffer.pomo_phase=0;
            Pomo_RestState=0;
            UI_Timer_Buffer.pomo_running=true;
            break;

        case UI_ACTION_POMO_PAUSE:
            UI_Timer_Buffer.pomo_running=false;
            break;
        
        case UI_ACTION_POMO_RESET:
            Pomo_RestState=0;
            UI_Timer_Buffer.pomo_work_s=0;
            UI_Timer_Buffer.pomo_left_s=0;
            UI_Timer_Buffer.pomo_rest_s=0;
            UI_Timer_Buffer.pomo_rounds=0;
            UI_Timer_Buffer.pomo_round=0;
            UI_Timer_Buffer.pomo_phase=0;
            UI_Timer_Buffer.pomo_running=false;
            break;

        case UI_ACTION_POMO_SKIP:
            if(Pomo_RestState==1){  
                UI_Timer_Buffer.pomo_left_s=UI_Timer_Buffer.pomo_work_s;
                UI_Timer_Buffer.pomo_round++;
                if(UI_Timer_Buffer.pomo_round>UI_Timer_Buffer.pomo_rounds){
                        Buzzer_Muti++;
                        UI_Timer_Buffer.pomo_running=false;
                        UI_Timer_Buffer.pomo_done++;
                        Pomo_RestState=0;
                        UI_Timer_Buffer.pomo_work_s=0;
                        UI_Timer_Buffer.pomo_left_s=0;
                        UI_Timer_Buffer.pomo_rest_s=0;
                        UI_Timer_Buffer.pomo_rounds=0;
                        UI_Timer_Buffer.pomo_round=0;
                        UI_Timer_Buffer.pomo_phase=0;
                        ui_data_post_event(UI_EVENT_POMO_END,0,0,0);
                        break;
                }
                Pomo_RestState=0;
                UI_Timer_Buffer.pomo_phase=0;
                ui_data_post_event(UI_EVENT_POMO_PHASE,0,UI_Timer_Buffer.pomo_round,0);
            }
            else{
                UI_Timer_Buffer.pomo_left_s=UI_Timer_Buffer.pomo_rest_s;
                UI_Timer_Buffer.pomo_phase=1;
                Pomo_RestState=1;
                ui_data_post_event(UI_EVENT_POMO_PHASE,1,UI_Timer_Buffer.pomo_round,0);
            }
            break;

        case UI_ACTION_POMO_DISMISS:
            UI_Timer_Buffer.pomo_work_s=0;
            UI_Timer_Buffer.pomo_left_s=0;
            UI_Timer_Buffer.pomo_rest_s=0;
            UI_Timer_Buffer.pomo_rounds=0;
            Buzzer_Muti=0;
            break;
        
        case UI_ACTION_SET_BRIGHTNESS:
            if(arg0<=1)arg0=1;
            Manual_Brightness=arg0;
            UI_Settings_Buffer.brightness=arg0;
            ui_data_post_settings(&UI_Settings_Buffer);
            break;
        
        case UI_ACTION_TOGGLE_AUTO_BRIGHT:
            if(AutoBrightness_State==0){
                Brightness_Sensor_On();
                AutoBrightness_State++;
                UI_Settings_Buffer.auto_bright=true;
                ui_data_post_settings(&UI_Settings_Buffer);
            }
            else {
                AutoBrightness_State=0;
                Brightness_Sensor_Off();
                UI_Settings_Buffer.auto_bright=false;
                ui_data_post_settings(&UI_Settings_Buffer);
            }
            break;

        case UI_ACTION_TOGGLE_HOUR24:
            if(Hour24_State==1){
                Hour24_State=0;
                UI_Settings_Buffer.hour24=false;
            }else{
                Hour24_State=1;
                UI_Settings_Buffer.hour24=true;
            }
            ui_data_post_settings(&UI_Settings_Buffer);
            break;

        case UI_ACTION_TOGGLE_MUTE:
            if(Buzzer_State==1){
                Buzzer_State=0;
                UI_Settings_Buffer.mute=true;
            }else{
                Buzzer_State=1;
                UI_Settings_Buffer.mute=false;
            }
            ui_data_post_settings(&UI_Settings_Buffer);
            break;



        default:
            break;
        }
    }

}

void Alarm_Snooze(int32_t SnoozeTime,int32_t Alarm_index){
    if(Snooze_State==0 && SnoozeTime !=0){
        Snooze_State++;
        Snooze_Ticker=(60*SnoozeTime);
        Snooze_Alarm_index=Alarm_index;
    }
    if(Snooze_State==1){
        --Snooze_Ticker;
        if(Snooze_Ticker==0){
            ui_data_post_event(UI_EVENT_ALARM_RING,Snooze_Alarm_index,0,0);
            Snooze_State=0;
            Snooze_Alarm_index=0;
        }
    }
}
