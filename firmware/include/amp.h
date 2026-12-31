/*
 * Amplifier control: settings, band selection, TX sequencing, keys and ATU.
 * Runs every 20 ms, like the stock control task. Measurement/protection live in meas.c (ADC interrupt).
 */
#ifndef AMP_H
#define AMP_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { AMP_OK = 0, AMP_RANGE, AMP_NOT_IMPL, AMP_BUSY } amp_result_t;

#define BAND_COUNT 11     /* 160 80 60 40 30 20 17 15 12 10 6 */

typedef enum {
    TUNE_NONE = 0,
    TUNE_OK = 1,          /* stock state 1 */
    TUNE_RUNNING = 2,     /* stock state 2 */
    TUNE_FAILED = 3,      /* stock state 3 (metric > 650) */
    TUNE_ABORTED = 4,     /* input power >= 10 W, nothing done */
    TUNE_NO_CARRIER = 5,  /* no (or lost) carrier, nothing stored; not in stock */
} tune_state_t;

/* Fault / warning flags reported by CAT ST; bits 0,1,3,4,5,6 = stock fault word */
enum {
    AMP_F_HIGH_REVERSE  = 1u << 0,   /* trip  */
    AMP_F_HIGH_SWR      = 1u << 1,   /* trip  */
    AMP_F_HIGH_POWER    = 1u << 2,   /* warning: Pout > 110 W (stock display limit) */
    AMP_F_OVER_CURRENT  = 1u << 3,   /* trip  */
    AMP_F_LOW_EFF       = 1u << 4,   /* trip  */
    AMP_F_ALC_LOST      = 1u << 5,   /* trip  */
    AMP_F_OVER_DRIVE    = 1u << 6,   /* trip  */
    AMP_F_OVER_TEMP     = 1u << 7,   /* warning: T > 70 degC (stock display limit) */
    AMP_F_STALL         = 1u << 8,   /* trip, not in stock: control loop or measurement stopped */
};

typedef enum {
    MTR_ALC = 0,        /* ALC output, DAC counts (2730 = no reduction) */
    MTR_SWR_IN,         /* x100 */
    MTR_SWR_OUT,        /* x100 */
    MTR_PWR_IN,         /* 0.1 W, forward */
    MTR_PWR_OUT,        /* 0.1 W, forward */
    MTR_TEMP,           /* 0.1 degC */
    MTR_CURRENT,        /* 0.01 A */
    MTR_VOLTAGE,        /* 0.01 V */
    MTR_COUNT
} meter_t;

void amp_init(void);                   /* load settings from EEPROM, apply */
void amp_admin(void);                  /* call every 20 ms */

const char *amp_band_name(int band);
int  amp_band(void);                   /* 0..10 */
bool amp_band_auto(void);
bool amp_pa_on(void);                  /* PA ON setting */
bool amp_pa_active(void);              /* PA_PEN currently driven */
bool amp_atu_on(void);
bool amp_tx(void);                     /* debounced PTT */
bool amp_tuning(void);
tune_state_t amp_tune_state(void);
uint32_t amp_tune_metric(void);
uint32_t amp_atu_word(void);           /* current band's stored word, 0 if none */
bool amp_atu_mem_valid(void);

/* ATU memory of any band by relay number (see relay_atu_encode). Setting it
 * stores to EEPROM and, for the band in use, switches the relays at once.
 * Refused while tuning, and while keyed unless the PA setting is off and the
 * drive is below 10 W (the tuner's own limit for switching under RF). */
typedef struct {
    bool valid;
    uint8_t type, l, c;
} atu_setting_t;
amp_result_t amp_atu_mem_get(int band, atu_setting_t *s);
amp_result_t amp_atu_mem_set(int band, const atu_setting_t *s);   /* !valid = erase */

/* Live setting: switches the relays without storing, for the band in use only
 * (AMP_RANGE for any other). It replaces the stored match, also when keying,
 * until !valid is set, the band changes, a tune search starts, a match is
 * stored or erased for this band, or the power goes off. Refused like
 * amp_atu_mem_set. The getter returns the band; !valid = none. */
int amp_atu_live_get(atu_setting_t *s);
amp_result_t amp_atu_live_set(int band, const atu_setting_t *s);

amp_result_t amp_set_pa(bool on);
amp_result_t amp_set_atu(bool on);
amp_result_t amp_request_tune(void);

/* CAT keying: same effect as the rear PTT input (either one keys the amp).
 * TX1 must be repeated within the timeout or the amp drops back to RX. */
#define AMP_CAT_TO_MIN 1
#define AMP_CAT_TO_MAX 600
amp_result_t amp_cat_tx(bool on);       /* true = key / refresh */
bool amp_cat_tx_active(void);
int  amp_cat_timeout(void);             /* seconds */
amp_result_t amp_set_cat_timeout(int s);   /* runs at the next admin pass */
amp_result_t amp_set_band_mode(bool automatic);
amp_result_t amp_set_band(int band);   /* switches to MANUAL */

/* LCD backlight on/off (LCD_BL on PB3), stored in EEPROM 0x014 */
bool amp_backlight_on(void);
void amp_backlight_apply(void);         /* drive the outputs from the setting */
amp_result_t amp_set_backlight(bool on);

bool amp_meter(meter_t m, int32_t *value);
uint32_t amp_flags(void);

void amp_set_idle_hook(void (*hook)(void));   /* called during long blocking work (tune) */

#endif
