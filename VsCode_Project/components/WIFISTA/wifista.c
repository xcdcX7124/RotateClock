#include "wifista.h"
#include "esp_wifi.h"
#include "string.h"

uint8_t WIFI_Status=0;
char IP_adr[16]={0};

void WIFI_Event_Handler(void* event_handler_arg,esp_event_base_t event_base,int32_t event_id,void* event_data){

    if(event_base == WIFI_EVENT){
        if(event_id == WIFI_EVENT_STA_START){  //STA启动后开始尝试连接WIFI
            esp_wifi_connect();
        }
        if(event_id == WIFI_EVENT_STA_CONNECTED){   //连接成功后执行下列代码
            
        }
        if(event_id == WIFI_EVENT_STA_DISCONNECTED){  //断开连接后执行下列代码
            WIFI_Status=0;
            esp_wifi_connect();
        }
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        printf("Got IP:" IPSTR "\n", IP2STR(&event->ip_info.ip));
        esp_ip4addr_ntoa(&event->ip_info.ip, IP_adr, sizeof(IP_adr));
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
                .ssid="YOUR_WIFI_SSID",          // 占位符, 请填入自己的 2.4GHz 热点名称
                .password="YOUR_WIFI_PASSWORD",  // 占位符, 请填入自己的热点密码
        }
    };
    esp_wifi_set_config(WIFI_IF_STA,&STA_Cfg);  //配置STA模块

    esp_wifi_start();


}
