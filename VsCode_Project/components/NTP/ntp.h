#ifndef __NTP_H_
#define __NTP_H_

#include<time.h>

extern time_t timer;
extern struct tm * local_time;

void NTP_Init(void);
void NTP_Get_Time(void);

#endif 
