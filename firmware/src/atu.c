#include "atu.h"
#include "board.h"
#include "meas.h"
#include "relay.h"

#define GOOD_ENOUGH   150u
#define SUCCESS_LIMIT 650u
#define MAX_SETTLE    50          /* guard; stock loops without a limit */

static void (*wait)(uint32_t);

/* coarse L/C steps */
static const uint8_t steps17[17] = {0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 254, 255};
/* fine search step sizes and directions */
static const int16_t fine_step[8] = {1, 2, 3, 4, 5, 6, 7, 8};
static const int16_t fine_dir[2] = {1, -1};

#define CARRIER_MIN_W   0.2f      /* below this a reading is not usable */
#define CARRIER_LOST_MS 500u      /* give up after this long without RF */
static uint32_t t_carrier;
static bool lost;

static uint32_t metric_now(void)
{
    if (meas_pin_now() < CARRIER_MIN_W) {
        if ((uint32_t)(HAL_GetTick() - t_carrier) >= CARRIER_LOST_MS)
            lost = true;
        return ATU_NO_CARRIER;
    }
    t_carrier = HAL_GetTick();
    float m = meas.atu_metric;
    return (m > 0.0f) ? (uint32_t)m : 0u;
}

static int64_t sq(int64_t d) { return d * d; }

/* read until two consecutive readings agree */
static uint32_t read_stable(void)
{
    uint32_t a = metric_now(), b = a;
    for (int i = 0; i < MAX_SETTLE; i++) {
        wait(2);
        b = metric_now();
        if (b == a || (a <= 5 && b <= 5) || sq((int64_t)b - (int64_t)a) <= 25)
            break;
        a = b;
    }
    return (a <= b) ? a : b;
}

static uint32_t read_avg(int n)
{
    if (n <= 1) {
        wait(2);
        return read_stable();
    }
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) {
        wait(2);
        sum += read_stable();
    }
    return sum / (uint32_t)n;
}

/* re-measure until stable; accept if not worse than *v */
static bool confirm(uint32_t *v, int n)
{
    uint32_t prev = *v, cur = prev;
    for (int it = 0; it < MAX_SETTLE; it++) {
        uint32_t sum = 0;
        for (int i = 0; i < n; i++) {
            wait(5);
            sum += read_avg(1);
        }
        cur = sum / (uint32_t)n;
        if (sq((int64_t)cur - (int64_t)prev) < 4)
            break;
        prev = cur;
    }
    if (cur > prev) cur = prev;
    if (*v < cur) return false;
    *v = cur;
    return true;
}

static void coarse(atu_result_t *r)
{
    uint32_t best = r->metric;         /* straight through, see atu_search() */

    for (uint8_t t = 0; t < 2; t++) {
        relay_set_type(t);
        for (int li = 0; li < 17; li++) {
            if (!relay_set_l(steps17[li]))
                continue;
            for (int ci = 0; ci < 17; ci++) {
                if (!relay_set_c(steps17[ci]))
                    continue;
                wait(2);
                uint32_t v = read_avg(3);
                if (lost)
                    return;
                if (best > v && confirm(&v, 3)) {
                    best = v;
                    r->metric = v;
                    r->c = steps17[ci];
                    r->l = steps17[li];
                    r->type = t;
                }
                if (v <= GOOD_ENOUGH && confirm(&v, 3)) {
                    r->metric = v;
                    r->c = steps17[ci];
                    r->l = steps17[li];
                    r->type = t;
                    return;
                }
            }
        }
    }
}

static int step_wrap(int v, int delta)
{
    v += delta;
    if (v > 0xFF && delta > 0) return 0;
    if (v < 0 && delta < 0) return 0xFF;
    return v & 0xFF;
}

/* walk L around the best point for each C offset */
static void fine(atu_result_t *r)
{
    bool improved = false;
    relay_set_c(r->c);
    relay_set_l(r->l);
    relay_set_type(r->type);

    int l_base = r->l, c_cur = r->c;
    int best_c = r->c, best_l = r->l;
    uint32_t best = r->metric;
    int c_step = 0, c_dir = 0;

    do {
        int l0 = l_base;
        for (int j = 0; j < 2; j++) {
            int l = l0;
            for (int k = 0; k < 8; k++) {
                if (relay_set_l((uint8_t)l))
                    wait(10);
                uint32_t v = read_avg(1);
                if (lost)
                    return;
                if (best > v && confirm(&v, 3)) {
                    best = v;
                    best_c = c_cur;
                    best_l = l;
                    improved = true;
                }
                l = step_wrap(l, fine_step[k] * fine_dir[j]);
            }
        }
        if (improved) {
            improved = false;
            relay_set_l((uint8_t)best_l);
            l_base = best_l;
            continue;
        }
        c_step++;
        l_base = r->l;
        if (c_step < 8) {
            c_cur = step_wrap(c_cur, fine_step[c_step] * fine_dir[c_dir]);
            relay_set_c((uint8_t)c_cur);
            continue;
        }
        c_dir++;
        if (c_dir > 1)
            break;
        c_cur = r->c;
        c_step = 0;
        relay_set_c((uint8_t)c_cur);
    } while (best > GOOD_ENOUGH);

    r->c = (uint8_t)best_c;
    r->l = (uint8_t)best_l;
    r->metric = best;
}

bool atu_search(atu_result_t *best, void (*wait_ms)(uint32_t))
{
    wait = wait_ms;
    lost = false;
    t_carrier = HAL_GetTick();
    best->metric = 0x7FFFFFFFu;
    best->l = best->c = best->type = 0;

    relay_invalidate_cache();
    relay_set_c(0);
    wait(10);
    relay_set_l(0);
    wait(10);
    relay_set_type(0);
    wait(500);

    /* Measure straight through (all relays off) first. The grid skips it: the
     * relays are already at 0, and it only measures after a change. Stock gets
     * to it only halfway through the grid, usually after an early stop, and so
     * adds L and C even to a perfectly matched antenna. */
    uint32_t v = read_avg(3);
    if (!lost && confirm(&v, 3))
        best->metric = v;

    if (best->metric > GOOD_ENOUGH && !lost)
        coarse(best);
    if (best->metric > GOOD_ENOUGH && !lost)
        fine(best);
    if (lost)
        best->metric = ATU_NO_CARRIER;

    relay_set_c(best->c);
    relay_set_l(best->l);
    relay_set_type(best->type);
    return best->metric <= SUCCESS_LIMIT;
}
