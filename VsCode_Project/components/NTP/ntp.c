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

    timer=time(NULL);
    local_time=localtime(&timer);//获取时间戳并转化为日期数据

}


