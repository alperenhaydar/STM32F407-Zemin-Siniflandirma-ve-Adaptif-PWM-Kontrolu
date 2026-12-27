#ifndef RUN_LOG_H
#define RUN_LOG_H
#include <stdint.h>
/* One surface per recording. Set before building. */
#ifndef LOG_SURFACE
#define LOG_SURFACE "UNLABELED"
#endif
#define LOG_COUNT 3200U
/* Set to 30, 50 or 75 for a fixed duty acquisition. 0 selects SVM. */
#ifndef FIXED_PWM
#define FIXED_PWM 0
#endif
#if FIXED_PWM!=0 && FIXED_PWM!=30 && FIXED_PWM!=50 && FIXED_PWM!=75
#error Unsupported fixed duty
#endif
int Log_Open(void);
void Log_Push(int8_t x,int8_t y,int8_t z,uint8_t duty,int8_t cls);
int Log_Full(void);
int Log_Save(void);
extern volatile uint32_t log_rows;
extern volatile uint8_t log_saved;
#endif
