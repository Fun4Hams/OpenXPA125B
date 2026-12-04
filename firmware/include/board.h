/*
 * XPA125B main board (XPA125B-MB V1.03) pin map.
 *
 * Source: main board schematic V1.03 (U8 STM32F103VET6) and the pin states
 * the stock firmware sets up.
 * Full table: ../docs/hardware-map.md
 */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f1xx_hal.h"

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;               /* GPIO_PIN_x mask */
} pin_t;

/* ---- control outputs (stock default in brackets) ------------------------ */
#define PIN_PWR_EN      ((pin_t){GPIOE, GPIO_PIN_3})   /* soft-power latch, 1 = stay on [0, then 1] */
#define PIN_ATU_EN      ((pin_t){GPIOE, GPIO_PIN_4})   /* ATU in-line relay             [0] */
#define PIN_TUNE        ((pin_t){GPIOE, GPIO_PIN_5})   /* ATU tune bridge relay         [0] */
#define PIN_PA_PEN      ((pin_t){GPIOB, GPIO_PIN_1})   /* PA supply + T/R relays        [0] */
#define PIN_SPI_LATCH   ((pin_t){GPIOB, GPIO_PIN_12})  /* relay shift register latch   [1] */
#define PIN_TESTPOINT   ((pin_t){GPIOB, GPIO_PIN_2})   /* BOOT1 net, stock toggles it per ADC pass [0] */

/* ---- inputs (all active low) -------------------------------------------- */
#define PIN_PWR_KEY     ((pin_t){GPIOE, GPIO_PIN_2})   /* power key */
#define PIN_KEY_PA      ((pin_t){GPIOB, GPIO_PIN_9})   /* KEY_00: PA key */
#define PIN_KEY_BAND    ((pin_t){GPIOE, GPIO_PIN_0})   /* KEY_01: BAND key */
#define PIN_KEY_ATU     ((pin_t){GPIOE, GPIO_PIN_1})   /* KEY_02: ATU key */
#define PIN_PTT         ((pin_t){GPIOE, GPIO_PIN_8})   /* PTT from ACC jack */
#define PIN_FAN_SPEED1  ((pin_t){GPIOC, GPIO_PIN_9})   /* fan tacho, floating input */
#define PIN_HW_VARIANT  ((pin_t){GPIOD, GPIO_PIN_8})   /* temperature table strap, pull-up */

/* ---- LCD (ST7565 type, 8080 bus, PD0..PD7 data) -------------------------- */
#define PIN_LCD_BL      ((pin_t){GPIOB, GPIO_PIN_3})   /* backlight [0] (needs JTAG off) */
#define PIN_LCD_CS      ((pin_t){GPIOB, GPIO_PIN_4})   /* [1] */
#define PIN_LCD_RESET   ((pin_t){GPIOB, GPIO_PIN_5})   /* [1] */
#define PIN_LCD_RD      ((pin_t){GPIOB, GPIO_PIN_8})   /* [1] */
#define PIN_LCD_WR      ((pin_t){GPIOC, GPIO_PIN_11})  /* [1] */
#define PIN_LCD_RS      ((pin_t){GPIOC, GPIO_PIN_12})  /* [1] */

/* ---- EEPROM AT24C32 (bit-banged I2C, open drain) ------------------------ */
#define PIN_I2C_SCL     ((pin_t){GPIOB, GPIO_PIN_6})
#define PIN_I2C_SDA     ((pin_t){GPIOB, GPIO_PIN_7})

/*
 * Peripheral pins (mode set in board_init_safe(), owned by their drivers):
 *   PB10/PB11  USART3 TX/RX   -> CAT jack (also used by the vendor XMODEM loader)
 *   PB13/PB15  SPI2 SCK/MOSI  -> BU2152 relay shift registers
 *   PA9/PA10   TIM1 CH2/CH3   -> FAN_PWM / stock backlight PWM (PA10 not connected)
 *   PA4        DAC1           -> ALC output to the radio (left analog = hi-Z)
 */

/* ---- ADC1 scan sequence (identical to stock: 12 ranks, 239.5 cycles) ----- */
enum adc_rank {
    ADC_R_PA0 = 0,      /* ch0  PA0  not routed on V1.03 */
    ADC_R_BAND_VOLT,    /* ch1  PA1  band voltage from the radio */
    ADC_R_PIN_FWD,      /* ch2  PA2  input coupler forward */
    ADC_R_PIN_REV,      /* ch3  PA3  input coupler reflected */
    ADC_R_PA_ISEN,      /* ch5  PA5  PA current sense */
    ADC_R_PA6,          /* ch6  PA6  not routed on V1.03 */
    ADC_R_PA7,          /* ch7  PA7  not routed on V1.03 */
    ADC_R_PA_TEMP,      /* ch8  PB0  PA heatsink temperature */
    ADC_R_PO_REV,       /* ch12 PC2  output coupler reflected */
    ADC_R_PO_FWD,       /* ch13 PC3  output coupler forward */
    ADC_R_ATU_G,        /* ch14 PC4  ATU bridge detector */
    ADC_R_VOLT_IN,      /* ch15 PC5  supply voltage divider */
    ADC_RANKS
};

static inline void pin_set(pin_t p, bool v) { HAL_GPIO_WritePin(p.port, p.pin, v ? GPIO_PIN_SET : GPIO_PIN_RESET); }
static inline bool pin_read(pin_t p)        { return HAL_GPIO_ReadPin(p.port, p.pin) == GPIO_PIN_SET; }

/* PTT: rear ACC pin (active low) OR keyed over CAT (TX1;). Every TX decision
 * (sequencing, measurement, protection) goes through this. */
extern volatile bool board_cat_ptt;
static inline bool ptt_asserted(void) { return board_cat_ptt || !pin_read(PIN_PTT); }

void board_init_safe(void);
void board_power_hold(void);
void board_power_off(void) __attribute__((noreturn));
bool board_pwr_key_pressed(void);

#endif
