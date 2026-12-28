/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the clock chip's start, every write read back (si5351_regs.h). */
#include <string.h>
#include "si5351_regs.h"

#define REG_OUT   3u
#define REG_SSC   149u          /* bit 7: spread spectrum on PLL A, which only a key-up uses */
#define REG_RESET 177u
#define OUT_OFF   0xFFu           /* every output off, and the value that opens the read-back */

enum { P_WRITE = 0, P_OPEN, P_READ, P_LOOK, P_ON, P_ON_READ, P_END };

/* What the receive and transmit states rely on and never write. Values: AN619's reset values, but 22 and 23, whose
 * bit 7 powers down two outputs this 3-output part hasn't got: a radio's chip read 0x80 there, and in 20 and 21.
 * Never written: 2 (interrupt masks, for a pin this part hasn't got; its low bits are reserved and it read 0x02), 183 (the
 * crystal's load: the stock sets 8 pF, power-on is 10 pF, and a change moves every frequency), 187 (no reset value printed),
 * 0 and 1 (status). 149 only when its bit 7 reads 1. */
static const si5351_write_t rest[] = {
    {   9, 1, { 0x00 } },               /* the OEB pin's masks */
    {  15, 1, { 0x00 } },               /* both PLLs from the crystal, CLKIN / 1 */
    {  22, 1, { 0x80 } },               /* bit 6, FBA_INT: PLL A's feedback fractional */
    {  23, 1, { 0x80 } },               /* bit 6, FBB_INT: PLL B's */
    {  24, 1, { 0x00 } },               /* CLK0 to CLK2 low when off */
    { 165, 3, { 0x00, 0x00, 0x00 } },   /* CLK0 to CLK2: no phase offset */
    { REG_SSC, 1, { 0x00 } },           /* only its bit 7 counts, and it's written only when that reads 1 */
};
#define N_REST (sizeof rest / sizeof rest[0])
static const uint8_t look[2] = { 183, 187 };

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
    case REG_SSC:   return 0x80;
    case REG_RESET: return 0x00;
    default:  return 0xFF;
    }
}

int si5351_start_init(uint32_t xtal_hz, si5351_start_t *s)
{
    si5351_plan_t rx;
    unsigned n = 0, bytes = 0;
    memset(s, 0, sizeof *s);
    s->phase = P_END;
    s->r.result = SI5351_SILENT;           /* nothing sent */
    if (si5351_rx_plan(xtal_hz, &rx) != 0 || rx.n + N_REST != SI5351_ROWS
        || rx.w[rx.n - 2].reg != REG_RESET || rx.w[rx.n - 1].reg != REG_OUT) return -1;
    s->w[n++] = (si5351_write_t){ REG_OUT, 1, { OUT_OFF } };
    for (unsigned i = 0; i < N_REST; i++) s->w[n++] = rest[i];
    for (unsigned i = 0; i < rx.n - 1u; i++) { s->w[n++] = rx.w[i]; }   /* its last, the outputs on, is P_ON's */
    s->w[SI5351_ROWS - 1].val[0] = 0xA0;   /* PLL A too: only at a start, an unkey resets PLL B alone */
    for (unsigned i = 0; i < SI5351_ROWS - 1u; i++) bytes += s->w[i].len;
    if (bytes != SI5351_BYTES) return -1;
    si5351_start_again(s);
    return 0;
}

void si5351_start_again(si5351_start_t *s)
{
    s->phase = P_WRITE;
    s->at = s->k = s->i = s->sweep = s->tries = s->mute = 0;
    memset(&s->r, 0, sizeof s->r);
}

/* the first of the worst kind stays in the record */
static void note(si5351_start_t *s, uint8_t result, uint8_t reg, uint8_t want, uint8_t got)
{
    if (result <= s->r.result) return;
    s->r.result = result;
    s->r.reg = reg;
    s->r.want = want;
    s->r.got = got;
}

static int more_tries(si5351_start_t *s)
{
    if (s->tries + 1u >= SI5351_TRIES) return 0;
    s->tries++;
    s->r.retries++;
    return 1;
}

/* Not acknowledged: the same again after a wait. SI5351_TRIES in a row, and neither chip is there: the outputs on, and over. */
static int silent(si5351_start_t *s, uint8_t reg)
{
    if (s->r.noack < 255) s->r.noack++;
    if (++s->mute < SI5351_TRIES) return SI5351_WAIT;
    note(s, SI5351_SILENT, reg, 0, 0);
    s->mute = s->tries = 0;
    s->phase = s->phase < P_ON ? P_ON : P_END;
    return s->phase == P_END ? SI5351_DONE : SI5351_WAIT;
}

/* the register as the second byte of a read from the one before it */
static int read_open(const si5351_io_t *io, uint8_t reg, uint8_t *val)
{
    uint8_t b[2] = { 0, 0 };
    const int rc = io->rd(io->ctx, (uint8_t)(reg - 1u), b, 2);
    *val = b[1];
    return rc;
}

/* one register read in a sweep, held against what belongs there */
static void judge(si5351_start_t *s, uint8_t reg, uint8_t want, uint8_t b)
{
    /* outputs off now: of register 3 only bit 2 (CLK2, off in receive too) means anything */
    const uint8_t miss = (uint8_t)((b ^ want) & (s->at == 0 ? 0x04u : si5351_readback_mask(reg)));
    uint8_t *now = &s->now[s->i], *bad = &s->bad[s->i];
    *now = (uint8_t)((s->sweep ? *now : 0u) | (miss & b));
    if (miss) note(s, SI5351_UNSEEN, reg, want, b);
    s->r.unsure |= miss;
    if (!s->sweep) return;
    *bad = s->tries ? *bad & *now : *now;
    /* only from the last try: a bus that goes silent sooner ends the start as SILENT */
    if (*bad && s->tries + 1u == SI5351_TRIES) note(s, SI5351_WRONG, reg, want, b | *now);
}

int si5351_start_step(const si5351_io_t *io, si5351_start_t *s)
{
    static const uint8_t off = OUT_OFF, on = SI5351_RX_REG3;
    const si5351_write_t *w = &s->w[s->at];
    const uint8_t reg = (uint8_t)(w->reg + s->k);
    uint8_t b = 0, b2 = 0;
    switch (s->phase) {
    case P_WRITE:
        if (reg != REG_SSC || (s->r.look[0] & 0x80u)) {
            b = s->r.look[0] & 0x7Fu;                    /* spread spectrum read as on: only its own bit cleared */
            if (io->wr(io->ctx, reg, reg == REG_SSC ? &b : w->val, w->len) != 0) return silent(s, reg);
            s->mute = 0;
        }
        if (++s->at == SI5351_ROWS) { s->at = 0; s->phase = P_OPEN; }
        return SI5351_MORE;
    case P_OPEN:
        if (io->wr(io->ctx, REG_OUT, &off, 1) != 0) return silent(s, REG_OUT);
        s->mute = 0;
        s->phase = P_READ;
        return SI5351_WAIT;                              /* an FM chip that lets go late */
    case P_READ:
        if (read_open(io, reg, &b) != 0) return silent(s, reg);
        s->mute = 0;
        judge(s, reg, w->val[s->k], b);
        if (reg == REG_SSC) s->r.look[0] = (uint8_t)((s->sweep ? s->r.look[0] : 0u) | b);
        s->i++;
        if (++s->k < w->len) return SI5351_MORE;
        s->k = 0;
        if (++s->at < SI5351_ROWS - 1) return SI5351_MORE;
        s->at = s->i = 0;
        s->sweep ^= 1u;
        if (s->sweep) return SI5351_MORE;
        if (s->r.result != SI5351_OK && more_tries(s)) {
            s->r.result = SI5351_OK;
            s->r.unsure = 0;
            s->phase = P_WRITE;
        } else {
            s->tries = 0;
            s->phase = P_LOOK;
        }
        return SI5351_MORE;
    case P_LOOK:                                         /* for diag, not judged */
        if (read_open(io, look[s->k], &s->r.look[s->k + 1u]) != 0) return silent(s, look[s->k]);
        s->mute = 0;
        if (++s->k == sizeof look) { s->k = 0; s->phase = P_ON; }
        return SI5351_MORE;
    case P_ON:
        b = s->r.look[0] & 0x7Fu;                        /* spread spectrum seen only in the last try: cleared, not read again */
        if (s->r.look[0] & 0x80u) (void)io->wr(io->ctx, REG_SSC, &b, 1);
        if (io->wr(io->ctx, REG_OUT, &on, 1) != 0) return silent(s, REG_OUT);
        s->mute = 0;
        s->phase = P_ON_READ;
        return SI5351_MORE;
    case P_ON_READ:   /* bits 0 and 1 show in a read's first byte: the register number sent is 3 */
        if (io->rd(io->ctx, REG_OUT, &b, 1) != 0 || io->rd(io->ctx, REG_OUT, &b2, 1) != 0) return silent(s, REG_OUT);
        s->mute = 0;
        b = (uint8_t)((b | b2) & 0x03u);
        if (b && more_tries(s)) {
            s->phase = P_ON;
            return SI5351_MORE;
        }
        if (b) note(s, SI5351_WRONG, REG_OUT, on, on | b);
        s->r.unsure |= b;
        s->phase = P_END;
        return SI5351_DONE;
    default:
        return SI5351_DONE;
    }
}

int si5351_status(const si5351_io_t *io, uint8_t *val)
{
    return read_open(io, 0, val);
}
