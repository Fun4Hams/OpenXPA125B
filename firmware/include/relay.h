/*
 * BU2152 relay word (24 bits) on SPI2, layout as on the XPA125B-MB V1.03:
 *
 *   bits 11..5   LPF bank select, LPF index n -> bit (11 - n)   (exactly one set)
 *   bits 19..12  ATU capacitors: C byte bit i -> word bit 12 + i
 *   L byte bits  -> word bits: b0->0, b1->23, b2->22, b3->2, b4->3, b5->4, b6->1, b7->21
 *   bit 20       ATU network type (0/1)
 *
 * C/L writes go through per-band masks (set before a tune), exactly like stock.
 */
#ifndef RELAY_H
#define RELAY_H

#include <stdbool.h>
#include <stdint.h>

#define LPF_COUNT 7
#define RELAY_LPF_MASK      0x00000FE0UL
#define RELAY_ATU_MASK      0x00FFF01FUL     /* everything that is not LPF */

bool relay_init(void);                 /* word 0 (all released), then LPF 6, like stock */
uint32_t relay_word(void);

void relay_set_lpf(uint8_t idx);       /* 0..6 */
int  relay_get_lpf(void);              /* index, -1 if none */
bool relay_lpf_valid(void);            /* exactly one LPF bit set */

void relay_set_masks(uint8_t l_mask, uint8_t c_mask);
bool relay_set_c(uint8_t c);           /* returns true if the masked value changed */
bool relay_set_l(uint8_t l);
void relay_set_type(uint8_t t);        /* sends only on change */
void relay_invalidate_cache(void);     /* forget cached C/L/type (start of tune) */

void relay_apply_atu_word(uint32_t w); /* stored ATU memory, LPF bits kept */
/* ATU part of the word from/to relay numbers: bit n of l = RLY_Ln, bit n of c =
 * RLY_Cn (so c rises with the capacitance, unlike the tuner's L/C bytes). */
uint32_t relay_atu_encode(uint8_t type, uint8_t l, uint8_t c);
void relay_atu_decode(uint32_t w, uint8_t *type, uint8_t *l, uint8_t *c);

void relay_clear_atu(void);            /* all ATU L/C/type released, LPF kept */

#endif
