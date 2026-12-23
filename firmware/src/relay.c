/*
 * BU2152FS relay driver chain on SPI2 (PB13 SCK, PB15 MOSI, PB12 latch).
 * SPI setup as stock: master, mode 0, MSB first, 8 bit,
 * f = PCLK1/32 = 1 MHz, software NSS (CR1 = 0x0364).
 * A word is sent as 3 bytes (bits 23..16, 15..8, 7..0), then the latch is
 * pulsed low -> high.
 */
#include "relay.h"
#include "board.h"

static SPI_HandleTypeDef hspi2;
static uint32_t word;
static uint8_t mask_l, mask_c;
static int cache_c = -1, cache_l = -1, cache_t = -1;

static void send(void)
{
    uint8_t buf[3] = {(uint8_t)(word >> 16), (uint8_t)(word >> 8), (uint8_t)word};

    pin_set(PIN_SPI_LATCH, true);
    if (HAL_SPI_Transmit(&hspi2, buf, 3, 10) != HAL_OK)
        return;                       /* latch not pulsed: outputs keep the old word */
    pin_set(PIN_SPI_LATCH, false);
    for (volatile int d = 0; d < 20; d++) { }
    pin_set(PIN_SPI_LATCH, true);
}

bool relay_init(void)
{
    __HAL_RCC_SPI2_CLK_ENABLE();
    __HAL_RCC_SPI2_FORCE_RESET();
    __HAL_RCC_SPI2_RELEASE_RESET();

    hspi2.Instance = SPI2;
    hspi2.Init.Mode = SPI_MODE_MASTER;
    hspi2.Init.Direction = SPI_DIRECTION_2LINES;
    hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
    hspi2.Init.NSS = SPI_NSS_SOFT;
    hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;
    hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi2.Init.CRCPolynomial = 10;
    if (HAL_SPI_Init(&hspi2) != HAL_OK)
        return false;

    /* like stock: PA_PEN and ATU_EN off, word 0, then LPF 6 */
    pin_set(PIN_PA_PEN, false);
    pin_set(PIN_ATU_EN, false);
    word = 0;
    send();
    relay_set_lpf(6);
    return true;
}

uint32_t relay_word(void) { return word; }

void relay_set_lpf(uint8_t idx)
{
    if (idx >= LPF_COUNT)
        return;
    word = (word & ~RELAY_LPF_MASK) | (1UL << (11 - idx));
    send();
}

int relay_get_lpf(void)
{
    for (int i = 0; i < LPF_COUNT; i++)
        if (word & (1UL << (11 - i)))
            return i;
    return -1;
}

bool relay_lpf_valid(void)
{
    uint32_t b = word & RELAY_LPF_MASK;
    return b && !(b & (b - 1));
}

void relay_set_masks(uint8_t l, uint8_t c)
{
    mask_l = l;
    mask_c = c;
}

void relay_invalidate_cache(void)
{
    cache_c = cache_l = cache_t = -1;
}

static void put_c(uint8_t c)
{
    word &= ~0x000FF000UL;
    word |= (uint32_t)(c & mask_c) << 12;
    send();
}

static void put_l(uint8_t l)
{
    static const uint8_t pos[8] = {0, 23, 22, 2, 3, 4, 1, 21};
    l &= mask_l;
    for (int i = 0; i < 8; i++) {
        if (l & (1U << i)) word |= 1UL << pos[i];
        else               word &= ~(1UL << pos[i]);
    }
    send();
}

bool relay_set_c(uint8_t c)
{
    uint8_t v = c & mask_c;
    if (cache_c == v) return false;
    cache_c = v;
    put_c(v);
    return true;
}

bool relay_set_l(uint8_t l)
{
    uint8_t v = l & mask_l;
    if (cache_l == v) return false;
    cache_l = v;
    put_l(v);
    return true;
}

void relay_set_type(uint8_t t)
{
    if (cache_t == t) return;
    cache_t = t;
    if (t) word |= 1UL << 20;
    else   word &= ~(1UL << 20);
    send();
}

void relay_apply_atu_word(uint32_t w)
{
    word = (word & RELAY_LPF_MASK) | (w & RELAY_ATU_MASK);
    send();
}

/* word bit of RLY_L0..7; RLY_Cn is bit 19 - n, RLY_LC_TYP0 bit 20 */
static const uint8_t l_bit[8] = {21, 1, 4, 3, 2, 22, 23, 0};

uint32_t relay_atu_encode(uint8_t type, uint8_t l, uint8_t c)
{
    uint32_t w = type ? 1UL << 20 : 0;
    for (int n = 0; n < 8; n++) {
        if (l & (1U << n)) w |= 1UL << l_bit[n];
        if (c & (1U << n)) w |= 1UL << (19 - n);
    }
    return w;
}

void relay_atu_decode(uint32_t w, uint8_t *type, uint8_t *l, uint8_t *c)
{
    *type = (uint8_t)((w >> 20) & 1U);
    *l = *c = 0;
    for (int n = 0; n < 8; n++) {
        if (w & (1UL << l_bit[n]))   *l |= (uint8_t)(1U << n);
        if (w & (1UL << (19 - n)))   *c |= (uint8_t)(1U << n);
    }
}

void relay_clear_atu(void)
{
    relay_apply_atu_word(0);
}
