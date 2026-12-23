#include <string.h>
#include "amp.h"
#include "cat.h"
#include "config.h"
#include "drivers.h"
#include "lcd.h"
#include "meas.h"
#include "ui.h"

#define SPLASH_MS   2000u
#define TUNE_MSG_MS 3000u

static uint32_t t_start;
static uint32_t t_tune_end;
static bool was_tuning;
static uint8_t blink;

/* ---- number formatting (no printf, no float printf) ---------------------- */
static char *put_u(char *p, uint32_t v)
{
    char t[10];
    int i = 0;
    do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v && i < 10);
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
}

/* value given in 1/10 units -> "12.3" (or "123" when >= 100 and no_dec_big) */
static char *put_d1(char *p, int32_t tenths, bool no_dec_big)
{
    if (tenths < 0) { *p++ = '-'; tenths = -tenths; }
    if (no_dec_big && tenths >= 1000)
        return put_u(p, (uint32_t)(tenths + 5) / 10);
    p = put_u(p, (uint32_t)tenths / 10);
    *p++ = '.';
    *p++ = (char)('0' + tenths % 10);
    *p = 0;
    return p;
}

static char *put_s(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static int32_t tenths(float v) { return (int32_t)(v * 10.0f + (v >= 0 ? 0.5f : -0.5f)); }

/* text that is shown inverted when warn is true */
static int field(int x, int y, const char *s, bool warn)
{
    int x1 = lcd_text(x, y, s, 1);
    if (warn)
        lcd_invert_rect(x - 1, y - 1, x1 - 1, y + 7);
    return x1;
}

static void label_box(int x, int y, const char *s, bool on)
{
    int w = lcd_text_width(s, 1);
    lcd_text(x + 2, y + 2, s, 1);
    lcd_rect(x, y, x + w + 2, y + 10, false, true);
    if (on)
        lcd_invert_rect(x + 1, y + 1, x + w + 1, y + 9);
}

static const char *fault_text(uint32_t f)
{
    if (f & AMP_F_STALL)        return "CONTROL STALLED!";
    if (f & AMP_F_HIGH_SWR)     return "HIGH SWR!";
    if (f & AMP_F_HIGH_REVERSE) return "HIGH REVERSE POWER!";
    if (f & AMP_F_OVER_DRIVE)   return "OVER DRIVING!";
    if (f & AMP_F_OVER_CURRENT) return "OVER CURRENT!";
    if (f & AMP_F_ALC_LOST)     return "ALC OUT OF CONTROL!";
    if (f & AMP_F_LOW_EFF)      return "LOW EFFICIENCY!";
    return NULL;
}

static void centered(int y, const char *s, int scale)
{
    lcd_text((LCD_W - lcd_text_width(s, scale)) / 2, y, s, scale);
}

static void draw_splash(void)
{
    lcd_clear();
    centered(14, FW_NAME, 1);
    centered(28, "XPA125B", 2);
    char b[24], *p = put_s(b, "FW ");
    put_s(p, FW_VERSION);
    centered(48, b, 1);
}

static void draw_main(void)
{
    char b[24], *p;
    bool tx = amp_tx();

    /* line 1: band mode, band, RX/TX */
    lcd_text(0, 0, amp_band_auto() ? "AUTO" : "MANUAL", 1);
    centered(0, amp_band_name(amp_band()), 1);
    lcd_text(LCD_W - 12, 0, tx ? "TX" : "RX", 1);
    if (tx)
        lcd_invert_rect(LCD_W - 14, 0, LCD_W - 1, 8);
    lcd_hline(0, LCD_W - 1, 10, true);

    /* line 2: PA and ATU state, ATU memory */
    label_box(0, 13, "PA", amp_pa_on());
    label_box(20, 13, "ATU", amp_atu_on());
    if (amp_atu_on())
        lcd_text(46, 15, amp_atu_mem_valid() ? "MEM" : "---", 1);

    /* output power, large */
    int32_t po = tenths(meas.pout_fwd);
    p = put_d1(b, po, true);
    put_s(p, "W");
    int x = LCD_W - lcd_text_width(b, 2);
    lcd_text(x, 13, b, 2);
    if (meas.pout_fwd > 110.0f)
        lcd_invert_rect(x - 1, 12, LCD_W - 1, 27);

    /* bar graph 0..125 W */
    lcd_rect(0, 30, LCD_W - 1, 35, false, true);
    int w = (int)(meas.pout_fwd * (float)(LCD_W - 3) / 125.0f);
    if (w > LCD_W - 3) w = LCD_W - 3;
    if (w > 0) lcd_rect(1, 31, w, 34, true, true);
    for (int t = 25; t < 125; t += 25)
        lcd_pixel(1 + t * (LCD_W - 3) / 125, 36, true);

    uint32_t f = amp_flags();
    const char *ft = fault_text(f);
    if (ft) {
        /* white text on a black banner: draw black on white, then invert */
        lcd_rect(0, 40, LCD_W - 1, 63, true, false);
        int tw = lcd_text_width(ft, 1);
        lcd_text((LCD_W - tw) / 2, 48, ft, 1);
        lcd_invert_rect(0, 40, LCD_W - 1, 63);
        return;
    }

    /* line: input power and SWR */
    p = put_s(b, "IN ");
    p = put_d1(p, tenths(meas.pin_fwd), true);
    put_s(p, "W");
    field(0, 40, b, meas.pin_fwd > 10.0f);
    p = put_s(b, "SWR ");
    put_d1(p, tenths(meas.swr_in), false);
    x = field(56, 40, b, meas.swr_in > 3.0f);
    lcd_text(x, 40, "/", 1);
    put_d1(b, tenths(meas.swr_out), false);
    field(x + 6, 40, b, meas.swr_out > 3.0f);

    /* line: voltage, current, temperature */
    p = put_d1(b, (int32_t)(meas.volt_mv / 100.0f + 0.5f), false);
    put_s(p, "V");
    field(0, 52, b, meas.volt_mv > 15000.0f);
    p = put_d1(b, tenths(meas.curr_a), false);
    put_s(p, "A");
    field(44, 52, b, meas.curr_a > 25.0f);
    p = put_d1(b, tenths(meas.temp_c), true);
    put_s(p, "C");
    field(LCD_W - lcd_text_width(b, 1), 52, b, meas.temp_c > 70.0f);
}

static void draw_tune_overlay(bool running)
{
    /* full width, so a fault banner underneath cannot show at the sides */
    lcd_rect(0, 38, LCD_W - 1, 63, true, false);
    lcd_rect(0, 38, LCD_W - 1, 63, false, true);
    if (running) {
        static const char *dots[] = {"TUNING", "TUNING.", "TUNING..", "TUNING..."};
        lcd_text(28, 47, dots[blink & 3], 1);
        return;
    }
    const char *s;
    switch (amp_tune_state()) {
    case TUNE_OK:      s = "TUNE OK"; break;
    case TUNE_FAILED:  s = "TUNE FAILED"; break;
    case TUNE_ABORTED: s = "DRIVE > 10W"; break;
    case TUNE_NO_CARRIER: s = "NO CARRIER"; break;
    default:           s = ""; break;
    }
    centered(42, s, 1);
    char b[16], *p = put_s(b, "M=");
    put_u(p, amp_tune_metric());
    if (amp_tune_state() != TUNE_ABORTED && amp_tune_state() != TUNE_NO_CARRIER)
        centered(53, b, 1);
}

static void draw_update_armed(void)
{
    lcd_rect(0, 38, LCD_W - 1, 63, true, false);
    lcd_rect(0, 38, LCD_W - 1, 63, false, true);
    centered(42, (blink & 2) ? "FW UPDATE ARMED" : "", 1);
    centered(53, "CONFIRM VIA CAT", 1);
}

void ui_init(void)
{
    lcd_init();
    amp_backlight_apply();              /* stock: 90 %, PB3 on; off if set so over CAT */
    t_start = HAL_GetTick();
    draw_splash();
    lcd_refresh();
}

void ui_tick(void)
{
    uint32_t now = HAL_GetTick();
    blink++;

    if ((uint32_t)(now - t_start) < SPLASH_MS)
        return;

    bool tuning = amp_tuning();
    if (was_tuning && !tuning)
        t_tune_end = now | 1u;
    was_tuning = tuning;

    lcd_clear();
    draw_main();
    if (cat_update_armed())
        draw_update_armed();
    else if (tuning)
        draw_tune_overlay(true);
    else if (t_tune_end && (uint32_t)(now - t_tune_end) < TUNE_MSG_MS)
        draw_tune_overlay(false);
    else
        t_tune_end = 0;
    lcd_refresh();
}
