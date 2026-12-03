/*
 * Board bring-up: puts every pin in the same state as the stock firmware.
 *
 * Same order as stock:
 *   1. JTAG off / SWD on (PB3, PB4 are LCD pins)
 *   2. output levels written first (HAL_GPIO_WritePin),
 *   3. then the pins are switched to output (HAL_GPIO_Init),
 * so an output never drives a wrong level. Pins not listed keep their reset
 * state (floating input), as in stock.
 */
#include "board.h"

static void init_pins(GPIO_TypeDef *port, uint32_t pins, uint32_t mode, uint32_t pull, uint32_t speed)
{
    GPIO_InitTypeDef g = {0};
    g.Pin = pins;
    g.Mode = mode;
    g.Pull = pull;
    g.Speed = speed;
    HAL_GPIO_Init(port, &g);
}

volatile bool board_cat_ptt;

void board_init_safe(void)
{
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    /* 1. SWD stays usable, JTAG pins become GPIO (stock AFIO_MAPR = 0x02000000) */
    __HAL_AFIO_REMAP_SWJ_NOJTAG();

    /* 2. output levels, same values and order as stock */
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5, GPIO_PIN_RESET);   /* PWR_EN, ATU_EN, TUNE */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3, GPIO_PIN_RESET);   /* PA_PEN, BOOT1 tp, LCD_BL */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8 |
                             GPIO_PIN_12 | GPIO_PIN_14, GPIO_PIN_SET);                /* LCD ctl, I2C, latch */
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_11 | GPIO_PIN_12, GPIO_PIN_SET);                /* LCD_WR, LCD_RS */
    HAL_GPIO_WritePin(GPIOD, 0x00FFU, GPIO_PIN_SET);                                  /* LCD data */

    /* 3. modes */
    /* inputs with pull-up: keys, PTT, hardware-variant strap */
    init_pins(GPIOE, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_8, GPIO_MODE_INPUT, GPIO_PULLUP, GPIO_SPEED_FREQ_LOW);
    init_pins(GPIOB, GPIO_PIN_9, GPIO_MODE_INPUT, GPIO_PULLUP, GPIO_SPEED_FREQ_LOW);
    init_pins(GPIOD, GPIO_PIN_8, GPIO_MODE_INPUT, GPIO_PULLUP, GPIO_SPEED_FREQ_LOW);

    /* RF / power control outputs, 2 MHz push-pull, all low */
    init_pins(GPIOE, GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);
    init_pins(GPIOB, GPIO_PIN_1 | GPIO_PIN_3, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);

    /* LCD bus, latch, test point, unused MISO: 50 MHz push-pull */
    init_pins(GPIOB, GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_8 | GPIO_PIN_12 | GPIO_PIN_14,
              GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_HIGH);
    init_pins(GPIOC, GPIO_PIN_11 | GPIO_PIN_12, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_HIGH);
    init_pins(GPIOD, 0x00FFU, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_HIGH);

    /* EEPROM I2C, bit-banged, open drain, released (high) */
    init_pins(GPIOB, GPIO_PIN_6 | GPIO_PIN_7, GPIO_MODE_OUTPUT_OD, GPIO_NOPULL, GPIO_SPEED_FREQ_HIGH);

    /* analog inputs (PA4 = DAC pin stays analog, i.e. not driven) */
    init_pins(GPIOA, 0x00FFU, GPIO_MODE_ANALOG, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);
    init_pins(GPIOB, GPIO_PIN_0, GPIO_MODE_ANALOG, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);
    init_pins(GPIOC, 0x003FU, GPIO_MODE_ANALOG, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);

    /* fan tacho and PC8 floating inputs (TIM8 capture pins in stock, never started) */
    init_pins(GPIOC, GPIO_PIN_8 | GPIO_PIN_9, GPIO_MODE_INPUT, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);

    /* peripheral pins */
    init_pins(GPIOA, GPIO_PIN_9 | GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);       /* TIM1 CH2/CH3 */
    init_pins(GPIOB, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_HIGH);                  /* USART3 TX */
    init_pins(GPIOB, GPIO_PIN_11, GPIO_MODE_INPUT, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW);                   /* USART3 RX */
    init_pins(GPIOB, GPIO_PIN_13 | GPIO_PIN_15, GPIO_MODE_AF_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_HIGH);    /* SPI2 SCK/MOSI */
}

/* Latch the soft-power switch (Q11 -> Q10). Without this the unit switches off
 * as soon as the power key is released. Stock sets it right after init. */
void board_power_hold(void)
{
    pin_set(PIN_PWR_EN, true);
}

bool board_pwr_key_pressed(void)
{
    return !pin_read(PIN_PWR_KEY);
}

/*
 * Shutdown, same sequence as stock: PA_PEN off, wait 1 s, release PWR_EN,
 * wait for the key to be released (it keeps the supply on through D22),
 * then reset in case power is still present.
 */
void board_power_off(void)
{
    pin_set(PIN_PA_PEN, false);
    pin_set(PIN_TUNE, false);
    HAL_Delay(1000);
    pin_set(PIN_PWR_EN, false);
    while (board_pwr_key_pressed()) { }
    HAL_Delay(100);
    NVIC_SystemReset();
}
