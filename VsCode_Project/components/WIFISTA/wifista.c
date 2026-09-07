#include "wifista.h"
#include "esp_wifi.h"
#include "OLED.h"

uint8_t WIFI_Status=0;

void WIFI_Event_Handler(void* event_handler_arg,esp_event_base_t event_base,int32_t event_id,void* event_data){

    if(event_base == WIFI_EVENT){
        if(event_id == WIFI_EVENT_STA_START){  //STA启动后开始尝试连接WIFI
            esp_wifi_connect();
        }
        if(event_id == WIFI_EVENT_STA_CONNECTED){   //连接成功后执行下列代码
            OLED_Clear();
            OLED_Update();
            OLED_ShowString(0,0,"WiFi Linked",OLED_8X16);
            OLED_Update();
            
        }
        if(event_id == WIFI_EVENT_STA_DISCONNECTED){  //断开连接后执行下列代码
            OLED_ShowString(0,0,"WiFi DISConn",OLED_8X16);
            OLED_Update();
            esp_wifi_connect();
        }
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        printf("Got IP:" IPSTR "\n", IP2STR(&event->ip_info.ip));
        WIFI_Status++;
    }

}

void WIFI_STA_Init(void){

    esp_netif_init();  //初始化LWIP协议栈
    esp_event_loop_create_default();  //创建循环事件组

    esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,&WIFI_Event_Handler,NULL);  //注册WIFI事件监听并设置回调函数
    esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,&WIFI_Event_Handler,NULL);  //注册IP事件监听并设置回调函数

    esp_netif_create_default_wifi_sta();  //将LWIP协议栈与STA连接

    wifi_init_config_t wifi_init_configuration=WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&wifi_init_configuration);   //初始化WIFI配置

    esp_wifi_set_mode(WIFI_MODE_STA);   //设置WIFI模式为STA

    wifi_config_t STA_Cfg={
        .sta={
                .ssid="moto X40",
                .password="1122334455",
        }
    };
    esp_wifi_set_config(WIFI_IF_STA,&STA_Cfg);  //配置STA模块

    esp_wifi_start();


}
