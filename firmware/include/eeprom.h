/*
 * AT24C32 (U13) on bit-banged I2C (PB6 SCL, PB7 SDA, open drain), address
 * 0xA0, 16-bit memory address. Layout is the stock one, so settings and ATU
 * memories survive switching between stock and open firmware:
 *
 *   0x000  int32  band mode   1 = AUTO, 0 = MANUAL
 *   0x004  int32  manual band 0..10
 *   0x008  int32  PA on/off
 *   0x00C  int32  ATU on/off
 *   0x010  int32  CAT keying timeout, s  (OpenXPA125B only)
 *   0x014  int32  LCD backlight on/off   (OpenXPA125B only, default on)
 *   0x400 + 4*band  ATU memory: 0xAA, word[23:16], word[15:8], word[7:0]
 */
#ifndef EEPROM_H
#define EEPROM_H

#include <stdbool.h>
#include <stdint.h>

#define EE_ADDR_SETTINGS  0x000u
#define EE_ADDR_ATU_MEM   0x400u
#define ATU_MEM_VALID     0xAAu

void eeprom_init(void);
bool eeprom_read(uint16_t addr, uint8_t *buf, uint16_t len);
bool eeprom_write(uint16_t addr, const uint8_t *buf, uint16_t len);

#endif
