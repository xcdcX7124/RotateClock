#include "ntp.h"
#include <time.h>
#include "esp_sntp.h"
#include "OLED.h"

time_t timer;
struct tm * local_time;

void NTP_Init(void){

    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL); //设置时间同步模式（ESP32主动获取时间）

    esp_sntp_setservername(0,"pool.ntp.org");   
    esp_sntp_setservername(1,"cn,pool.ntp.org");
    esp_sntp_setservername(2,"ntp1.aliyun.com");  //设置授时服务器

    esp_sntp_init(); //初始化SNTP

    setenv("TZ","CST-8",1);  //设置时区
    tzset();  //应用时区设置

}

void NTP_Get_Time(void){
    OLED_ShowString(0,16,"    .  .",OLED_8X16);  //在屏幕上显示分隔符
    OLED_ShowString(0,32,"  :  :",OLED_8X16);

    timer=time(NULL);
    local_time=localtime(&timer);//获取时间戳并转化为日期数据

    OLED_ShowNum(0,16,local_time->tm_year + 1900,4,OLED_8X16);  //获取到的年份是与1900年的差值所以要固定增加1900
    OLED_ShowNum(40,16,local_time->tm_mon + 1,2,OLED_8X16);     //获取到的月份范围是0-11，所以要固定加1
    OLED_ShowNum(64,16,local_time->tm_mday,2,OLED_8X16);
    OLED_ShowNum(0,32,local_time->tm_hour,2,OLED_8X16);
    OLED_ShowNum(24,32,local_time->tm_min,2,OLED_8X16);
    OLED_ShowNum(48,32,local_time->tm_sec,2,OLED_8X16);
    OLED_Update();  //显示时间并更新屏幕


}


