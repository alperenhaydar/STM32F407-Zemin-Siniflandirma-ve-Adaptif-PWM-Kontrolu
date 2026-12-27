#include "../firmware/Core/Src/sd_spi2.c"
#include <assert.h>
static int selected,n,phase,read_pos,size,fail_tx;
static BYTE packet[6],answer[10],memory[2][512];
static unsigned address;
void HAL_GPIO_WritePin(int port,int pin,int state){
    assert(port==GPIOB && pin==GPIO_PIN_12);
    selected=state==GPIO_PIN_RESET;
    if(!selected)n=phase=read_pos=size=0;
}
int HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h,BYTE *tx,BYTE *rx,int len,int timeout){
    assert(h->Instance==SPI2 && timeout>0);
    if(fail_tx)return 1;
    memset(rx,255,len);
    if(!selected)return 0;
    if(len==512){
        assert(address<2);
        if(phase==17)memcpy(rx,memory[address],512);
        else {assert(phase==25);memcpy(memory[address],tx,512);}
        phase=phase==25?26:0;return 0;
    }
    if(read_pos<size){*rx=answer[read_pos++];return 0;}
    if(phase==24){if(*tx==254)phase=25;return 0;}
    if(phase>=26){if(phase++==28){*rx=5;phase=0;}return 0;}
    if(!n && *tx==255)return 0;
    packet[n++]=*tx;
    if(n<6)return 0;
    n=0;
    int op=packet[0]&63;
    address=packet[4];read_pos=0;size=1;memset(answer,0,sizeof answer);
    switch(op){
        case 0:case 55:answer[0]=1;break;
        case 8:answer[0]=1;answer[3]=1;answer[4]=170;size=5;break;
        case 41:break;
        case 58:answer[1]=192;size=5;break;
        case 17:answer[1]=254;size=2;phase=17;break;
        case 24:phase=24;break;
        default:assert(0);
    }
    return 0;
}
int main(void){
    BYTE x[1024],y[1024];
    memset(x,42,512);memset(x+512,88,512);
    assert(disk_initialize(0)==0);
    assert(disk_write(0,x,0,2)==RES_OK);
    assert(disk_ioctl(0,CTRL_SYNC,NULL)==RES_OK);
    assert(disk_read(0,y,0,2)==RES_OK && !memcmp(x,y,1024));
    fail_tx=1;
    assert(disk_read(0,y,0,1)==RES_ERROR && disk_status(0));
    puts("Mock SDHC initialization, sector read/write and bus error OK");
}
