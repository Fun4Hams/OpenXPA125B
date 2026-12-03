/*
 * OpenXPA125B main loop.
 *
 * Init order:
 *   1. HAL_Init()         - SysTick 1 ms
 *   2. board_init_safe()  - every pin to the stock firmware's idle state
 *   3. board_power_hold() - latch the soft-power switch (PWR_EN) early
 *   4. clock to 64 MHz, relays released (LPF 6 like stock), EEPROM,
 *      DAC at 2730 (no ALC reduction), fan PWM 0 %, measurement, settings,
 *      ADC scan (measurement + protection run in its DMA interrupt),
 *      CAT UART, display
 * PA_PEN, ATU_EN and TUNE stay low until the control loop decides otherwise.
 *
 * Scheduling (single thread, like the stock tasks' periods):
 *   keys every 25 ms, control (amp_admin) every 20 ms, display every 100 ms,
 *   CAT continuously. A tune blocks amp_admin for a few seconds; the display,
 *   keys and CAT keep running through the idle hook.
 *
 * The stock FT-817 radio polling on the CAT jack is intentionally not ported.
 */
#include "amp.h"
#include "board.h"
#include "cat.h"
#include "config.h"
#include "drivers.h"
#include "eeprom.h"
#include "keys.h"
#include "meas.h"
#include "relay.h"
#include "system.h"
#include "ui.h"

static uint32_t t_keys, t_ui;

static void background(void)
{
    uint32_t now = HAL_GetTick();
    if ((uint32_t)(now - t_keys) >= 25u) {
        t_keys = now;
        keys_scan();
    }
    if ((uint32_t)(now - t_ui) >= 100u) {
        t_ui = now;
        ui_tick();
    }
    cat_poll();
}

/* Init failure: keep everything idle, stay powered so the key still works. */
static void init_failed(void)
{
    bool armed = false;
    uint32_t t_down = 0;

    pin_set(PIN_PA_PEN, false);
    pin_set(PIN_ATU_EN, false);
    pin_set(PIN_TUNE, false);
    for (;;) {
        bool down = board_pwr_key_pressed();
        if (!armed) {
            armed = !down;
        } else if (!down) {
            t_down = 0;
        } else if (t_down == 0) {
            t_down = HAL_GetTick() | 1u;
        } else if ((uint32_t)(HAL_GetTick() - t_down) >= 1500u) {
            board_power_off();
        }
    }
}

int main(void)
{
    HAL_Init();
    board_init_safe();
    board_power_hold();

    if (!system_clock_config())
        init_failed();

    if (!relay_init())
        init_failed();
    eeprom_init();
    if (!dac_init(DAC_ALC_IDLE) || !pwm_init())
        init_failed();
    meas_init();
    amp_init();
    if (!adc_init(meas_pass) || !uart_init(CAT_BAUD))
        init_failed();
    ui_init();
    amp_set_idle_hook(background);

    uint32_t t_admin = HAL_GetTick();
    for (;;) {
        background();
        uint32_t now = HAL_GetTick();
        if ((uint32_t)(now - t_admin) >= 20u) {
            t_admin = now;
            amp_admin();
        }
    }
}
