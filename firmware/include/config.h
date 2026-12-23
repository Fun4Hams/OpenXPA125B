#ifndef CONFIG_H
#define CONFIG_H

#define FW_NAME         "OpenXPA125B"
#define FW_VERSION      "1.0.0-rc1"

/* CAT port (USART3, rear CAT jack), 8N1. Stock runs this jack at 4800 baud
 * (for its FT-817 polling, which is not ported). 115200 at PCLK1 = 32 MHz
 * gives BRR 0x116 = 115108 baud (-0.08 %). The vendor bootloader's XMODEM
 * update uses its own rate and is not affected. */
#define CAT_BAUD        115200U

#endif
