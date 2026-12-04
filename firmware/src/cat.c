/*
 * CAT command parser (USART3).
 *
 * Framing: ASCII, Kenwood style. Two-letter command, optional parameter,
 * terminated by ';' (CR or LF also accepted). Letters are case-insensitive.
 *   "XX;"       read   -> "XX<value>;"
 *   "XX<p>;"    set    -> "XX<value>;" (new state) or an error
 * Errors:  "?;" unknown command / syntax,  "E1;" out of range,
 *          "E2;" not available,  "E3;" busy (TX or tune in progress).
 * Full list: docs/cat-protocol.md
 */
#include <stdbool.h>
#include <stdint.h>
#include "amp.h"
#include "board.h"
#include "cat.h"
#include "config.h"
#include "drivers.h"
#include "meas.h"
#include "relay.h"

#define CMD_MAX 32

/* ---- small output helpers --------------------------------------------- */
typedef struct {
    char *p;
    size_t n, cap;
} out_t;

static void put_c(out_t *o, char c)
{
    if (o->n + 1 < o->cap) o->p[o->n++] = c;
}
static void put_s(out_t *o, const char *s)
{
    while (*s) put_c(o, *s++);
}
static void put_u(out_t *o, uint32_t v, int width)
{
    char t[10];
    int i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v && i < 10);
    while (i < width && i < 10) t[i++] = '0';
    while (i) put_c(o, t[--i]);
}
static void put_i(out_t *o, int32_t v)
{
    if (v < 0) { put_c(o, '-'); put_u(o, (uint32_t)(-v), 1); }
    else put_u(o, (uint32_t)v, 1);
}
static void put_hex(out_t *o, uint32_t v, int digits)
{
    while (digits--) put_c(o, "0123456789ABCDEF"[(v >> (4 * digits)) & 15]);
}

static bool parse_u(const char *s, size_t n, uint32_t *v)
{
    if (n == 0 || n > 9) return false;
    uint32_t x = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        x = x * 10 + (uint32_t)(s[i] - '0');
    }
    *v = x;
    return true;
}

/* ---- handlers ------------------------------------------------------------ */
typedef enum { R_OK, R_SYNTAX, R_RANGE, R_NOT_IMPL, R_BUSY } res_t;
typedef res_t (*handler_t)(const char *arg, size_t n, out_t *o);

static res_t map(amp_result_t r)
{
    switch (r) {
    case AMP_OK:    return R_OK;
    case AMP_RANGE: return R_RANGE;
    case AMP_BUSY:  return R_BUSY;
    default:        return R_NOT_IMPL;
    }
}

static volatile bool power_off_req;

static res_t h_id(const char *a, size_t n, out_t *o) { if (n) return R_SYNTAX; put_s(o, FW_NAME); return R_OK; }
static res_t h_fv(const char *a, size_t n, out_t *o) { if (n) return R_SYNTAX; put_s(o, FW_VERSION); return R_OK; }

static res_t h_ps(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v > 1) return R_RANGE;
        if (v == 0) power_off_req = true;     /* done after the reply is sent */
        put_u(o, v, 1);
        return R_OK;
    }
    put_c(o, '1');
    return R_OK;
}

/* OP: PA on/off setting (PA key) */
static res_t h_op(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v > 1) return R_RANGE;
        res_t r = map(amp_set_pa(v == 1));
        if (r != R_OK) return r;
    }
    put_u(o, amp_pa_on(), 1);
    return R_OK;
}

/* AT: ATU on/off (ATU key) */
static res_t h_at(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v > 1) return R_RANGE;
        res_t r = map(amp_set_atu(v == 1));
        if (r != R_OK) return r;
    }
    put_u(o, amp_atu_on(), 1);
    return R_OK;
}

/* TU: start a tune (TU1;), read state 0 none, 1 ok, 2 running, 3 failed, 4 aborted */
static res_t h_tu(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v != 1) return R_RANGE;
        res_t r = map(amp_request_tune());
        if (r != R_OK) return r;
    }
    put_u(o, (uint32_t)amp_tune_state(), 1);
    return R_OK;
}

/* TR: last tune result "TR<state>,<metric>,<ATU word hex>" */
static res_t h_tr(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    put_u(o, (uint32_t)amp_tune_state(), 1);
    put_c(o, ',');
    put_u(o, amp_tune_metric(), 1);
    put_c(o, ',');
    put_hex(o, amp_atu_word(), 6);
    return R_OK;
}

/* BM: band mode 0 manual, 1 auto (band voltage) */
static res_t h_bm(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v > 1) return R_RANGE;
        res_t r = map(amp_set_band_mode(v == 1));
        if (r != R_OK) return r;
    }
    put_u(o, amp_band_auto(), 1);
    return R_OK;
}

/* BN: band 00..10 (160 80 60 40 30 20 17 15 12 10 6); setting it selects MANUAL.
 * The reply shows the band in use, which follows at the next control pass. */
static res_t h_bn(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v >= BAND_COUNT) return R_RANGE;
        res_t r = map(amp_set_band((int)v));
        if (r != R_OK) return r;
        put_u(o, v, 2);
        return R_OK;
    }
    put_u(o, (uint32_t)amp_band(), 2);
    return R_OK;
}

static res_t meter(meter_t m, size_t n, out_t *o)
{
    int32_t v;
    if (n) return R_SYNTAX;
    if (!amp_meter(m, &v)) return R_NOT_IMPL;
    put_i(o, v);
    return R_OK;
}
static res_t h_al(const char *a, size_t n, out_t *o) { return meter(MTR_ALC, n, o); }
static res_t h_si(const char *a, size_t n, out_t *o) { return meter(MTR_SWR_IN, n, o); }
static res_t h_so(const char *a, size_t n, out_t *o) { return meter(MTR_SWR_OUT, n, o); }
static res_t h_pi(const char *a, size_t n, out_t *o) { return meter(MTR_PWR_IN, n, o); }
static res_t h_po(const char *a, size_t n, out_t *o) { return meter(MTR_PWR_OUT, n, o); }
static res_t h_tp(const char *a, size_t n, out_t *o) { return meter(MTR_TEMP, n, o); }
static res_t h_cu(const char *a, size_t n, out_t *o) { return meter(MTR_CURRENT, n, o); }
static res_t h_vo(const char *a, size_t n, out_t *o) { return meter(MTR_VOLTAGE, n, o); }

static res_t h_mt(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    for (int m = 0; m < MTR_COUNT; m++) {
        int32_t v;
        if (!amp_meter((meter_t)m, &v)) return R_NOT_IMPL;
        if (m) put_c(o, ',');
        put_i(o, v);
    }
    return R_OK;
}

static res_t h_st(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    put_hex(o, amp_flags(), 4);
    return R_OK;
}

/* development helpers */
static res_t h_ra(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    for (int r = 0; r < ADC_RANKS; r++) {
        if (r) put_c(o, ',');
        put_u(o, adc_raw((enum adc_rank)r), 4);
    }
    return R_OK;
}

static res_t h_rl(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    put_hex(o, relay_word(), 6);
    return R_OK;
}

static res_t h_pt(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    put_u(o, amp_tx(), 1);                 /* debounced PTT */
    return R_OK;
}

/* TX: key the amp over CAT like the rear PTT (TX1 = key/refresh, TX0 = release) */
static res_t h_tx(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v > 1) return R_RANGE;
        amp_cat_tx(v == 1);
    }
    put_u(o, amp_cat_tx_active(), 1);
    return R_OK;
}

/* TO: CAT keying timeout in seconds (1..600), stored in EEPROM */
static res_t h_to(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v < AMP_CAT_TO_MIN || v > AMP_CAT_TO_MAX) return R_RANGE;
        res_t r = map(amp_set_cat_timeout((int)v));
        if (r != R_OK) return r;
    }
    put_u(o, (uint32_t)amp_cat_timeout(), 3);
    return R_OK;
}

static res_t h_pe(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    put_u(o, amp_pa_active(), 1);          /* PA_PEN driven (PA in line) */
    return R_OK;
}

/* BL: LCD backlight off/on, stored in EEPROM */
static res_t h_bl(const char *a, size_t n, out_t *o)
{
    uint32_t v;
    if (n) {
        if (!parse_u(a, n, &v) || v > 1) return R_RANGE;
        res_t r = map(amp_set_backlight(v == 1));
        if (r != R_OK) return r;
    }
    put_u(o, amp_backlight_on(), 1);
    return R_OK;
}

/* FP: fan PWM output "FP<duty 0.1 %>,<CCR 0..5000>" (read only) */
static res_t h_fp(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    uint32_t ccr = pwm_get_fan();
    put_u(o, (ccr * 1000u + PWM_ARR / 2u) / PWM_ARR, 1);
    put_c(o, ',');
    put_u(o, ccr, 1);
    return R_OK;
}

/* FR: fan tachometer "FR<rpm>,<pulses per second x10>" (read only) */
static res_t h_fr(const char *a, size_t n, out_t *o)
{
    if (n) return R_SYNTAX;
    put_u(o, meas_fan_rpm(), 1);
    put_c(o, ',');
    put_u(o, meas_fan_tach_x10(), 1);
    return R_OK;
}

/* RB: read the vendor bootloader flash, 32 bytes per request (temporary,
 * for analysing how the bootloader enters update mode).
 *   "RB<oooo>;"  oooo = hex offset 0000..3FE0 from 0x08000000, multiple of 32
 *   reply "RB<oooo>,<64 hex digits>,<ssss>;"  ssss = 16-bit sum of the 32 bytes
 * Reads only, through the CPU (works under RDP level 1). Refused while keyed. */
#define BOOT_BASE 0x08000000u
#define BOOT_SIZE 0x4000u
#define RB_CHUNK  32u
static res_t h_rb(const char *a, size_t n, out_t *o)
{
    if (n != 4) return R_SYNTAX;
    uint32_t off = 0;
    for (size_t i = 0; i < 4; i++) {
        char c = a[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else return R_SYNTAX;
        off = (off << 4) | d;
    }
    if (off % RB_CHUNK || off >= BOOT_SIZE) return R_RANGE;
    if (amp_tx() || amp_tuning()) return R_BUSY;

    const volatile uint8_t *p = (const volatile uint8_t *)(BOOT_BASE + off);
    uint32_t sum = 0;
    put_hex(o, off, 4);
    put_c(o, ',');
    for (uint32_t i = 0; i < RB_CHUNK; i++) {
        uint8_t b = p[i];
        sum += b;
        put_hex(o, b, 2);
    }
    put_c(o, ',');
    put_hex(o, sum & 0xFFFFu, 4);
    return R_OK;
}

static const struct {
    char name[3];
    handler_t fn;
} commands[] = {
    {"ID", h_id}, {"FV", h_fv}, {"PS", h_ps}, {"OP", h_op},
    {"AT", h_at}, {"TU", h_tu}, {"BM", h_bm}, {"BN", h_bn},
    {"AL", h_al}, {"SI", h_si}, {"SO", h_so}, {"PI", h_pi},
    {"PO", h_po}, {"TP", h_tp}, {"CU", h_cu}, {"VO", h_vo},
    {"MT", h_mt}, {"ST", h_st}, {"RA", h_ra}, {"RL", h_rl},
    {"PT", h_pt}, {"PE", h_pe}, {"TR", h_tr},
    {"TX", h_tx}, {"TO", h_to}, {"BL", h_bl}, {"FP", h_fp},
    {"FR", h_fr}, {"RB", h_rb},
};

static char up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

size_t cat_execute(const char *cmd, size_t len, char *buf, size_t cap)
{
    out_t o = {buf, 0, cap};
    res_t r = R_SYNTAX;

    if (len >= 2) {
        char c0 = up(cmd[0]), c1 = up(cmd[1]);
        for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++) {
            if (commands[i].name[0] == c0 && commands[i].name[1] == c1) {
                put_c(&o, c0);
                put_c(&o, c1);
                r = commands[i].fn(cmd + 2, len - 2, &o);
                break;
            }
        }
    }
    if (r != R_OK) {
        o.n = 0;
        put_s(&o, r == R_RANGE ? "E1" : r == R_NOT_IMPL ? "E2" : r == R_BUSY ? "E3" : "?");
    }
    put_c(&o, ';');
    if (o.n < cap) buf[o.n] = 0;
    return o.n;
}

/* ---- stream side --------------------------------------------------------- */
static char line[CMD_MAX];
static size_t line_len;
static bool overflow;

void cat_feed(char c)
{
    if (c == ';' || c == '\r' || c == '\n') {
        if (overflow) {
            uart_puts("?;");
        } else if (line_len) {
            char reply[96];
            size_t n = cat_execute(line, line_len, reply, sizeof reply);
            uart_write(reply, n);
        }
        line_len = 0;
        overflow = false;
        return;
    }
    if (c == ' ' || c == '\t')
        return;
    if (line_len < CMD_MAX)
        line[line_len++] = c;
    else
        overflow = true;
}

void cat_poll(void)
{
    int c;
    while ((c = uart_getc()) >= 0)
        cat_feed((char)c);

    if (power_off_req) {
        uint32_t t0 = HAL_GetTick();        /* let "PS0;" leave the UART */
        while (!uart_tx_idle() && (HAL_GetTick() - t0) < 100U) { }
        board_power_off();
    }
}
