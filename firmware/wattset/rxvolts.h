/* rxvolts: the supply's volts as last read in receive, for the drive of a key-up set in watts (docs/reports/watts-power.md).
 * More volts means less drive, so the figure is the highest of the averages read wholly in receive over the last 10 s of
 * receiving: a supply still low after an unkey never asks for more. Time spent keyed doesn't count, so a long key-up leaves
 * the figure from before it. Portable C11, no hardware; main loop only. */
#ifndef RXVOLTS_H
#define RXVOLTS_H

#include <stdint.h>

#define RXVOLTS_SECONDS 11u         /* the second under way and the 10 before it */
#define RXVOLTS_MIN_10MV 900u       /* under 9.0 V: not believed */

typedef struct {
    uint32_t last;                  /* the last tick's ms */
    uint16_t into;                  /* ms into the second under way */
    uint16_t best[RXVOLTS_SECONDS]; /* 10 mV, 0 none */
    uint8_t at, was_rx, mixed;      /* mixed: the average under way holds reads made keyed */
} rxvolts_t;

/* Each main loop tick: v10mv the supply's new average in 10 mV, 0 when this tick made none. */
void rxvolts_tick(rxvolts_t *r, uint32_t ms, int receiving, uint32_t v10mv);
float rxvolts_get(const rxvolts_t *r);  /* volts, 0 not known */

#endif
