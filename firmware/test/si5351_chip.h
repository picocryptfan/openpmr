/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-start: the clock chip in RAM for the host tests, with the FM chip that answers at its address (si5351_regs.h).
 * Both drive the data line, so a bit either holds low reads 0. The FM chip's bytes, from a radio's reads of 23 Dec 2026:
 * the first the register number sent (bits 0 to 5; bit 7 comes and goes, off here), the second the first value byte of
 * the last write, the rest 0. Faults: a register that keeps its value, one write lost, no acknowledge. */
#ifndef SI5351_CHIP_H
#define SI5351_CHIP_H
#include <string.h>
#include "si5351_regs.h"

typedef struct {
    uint8_t reg[256];
    uint8_t stuck[256];      /* 1: a write is acknowledged and lost */
    uint8_t written[256];
    int fm;                  /* 1: the FM chip answers too */
    uint8_t hold;            /* the bits of a second byte it never lets go of */
    uint8_t fm2;
    int no3;                 /* 1: register 3 reads 0 in bits 3 to 7 */
    int lose;                /* the n-th write from now (1 on) is acknowledged by the FM chip and lost; 0: none */
    int blank;               /* the n-th read from now shows only 0s, once */
    int let_go;              /* the n-th read from now hides nothing, once */
    int hide;                /* the chance, in 1,000, that the FM chip hides a bit of a second byte: each bit, each read */
    uint32_t seed;
    int nack;                /* the next n transactions aren't acknowledged; -1: none ever is */
    int n_rd, n_wr, bytes;
    uint8_t order[256];
} chip_t;

/* AN619's values, and for 2, 16-23, 183 and 187 what the radio's chip showed; unknown: whatever isn't printed */
static inline void chip_power_on(chip_t *c, uint8_t unknown)
{
    memset(c, 0, sizeof *c);
    c->fm = 1;
    c->reg[2] = 0x02;
    memset(c->reg + 16, 0x80, 8);
    memset(c->reg + 26, unknown, 93 - 26);
    memset(c->reg + 149, unknown, 165 - 149);
    c->reg[183] = 0xD2;
    c->reg[187] = 0xD2;
}

static inline int chip_nacks(chip_t *c)
{
    if (c->nack > 0) { c->nack--; return 1; }
    return c->nack < 0;
}

static inline uint8_t chip_hides(chip_t *c)
{
    uint8_t m = c->hold;
    for (int i = 0; c->hide && i < 8; i++) {
        c->seed = c->seed * 1103515245u + 12345u;
        if ((int)((c->seed >> 12) % 1000u) < c->hide) m |= (uint8_t)(1u << i);
    }
    return c->let_go > 0 && --c->let_go == 0 ? 0 : m;
}

static inline int chip_rd(void *ctx, uint8_t reg, uint8_t *val, size_t len)
{
    chip_t *c = ctx;
    c->n_rd++;
    c->bytes += (int)len + 3;
    if (chip_nacks(c)) return -1;
    const uint8_t hides = chip_hides(c);
    for (size_t i = 0; i < len; i++) {
        val[i] = c->reg[(reg + i) & 0xFF];
        if (c->no3 && ((reg + i) & 0xFF) == 3) val[i] &= 0x07;
        if (c->fm) val[i] &= i == 0 ? reg & 0x3Fu : i == 1 ? c->fm2 & ~hides : 0u;
    }
    if (c->blank > 0 && --c->blank == 0) memset(val, 0, len);
    return 0;
}

static inline int chip_wr(void *ctx, uint8_t reg, const uint8_t *val, size_t len)
{
    chip_t *c = ctx;
    if (c->n_wr < 256) c->order[c->n_wr] = reg;
    c->n_wr++;
    c->bytes += (int)len + 2;
    if (chip_nacks(c)) return -1;
    c->fm2 = val[0];
    if (c->lose > 0 && --c->lose == 0) return 0;
    for (size_t i = 0; i < len; i++) {
        const uint8_t r = (uint8_t)(reg + i);
        c->written[r] = 1;
        if (r > 1 && r != 177 && !c->stuck[r]) c->reg[r] = val[i];
    }
    return 0;
}
#endif
