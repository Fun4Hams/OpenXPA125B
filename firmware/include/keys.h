/*
 * Front keys, scanned every 25 ms like stock.
 * Masks: PA = 1 (PB9), BAND = 2 (PE0), ATU = 4 (PE1), PWR = 8 (PE2).
 * Events: PRESS on a new key, LONG after 12 scans (300 ms), then REPEAT with
 * a shrinking interval (15, 10, 5, 4, 4 ... scans), RELEASE when let go.
 */
#ifndef KEYS_H
#define KEYS_H

#include <stdbool.h>
#include <stdint.h>

#define KEY_PA    1u
#define KEY_BAND  2u
#define KEY_ATU   4u
#define KEY_PWR   8u

typedef enum {
    KEV_RELEASE = 1,
    KEV_PRESS = 2,
    KEV_REPEAT = 4,
    KEV_LONG = 5,
} key_event_t;

typedef struct {
    key_event_t type;
    uint8_t mask;
} key_msg_t;

void keys_scan(void);                  /* call every 25 ms */
bool keys_get(key_msg_t *m);
void keys_flush(void);
uint8_t keys_held(void);

#endif
