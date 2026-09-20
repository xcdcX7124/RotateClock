#include "brightness.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

void Brightness_Ctrl_Init(void){

    ledc_timer_config_t ledc_cfg={
        .clk_cfg=LEDC_AUTO_CLK,
        .freq_hz=2000,
        .speed_mode=LEDC_LOW_SPEED_MODE,
        .timer_num=LEDC_TIMER_1,
        .duty_resolution=LEDC_TIMER_10_BIT,
    };

    ledc_timer_config(&ledc_cfg);

    ledc_channel_config_t ledc_channel_cfg={
        .channel=LEDC_CHANNEL_1,
        .duty=512,
        .flags.output_invert=0,
        .gpio_num=GPIO_NUM_39,
        .hpoint=0,
        .intr_type=LEDC_INTR_DISABLE,
        .speed_mode=LEDC_LOW_SPEED_MODE,
        .timer_sel=LEDC_TIMER_1,
    };
    ledc_channel_config(&ledc_channel_cfg);
}

void Brightness_duty_Set(uint8_t duty){
    uint32_t PWM_Duty=1024*(duty*0.01);
    ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_1,PWM_Duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_1);
}
