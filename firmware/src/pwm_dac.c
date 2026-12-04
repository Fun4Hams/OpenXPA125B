/*
 * TIM1 PWM and DAC.
 *
 * TIM1 timing copied from stock: PSC = 71, ARR = 5000 (~178 Hz), PWM mode 1
 * with preload. CH2 (PA9) = fan, CH3 (PA10) = stock's "backlight" PWM. Both start at 0.
 * PA10 is not connected on board V1.03; CH3 is kept only to match stock.
 * The backlight itself is switched on/off by LCD_BL (PB3).
 *
 * DAC channel 1 (PA4) drives the ALC line to the radio through U9 (gain 2).
 * Stock writes 2730 (~2.0 V, ~4.0 V on the ACC jack = no power reduction)
 * whenever the PA is idle, so the line is never left floating once running.
 */
#include "drivers.h"

static TIM_HandleTypeDef htim1;
static DAC_HandleTypeDef hdac;

bool pwm_init(void)
{
    __HAL_RCC_TIM1_CLK_ENABLE();

    htim1.Instance = TIM1;
    htim1.Init.Prescaler = 71;
    htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim1.Init.Period = PWM_ARR;
    htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim1.Init.RepetitionCounter = 0;
    htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
        return false;

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 0;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    oc.OCIdleState = TIM_OCIDLESTATE_RESET;
    oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    if (HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_2) != HAL_OK ||
        HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_3) != HAL_OK)
        return false;

    return HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2) == HAL_OK &&
           HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_3) == HAL_OK;
}

void pwm_set_fan(uint16_t ccr)
{
    if (ccr > PWM_ARR) ccr = PWM_ARR;
    if (TIM1->CCR2 != ccr)
        TIM1->CCR2 = ccr;
}

uint16_t pwm_get_fan(void)
{
    return (uint16_t)TIM1->CCR2;
}

void backlight_set(uint8_t percent)
{
    if (percent == 0) {
        TIM1->CCR3 = 0;
        pin_set(PIN_LCD_BL, false);
    } else {
        if (percent > 100) percent = 100;
        TIM1->CCR3 = (uint32_t)percent * PWM_ARR / 100U;
        pin_set(PIN_LCD_BL, true);
    }
}

bool dac_init(uint16_t initial)
{
    __HAL_RCC_DAC_CLK_ENABLE();
    hdac.Instance = DAC;
    if (HAL_DAC_Init(&hdac) != HAL_OK)
        return false;

    DAC_ChannelConfTypeDef ch = {0};
    ch.DAC_Trigger = DAC_TRIGGER_NONE;             /* DHR -> output directly */
    ch.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
    if (HAL_DAC_ConfigChannel(&hdac, &ch, DAC_CHANNEL_1) != HAL_OK)
        return false;
    if (HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, initial) != HAL_OK)
        return false;
    return HAL_DAC_Start(&hdac, DAC_CHANNEL_1) == HAL_OK;
}

void dac_set(uint16_t value)
{
    DAC->DHR12R1 = value & 0x0FFFU;
}
