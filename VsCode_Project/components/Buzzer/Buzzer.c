#include "Buzzer.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"

uint8_t Buzzer_Level=0;

void Buzzer_Init(void){
    gpio_config_t GPIO_cfg={
        .intr_type=GPIO_INTR_DISABLE,
        .mode=GPIO_MODE_OUTPUT,
        .pin_bit_mask=1ULL << GPIO_NUM_40,
        .pull_up_en=GPIO_PULLUP_ENABLE,
        .pull_down_en=GPIO_PULLDOWN_DISABLE,
    };
    gpio_config(&GPIO_cfg);
    
    gpio_set_level(GPIO_NUM_40,0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(GPIO_NUM_40,1);
    vTaskDelay(pdMS_TO_TICKS(10));

}

void Buzzer_Trigger(void){
    if(Buzzer_Level==0){
        Buzzer_Level++;
        gpio_set_level(GPIO_NUM_40,0);
    }
    else{
        Buzzer_Level=0;
        gpio_set_level(GPIO_NUM_40,1);
    }
}

void Buzzer_Alarm(void){

    Buzzer_Trigger();
    vTaskDelay(pdMS_TO_TICKS(100));
    Buzzer_Trigger();
    vTaskDelay(pdMS_TO_TICKS(100));
    Buzzer_Trigger();
    vTaskDelay(pdMS_TO_TICKS(100));
    Buzzer_Trigger();
    vTaskDelay(pdMS_TO_TICKS(100));
    Buzzer_Trigger();
    vTaskDelay(pdMS_TO_TICKS(100));
    Buzzer_Trigger();
    vTaskDelay(pdMS_TO_TICKS(100));
    
}