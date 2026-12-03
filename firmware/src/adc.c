/*
 * ADC1: continuous scan of 12 channels into RAM by DMA1 channel 1 (circular).
 * Channel order and sample time (239.5 cycles) are the ones stock uses, so one
 * scan takes 12 x 252 / 10.67 MHz = 283 us (~3.5 kHz). After every scan the
 * transfer-complete interrupt calls the measurement callback, as in stock
 * (HAL_ADC_ConvCpltCallback -> measure, protect, fan).
 */
#include "drivers.h"

static ADC_HandleTypeDef hadc1;
static DMA_HandleTypeDef hdma_adc1;
static volatile uint16_t adc_buf[ADC_RANKS];
static adc_pass_cb_t pass_cb;

static const uint32_t adc_channels[ADC_RANKS] = {
    ADC_CHANNEL_0, ADC_CHANNEL_1, ADC_CHANNEL_2, ADC_CHANNEL_3,
    ADC_CHANNEL_5, ADC_CHANNEL_6, ADC_CHANNEL_7, ADC_CHANNEL_8,
    ADC_CHANNEL_12, ADC_CHANNEL_13, ADC_CHANNEL_14, ADC_CHANNEL_15,
};

bool adc_init(adc_pass_cb_t cb)
{
    pass_cb = cb;
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_ADC1_CLK_ENABLE();

    hdma_adc1.Instance = DMA1_Channel1;
    hdma_adc1.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_adc1.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_adc1.Init.MemInc = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode = DMA_CIRCULAR;
    hdma_adc1.Init.Priority = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK)
        return false;
    __HAL_LINKDMA(&hadc1, DMA_Handle, hdma_adc1);

    hadc1.Instance = ADC1;
    hadc1.Init.ScanConvMode = ADC_SCAN_ENABLE;
    hadc1.Init.ContinuousConvMode = ENABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = ADC_RANKS;
    if (HAL_ADC_Init(&hadc1) != HAL_OK)
        return false;

    ADC_ChannelConfTypeDef ch = {0};
    ch.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
    for (int i = 0; i < ADC_RANKS; i++) {
        ch.Channel = adc_channels[i];
        ch.Rank = (uint32_t)(i + 1);
        if (HAL_ADC_ConfigChannel(&hadc1, &ch) != HAL_OK)
            return false;
    }

    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK)
        return false;

    HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 5, 0);    /* stock priority */
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buf, ADC_RANKS) != HAL_OK)
        return false;
    __HAL_DMA_DISABLE_IT(&hdma_adc1, DMA_IT_HT);      /* only full scans are used */
    return true;
}

void DMA1_Channel1_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc1);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h)
{
    uint16_t snap[ADC_RANKS];
    for (int i = 0; i < ADC_RANKS; i++)
        snap[i] = adc_buf[i];
    if (pass_cb)
        pass_cb(snap);
}

uint16_t adc_raw(enum adc_rank r)
{
    return (r < ADC_RANKS) ? adc_buf[r] : 0;
}
