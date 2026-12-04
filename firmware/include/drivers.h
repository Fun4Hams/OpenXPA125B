#ifndef DRIVERS_H
#define DRIVERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "board.h"

/* USART3 / CAT port, interrupt driven ring buffers */
bool uart_init(uint32_t baud);
int  uart_getc(void);                         /* -1 if empty */
void uart_write(const char *s, size_t n);
void uart_puts(const char *s);
bool uart_tx_idle(void);

/* ADC1 continuous scan with DMA, 12 ranks (see enum adc_rank).
 * cb is called from the DMA interrupt after every complete scan
 * (about 3.5 kHz, like stock) with a stable copy of the 12 samples. */
typedef void (*adc_pass_cb_t)(const uint16_t raw[ADC_RANKS]);
bool adc_init(adc_pass_cb_t cb);
uint16_t adc_raw(enum adc_rank r);

/* DAC channel 1 (PA4): ALC output to the radio */
bool dac_init(uint16_t initial);
void dac_set(uint16_t value);                  /* 12 bit, safe from IRQ */

/* TIM1 PWM: fan on CH2 (PA9); CH3 (PA10) mirrors stock's backlight PWM,
 * but PA10 is not connected on V1.03, so only PB3 (LCD_BL) has an effect */
#define PWM_ARR 5000U
bool pwm_init(void);
void pwm_set_fan(uint16_t ccr);                /* 0..PWM_ARR */
uint16_t pwm_get_fan(void);                    /* current CCR2 */
void backlight_set(uint8_t percent);           /* stock: 90 % (PA10, n.c.), PB3 on; 0 = PB3 off */

#endif
