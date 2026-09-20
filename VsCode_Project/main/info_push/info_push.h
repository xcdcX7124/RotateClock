#ifndef __INFO_PUSH_H_
#define __INFO_PUSH_H_

#include <stdint.h>

extern uint8_t Manual_Brightness;
extern uint8_t AutoBrightness_State;
extern uint8_t Buzzer_Once;
extern uint8_t Buzzer_Muti;
extern uint8_t Buzzer_State;

void Info_Push_Sync(void);
void Info_Push_Weather(void);
void Info_Get_Action(void);


#endif
