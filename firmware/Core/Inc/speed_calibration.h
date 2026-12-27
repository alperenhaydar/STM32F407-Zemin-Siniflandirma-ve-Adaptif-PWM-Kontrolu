#ifndef SPEED_CALIBRATION_H
#define SPEED_CALIBRATION_H
#include <stdint.h>
#define WHEEL_DIAMETER_MM 65.0f
/* Nominal values only. Replace with turns * 60 / seconds after measurement. */
#define RPM_30 60.0f
#define RPM_50 100.0f
#define RPM_75 150.0f
float Speed_EstimatedWheelKmh(uint8_t pwm);
#endif
