/*
 * LCD bus as stock drives it (6800-style strobes on the "RD" line):
 *   CS  PB4, RESET PB5, E ("LCD_RD") PB8, R/W ("LCD_WR") PC11, A0 ("LCD_RS") PC12,
 *   data PD0..PD7.
 * Command write: A0=0, RW=0, E=1, CS=0, data, E=0, RW=1, A0=1, CS=1
 * Data write   : A0=1, RW=0, E=1, CS=0, data, E=0, RW=1, A0=0, CS=1
 */
#include <string.h>
#include "lcd.h"
#include "board.h"
#include "font5x7.h"

static uint8_t fb[LCD_W * 8];

#define SET(port, pin)   ((port)->BSRR = (pin))
#define CLR(port, pin)   ((port)->BSRR = (uint32_t)(pin) << 16)

static void bus(uint8_t v)
{
    GPIOD->BSRR = (uint32_t)v | ((uint32_t)(uint8_t)~v << 16);
}

static void lcd_cmd(uint8_t c)
{
    CLR(GPIOC, GPIO_PIN_12);   /* A0 = command */
    CLR(GPIOC, GPIO_PIN_11);   /* R/W = write */
    SET(GPIOB, GPIO_PIN_8);    /* E */
    CLR(GPIOB, GPIO_PIN_4);    /* CS */
    bus(c);
    CLR(GPIOB, GPIO_PIN_8);
    SET(GPIOC, GPIO_PIN_11);
    SET(GPIOC, GPIO_PIN_12);
    SET(GPIOB, GPIO_PIN_4);
}

static void lcd_data(uint8_t d)
{
    SET(GPIOC, GPIO_PIN_12);   /* A0 = data */
    CLR(GPIOC, GPIO_PIN_11);
    SET(GPIOB, GPIO_PIN_8);
    CLR(GPIOB, GPIO_PIN_4);
    bus(d);
    CLR(GPIOB, GPIO_PIN_8);
    SET(GPIOC, GPIO_PIN_11);
    CLR(GPIOC, GPIO_PIN_12);
    SET(GPIOB, GPIO_PIN_4);
}

static void short_delay(void)
{
    for (volatile int i = 0; i < 200; i++) { }
}

void lcd_init(void)
{
    pin_set(PIN_LCD_RESET, false);
    short_delay();
    pin_set(PIN_LCD_RESET, true);
    short_delay();

    static const uint8_t seq[] = {
        0xE2,       /* reset */
        0x2C, 0x2E, 0x2F,   /* power control: booster, regulator, follower */
        0x24,       /* regulator resistor ratio */
        0x81, 0x0D, /* contrast */
        0xA2,       /* bias 1/9 */
        0xC8,       /* COM reverse */
        0xA0,       /* SEG normal */
        0x40,       /* start line 0 */
        0xAF,       /* display on */
    };
    for (unsigned i = 0; i < sizeof seq; i++)
        lcd_cmd(seq[i]);

    lcd_clear();
    lcd_refresh();
}

void lcd_refresh(void)
{
    for (int page = 0; page < 8; page++) {
        lcd_cmd((uint8_t)(0xB0 | page));
        lcd_cmd(0x10);
        lcd_cmd(0x00);
        for (int x = 0; x < LCD_W; x++)
            lcd_data(fb[x * 8 + page]);
    }
}

void lcd_clear(void)
{
    memset(fb, 0, sizeof fb);
}

void lcd_pixel(int x, int y, bool on)
{
    if (x < 0 || x >= LCD_W || y < 0 || y >= LCD_H)
        return;
    uint8_t *p = &fb[x * 8 + (y >> 3)];
    uint8_t m = (uint8_t)(1U << (y & 7));
    if (on) *p |= m; else *p &= (uint8_t)~m;
}

void lcd_hline(int x0, int x1, int y, bool on)
{
    for (int x = x0; x <= x1; x++) lcd_pixel(x, y, on);
}

void lcd_vline(int x, int y0, int y1, bool on)
{
    for (int y = y0; y <= y1; y++) lcd_pixel(x, y, on);
}

void lcd_rect(int x0, int y0, int x1, int y1, bool fill, bool on)
{
    if (fill) {
        for (int y = y0; y <= y1; y++) lcd_hline(x0, x1, y, on);
    } else {
        lcd_hline(x0, x1, y0, on);
        lcd_hline(x0, x1, y1, on);
        lcd_vline(x0, y0, y1, on);
        lcd_vline(x1, y0, y1, on);
    }
}

void lcd_invert_rect(int x0, int y0, int x1, int y1)
{
    for (int x = x0; x <= x1; x++)
        for (int y = y0; y <= y1; y++) {
            if (x < 0 || x >= LCD_W || y < 0 || y >= LCD_H) continue;
            fb[x * 8 + (y >> 3)] ^= (uint8_t)(1U << (y & 7));
        }
}

static void glyph(int x, int y, char c, int s)
{
    if (c < 0x20 || c > 0x7E) c = '?';
    const uint8_t *g = font5x7[c - 0x20];
    for (int col = 0; col < 5; col++)
        for (int row = 0; row < 7; row++)
            if (g[col] & (1U << row))
                for (int dx = 0; dx < s; dx++)
                    for (int dy = 0; dy < s; dy++)
                        lcd_pixel(x + col * s + dx, y + row * s + dy, true);
}

int lcd_text(int x, int y, const char *s, int scale)
{
    while (*s) {
        glyph(x, y, *s++, scale);
        x += 6 * scale;
    }
    return x;
}

int lcd_text_width(const char *s, int scale)
{
    return (int)strlen(s) * 6 * scale;
}
