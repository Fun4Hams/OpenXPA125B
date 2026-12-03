/*
 * 128x64 monochrome LCD with ST7565-type controller on a bit-banged bus,
 * driven with the same bus timing and init sequence as stock. Frame buffer
 * layout is column major
 * like stock: fb[x * 8 + page], bit (y & 7) of page (y >> 3).
 */
#ifndef LCD_DRV_H
#define LCD_DRV_H

#include <stdbool.h>
#include <stdint.h>

#define LCD_W 128
#define LCD_H 64

void lcd_init(void);
void lcd_refresh(void);                         /* push frame buffer */

void lcd_clear(void);
void lcd_pixel(int x, int y, bool on);
void lcd_hline(int x0, int x1, int y, bool on);
void lcd_vline(int x, int y0, int y1, bool on);
void lcd_rect(int x0, int y0, int x1, int y1, bool fill, bool on);
void lcd_invert_rect(int x0, int y0, int x1, int y1);

/* 5x7 font in a 6x8 cell; scale 1..3. Returns x after the text. */
int lcd_text(int x, int y, const char *s, int scale);
int lcd_text_width(const char *s, int scale);

#endif
