/*
 * STM32F407 Discovery (LIS302DL revision) + DRV8833
 * FULL APPLICATION: 400 Hz LIS302DL -> 7 features -> trained 3-class SVM
 *                   -> PWM 75/50/30 -> two forward DC motors.
 *
 * Firmware: STM32CubeIDE HAL (STM32F407VGT6), 168 MHz from internal HSI PLL.
 * PD12 / TIM4_CH1 -> DRV8833 AIN1    PD13 / TIM4_CH2 -> DRV8833 BIN1
 * DRV8833 AIN2 and BIN2 -> GND, nSLEEP -> 3.3V, VM -> regulated 5 V.
 * GND of motor battery/driver MUST connect to MCU GND.
 * PE3 -> LIS302DL CS  PA5/6/7 -> SPI1  PE0 <- LIS302DL INT1 DRDY.
 * PA0 = blue USER button: stop both motors, latched until reset.
 * PD14 = RED LED: fault indicator; PD12/13 onboard LEDs also carry PWM.
 *
 * Important: Onboard LIS3DSH (WHO_AM_I=0x3F) != LIS302DL (0x3B).
 * Firmware halts safely on wrong sensor or missing interrupt data.
 * 21-run model (data/PROVENANCE.md). Physical performance is
 * not independently verified. SPI2 CS, SCK, MISO, MOSI: PB12..PB15.
 */

#include "stm32f4xx_hal.h"
#include "run_log.h"
#include "svm_model.h"
#include "svm_features.h"
#include "speed_calibration.h"
#include <stdint.h>
#include <stddef.h>

/* Register map for LIS302DL */
#define LIS_REG_WHOAMI           0x0FU
#define LIS_REG_CTRL1            0x20U
#define LIS_REG_CTRL3            0x22U
#define LIS_REG_OUT_X            0x29U /* burst X (29), Y (2B), Z (2D) */
#define LIS_REG_OUT_Z            0x2DU
#define LIS_WHOAMI_EXPECTED      0x3BU
#define LIS_CTRL1_400HZ_8G       0xE7U
#define LIS_CTRL3_INT1_DRDY      0x04U

#define PWM_FAST                 75U
#define PWM_MEDIUM               50U
#define PWM_SLOW                 30U
#define PWM_RAMP_INTERVAL_MS     20U
#define PWM_RAMP_INCREMENT        1U
#define WARMUP_MS              3000U
#define SENSOR_TIMEOUT_MS       100U
#define SENSOR_RING_LEN        2048U /* Must be power of two >=400+200 */
#define MAX_SPI_BUSY_EVENTS       5U
#define CLASS_VOTES_REQUIRED      2U

SPI_HandleTypeDef hspi1;
TIM_HandleTypeDef htim4;

/* Debug: STM32CubeIDE Live Expressions. */
volatile uint8_t  g_lis_id = 0U;
volatile uint32_t g_sample_total = 0U;
volatile uint16_t g_sampling_rate_hz = 0U;
volatile uint32_t g_spi_busy_events = 0U;
volatile uint8_t  g_fault = 0U; /* 1=init,2=SPI,3=no data,4=overrun,5=SVM,6=button,7=SD */
volatile uint8_t  g_pwm_left_pct = 0U;
volatile uint8_t  g_pwm_right_pct = 0U;
volatile uint8_t  g_pwm_target_pct = 0U;
volatile int8_t   g_class_index = -1; /* sklearn: 0=PARKE,1=CAKIL,2=KUM */
volatile uint8_t  g_surface = 0U; /* 0=unknown,1=PARKE,2=KUM,3=CAKIL */
volatile uint32_t g_prediction_count = 0U;
volatile uint32_t g_inference_time_us = 0U;
volatile float    g_vibration_rms_g = 0.0f;
volatile float    g_features[SVM_N_FEATURES] = {0};
volatile float    g_estimated_wheel_kmh = -1.0f;

/* SPSC ring: SPI IRQ writes; main copies historical 400 samples. */
static volatile int8_t s_ring[SENSOR_RING_LEN];
static volatile uint32_t s_write_total = 0U;
static volatile uint32_t s_last_sample_ms = 0U;
static volatile uint8_t s_spi_active = 0U;
static volatile uint8_t s_motor_pwm_started = 0U;
/* Multi-byte read (MS bit6): 0x29..0x2D contains X, reserved, Y, reserved, Z.
 * Reading all THREE enabled axes is REQUIRED to deassert INT1/DRDY.
 * If only OUT_Z is read, INT1 can stay high and EXTI stops firing! */
static uint8_t s_spi_tx[6] = { (uint8_t)(0x80U | 0x40U | LIS_REG_OUT_X), 0, 0, 0, 0, 0 };
static uint8_t s_spi_rx[6];

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_TIM4_Init(void);
static HAL_StatusTypeDef LIS_WriteReg(uint8_t reg, uint8_t val);
static HAL_StatusTypeDef LIS_ReadReg(uint8_t reg, uint8_t *val);
static HAL_StatusTypeDef LIS_ReadAllAxesBurst(uint8_t *z);
static void PWM_SetBoth(uint8_t percent);
static void Fatal(uint8_t code);
static uint8_t SurfaceFromModel(int model_class);

/* Warning: GPIO, EXTI and SPI interrupts are owned by stm32f4xx_it.c.
 * See EXTI0_IRQHandler/SPI1_IRQHandler in that companion file. */

static HAL_StatusTypeDef LIS_ReadAllAxesBurst(uint8_t *z)
{
    uint8_t rx[6]={0};
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_RESET);
    HAL_StatusTypeDef status=HAL_SPI_TransmitReceive(&hspi1,s_spi_tx,rx,6U,30U);
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
    if (status==HAL_OK && z!=NULL) *z=rx[5];
    return status;
}

static void PWM_SetBoth(uint8_t percent)
{
    if (percent > 100U) percent=100U;
    if (!s_motor_pwm_started || g_fault) percent=0U;
    uint32_t ticks = __HAL_TIM_GET_AUTORELOAD(&htim4) + 1U;
    uint32_t cmp = (ticks * (uint32_t)percent) / 100U;
    if (s_motor_pwm_started) {
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, cmp);
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, cmp);
    }
    g_pwm_left_pct=percent;
    g_pwm_right_pct=percent;
}

static void Fatal(uint8_t code)
{
    g_fault = code;
    g_pwm_target_pct=0U;
    PWM_SetBoth(0U);
    /* 400Hz SPI / EXTI remains enabled but this loop keeps both PWM outputs off. */
    for (;;) {
        PWM_SetBoth(0U);
        HAL_GPIO_TogglePin(GPIOD, GPIO_PIN_14);
        HAL_Delay(200U);
    }
}

static HAL_StatusTypeDef LIS_WriteReg(uint8_t reg, uint8_t value)
{
    uint8_t tx[2]={ (uint8_t)(reg&0x3FU), value };
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_RESET);
    HAL_StatusTypeDef st=HAL_SPI_Transmit(&hspi1,tx,2U,30U);
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
    return st;
}

static HAL_StatusTypeDef LIS_ReadReg(uint8_t reg, uint8_t *value)
{
    uint8_t tx[2]={ (uint8_t)(reg|0x80U), 0x00U };
    uint8_t rx[2]={0U,0U};
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_RESET);
    HAL_StatusTypeDef st=HAL_SPI_TransmitReceive(&hspi1,tx,rx,2U,30U);
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
    if (st==HAL_OK && value!=NULL) *value=rx[1];
    return st;
}

/* Sensor DRDY rising: issue 6-byte asynchronous SPI burst X/Y/Z.
 * The interrupt remains short; FFT and SVM NEVER execute in ISR. */
void HAL_GPIO_EXTI_Callback(uint16_t gpio_pin)
{
    if (gpio_pin!=GPIO_PIN_0 || g_fault) return;
    if (s_spi_active || hspi1.State != HAL_SPI_STATE_READY) {
        ++g_spi_busy_events;
        if (g_spi_busy_events > MAX_SPI_BUSY_EVENTS) {
            g_fault=2U;
            PWM_SetBoth(0U);
        }
        return;
    }
    s_spi_active=1U;
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_RESET);
    if (HAL_SPI_TransmitReceive_IT(&hspi1,s_spi_tx,s_spi_rx,6U)!=HAL_OK) {
        HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
        s_spi_active=0U;
        g_fault=2U;
        PWM_SetBoth(0U);
    }
}

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi->Instance != SPI1) return;
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
    s_spi_active=0U;
    if (g_fault) return;
    Log_Push((int8_t)s_spi_rx[1],(int8_t)s_spi_rx[3],(int8_t)s_spi_rx[5],
             g_pwm_left_pct,g_class_index);
    uint32_t pos=s_write_total;
    s_ring[pos & (SENSOR_RING_LEN-1U)] = (int8_t)s_spi_rx[5];
    s_write_total=pos+1U;
    g_sample_total=s_write_total;
    s_last_sample_ms=HAL_GetTick();
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi->Instance!=SPI1) return;
    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
    s_spi_active=0U;
    g_fault=2U;
    PWM_SetBoth(0U);
}

static uint8_t SurfaceFromModel(int cls)
{
    if (cls==0) return 1U; /* parke */
    if (cls==2) return 2U; /* kum */
    if (cls==1) return 3U; /* cakil */
    return 0U;
}

int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_SPI1_Init();
    MX_TIM4_Init();
    SVM_Features_Init();
    if (!Log_Open()) Fatal(7U);

    if (HAL_TIM_PWM_Start(&htim4,TIM_CHANNEL_1)!=HAL_OK) Fatal(1U);
    if (HAL_TIM_PWM_Start(&htim4,TIM_CHANNEL_2)!=HAL_OK) Fatal(1U);
    s_motor_pwm_started=1U;
    PWM_SetBoth(0U);

    /* Verify the actual accelerometer variant before any motor motion. */
    uint8_t sensor_id=0U;
    if (LIS_ReadReg(LIS_REG_WHOAMI,&sensor_id)!=HAL_OK) Fatal(1U);
    g_lis_id=sensor_id;
    if (g_lis_id != LIS_WHOAMI_EXPECTED) Fatal(1U);
    if (LIS_WriteReg(LIS_REG_CTRL3,0x00U)!=HAL_OK) Fatal(1U);
    if (LIS_WriteReg(LIS_REG_CTRL1,LIS_CTRL1_400HZ_8G)!=HAL_OK) Fatal(1U);
    HAL_Delay(20U);
    uint8_t verify=0U;
    if (LIS_ReadReg(LIS_REG_CTRL1,&verify)!=HAL_OK || verify!=LIS_CTRL1_400HZ_8G) Fatal(1U);

    /* Enable data-ready pin route on the sensor, clear the current sample,
     * then enable PE0 interrupt. */
    if (LIS_WriteReg(LIS_REG_CTRL3,LIS_CTRL3_INT1_DRDY)!=HAL_OK) Fatal(1U);
    if (LIS_ReadAllAxesBurst(&verify)!=HAL_OK) Fatal(1U);
    __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);

    /* DWT 168-MHz cycle counter: measure actual inference elapsed cycles. */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT=0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    const uint32_t begin_ms=HAL_GetTick();
    uint32_t last_pwm_step_ms=begin_ms;
    uint32_t last_rate_ms=begin_ms;
    uint32_t last_rate_count=0U;
    uint32_t next_window_end=0U;
    int last_candidate=-1;
    uint8_t votes=0U;
    int8_t z_window[SVM_N_SAMPLES];
    float feat[SVM_N_FEATURES];

    for (;;) {
        uint32_t now=HAL_GetTick();
        if (g_fault) Fatal(g_fault);

        /* On-board blue button is an immediate, latched manual stop. */
        if (HAL_GPIO_ReadPin(GPIOA,GPIO_PIN_0)==GPIO_PIN_SET) Fatal(6U);
        if (Log_Full()) {
            HAL_NVIC_DisableIRQ(EXTI0_IRQn);
            g_pwm_target_pct=0U;
            PWM_SetBoth(0U);
            g_estimated_wheel_kmh=0;
            if (g_spi_busy_events || g_fault) Fatal(2U);
            if (!Log_Save()) Fatal(7U);
            for (;;) { HAL_Delay(100U); } /* reset to arm another run */
        }
        if (s_write_total==0U) {
            if ((uint32_t)(now-begin_ms)>SENSOR_TIMEOUT_MS) Fatal(3U);
        } else if ((uint32_t)(HAL_GetTick()-s_last_sample_ms)>SENSOR_TIMEOUT_MS) Fatal(3U);

        /* Delay motor start until basic 400Hz sensing confirmed. */
        if (g_pwm_target_pct==0U && (uint32_t)(now-begin_ms)>300U && s_write_total>=50U)
            g_pwm_target_pct=FIXED_PWM ? FIXED_PWM : PWM_FAST;

        /* One percent duty per 20 ms, both channels always identical. */
        if ((uint32_t)(now-last_pwm_step_ms)>=PWM_RAMP_INTERVAL_MS) {
            last_pwm_step_ms=now;
            uint8_t duty=g_pwm_left_pct;
            if (duty<g_pwm_target_pct) duty+=PWM_RAMP_INCREMENT;
            if (duty>g_pwm_target_pct) duty-=PWM_RAMP_INCREMENT;
            PWM_SetBoth(duty);
            g_estimated_wheel_kmh=Speed_EstimatedWheelKmh(duty);
        }

        if ((uint32_t)(now-last_rate_ms)>=1000U) {
            uint32_t count=s_write_total;
            g_sampling_rate_hz=(uint16_t)((count-last_rate_count)*1000U/(now-last_rate_ms));
            last_rate_count=count;
            last_rate_ms=now;
        }

        /* Wait until the soft-start PWM and physical system have settled. */
        if (FIXED_PWM || (uint32_t)(now-begin_ms)<WARMUP_MS) continue;
        if (next_window_end==0U) next_window_end=s_write_total+SVM_N_SAMPLES;

        uint32_t available=s_write_total;
        if (available<next_window_end) continue;
        if (available-next_window_end> SENSOR_RING_LEN-SVM_N_SAMPLES) Fatal(4U);

        /* Only this 400-byte copy is atomic; the expensive features/SVM
         * are computed with EXTI/SPI interrupts enabled. */
        uint32_t primask=__get_PRIMASK();
        __disable_irq();
        available=s_write_total;
        if (available-next_window_end> SENSOR_RING_LEN-SVM_N_SAMPLES) {
            __set_PRIMASK(primask);
            Fatal(4U);
        }
        uint32_t start=next_window_end-SVM_N_SAMPLES;
        for (uint32_t n=0U;n<SVM_N_SAMPLES;n++)
            z_window[n]=s_ring[(start+n)&(SENSOR_RING_LEN-1U)];
        __set_PRIMASK(primask);
        next_window_end+=200U; /* 50% overlap, one update per 0.5 s */

        uint32_t cycles_before=DWT->CYCCNT;
        if (SVM_Features_FromRawZ(z_window,feat)!=0) Fatal(5U);
        int cls=svm_predict_from_features(feat);
        uint32_t cycles_after=DWT->CYCCNT;
        g_inference_time_us=(cycles_after-cycles_before)/168U;
        if (cls<0) Fatal(5U);
        g_prediction_count++;
        g_class_index=(int8_t)cls;
        g_vibration_rms_g=feat[0];
        for (unsigned k=0U;k<SVM_N_FEATURES;k++) g_features[k]=feat[k];

        if (cls==last_candidate) {
            if (votes<255U) ++votes;
        } else {
            votes=1U;
            last_candidate=cls;
        }
        if (votes>=CLASS_VOTES_REQUIRED) {
            g_surface=SurfaceFromModel(cls);
            g_pwm_target_pct=(uint8_t)pwm_target_from_svm_class(cls);
        }
    }
}

static void SystemClock_Config(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    RCC_OscInitTypeDef osc={0};
    osc.OscillatorType=RCC_OSCILLATORTYPE_HSI;
    osc.HSIState=RCC_HSI_ON;
    osc.HSICalibrationValue=RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState=RCC_PLL_ON;
    osc.PLL.PLLSource=RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM=16U;
    osc.PLL.PLLN=336U;
    osc.PLL.PLLP=RCC_PLLP_DIV2;
    osc.PLL.PLLQ=7U;
    if (HAL_RCC_OscConfig(&osc)!=HAL_OK) Fatal(1U);

    RCC_ClkInitTypeDef clk={0};
    clk.ClockType=RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|
                  RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource=RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider=RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider=RCC_HCLK_DIV4;
    clk.APB2CLKDivider=RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clk,FLASH_LATENCY_5)!=HAL_OK) Fatal(1U);
}

static void MX_GPIO_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    GPIO_InitTypeDef io={0};

    io.Pin=GPIO_PIN_5|GPIO_PIN_6|GPIO_PIN_7;
    io.Mode=GPIO_MODE_AF_PP; io.Pull=GPIO_NOPULL;
    io.Speed=GPIO_SPEED_FREQ_VERY_HIGH; io.Alternate=GPIO_AF5_SPI1;
    HAL_GPIO_Init(GPIOA,&io);

    HAL_GPIO_WritePin(GPIOE,GPIO_PIN_3,GPIO_PIN_SET);
    io.Pin=GPIO_PIN_3; io.Mode=GPIO_MODE_OUTPUT_PP;
    io.Pull=GPIO_NOPULL; io.Speed=GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOE,&io);

    /* INT1/DRDY of onboard LIS302DL to PE0. */
    io.Pin=GPIO_PIN_0; io.Mode=GPIO_MODE_IT_RISING;
    io.Pull=GPIO_NOPULL; io.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOE,&io);
    HAL_NVIC_SetPriority(EXTI0_IRQn,1U,0U);
    /* Enabled only after register configuration and clearing first sample. */

    io.Pin=GPIO_PIN_12|GPIO_PIN_13; io.Mode=GPIO_MODE_AF_PP;
    io.Pull=GPIO_NOPULL; io.Speed=GPIO_SPEED_FREQ_HIGH;
    io.Alternate=GPIO_AF2_TIM4;
    HAL_GPIO_Init(GPIOD,&io);

    io.Pin=GPIO_PIN_14; io.Mode=GPIO_MODE_OUTPUT_PP;
    io.Pull=GPIO_NOPULL; io.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOD,&io);
    HAL_GPIO_WritePin(GPIOD,GPIO_PIN_14,GPIO_PIN_RESET);

    io.Pin=GPIO_PIN_0; io.Mode=GPIO_MODE_INPUT;
    io.Pull=GPIO_PULLDOWN; io.Speed=GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA,&io);
}

static void MX_SPI1_Init(void)
{
    __HAL_RCC_SPI1_CLK_ENABLE();
    hspi1.Instance=SPI1;
    hspi1.Init.Mode=SPI_MODE_MASTER;
    hspi1.Init.Direction=SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize=SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity=SPI_POLARITY_HIGH;
    hspi1.Init.CLKPhase=SPI_PHASE_2EDGE; /* Mode 3 */
    hspi1.Init.NSS=SPI_NSS_SOFT;
    hspi1.Init.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_64; /* 84/64=1.3125MHz */
    hspi1.Init.FirstBit=SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode=SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation=SPI_CRCCALCULATION_DISABLE;
    hspi1.Init.CRCPolynomial=7U;
    if (HAL_SPI_Init(&hspi1)!=HAL_OK) Fatal(1U);
    HAL_NVIC_SetPriority(SPI1_IRQn,2U,0U);
    HAL_NVIC_EnableIRQ(SPI1_IRQn);
}

static void MX_TIM4_Init(void)
{
    __HAL_RCC_TIM4_CLK_ENABLE();
    htim4.Instance=TIM4;
    htim4.Init.Prescaler=0U;
    htim4.Init.CounterMode=TIM_COUNTERMODE_UP;
    htim4.Init.Period=4199U; /* TIM4 84MHz / 4200 = 20kHz PWM */
    htim4.Init.ClockDivision=TIM_CLOCKDIVISION_DIV1;
    htim4.Init.AutoReloadPreload=TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_PWM_Init(&htim4)!=HAL_OK) Fatal(1U);
    TIM_OC_InitTypeDef oc={0};
    oc.OCMode=TIM_OCMODE_PWM1;
    oc.Pulse=0U;
    oc.OCPolarity=TIM_OCPOLARITY_HIGH;
    oc.OCFastMode=TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim4,&oc,TIM_CHANNEL_1)!=HAL_OK) Fatal(1U);
    if (HAL_TIM_PWM_ConfigChannel(&htim4,&oc,TIM_CHANNEL_2)!=HAL_OK) Fatal(1U);
}
