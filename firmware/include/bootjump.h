/*
 * CAT-triggered firmware update: reboot straight into the vendor bootloader's
 * update mode (flash erase + XMODEM), as if PA + BAND had been held at
 * power-on and UPDATE selected.
 *
 * Only for the bootloader this was analysed against (XPA125B Bootloader
 * V1.0.00, Sep 5 2018), identified by its CRC-32. See bootjump.c.
 */
#ifndef BOOTJUMP_H
#define BOOTJUMP_H

#include <stdbool.h>

bool bootjump_supported(void);                    /* bootloader CRC matches */
void bootjump_enter_update(void) __attribute__((noreturn));

#endif
