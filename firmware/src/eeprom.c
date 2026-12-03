/*
 * Bit-banged I2C for the AT24C32 EEPROM (stock does the same on PB6/PB7,
 * open drain with R87/R88 4.7k pull-ups). ~100 kHz, byte-wise access like
 * stock (one byte per transaction, write cycle wait after each byte).
 */
#include "eeprom.h"
#include "board.h"

#define DEV_W 0xA0u
#define DEV_R 0xA1u

static void dly(void)
{
    for (volatile int i = 0; i < 40; i++) { }      /* ~5 us at 64 MHz */
}

static inline void scl(bool v) { pin_set(PIN_I2C_SCL, v); }
static inline void sda(bool v) { pin_set(PIN_I2C_SDA, v); }
static inline bool sda_in(void) { return pin_read(PIN_I2C_SDA); }

static void start(void)
{
    sda(true); scl(true); dly();
    sda(false); dly();
    scl(false); dly();
}

static void stop(void)
{
    sda(false); dly();
    scl(true); dly();
    sda(true); dly();
}

static bool tx(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        sda((b >> i) & 1U); dly();
        scl(true); dly();
        scl(false);
    }
    sda(true); dly();                 /* release for ACK */
    scl(true); dly();
    bool ack = !sda_in();
    scl(false); dly();
    return ack;
}

static uint8_t rx(bool ack)
{
    uint8_t b = 0;
    sda(true);
    for (int i = 0; i < 8; i++) {
        dly();
        scl(true); dly();
        b = (uint8_t)((b << 1) | (sda_in() ? 1U : 0U));
        scl(false);
    }
    sda(!ack); dly();
    scl(true); dly();
    scl(false);
    sda(true); dly();
    return b;
}

void eeprom_init(void)
{
    /* bus recovery: clock out a stuck slave, then STOP */
    sda(true);
    for (int i = 0; i < 9; i++) { scl(false); dly(); scl(true); dly(); }
    stop();
}

static bool addr_phase(uint16_t a)
{
    start();
    if (!tx(DEV_W)) { stop(); return false; }
    if (!tx((uint8_t)(a >> 8)) || !tx((uint8_t)a)) { stop(); return false; }
    return true;
}

bool eeprom_read(uint16_t addr, uint8_t *buf, uint16_t len)
{
    for (uint16_t i = 0; i < len; i++) {
        if (!addr_phase((uint16_t)(addr + i)))
            return false;
        start();
        if (!tx(DEV_R)) { stop(); return false; }
        buf[i] = rx(false);
        stop();
    }
    return true;
}

bool eeprom_write(uint16_t addr, const uint8_t *buf, uint16_t len)
{
    for (uint16_t i = 0; i < len; i++) {
        uint8_t cur;
        if (eeprom_read((uint16_t)(addr + i), &cur, 1) && cur == buf[i])
            continue;                                  /* spare the cells */
        if (!addr_phase((uint16_t)(addr + i)))
            return false;
        if (!tx(buf[i])) { stop(); return false; }
        stop();
        /* write cycle (t_WR max 10 ms): poll for ACK */
        uint32_t t0 = HAL_GetTick();
        for (;;) {
            start();
            bool ack = tx(DEV_W);
            stop();
            if (ack) break;
            if (HAL_GetTick() - t0 > 20U) return false;
        }
    }
    return true;
}
