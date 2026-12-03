#include "keys.h"
#include "board.h"

#define QLEN 10

static key_msg_t q[QLEN];
static uint8_t q_head, q_tail;
static uint8_t held, last_nonzero;
static uint16_t count, interval;
static bool first_long;
static uint8_t prev_raw;

static uint8_t raw_keys(void)
{
    uint8_t v = 0;
    if (!pin_read(PIN_KEY_ATU))  v |= KEY_ATU;
    if (!pin_read(PIN_KEY_BAND)) v |= KEY_BAND;
    if (!pin_read(PIN_KEY_PA))   v |= KEY_PA;
    if (!pin_read(PIN_PWR_KEY))  v |= KEY_PWR;
    return v;
}

static void push(key_event_t t, uint8_t m)
{
    uint8_t n = (uint8_t)((q_head + 1) % QLEN);
    if (n == q_tail) return;           /* full: drop, like a full RTOS queue */
    q[q_head].type = t;
    q[q_head].mask = m;
    q_head = n;
}

/* stock samples twice 10 ms apart; two scans 25 ms apart serve the same purpose */
void keys_scan(void)
{
    uint8_t now = raw_keys();
    uint8_t v = (now == prev_raw) ? now : 0;
    prev_raw = now;

    uint8_t pressed = (uint8_t)((v ^ held) & v);
    held = v;
    if (v) last_nonzero = v;

    if (pressed) {
        count = 12;
        interval = 15;
        first_long = true;
        push(KEV_PRESS, pressed);
    } else if (held) {
        if (count) { count--; return; }
        push(first_long ? KEV_LONG : KEV_REPEAT, held);
        first_long = false;
        count = interval;
        interval = (interval > 4) ? (uint16_t)(interval - 5 < 4 ? 4 : interval - 5) : 4;
    } else if (last_nonzero) {
        first_long = false;
        push(KEV_RELEASE, last_nonzero);
        last_nonzero = 0;
    }
}

bool keys_get(key_msg_t *m)
{
    if (q_tail == q_head) return false;
    *m = q[q_tail];
    q_tail = (uint8_t)((q_tail + 1) % QLEN);
    return true;
}

void keys_flush(void)
{
    q_tail = q_head;
}

uint8_t keys_held(void)
{
    return held;
}
