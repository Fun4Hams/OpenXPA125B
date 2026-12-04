/*
 * Front panel display (128x64). Layout follows the stock screen: band mode,
 * band, RX/TX, PA and ATU state, output and input power, SWR in/out, supply
 * voltage, PA current and temperature, warnings shown inverted and the stock
 * fault texts in a banner.
 */
#ifndef UI_H
#define UI_H

#include <stdbool.h>

void ui_init(void);          /* LCD init, backlight from setting (stock 90 %), splash */
void ui_tick(void);          /* redraw, call every 100 ms (also from the tune idle hook) */

#endif
