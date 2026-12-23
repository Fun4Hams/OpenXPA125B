/*
 * ATU tune search with the same steps as stock: a coarse 2 x 17 x 17 grid,
 * then a fine search around the best point. The metric is meas.atu_metric
 * (ATU_G bridge detector while TUNE = 1); lower is better.
 */
#ifndef ATU_H
#define ATU_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t metric;
    uint8_t l, c, type;
} atu_result_t;

/* r.metric when the carrier was missing. Without RF the detector reads 0, which
 * would look like a perfect match (and does in stock). */
#define ATU_NO_CARRIER 100000u

/* Runs the search with TUNE and ATU_EN already set and masks configured.
 * Returns true if the final metric is <= 650 (stock success criterion). */
bool atu_search(atu_result_t *best, void (*wait_ms)(uint32_t));

#endif
