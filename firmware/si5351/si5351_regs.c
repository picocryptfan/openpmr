/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the clock chip's start, every write read back (si5351_regs.h). */
#include <string.h>
#include "si5351_regs.h"

#define REG_OUT   3u
#define REG_RESET 177u
#define OUT_OFF   0xFFu           /* every output off, and the value that opens the read-back */

enum { P_WRITE = 0, P_OPEN, P_READ, P_LOOK_OPEN, P_LOOK, P_OUT, P_END };

/* What the receive and transmit states rely on and never write. Values: AN619's reset values, but 22 and 23, whose
 * bit 7 powers down two outputs this 3-output part hasn't got: a radio's chip read 0x80 there, and in 20 and 21.
 * Never written: 2 (interrupt masks, for a pin this part hasn't got; its low bits are reserved and it read 0x02), 183 (the
 * crystal's load: the stock sets 8 pF, power-on is 10 pF, and a change moves every frequency), 149 and 187 (no reset
 * value printed), 0 and 1 (status). */
static const si5351_write_t rest[] = {
    {   9, 1, { 0x00 } },               /* the OEB pin's masks */
    {  15, 1, { 0x00 } },               /* both PLLs from the crystal, CLKIN / 1 */
    {  22, 1, { 0x80 } },               /* bit 6, FBA_INT: PLL A's feedback fractional */
    {  23, 1, { 0x80 } },               /* bit 6, FBB_INT: PLL B's */
    {  24, 1, { 0x00 } },               /* CLK0 to CLK2 low when off */
    { 165, 3, { 0x00, 0x00, 0x00 } },   /* CLK0 to CLK2: no phase offset */
};
#define N_REST (sizeof rest / sizeof rest[0])
static const uint8_t look[3] = { 149, 183, 187 };

uint8_t si5351_readback_mask(uint8_t reg)
{
    switch (reg) {
    case 3:
    case 9:   return 0x07;           /* the three outputs this part has */
    case 15:  return 0xCC;
    case 22:
    case 23:  return 0x40;
    case 24:  return 0x3F;
    case 28:
    case 36:  return 0x03;
    case 44:
    case 52:
    case 60:
    case 165:
    case 166:
    case 167: return 0x7F;
    case REG_RESET: return 0x00;
    default:  return 0xFF;
    }
}

int si5351_start_init(uint32_t xtal_hz, si5351_start_t *s)
{
    si5351_plan_t rx;
    unsigned n = 0;
    memset(s, 0, sizeof *s);
    s->phase = P_END;
    if (si5351_rx_plan(xtal_hz, &rx) != 0 || rx.n + N_REST + 1u != SI5351_ROWS
        || rx.w[rx.n - 2].reg != REG_RESET || rx.w[rx.n - 1].reg != REG_OUT) return -1;
    s->w[n++] = (si5351_write_t){ REG_OUT, 1, { OUT_OFF } };
    for (unsigned i = 0; i < N_REST; i++) s->w[n++] = rest[i];
    for (unsigned i = 0; i < rx.n; i++) s->w[n++] = rx.w[i];
    s->w[SI5351_ROWS - 2].val[0] = 0xA0;   /* PLL A too: only at a start, an unkey resets PLL B alone */
    si5351_start_again(s);
    return 0;
}

void si5351_start_again(si5351_start_t *s)
{
    s->at = s->tries = s->k = 0;
    s->phase = P_WRITE;
    memset(&s->r, 0, sizeof s->r);
}

static int next_row(si5351_start_t *s)
{
    s->at++;
    s->tries = s->k = 0;
    s->phase = s->at == SI5351_ROWS ? P_END : s->at == SI5351_ROWS - 2 ? P_LOOK_OPEN : P_WRITE;
    return s->phase == P_END ? SI5351_DONE : SI5351_MORE;
}

static void no_ack(si5351_start_t *s) { if (s->r.noack < 255) s->r.noack++; }

static int try_failed(si5351_start_t *s, uint8_t reg, uint8_t want, uint8_t got)
{
    if (++s->tries < SI5351_TRIES) {
        if (s->r.retries < 255) s->r.retries++;
        s->phase = P_WRITE;
        s->k = 0;
        return SI5351_AGAIN;
    }
    if (s->r.fails++ == 0) {
        s->r.first_bad = reg;
        s->r.want = want;
        s->r.got = got;
    }
    return next_row(s);
}

/* the register as the second byte of a read from the one before it */
static int read_open(const si5351_io_t *io, uint8_t reg, uint8_t *val)
{
    uint8_t b[2] = { 0, 0 };
    const int rc = io->rd(io->ctx, (uint8_t)(reg - 1u), b, 2);
    *val = b[1];
    return rc;
}

int si5351_start_step(const si5351_io_t *io, si5351_start_t *s)
{
    static const uint8_t off = OUT_OFF;
    const si5351_write_t *w = &s->w[s->at < SI5351_ROWS ? s->at : SI5351_ROWS - 1];
    uint8_t reg = (uint8_t)(w->reg + s->k), b = 0, b0 = 0;
    switch (s->phase) {
    case P_WRITE:
        if (io->wr(io->ctx, w->reg, w->val, w->len) != 0) { no_ack(s); return try_failed(s, w->reg, w->val[0], 0); }
        if (s->at == 0 || w->reg == REG_RESET) return next_row(s);
        s->phase = w->reg == REG_OUT ? P_OUT : P_OPEN;
        return SI5351_MORE;
    case P_OPEN:
        if (io->wr(io->ctx, REG_OUT, &off, 1) != 0) { no_ack(s); return try_failed(s, w->reg, w->val[0], 0); }
        s->phase = P_READ;
        return SI5351_MORE;
    case P_READ:
        if (read_open(io, reg, &b) != 0) { no_ack(s); return try_failed(s, reg, w->val[s->k], 0); }
        s->r.seen |= b;
        if ((b ^ w->val[s->k]) & si5351_readback_mask(reg)) return try_failed(s, reg, w->val[s->k], b);
        return ++s->k < w->len ? SI5351_MORE : next_row(s);
    case P_LOOK_OPEN:
        if (io->wr(io->ctx, REG_OUT, &off, 1) != 0) no_ack(s);
        s->phase = P_LOOK;
        return SI5351_MORE;
    case P_LOOK:
        if (read_open(io, look[s->k], &s->r.look[s->k]) != 0) no_ack(s);
        if (++s->k == sizeof look) { s->k = 0; s->phase = P_WRITE; }
        return SI5351_MORE;
    case P_OUT:   /* the last write is 0xFC, so bits 0 and 1 show in a read's first byte (the register number, 3) */
        if (read_open(io, REG_OUT, &b) != 0 || io->rd(io->ctx, REG_OUT, &b0, 1) != 0) { no_ack(s); return try_failed(s, REG_OUT, w->val[0], 0); }
        b |= b0;
        return ((b ^ w->val[0]) & si5351_readback_mask(REG_OUT)) ? try_failed(s, REG_OUT, w->val[0], b) : next_row(s);
    default:
        return SI5351_DONE;
    }
}

int si5351_start_ok(const si5351_start_t *s)
{
    return s->phase == P_END && s->at == SI5351_ROWS && s->r.fails == 0;
}

int si5351_status(const si5351_io_t *io, uint8_t *val)
{
    return read_open(io, 0, val);
}
