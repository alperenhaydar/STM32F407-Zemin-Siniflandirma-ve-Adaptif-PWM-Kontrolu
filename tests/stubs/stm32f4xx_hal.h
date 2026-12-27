/* Mock SPI2 bus for host-side protocol tests. */
#include <stdint.h>
typedef struct { int Pin,Mode,Pull,Speed,Alternate; } GPIO_InitTypeDef;
typedef struct { int Instance; struct { int Mode,Direction,DataSize,CLKPolarity,CLKPhase,NSS,
FirstBit,BaudRatePrescaler,TIMode,CRCCalculation,CRCPolynomial; } Init;} SPI_HandleTypeDef;
enum {HAL_OK,GPIOB,GPIO_PIN_12,GPIO_PIN_13,GPIO_PIN_14,GPIO_PIN_15,GPIO_PIN_SET,GPIO_PIN_RESET,
GPIO_MODE_OUTPUT_PP,GPIO_PULLUP,GPIO_SPEED_FREQ_HIGH,GPIO_MODE_AF_PP,GPIO_AF5_SPI2,SPI2,
SPI_MODE_MASTER,SPI_DIRECTION_2LINES,SPI_DATASIZE_8BIT,SPI_POLARITY_LOW,SPI_PHASE_1EDGE,
SPI_NSS_SOFT,SPI_FIRSTBIT_MSB,SPI_BAUDRATEPRESCALER_128,SPI_TIMODE_DISABLE,
SPI_CRCCALCULATION_DISABLE,SPI_BAUDRATEPRESCALER_8};
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_SPI2_CLK_ENABLE() ((void)0)
#define HAL_GPIO_Init(port,p) ((void)(p))
#define HAL_SPI_Init(h) HAL_OK
#define HAL_Delay(t) ((void)0)
static uint32_t HAL_GetTick(void){static uint32_t t;return ++t;}
void HAL_GPIO_WritePin(int port,int pin,int state);
int HAL_SPI_TransmitReceive(SPI_HandleTypeDef*,uint8_t*,uint8_t*,int,int);
