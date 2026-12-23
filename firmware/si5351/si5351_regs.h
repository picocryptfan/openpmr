/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Si5351 registers our start leaves out, and a start that checks
 * every write, portable C11 (the plan itself is si5351_plan.h).
 *
 * The chip keeps its registers over an MCU reset, and the receive plan writes only 3, 16-18,
 * PLL B, multisynths 0 and 1 and 177. A register it leaves out that once took a wrong value
 * keeps it until the power goes. This table gives each one that can move CLK0-CLK2 its value,
 * under a mask: bits outside it (reserved, or the outputs this 3-output part hasn't got) are
 * written back as read. AN619 is Skyworks' AN619 Rev. 0.8, the chip's register map. */
#ifndef SI5351_REGS_H
#define SI5351_REGS_H
#include <stddef.h>
#include <stdint.h>
#include "si5351_plan.h"

#define SI5351_TRIES 3u          /* each write, its read-back included */

/* Where a value comes from. Only SI5351_SRC_POWER_ON is written at every start. */
enum {
    SI5351_SRC_POWER_ON = 1,     /* AN619's "Reset value" of that register */
    SI5351_SRC_AN619 = 2         /* AN619 prints no reset value (x); the setting its text asks for */
};
typedef struct { uint8_t reg, mask, val, src; } si5351_rest_t;
#define SI5351_REST_N 12u
extern const si5351_rest_t si5351_rest[SI5351_REST_N];

typedef struct {
    int (*rd)(void *ctx, uint8_t reg, uint8_t *val);                       /* 0: acknowledged */
    int (*wr)(void *ctx, uint8_t reg, const uint8_t *val, size_t len);     /* 0: acknowledged */
    void (*wait_ms)(void *ctx, unsigned ms);
    void *ctx;
} si5351_io_t;

typedef struct {
    uint8_t writes;      /* writes asked for: rows of the table and of the plan */
    uint8_t retries;     /* tries past the first, all writes together (up to 255) */
    uint8_t fails;       /* writes never acknowledged, or never read back right */
    uint8_t first_bad;   /* the first of those's register, 0 when none */
} si5351_result_t;

/* The bits of reg a read-back must match: 0 for 177, whose bits clear themselves. */
uint8_t si5351_readback_mask(uint8_t reg);

/* Writes the table (all 0: only the SI5351_SRC_POWER_ON rows), then the plan in its own order,
 * so its PLL reset and register 3 come last. Each write is acknowledged and read back, else
 * tried again, SI5351_TRIES in all, 1 ms apart; one that never takes is counted and the rest
 * still go out. A table row whose register can't be read is not written: its other bits aren't
 * known. *r is cleared first. Returns r->fails. */
int si5351_start(const si5351_io_t *io, const si5351_plan_t *plan, int all, si5351_result_t *r);
#endif
