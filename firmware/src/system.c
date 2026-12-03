/*
 * Clock tree identical to stock:
 *   PLL source HSI/2, x16 -> SYSCLK 64 MHz, AHB /1, APB1 /2 (32 MHz),
 *   APB2 /1 (64 MHz), ADC /6, flash 2 wait states. No crystal is fitted.
 */
#include <stdbool.h>
#include "system.h"

bool system_clock_config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    RCC_PeriphCLKInitTypeDef pclk = {0};

    /* The bootloader may already run from the PLL; HAL refuses to
     * reconfigure a PLL that is the system clock, so go back to HSI first. */
    if (HAL_RCC_DeInit() != HAL_OK)
        return false;

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI_DIV2;
    osc.PLL.PLLMUL = RCC_PLL_MUL16;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
        return false;

    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK)
        return false;

    pclk.PeriphClockSelection = RCC_PERIPHCLK_ADC;
    pclk.AdcClockSelection = RCC_ADCPCLK2_DIV6;
    return HAL_RCCEx_PeriphCLKConfig(&pclk) == HAL_OK;
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}
