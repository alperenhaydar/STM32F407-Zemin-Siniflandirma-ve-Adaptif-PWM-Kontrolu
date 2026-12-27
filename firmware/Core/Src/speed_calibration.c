#include "speed_calibration.h"
/* No slip compensation. No data during transitions outside the three points. */
float Speed_EstimatedWheelKmh(uint8_t pwm) {
    float rpm;
    switch (pwm) {
        case 0: return 0;
        case 30: rpm=RPM_30; break;
        case 50: rpm=RPM_50; break;
        case 75: rpm=RPM_75; break;
        default: return -1;
    }
    return 0.00006f * 3.14159265f * WHEEL_DIAMETER_MM * rpm;
}
