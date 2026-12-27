/* Single-volume FatFs R0.15 diskio, SDHC/SDXC in SPI mode, 512-byte blocks.
 * Use a preformatted FAT32 card. Does not implement partitioning / formatting.
 * Protocol reference: https://elm-chan.org/docs/mmc/mmc_e.html */
#include "stm32f4xx_hal.h"
#include "ff.h"
#include "diskio.h"
#include <string.h>
static SPI_HandleTypeDef bus;
static DSTATUS status=STA_NOINIT;
static int error;
static uint8_t dummy[512],sink[512];
static void cs(int high){
    HAL_GPIO_WritePin(GPIOB,GPIO_PIN_12,high?GPIO_PIN_SET:GPIO_PIN_RESET);
}
static uint8_t byte_spi(uint8_t tx){
    uint8_t rx=255;
    if(!error && HAL_SPI_TransmitReceive(&bus,&tx,&rx,1,20)!=HAL_OK) error=1;
    return rx;
}
static void release(void){cs(1); byte_spi(255);}
static int ready(void){
    uint32_t t=HAL_GetTick();
    do {if(byte_spi(255)==255) return !error;} while(!error && HAL_GetTick()-t<1000U);
    return 0;
}
static uint8_t cmd(uint8_t c,uint32_t arg){
    release(); cs(0);
    if(!ready()) return 255;
    byte_spi((uint8_t)(0x40|c));
    for(int shift=24;shift>=0;shift-=8) byte_spi((uint8_t)(arg>>shift));
    byte_spi(c==0?0x95:c==8?0x87:1);
    for(int i=0;i<10;i++){
        uint8_t v=byte_spi(255);
        if(!(v&128)) return v;
    }
    return 255;
}
static uint32_t reply(void){
    uint32_t r=0;
    for(int i=0;i<4;i++) r=(r<<8)|byte_spi(255);
    return r;
}
DSTATUS disk_status(BYTE drive){return drive?STA_NOINIT:status;}
DSTATUS disk_initialize(BYTE drive){
    if(drive) return STA_NOINIT;
    status=STA_NOINIT;error=0;
    __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_SPI2_CLK_ENABLE();
    cs(1);
    GPIO_InitTypeDef io={0};
    io.Pin=GPIO_PIN_12;io.Mode=GPIO_MODE_OUTPUT_PP;io.Pull=GPIO_PULLUP;
    io.Speed=GPIO_SPEED_FREQ_HIGH; HAL_GPIO_Init(GPIOB,&io);
    io.Pin=GPIO_PIN_13|GPIO_PIN_14|GPIO_PIN_15;
    io.Mode=GPIO_MODE_AF_PP;io.Alternate=GPIO_AF5_SPI2; HAL_GPIO_Init(GPIOB,&io);
    bus.Instance=SPI2;
    bus.Init.Mode=SPI_MODE_MASTER;bus.Init.Direction=SPI_DIRECTION_2LINES;
    bus.Init.DataSize=SPI_DATASIZE_8BIT;bus.Init.CLKPolarity=SPI_POLARITY_LOW;
    bus.Init.CLKPhase=SPI_PHASE_1EDGE;bus.Init.NSS=SPI_NSS_SOFT;
    bus.Init.FirstBit=SPI_FIRSTBIT_MSB;bus.Init.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_128;
    bus.Init.TIMode=SPI_TIMODE_DISABLE;bus.Init.CRCCalculation=SPI_CRCCALCULATION_DISABLE;
    bus.Init.CRCPolynomial=7;
    if(HAL_SPI_Init(&bus)!=HAL_OK) return status;
    memset(dummy,255,sizeof dummy);
    HAL_Delay(10);
    for(int i=0;i<12;i++) byte_spi(255);
    uint32_t t=HAL_GetTick();
    while(cmd(0,0)!=1) if(error||HAL_GetTick()-t>500U) goto fail;
    if(cmd(8,0x1AA)!=1 || (reply()&0xfff)!=0x1aa) goto fail;
    t=HAL_GetTick();
    for(;;){
        if(cmd(55,0)>1) goto fail;
        uint8_t r=cmd(41,0x40000000);
        if(!r) break;
        if(r!=1 || HAL_GetTick()-t>2000U) goto fail;
    }
    if(cmd(58,0)!=0 || (reply()&0xc0000000U)!=0xc0000000U) goto fail;
    release();
    bus.Init.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_8;
    if(!error && HAL_SPI_Init(&bus)==HAL_OK) status=0;
    return status;
fail:
    release();return status;
}
static int token(void){
    uint32_t t=HAL_GetTick();
    do{
        uint8_t v=byte_spi(255);
        if(v!=255) return v==0xfe;
    }while(!error && HAL_GetTick()-t<500U);
    return 0;
}
DRESULT disk_read(BYTE drive,BYTE *buf,LBA_t sector,UINT count){
    if(disk_status(drive)) return RES_NOTRDY;
    if(!count||!buf) return RES_PARERR;
    while(count--){
        if(cmd(17,sector++) || !token() ||
           HAL_SPI_TransmitReceive(&bus,dummy,buf,512,100)!=HAL_OK) goto fail;
        byte_spi(255);byte_spi(255);release();buf+=512;
        if(error) goto fail;
    }
    return RES_OK;
fail:
    release();status=STA_NOINIT;return RES_ERROR;
}
DRESULT disk_write(BYTE drive,const BYTE *buf,LBA_t sector,UINT count){
    if(disk_status(drive)) return RES_NOTRDY;
    if(!count||!buf) return RES_PARERR;
    while(count--){
        if(cmd(24,sector++)||!ready()) goto fail;
        byte_spi(0xfe);
        if(HAL_SPI_TransmitReceive(&bus,(uint8_t*)buf,sink,512,100)!=HAL_OK) goto fail;
        byte_spi(255);byte_spi(255);
        if((byte_spi(255)&31)!=5 || !ready()) goto fail;
        release();buf+=512;
        if(error) goto fail;
    }
    return RES_OK;
fail:
    release();status=STA_NOINIT;return RES_ERROR;
}
DRESULT disk_ioctl(BYTE drive,BYTE op,void *ptr){
    if(disk_status(drive)) return RES_NOTRDY;
    if(op==CTRL_SYNC){
        cs(0);int ok=ready();release();return ok&&!error?RES_OK:RES_ERROR;
    }
    if(!ptr) return RES_PARERR;
    if(op==GET_SECTOR_SIZE){*(WORD*)ptr=512;return RES_OK;}
    if(op==GET_SECTOR_COUNT){
        if(cmd(9,0)||!token()){release();return RES_ERROR;}
        uint8_t csd[16];
        for(int i=0;i<16;i++) csd[i]=byte_spi(255);
        byte_spi(255);byte_spi(255);release();
        if(error || (csd[0]>>6)!=1) return RES_ERROR;
        DWORD n=((DWORD)(csd[7]&63)<<16)|((DWORD)csd[8]<<8)|csd[9];
        *(LBA_t*)ptr=(n+1U)*1024U;return RES_OK;
    }
    return RES_PARERR;
}
