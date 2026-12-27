/* Capture in RAM. No filesystem operations from the SPI1 interrupt. */
#include "run_log.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>
typedef struct { int8_t x,y,z; uint8_t duty; int8_t cls; } Sample;
static volatile Sample records[LOG_COUNT];
static FATFS volume;
static FIL file;
static char path[20],block[1024];
volatile uint32_t log_rows;
volatile uint8_t log_saved;
static int flush(UINT len) {
    UINT actual=0;
    return f_write(&file,block,len,&actual)==FR_OK && actual==len;
}
int Log_Open(void) {
    if(f_mount(&volume,"0:",1)!=FR_OK) return 0;
    for(unsigned i=1;i<=9999;i++) {
        snprintf(path,sizeof path,"0:/RUN%04u.TXT",i);
        FRESULT fr=f_open(&file,path,FA_WRITE|FA_CREATE_NEW);
        if(fr==FR_EXIST) continue;
        if(fr!=FR_OK) return 0;
        log_rows=0; log_saved=0;
        return 1;
    }
    return 0;
}
void Log_Push(int8_t x,int8_t y,int8_t z,uint8_t duty,int8_t cls) {
    uint32_t i=log_rows;
    if(i>=LOG_COUNT) return;
    records[i]=(Sample){x,y,z,duty,cls};
    log_rows=i+1;
}
int Log_Full(void) { return log_rows==LOG_COUNT; }
int Log_Save(void) {
    if(!Log_Full()) return 0;
    const char *header="run_id\tzemin_gercek\tmode\tornek_no\tax_raw_int8\tay_raw_int8\taz_raw_int8\tpwm_sol_pct\tpwm_sag_pct\tclass_index\r\n";
    UINT used=(UINT)strlen(header);
    memcpy(block,header,used);
    int ok=1;
    for(unsigned i=0;i<LOG_COUNT && ok;i++) {
        Sample r=records[i];
        char line[128];
        int n=snprintf(line,sizeof line,"%.7s\t%s\t%s\t%u\t%d\t%d\t%d\t%u\t%u\t%d\r\n",
            path+3,LOG_SURFACE,FIXED_PWM?"FIXED":"SVM",i+1,r.x,r.y,r.z,
            (unsigned)r.duty,(unsigned)r.duty,r.cls);
        if(n<=0 || n>=(int)sizeof line) { ok=0; break; }
        if(used+(UINT)n>sizeof block) {
            if(!flush(used)) {ok=0; break;}
            used=0;
        }
        memcpy(block+used,line,(size_t)n);
        used+=(UINT)n;
    }
    if(ok) ok=flush(used) && f_sync(&file)==FR_OK;
    if(f_close(&file)!=FR_OK) ok=0;
    log_saved=(uint8_t)ok;
    return ok;
}
