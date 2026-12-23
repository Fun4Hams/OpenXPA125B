/*
 * Measurement chain, protection, ALC loop and fan control.
 * Same behaviour and constants as the stock firmware, see
 * ../docs/hardware-map.md, section 4.
 */
#include "meas.h"
#include "board.h"
#include "drivers.h"
#include "temp_table.h"

volatile meas_t meas;

/* per-channel IIR coefficients */
static const float filt_a[ADC_RANKS] = {
    0.9f, 0.01f, 1.0f, 1.0f, 0.75f, 0.5f, 0.5f, 0.0005f, 1.0f, 1.0f, 1.0f, 0.001f,
};

static float filt[ADC_RANKS];
static float pk_vf_in, pk_vr_in;  /* input detector volts, peak held */
static float pk_po_fwd, pk_po_rev;  /* output detector counts, peak held */
static int16_t rf_hold;  /* passes to blank after PTT */
static volatile bool pa_on, tuning;
static volatile uint32_t faults;
static uint32_t cnt_t, cnt_i, cnt_od, cnt_alc, cnt_swr, cnt_rev, cnt_eff;
static uint16_t fan_hold;
/* fan tachometer (PC9, FAN_SPEED1, 1k pull-up on the board): falling edges
 * counted per pass by polling, evaluated over ~1 s windows */
static bool tach_level = true, tach_last = true;
static uint32_t tach_edges, tach_t0;
static volatile uint32_t tach_rate_x10;      /* edges per second x10 */
static volatile uint32_t passes;
static volatile uint32_t since_alive;      /* passes since the control loop last reported */
static volatile bool supervised;

/* 5-sample reflection metric */
static int rm_last_v5 = -1;
static bool rm_reset = true;
static int rm_idx;
static int rm_f[5], rm_r[5];
static float rm_out;

void meas_set_pa_on(bool on)  { pa_on = on; }
void meas_set_tuning(bool on) { tuning = on; }
uint32_t meas_faults(void)    { return faults; }
float meas_pin_now(void)
{
    float v = filt[ADC_R_PIN_FWD] * 0.000732421875f;
    return v * v * 1.47f * 2.0f;
}
uint32_t meas_passes(void)    { return passes; }
void meas_control_alive(void) { since_alive = 0; supervised = true; }
uint32_t meas_fan_tach_x10(void) { return tach_rate_x10; }
uint32_t meas_fan_rpm(void)   { return tach_rate_x10 * 6u / FAN_TACH_PPR; }
float meas_filtered(int r)    { return (r >= 0 && r < ADC_RANKS) ? filt[r] : 0.0f; }

void meas_init(void)
{
    meas.swr_in = meas.swr_out = 1.0f;
    meas.alc_ctl = 1.0f;
    meas.alc_out = (float)DAC_ALC_IDLE;
    rf_hold = 500;
}

/* fast attack, slow release (0.1 % per pass) */
static void peak(float x, float *y)
{
    float d = x - *y;
    if (d > 0.0f) {
        *y = x;                          /* a = 1.0 */
    } else if (d < 0.0f) {
        float v = *y - *y * 0.001f;
        *y = (v > 0.0f) ? v : 0.0f;
    }
}

/* SWR from detector voltages */
static float swr(float f, float r, float min)
{
    if (f < min && r < min) return 1.0f;
    if (r <= 0.0f) return 1.0f;
    if (f <= 0.0f) return 99.9f;
    if (f <= r) return 99.9f;
    float rho = r / f;
    if (rho >= 1.0f) return 99.9f;
    float s = (1.0f + rho) / (1.0f - rho);
    return (s < 99.9f) ? s : 99.9f;
}

static float refl_metric(int v5, int f, int r)
{
    if (rm_last_v5 != v5) {
        rm_last_v5 = v5;
        rm_reset = true;
    }
    if (rm_reset) {
        rm_reset = false;
        rm_out = 0.0f;
        for (int i = 0; i < 5; i++) rm_f[i] = rm_r[i] = 0;
        rm_idx = 0;
    }
    rm_f[rm_idx] = f;
    rm_r[rm_idx] = r;
    rm_idx = (rm_idx + 1) % 5;
    float sf = 0.0f, sr = 0.0f;
    for (int i = 0; i < 5; i++) { sf += (float)rm_f[i]; sr += (float)rm_r[i]; }
    float v = (sf <= 2.0f) ? 0.0f : sr * 1000.0f / sf;
    rm_out = 0.5f * v + 0.5f * rm_out;
    if (rm_out > 4294967296.0f) rm_out = 4294967296.0f;
    return (float)(uint32_t)rm_out;
}

static void measure(const uint16_t *raw)
{
    int v5;

    for (int i = 0; i < ADC_RANKS; i++)
        filt[i] = filt_a[i] * (float)raw[i] + (1.0f - filt_a[i]) * filt[i];

    bool ptt = ptt_asserted();
    if (ptt || tuning) {
        if (rf_hold > 0) {
            rf_hold--;
            pk_vf_in = pk_vr_in = pk_po_fwd = pk_po_rev = 0.0f;
            meas.pin_fwd = meas.pin_rev = meas.pout_fwd = meas.pout_rev = 0.0f;
            meas.swr_in = meas.swr_out = 1.0f;
        } else {
            peak(filt[ADC_R_PIN_FWD] * 0.000732421875f, &pk_vf_in);
            peak(filt[ADC_R_PIN_REV] * 0.000732421875f, &pk_vr_in);
            meas.pin_fwd = pk_vf_in * pk_vf_in * 1.47f * 2.0f;
            meas.pin_rev = pk_vr_in * pk_vr_in * 1.47f * 2.0f;
            peak(filt[ADC_R_PO_FWD], &pk_po_fwd);
            peak(filt[ADC_R_PO_REV], &pk_po_rev);
            meas.pout_fwd = 5.597e-5f * pk_po_fwd * pk_po_fwd + 0.01467f * pk_po_fwd;
            meas.pout_rev = 5.597e-5f * pk_po_rev * pk_po_rev + 0.01467f * pk_po_rev;
            meas.swr_in = swr(pk_vf_in, pk_vr_in, 0.5f);
            meas.swr_out = swr(pk_po_fwd, pk_po_rev, 50.0f);
        }
        v5 = 1;
    } else {
        meas.pin_fwd = meas.pin_rev = meas.pout_fwd = meas.pout_rev = 0.0f;
        meas.swr_in = meas.swr_out = 1.0f;
        pk_vf_in = pk_vr_in = pk_po_fwd = pk_po_rev = 0.0f;
        meas.term_od = meas.term_t = meas.term_i = 0.0f;
        meas.atu_metric = 0.0f;
        filt[ADC_R_PIN_FWD] = filt[ADC_R_PIN_REV] = 0.0f;
        filt[ADC_R_PO_REV] = filt[ADC_R_PO_FWD] = 0.0f;
        rf_hold = 500;
        v5 = 0;
    }

    meas.curr_a = filt[ADC_R_PA_ISEN] * 0.00732421875f;
    meas.volt_mv = filt[ADC_R_VOLT_IN] * 5.859375f;

    if (!pin_read(PIN_HW_VARIANT)) {
        uint32_t i = (filt[ADC_R_PA_TEMP] > 0.0f) ? (uint32_t)filt[ADC_R_PA_TEMP] : 0u;
        meas.temp_c = temp_table_f[i & 0x0FFFu];
    } else {
        int i = 4095 - (int)filt[ADC_R_PA_TEMP];
        if (i >= TEMP_TABLE_U16_LEN)  meas.temp_c = 131.0f;
        else if (i < 0)               meas.temp_c = 8.0f;
        else                          meas.temp_c = (float)temp_table_u16[i];
    }

    if (!pin_read(PIN_TUNE)) {
        meas.atu_metric = refl_metric(v5, (int)filt[ADC_R_PIN_FWD], (int)filt[ADC_R_PIN_REV]);
    } else {
        int g = (int)(filt[ADC_R_ATU_G] * 0.5f);
        meas.atu_metric = 0.15f * (float)g + 0.85f * meas.atu_metric;
    }
}

static void protect(void)
{
    bool active = ptt_asserted() && pa_on;
    bool stalled = false;

    if (supervised) {
        if (since_alive < MEAS_STALL_PASSES) since_alive++;
        stalled = since_alive >= MEAS_STALL_PASSES;
    }
    if (stalled)
        pin_set(PIN_PA_PEN, false);        /* keyed or not: nobody else would do it */

    if (active) {
        float t = (60.0f - meas.temp_c) * 2.5f;
        if (t >= 0.0f) { t = 0.0f; if (cnt_t) cnt_t--; }
        else if (cnt_t < 937500u) cnt_t++;
        meas.term_t = t;

        float od = (10.0f - meas.pin_fwd) * 10.0f;
        if (od >= 0.0f) { od = 0.0f; if (cnt_od) cnt_od--; }
        else if (cnt_od < 93750u) cnt_od++;
        meas.term_od = od;

        float ti = (20.0f - meas.curr_a) * 10.0f;
        if (ti >= 0.0f) {
            ti = 0.0f;
            if (cnt_i) cnt_i--;
        } else if (meas.curr_a >= 27.0f) {
            if (cnt_i < 93750u) cnt_i++;
        } else if (cnt_i) {
            cnt_i--;
        }
        meas.term_i = ti;

        if (!tuning) {
            if (meas.pin_fwd + meas.pin_rev > 0.5f) {
                float pdc = meas.curr_a * meas.volt_mv * 0.001f;
                meas.eff = (pdc > 0.0f) ? (meas.pout_fwd + meas.pout_rev) / pdc : 0.0f;
                if (meas.eff < 0.15f) { if (cnt_eff < 1562u) cnt_eff++; }
                else if (cnt_eff) cnt_eff--;
            } else {
                cnt_eff = 0;
            }
        }

        /* ALC: PI loop to 100 W output, folded back by the I/T/overdrive terms */
        float err = 100.0f - meas.pout_fwd - meas.pout_rev + meas.term_i + meas.term_t + meas.term_od;
        float integ = meas.alc_integ + err * 0.05f;
        if (integ > 2047.0f) integ = 2047.0f;
        else if (integ < -2047.0f) integ = -2047.0f;
        meas.alc_integ = integ;
        float m8 = 5.0f * err + integ;
        if (m8 > 2730.0f) m8 = 2730.0f;
        else if (m8 < 1.0f) m8 = 1.0f;
        meas.alc_ctl = m8;

        if (meas.swr_out >= 35.0f) { if (cnt_swr < 1562u) cnt_swr++; }
        else if (cnt_swr) cnt_swr--;

        if (meas.pout_rev >= 20.0f) { if (cnt_rev < 1562u) cnt_rev++; }
        else if (cnt_rev) cnt_rev--;

        if (m8 <= 1.0f) {
            if (meas.pout_fwd + meas.pout_rev >= 120.0f) { if (cnt_alc < 3125u) cnt_alc++; }
            else if (cnt_alc) cnt_alc--;
        } else if (cnt_alc) {
            cnt_alc--;
        }

        uint32_t f = faults;
        if (cnt_swr >= 1562u)        f |= FAULT_HIGH_SWR;
        else if (cnt_rev >= 1562u)   f |= FAULT_HIGH_REVERSE;
        else if (cnt_od >= 93750u)   f |= FAULT_OVER_DRIVE;
        else if (cnt_i >= 93750u)    f |= FAULT_OVER_CURRENT;
        else if (cnt_alc >= 3125u)   f |= FAULT_ALC_LOST;
        else if (cnt_eff >= 1562u)   f |= FAULT_LOW_EFF;
        if (stalled)                 f |= FAULT_CONTROL_STALL;
        faults = f;

        if (f) {
            pin_set(PIN_PA_PEN, false);              /* bypass immediately */
            meas.alc_out = (float)DAC_ALC_IDLE;
        } else {
            meas.alc_out = m8;
        }
    } else {
        meas.alc_ctl = 1.0f;
        meas.alc_out = (float)DAC_ALC_IDLE;
        meas.alc_integ = 0.0f;
        cnt_t = cnt_i = cnt_od = cnt_alc = cnt_swr = cnt_rev = cnt_eff = 0;
        faults = 0;
    }
    dac_set((uint16_t)meas.alc_out);
}

/* 35 % at 40 degC rising to 90 % at 131 degC, ~9 s run-on */
static void fan(void)
{
    int t = (int)meas.temp_c;
    uint16_t ccr = 0;

    if (t >= 40)
        fan_hold = 31319;
    if (fan_hold) {
        fan_hold--;
        int lo = (int)(PWM_ARR * 7U / 20U);
        int hi = (int)(PWM_ARR * 9U / 10U);
        int v = (t - 40) * (hi - lo) / 91 + lo;
        ccr = (uint16_t)(v < 0 ? 0 : v);
    }
    pwm_set_fan(ccr);
}

/* Read-only: the stock firmware leaves this input unused. Two equal samples
 * in a row are needed for a level change (fan PWM crosstalk). */
static void tach(void)
{
    bool s = pin_read(PIN_FAN_SPEED1);
    if (s == tach_last && s != tach_level) {
        tach_level = s;
        if (!s)
            tach_edges++;
    }
    tach_last = s;

    uint32_t dt = HAL_GetTick() - tach_t0;
    if (dt >= 1000u) {
        tach_rate_x10 = (uint32_t)(((uint64_t)tach_edges * 10000u + dt / 2u) / dt);
        tach_edges = 0;
        tach_t0 += dt;
    }
}

void meas_pass(const uint16_t *raw)
{
    measure(raw);
    protect();
    fan();
    tach();
    GPIOB->BSRR = (GPIOB->ODR & GPIO_PIN_2) ? (GPIO_PIN_2 << 16) : GPIO_PIN_2; /* PB2 test point, like stock */
    passes++;
}
