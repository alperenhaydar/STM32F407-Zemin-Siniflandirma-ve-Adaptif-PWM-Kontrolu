#include "../firmware/Core/Src/run_log.c"
#include "speed_calibration.h"
#include <assert.h>
#include <math.h>
int main(void){
    assert(Log_Open());
    assert(!Log_Save());
    for(int i=0;i<3201;i++)Log_Push(-128,127,13,75,-1);
    assert(log_rows==3200 && Log_Save() && log_saved);
    assert(Log_Open());
    for(int i=0;i<3200;i++)Log_Push(0,0,0,30,1);
    short_write=1;
    assert(!Log_Save() && !log_saved);
    assert(fabsf(Speed_EstimatedWheelKmh(75)-1.83783f)<0.0001f);
    return 0;
}
