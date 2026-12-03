#ifndef SYSTEM_H
#define SYSTEM_H

#include <stdbool.h>
#include "stm32f1xx_hal.h"

#define SYSCLK_HZ   64000000UL     /* HSI/2 x16, same as stock */

/* Clock tree identical to stock (returns false if the PLL failed and
 * the MCU stays on HSI 8 MHz). */
bool system_clock_config(void);

#endif
