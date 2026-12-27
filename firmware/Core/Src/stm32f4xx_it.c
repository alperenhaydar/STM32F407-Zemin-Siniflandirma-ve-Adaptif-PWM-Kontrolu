/* Replace generated file ONLY if there are no other custom interrupt handlers.
 * Alternatively merge EXTI0_IRQHandler and SPI1_IRQHandler into the existing file.
 * SysTick is required for HAL_Delay(), HAL_GetTick(). */
#include "stm32f4xx_hal.h"
extern SPI_HandleTypeDef hspi1;

void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
}

void SPI1_IRQHandler(void)
{
    HAL_SPI_IRQHandler(&hspi1);
}

void SysTick_Handler(void)
{
    HAL_IncTick();
    HAL_SYSTICK_IRQHandler();
}

void NMI_Handler(void) { while (1) {} }
void HardFault_Handler(void) { while (1) {} }
void MemManage_Handler(void) { while (1) {} }
void BusFault_Handler(void) { while (1) {} }
void UsageFault_Handler(void) { while (1) {} }
void SVC_Handler(void) {}
void DebugMon_Handler(void) {}
void PendSV_Handler(void) {}
