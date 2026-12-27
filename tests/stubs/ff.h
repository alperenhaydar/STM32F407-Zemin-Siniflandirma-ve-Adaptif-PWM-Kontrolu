/* Host test double. Never include this directory in the target build. */
#include <stdio.h>
typedef unsigned UINT;
typedef int FRESULT;
typedef FILE *FIL;
typedef int FATFS;
enum {FR_OK=0,FR_EXIST=8,FA_WRITE=2,FA_CREATE_NEW=4};
static int short_write;
static int f_mount(FATFS *v,const char *p,int x){return !v||!p||!x;}
static int f_open(FIL *f,const char *p,int mode){
    if(mode!=6)return 1;
    *f=fopen(p+3,"wbx");return *f?0:FR_EXIST;
}
static int f_write(FIL *f,void *buf,UINT n,UINT *done){
    *done=fwrite(buf,1,n-short_write,*f);return FR_OK;
}
static int f_sync(FIL *f){return fflush(*f);}
static int f_close(FIL *f){return fclose(*f);}
