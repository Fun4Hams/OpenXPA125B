/*
 * Amplifier control, runs every 20 ms and behaves like the stock firmware:
 *   init         settings from EEPROM, defaults, ATU relay state
 *   loop         keys, TX sequencing, band select, LPF, ATU memory
 *   TX sequence  PTT debounce, PA_PEN, ATU on first TX cycle
 *   band select  frozen in TX, MANUAL band or band voltage (AUTO)
 *   band voltage (int)(adc / 156 + 0.3) - 1, clamped to 0..10
 *   tune         masks per band, search, store ATU memory
 *
 * Differences to stock (all on the safe side):
 *   - PA_PEN is only raised when exactly one LPF relay is selected and the
 *     protection has no latched fault.
 *   - the ATU memory is only applied at boot when it is marked valid (0xAA);
 *     stock applies band 0's bytes unconditionally.
 *   - a tune switches the ATU setting on, because it leaves ATU_EN on (as
 *     stock does) and the display would otherwise show ATU OFF.
 *   - a band without a stored match gets all ATU relays released; stock leaves
 *     the previous band's L/C in line.
 *   - a tune needs a carrier, and only a successful tune is stored; stock also
 *     stores failed tunes, and without RF takes the zero reading for a match.
 *   - a tune measures the all-relays-off setting first and keeps it if it is
 *     good enough; stock usually stops before it gets there.
 *   - the drive check before a tune waits for the measurement; at PTT stock
 *     checks while the readings are still blanked to 0.
 *   - the control loop and the measurement interrupt watch each other: if
 *     either stops, PA_PEN drops and stays off until PTT is released.
 *   - a live ATU setting (CAT AP) can take the place of the stored match until
 *     the band changes, a tune runs or a match is stored. It is never stored.
 *   - the stock FT-817 polling on the CAT jack and the boot-time "hold PWR"
 *     service mode are not ported.
 */
#include <string.h>
#include "amp.h"
#include "atu.h"
#include "board.h"
#include "drivers.h"
#include "eeprom.h"
#include "keys.h"
#include "meas.h"
#include "relay.h"

/* band table: name and LPF bank */
static const struct {
    char name[5];
    uint8_t lpf;
} bands[BAND_COUNT] = {
    {"160m", 0}, {"80m", 1}, {"60m", 2}, {"40m", 2}, {"30m", 3}, {"20m", 3},
    {"17m", 4},  {"15m", 4}, {"12m", 5}, {"10m", 5}, {"6m", 6},
};

/* EEPROM settings, same order and meaning as stock */
enum { CFG_MODE = 0, CFG_BAND, CFG_PA, CFG_ATU, CFG_COUNT };
static int32_t cfg[CFG_COUNT];
#define MODE_MANUAL 0
#define MODE_AUTO   1

static int band = 10;
static int last_band = -1;
static bool ptt;  /* debounced */
static bool ptt_sample, ptt_phase;
static bool first_pa = true;
static bool first_atu = true;
static bool pa_active;
static bool ignore_band_release;
static bool pwr_released;
static int  bv_sample;
static bool bv_phase;
static uint8_t atu_mem[4];
static bool atu_live;          /* atu_live_word is used instead of atu_mem */
static uint32_t atu_live_word;

static volatile bool tuning;
static volatile bool tune_req;
static tune_state_t tune_state;
static uint32_t tune_metric;

static void (*idle_hook)(void);

/* CAT keying (TX1;) with a safety timeout, stored at EEPROM 0x010 (seconds).
 * The stock firmware does not use that address. */
#define EE_ADDR_CAT_TO   0x010u
#define CAT_TO_DEFAULT   10
static int32_t cat_to_s = CAT_TO_DEFAULT;
static uint32_t cat_tx_t0;

/* LCD backlight on/off, stored at EEPROM 0x014 (1 = on, 0 = off). Stock does
 * not use that address; anything else (erased 0xFFFFFFFF) means on, which is
 * what stock always does. */
#define EE_ADDR_BACKLIGHT 0x014u
#define BACKLIGHT_PERCENT 90u           /* stock TIM1 CH3 value (PA10, n.c.) */
static int32_t backlight = 1;

static void cat_tx_check(void)
{
    if (board_cat_ptt &&
        (uint32_t)(HAL_GetTick() - cat_tx_t0) >= (uint32_t)cat_to_s * 1000u)
        board_cat_ptt = false;          /* not refreshed in time: back to RX */
}

/* ---- helpers ------------------------------------------------------------- */
/* Mutual supervision with the measurement interrupt. It drops the PA when the
 * calls to meas_control_alive() stop; here the PA drops when its passes stop,
 * since the protection runs in it. Latched until PTT is released. */
#define MEAS_LOST_MS 100u              /* ~350 passes */
static bool meas_lost;

static void supervise(void)
{
    static uint32_t last_pass, t_pass;
    uint32_t p = meas_passes(), now = HAL_GetTick();

    meas_control_alive();
    if (p != last_pass) {
        last_pass = p;
        t_pass = now;
    } else if ((uint32_t)(now - t_pass) >= MEAS_LOST_MS) {
        meas_lost = true;
        pin_set(PIN_PA_PEN, false);
    }
}

static void wait_ms(uint32_t ms)
{
    uint32_t t0 = HAL_GetTick();
    while ((uint32_t)(HAL_GetTick() - t0) < ms) {
        cat_tx_check();                 /* also while a tune blocks */
        supervise();
        if (idle_hook)
            idle_hook();
    }
}

static void cfg_save(int idx)
{
    uint8_t b[4];
    memcpy(b, &cfg[idx], 4);           /* little endian int32, like stock */
    eeprom_write((uint16_t)(EE_ADDR_SETTINGS + 4u * (unsigned)idx), b, 4);
}

static void atu_mem_load(int b)
{
    if (!eeprom_read((uint16_t)(EE_ADDR_ATU_MEM + 4u * (unsigned)b), atu_mem, 4))
        atu_mem[0] = 0;
}

static uint32_t atu_mem_word(void)
{
    return ((uint32_t)atu_mem[1] << 16) | ((uint32_t)atu_mem[2] << 8) | atu_mem[3];
}

/* the live setting, else the band's stored match, or straight through if there
 * is none */
static void atu_apply(void)
{
    if (atu_live)
        relay_apply_atu_word(atu_live_word);
    else if (atu_mem[0] == ATU_MEM_VALID)
        relay_apply_atu_word(atu_mem_word());
    else
        relay_clear_atu();
}

static void pa_enable(void)
{
    if (relay_lpf_valid() && meas_faults() == 0 && !meas_lost) {
        pa_active = true;
        pin_set(PIN_PA_PEN, true);
    }
}

static void pa_disable(void)
{
    pa_active = false;
    pin_set(PIN_PA_PEN, false);
}

/* ---- tune ---------------------------------------------------- */
#define TUNE_CARRIER_W   0.5f
#define TUNE_BLANK_MS    160u     /* RF readings are blanked for ~140 ms after PTT */
#define TUNE_WAIT_PTT    300u     /* automatic tune at PTT: delays the PA */
#define TUNE_WAIT_MANUAL 2000u    /* key or CAT: time to start the carrier */

static bool wait_carrier(uint32_t timeout)
{
    uint32_t t0 = HAL_GetTick(), dt;
    bool keyed = ptt_asserted();
    while ((dt = HAL_GetTick() - t0) < timeout) {
        wait_ms(5);
        if (keyed && !ptt_asserted())
            return false;
        if (dt >= TUNE_BLANK_MS && meas.pin_fwd >= TUNE_CARRIER_W)
            return true;
    }
    return false;
}

static void tune(uint32_t carrier_timeout)
{
    tuning = true;
    tune_state = TUNE_RUNNING;
    meas_set_tuning(true);
    wait_ms(10);
    pa_disable();

    if (!wait_carrier(carrier_timeout)) {
        tune_state = TUNE_NO_CARRIER;
    } else if (meas.pin_fwd + meas.pin_rev >= 10.0f) {
        tune_state = TUNE_ABORTED;     /* too much drive for the tune bridge */
    } else {
        atu_live = false;              /* the search moves the relays from here on */
        pin_set(PIN_TUNE, true);
        pin_set(PIN_ATU_EN, true);
        /* stock leaves ATU_EN on after a tune; make the setting (and the
         * ATU icon) say so instead of showing OFF with the tuner in line */
        if (cfg[CFG_ATU] != 1) {
            cfg[CFG_ATU] = 1;
            cfg_save(CFG_ATU);
        }
        switch (band) {
        case 0: case 1: case 3: relay_set_masks(0xFF, 0xFF); break;
        case 5:                 relay_set_masks(0x7C, 0xF8); break;
        case 7:                 relay_set_masks(0x78, 0xF8); break;
        default:                relay_set_masks(0x78, 0xF0); break;
        }

        atu_result_t r;
        bool ok = atu_search(&r, wait_ms);
        tune_metric = r.metric;
        tune_state = ok ? TUNE_OK : r.metric >= ATU_NO_CARRIER ? TUNE_NO_CARRIER : TUNE_FAILED;

        if (ok && cfg[CFG_PA] && ptt)
            pa_enable();

        if (ok) {
            uint32_t w = relay_word();
            atu_mem[0] = ATU_MEM_VALID;
            atu_mem[1] = (uint8_t)(w >> 16);
            atu_mem[2] = (uint8_t)(w >> 8);
            atu_mem[3] = (uint8_t)w;
            eeprom_write((uint16_t)(EE_ADDR_ATU_MEM + 4u * (unsigned)band), atu_mem, 4);
        } else {
            atu_apply();               /* previous match, or straight through */
        }

        wait_ms(100);
        pin_set(PIN_TUNE, false);
    }
    wait_ms(100);
    meas_set_tuning(false);
    tuning = false;
}

/* ---- TX sequencing ------------------------------------------ */
static void tx_seq(void)
{
    bool s = ptt_asserted();
    if (!ptt_phase) {
        ptt_sample = s;
        ptt_phase = true;
    } else {
        if (s == ptt_sample)
            ptt = s;
        ptt_phase = false;
    }

    if (!ptt) {
        pa_disable();
        meas_lost = false;             /* set again at once if still stopped */
        first_pa = true;
        first_atu = true;
        return;
    }

    if (first_atu) {
        first_atu = false;
        if (cfg[CFG_ATU] == 1) {
            if (!atu_live && atu_mem[0] != ATU_MEM_VALID) {
                tune(TUNE_WAIT_PTT);
                keys_flush();
            } else {
                atu_apply();
                pin_set(PIN_ATU_EN, true);
            }
        }
    }
    if (cfg[CFG_PA] && first_pa) {
        first_pa = false;
        pa_enable();
    }
}

/* ---- band selection ------------------------------ */
static int band_from_voltage(void)
{
    int b = (int)((float)adc_raw(ADC_R_BAND_VOLT) / 156.0f + 0.3f) - 1;
    if (b > 10) b = 10;
    if (b < 0) b = 0;
    return b;
}

static void band_select(void)
{
    if (ptt) {
        bv_phase = false;
        bv_sample = 0;
        return;
    }
    if (cfg[CFG_MODE] == MODE_MANUAL && cfg[CFG_BAND] >= 0 && cfg[CFG_BAND] < BAND_COUNT) {
        bv_phase = false;
        bv_sample = 0;
        band = cfg[CFG_BAND];
        return;
    }
    if (!bv_phase) {
        bv_sample = band_from_voltage();
        bv_phase = true;
    } else {
        if (band_from_voltage() == bv_sample)
            band = bv_sample;
        bv_phase = false;
    }
}

/* ---- keys -------------------------------------------- */
static void handle_keys(void)
{
    if (!pwr_released && !board_pwr_key_pressed())
        pwr_released = true;

    key_msg_t k;
    if (!keys_get(&k))
        return;

    if (k.type == KEV_LONG && k.mask == KEY_ATU) {
        tune(TUNE_WAIT_MANUAL);
        keys_flush();
    }
    if (k.type == KEV_REPEAT && k.mask == KEY_PWR && pwr_released) {
        pa_disable();
        board_power_off();                 /* 1 s, PWR_EN low, reset */
    }
    if (ptt)
        return;

    if (k.type == KEV_LONG) {
        if (k.mask == KEY_BAND) {
            cfg[CFG_MODE] = cfg[CFG_MODE] ? MODE_MANUAL : MODE_AUTO;
            cfg_save(CFG_MODE);
        }
        ignore_band_release = true;
        keys_flush();
    }
    if (k.type == KEV_PRESS && k.mask == KEY_PA) {
        cfg[CFG_PA] ^= 1;
        cfg_save(CFG_PA);
    }
    if (k.type == KEV_RELEASE && k.mask == KEY_BAND) {
        if (ignore_band_release) {
            ignore_band_release = false;
        } else if (cfg[CFG_MODE] == MODE_MANUAL) {
            cfg[CFG_BAND] = (cfg[CFG_BAND] + 1) % BAND_COUNT;
            band = cfg[CFG_BAND];
            cfg_save(CFG_BAND);
        }
    }
    if (k.type == KEV_RELEASE && k.mask == KEY_ATU) {
        cfg[CFG_ATU] = cfg[CFG_ATU] == 1 ? 0 : 1;
        pin_set(PIN_ATU_EN, cfg[CFG_ATU] == 1);
        cfg_save(CFG_ATU);
    }
}

/* ---- public ---------------------------------------------------------------- */
void amp_init(void)
{
    for (int i = 0; i < CFG_COUNT; i++) {
        uint8_t b[4];
        if (eeprom_read((uint16_t)(EE_ADDR_SETTINGS + 4u * (unsigned)i), b, 4))
            memcpy(&cfg[i], b, 4);
        else
            cfg[i] = -1;               /* forces the default below */
    }
    if (cfg[CFG_MODE] < 0 || cfg[CFG_MODE] > 1) {
        cfg[CFG_MODE] = MODE_AUTO;
        cfg[CFG_BAND] = 10;
        cfg_save(CFG_BAND);
        cfg_save(CFG_MODE);
    }
    if (cfg[CFG_BAND] < 0 || cfg[CFG_BAND] >= BAND_COUNT) {
        cfg[CFG_BAND] = 10;
        cfg_save(CFG_BAND);
    }
    if (cfg[CFG_ATU] < 0 || cfg[CFG_ATU] > 1) {
        cfg[CFG_ATU] = 1;
        cfg_save(CFG_ATU);
    }
    if (cfg[CFG_PA] < 0 || cfg[CFG_PA] > 1) {
        cfg[CFG_PA] = 0;
        cfg_save(CFG_PA);
    }

    atu_mem_load(0);
    if (atu_mem[0] == ATU_MEM_VALID)
        relay_apply_atu_word(atu_mem_word());
    pin_set(PIN_ATU_EN, cfg[CFG_ATU] == 1);
    uint8_t b[4];
    if (eeprom_read(EE_ADDR_CAT_TO, b, 4))
        memcpy(&cat_to_s, b, 4);
    if (cat_to_s < AMP_CAT_TO_MIN || cat_to_s > AMP_CAT_TO_MAX)
        cat_to_s = CAT_TO_DEFAULT;
    if (eeprom_read(EE_ADDR_BACKLIGHT, b, 4))
        memcpy(&backlight, b, 4);
    if (backlight != 0)
        backlight = 1;
    board_cat_ptt = false;

    pwr_released = false;
    last_band = -1;
    meas_set_pa_on(cfg[CFG_PA] != 0);
}

void amp_admin(void)
{
    cat_tx_check();
    supervise();
    handle_keys();

    if (tune_req) {
        tune_req = false;
        tune(TUNE_WAIT_MANUAL);
        keys_flush();
    }

    tx_seq();
    band_select();

    uint8_t lpf = bands[band].lpf;
    if (relay_get_lpf() != lpf && !pa_active)
        relay_set_lpf(lpf);

    if (last_band != band) {
        last_band = band;
        atu_live = false;
        atu_mem_load(band);
        atu_apply();
    }
    meas_set_pa_on(cfg[CFG_PA] != 0);
}

const char *amp_band_name(int b) { return (b >= 0 && b < BAND_COUNT) ? bands[b].name : "?"; }
int  amp_band(void)          { return band; }
bool amp_band_auto(void)     { return cfg[CFG_MODE] == MODE_AUTO; }
bool amp_pa_on(void)         { return cfg[CFG_PA] != 0; }
bool amp_pa_active(void)     { return pa_active && pin_read(PIN_PA_PEN); }
bool amp_atu_on(void)        { return cfg[CFG_ATU] == 1; }
bool amp_tx(void)            { return ptt; }
bool amp_tuning(void)        { return tuning || tune_req; }
tune_state_t amp_tune_state(void) { return tune_req ? TUNE_RUNNING : tune_state; }
uint32_t amp_tune_metric(void)    { return tune_metric; }
bool amp_atu_mem_valid(void) { return atu_mem[0] == ATU_MEM_VALID; }
uint32_t amp_atu_word(void)  { return amp_atu_mem_valid() ? atu_mem_word() : 0; }
void amp_set_idle_hook(void (*hook)(void)) { idle_hook = hook; }

amp_result_t amp_atu_mem_get(int b, atu_setting_t *s)
{
    uint8_t m[4];
    if (b < 0 || b >= BAND_COUNT) return AMP_RANGE;
    if (!eeprom_read((uint16_t)(EE_ADDR_ATU_MEM + 4u * (unsigned)b), m, 4))
        return AMP_NOT_IMPL;
    s->valid = m[0] == ATU_MEM_VALID;
    relay_atu_decode(((uint32_t)m[1] << 16) | ((uint32_t)m[2] << 8) | m[3],
                     &s->type, &s->l, &s->c);
    return AMP_OK;
}

/* never switch the relays under PA power; low drive is fine, as in a tune */
static bool atu_locked(void)
{
    return amp_tuning() || pa_active ||
           ((ptt || ptt_asserted()) &&
            (cfg[CFG_PA] || meas.pin_fwd + meas.pin_rev >= 10.0f));
}

int amp_atu_live_get(atu_setting_t *s)
{
    s->valid = atu_live;
    relay_atu_decode(atu_live_word, &s->type, &s->l, &s->c);
    return last_band >= 0 ? last_band : band;
}

amp_result_t amp_atu_live_set(int b, const atu_setting_t *s)
{
    /* last_band: the band whose match is loaded. If the band is just changing,
     * the next control pass would drop the setting again. */
    if (b < 0 || b >= BAND_COUNT || b != last_band || b != band) return AMP_RANGE;
    if (!s->valid && !atu_live) return AMP_OK;     /* nothing to end */
    if (atu_locked()) return AMP_BUSY;
    atu_live = s->valid;
    if (s->valid)
        atu_live_word = relay_atu_encode(s->type, s->l, s->c);
    atu_apply();
    return AMP_OK;
}

amp_result_t amp_atu_mem_set(int b, const atu_setting_t *s)
{
    if (b < 0 || b >= BAND_COUNT) return AMP_RANGE;
    if (atu_locked()) return AMP_BUSY;

    uint16_t addr = (uint16_t)(EE_ADDR_ATU_MEM + 4u * (unsigned)b);
    uint8_t m[4] = {0xFF, 0xFF, 0xFF, 0xFF};       /* erased */
    if (s->valid) {
        /* like stock, the stored word includes the band's LPF bit */
        uint32_t w = relay_atu_encode(s->type, s->l, s->c) | (1UL << (11 - bands[b].lpf));
        m[0] = ATU_MEM_VALID;
        m[1] = (uint8_t)(w >> 16);
        m[2] = (uint8_t)(w >> 8);
        m[3] = (uint8_t)w;
    }
    if (!eeprom_write(addr, m, 4))
        return AMP_NOT_IMPL;
    if (b == last_band) {                          /* band in use */
        memcpy(atu_mem, m, 4);
        atu_live = false;                          /* the stored one counts now */
        atu_apply();
    }
    return AMP_OK;
}

amp_result_t amp_set_pa(bool on)
{
    if (tuning) return AMP_BUSY;
    if (ptt && on != (cfg[CFG_PA] != 0)) return AMP_BUSY;   /* stock ignores the key in TX */
    cfg[CFG_PA] = on ? 1 : 0;
    cfg_save(CFG_PA);
    return AMP_OK;
}

amp_result_t amp_set_atu(bool on)
{
    if (tuning) return AMP_BUSY;
    if (ptt && on != (cfg[CFG_ATU] == 1)) return AMP_BUSY;
    cfg[CFG_ATU] = on ? 1 : 0;
    pin_set(PIN_ATU_EN, on);
    cfg_save(CFG_ATU);
    return AMP_OK;
}

amp_result_t amp_cat_tx(bool on)
{
    if (on) {
        cat_tx_t0 = HAL_GetTick();      /* key or refresh */
        board_cat_ptt = true;
    } else {
        board_cat_ptt = false;
    }
    return AMP_OK;
}

bool amp_cat_tx_active(void) { return board_cat_ptt; }
int  amp_cat_timeout(void)   { return (int)cat_to_s; }

amp_result_t amp_set_cat_timeout(int s)
{
    if (s < AMP_CAT_TO_MIN || s > AMP_CAT_TO_MAX) return AMP_RANGE;
    cat_to_s = s;
    uint8_t b[4];
    memcpy(b, &cat_to_s, 4);
    eeprom_write(EE_ADDR_CAT_TO, b, 4);
    return AMP_OK;
}

bool amp_backlight_on(void) { return backlight != 0; }

void amp_backlight_apply(void)
{
    backlight_set(backlight ? BACKLIGHT_PERCENT : 0u);
}

amp_result_t amp_set_backlight(bool on)
{
    backlight = on ? 1 : 0;
    amp_backlight_apply();
    uint8_t b[4];
    memcpy(b, &backlight, 4);
    eeprom_write(EE_ADDR_BACKLIGHT, b, 4);
    return AMP_OK;
}

amp_result_t amp_request_tune(void)
{
    if (tuning || tune_req) return AMP_BUSY;
    tune_req = true;
    return AMP_OK;
}

amp_result_t amp_set_band_mode(bool automatic)
{
    if (tuning || ptt) return AMP_BUSY;
    cfg[CFG_MODE] = automatic ? MODE_AUTO : MODE_MANUAL;
    cfg_save(CFG_MODE);
    return AMP_OK;
}

amp_result_t amp_set_band(int b)
{
    if (b < 0 || b >= BAND_COUNT) return AMP_RANGE;
    if (tuning || ptt) return AMP_BUSY;
    cfg[CFG_BAND] = b;
    cfg_save(CFG_BAND);
    if (cfg[CFG_MODE] != MODE_MANUAL) {
        cfg[CFG_MODE] = MODE_MANUAL;
        cfg_save(CFG_MODE);
    }
    return AMP_OK;
}

bool amp_meter(meter_t m, int32_t *v)
{
    switch (m) {
    case MTR_ALC:     *v = (int32_t)meas.alc_out; break;
    case MTR_SWR_IN:  *v = (int32_t)(meas.swr_in * 100.0f + 0.5f); break;
    case MTR_SWR_OUT: *v = (int32_t)(meas.swr_out * 100.0f + 0.5f); break;
    case MTR_PWR_IN:  *v = (int32_t)(meas.pin_fwd * 10.0f + 0.5f); break;
    case MTR_PWR_OUT: *v = (int32_t)(meas.pout_fwd * 10.0f + 0.5f); break;
    case MTR_TEMP:    *v = (int32_t)(meas.temp_c * 10.0f); break;
    case MTR_CURRENT: *v = (int32_t)(meas.curr_a * 100.0f + 0.5f); break;
    case MTR_VOLTAGE: *v = (int32_t)(meas.volt_mv * 0.1f + 0.5f); break;
    default: return false;
    }
    return true;
}

uint32_t amp_flags(void)
{
    uint32_t f = meas_faults() & (AMP_F_HIGH_REVERSE | AMP_F_HIGH_SWR | AMP_F_OVER_CURRENT |
                                  AMP_F_LOW_EFF | AMP_F_ALC_LOST | AMP_F_OVER_DRIVE |
                                  AMP_F_STALL);
    if (meas_lost)              f |= AMP_F_STALL;
    if (meas.pout_fwd > 110.0f) f |= AMP_F_HIGH_POWER;
    if (meas.temp_c > 70.0f)    f |= AMP_F_OVER_TEMP;
    return f;
}
