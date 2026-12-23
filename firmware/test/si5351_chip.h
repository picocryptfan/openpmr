/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read: a Si5351 in RAM for the host tests: its registers, what power-on gives them where AN619
 * says so, and faults: a register that never takes a write, NACKs for a while or for good. */
#ifndef SI5351_CHIP_H
#define SI5351_CHIP_H
#include <string.h>
#include "si5351_regs.h"

typedef struct {
    uint8_t reg[256];
    uint8_t stuck[256];      /* 1: writes are acknowledged and lost */
    int nack;                /* the next n transactions aren't acknowledged; -1: none ever is */
    int nack_reg;            /* this register alone is never acknowledged; -1: none */
    int n_rd, n_wr, ms;
    uint8_t order[64];       /* the first writes' registers, in order */
} chip_t;

static inline void chip_power_on(chip_t *c, uint8_t unknown)
{
    memset(c, 0, sizeof *c);
    c->nack_reg = -1;
    memset(c->reg + 26, unknown, 93 - 26);          /* AN619: x at power-on */
    memset(c->reg + 149, unknown, 165 - 149);
    c->reg[183] = (uint8_t)(0xC0 | (unknown & 0x3F));
    c->reg[187] = unknown;
}

static inline int chip_nacks(chip_t *c, uint8_t reg)
{
    if (c->nack > 0) { c->nack--; return 1; }
    return c->nack < 0 || c->nack_reg == reg;
}

static inline int chip_rd(void *ctx, uint8_t reg, uint8_t *val)
{
    chip_t *c = ctx;
    c->n_rd++;
    if (chip_nacks(c, reg)) return -1;
    *val = c->reg[reg];
    return 0;
}

static inline int chip_wr(void *ctx, uint8_t reg, const uint8_t *val, size_t len)
{
    chip_t *c = ctx;
    if (c->n_wr < 64) c->order[c->n_wr] = reg;
    c->n_wr++;
    if (chip_nacks(c, reg)) return -1;
    for (size_t i = 0; i < len; i++)
        if (reg + i != 177 && !c->stuck[(reg + i) & 0xFF]) c->reg[(reg + i) & 0xFF] = val[i];
    return 0;
}

static inline void chip_wait(void *ctx, unsigned ms) { ((chip_t *)ctx)->ms += (int)ms; }

static inline si5351_io_t chip_io(chip_t *c)
{
    const si5351_io_t io = { chip_rd, chip_wr, chip_wait, c };
    return io;
}

/* the start as it was before clk-read: the plan's writes, no check */
static inline void chip_old_start(chip_t *c, const si5351_plan_t *p)
{
    for (uint8_t i = 0; i < p->n; i++) (void)chip_wr(c, p->w[i].reg, p->w[i].val, p->w[i].len);
}
#endif
