/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the clock chip's start, every write read back (si5351_regs.h). */
#include <string.h>
#include "si5351_regs.h"

#define REG_OUT   3u
#define REG_SSC   149u          /* bit 7: spread spectrum on PLL A, which only a key-up uses */
#define REG_RESET 177u
#define OUT_OFF   0xFFu           /* every output off, and the value that opens the read-back */

enum { P_WRITE = 0, P_OPEN, P_READ, P_LOOK_OPEN, P_LOOK, P_CLEAR, P_OUT, P_AUDIT_OPEN, P_AUDIT, P_LAST, P_END };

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
};
#define N_REST (sizeof rest / sizeof rest[0])
static const uint8_t look[3] = { REG_SSC, 183, 187 };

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
    unsigned n = 0;
    memset(s, 0, sizeof *s);
    s->phase = P_END;
    s->r.result = SI5351_SILENT;           /* nothing sent */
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
    s->at = s->tries = s->k = s->missed = 0;
    s->phase = P_WRITE;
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

static int next_row(si5351_start_t *s)
{
    s->at++;
    s->tries = s->k = 0;
    s->phase = s->at == SI5351_ROWS - 2 ? P_LOOK_OPEN : s->at < SI5351_ROWS ? P_WRITE
             : s->missed && s->r.result == SI5351_OK ? P_AUDIT_OPEN : P_END;
    return s->phase == P_END ? SI5351_DONE : SI5351_MORE;
}

static int more_tries(si5351_start_t *s)
{
    if (++s->tries >= SI5351_TRIES) return 0;
    if (s->r.retries < 255) s->r.retries++;
    return 1;
}

static void no_ack(si5351_start_t *s) { if (s->r.noack < 255) s->r.noack++; }

/* the row again, or the next one: what it holds is then judged by the audit, or, not acknowledged, refused */
static int try_failed(si5351_start_t *s, int silent, uint8_t reg, uint8_t want)
{
    if (silent) no_ack(s);
    if (more_tries(s)) {
        s->phase = P_WRITE;
        s->k = 0;
        return silent ? SI5351_WAIT : SI5351_MORE;
    }
    if (silent) note(s, SI5351_SILENT, reg, want, 0);
    s->missed = 1;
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

/* One register of the audit. Every read follows one 0xFF with no write between, so a bit read as 1 earlier in it is one the
 * FM chip has let go of: a 0 there is the clock chip's own. Sweep 0 only gathers those bits; what sweep 1 finds wrong
 * counts once sweep 2 finds the same row wrong. */
static int audit(const si5351_io_t *io, si5351_start_t *s)
{
    const si5351_write_t *w = &s->w[s->at];
    const uint8_t reg = (uint8_t)(w->reg + s->k), want = w->val[s->k];
    uint8_t b = 0;
    if (read_open(io, reg, &b) != 0) {
        no_ack(s);
        note(s, SI5351_SILENT, reg, want, 0);
        s->phase = P_LAST;
        return SI5351_MORE;
    }
    if (s->sweep > 0) {
        /* outputs off now: of register 3 only bit 2 (CLK2, off in receive too) means anything */
        const uint8_t miss = (uint8_t)((b ^ want) & (s->at == 0 ? 0x04u : si5351_readback_mask(reg)));
        const uint8_t proof = (uint8_t)(miss & (b | s->r.open));
        const uint16_t row = (uint16_t)(1u << s->at);
        if (proof && s->sweep == 1) s->suspect |= row;
        else if (proof && (s->suspect & row)) {
            note(s, SI5351_WRONG, reg, want, b);
            s->r.wrong |= proof;
        } else if (miss) {
            note(s, SI5351_UNSEEN, reg, want, b);
            s->r.hidden |= miss;
        }
    }
    s->r.open |= b;
    if (++s->k < w->len) return SI5351_MORE;
    s->k = 0;
    if (++s->at < SI5351_ROWS - 2) return SI5351_MORE;
    s->at = 0;
    if (++s->sweep > 2 || (s->sweep == 2 && !s->suspect)) s->phase = P_LAST;
    return SI5351_MORE;
}

int si5351_start_step(const si5351_io_t *io, si5351_start_t *s)
{
    static const uint8_t off = OUT_OFF, on = SI5351_RX_REG3;
    const si5351_write_t *w = &s->w[s->at < SI5351_ROWS ? s->at : SI5351_ROWS - 1];
    uint8_t reg = (uint8_t)(w->reg + s->k), want = w->val[s->k], b = 0, b0 = 0;
    switch (s->phase) {
    case P_WRITE:
        if (io->wr(io->ctx, w->reg, w->val, w->len) != 0) return try_failed(s, 1, w->reg, w->val[0]);
        if (s->at == 0 || w->reg == REG_RESET) return next_row(s);
        s->phase = w->reg == REG_OUT ? P_OUT : P_OPEN;
        return SI5351_MORE;
    case P_OPEN:
        if (io->wr(io->ctx, REG_OUT, &off, 1) != 0) return try_failed(s, 1, w->reg, w->val[0]);
        s->phase = P_READ;
        return s->tries ? SI5351_WAIT : SI5351_MORE;   /* an FM chip that lets go late */
    case P_READ:
        if (read_open(io, reg, &b) != 0) return try_failed(s, 1, reg, want);
        s->r.seen |= b;
        if ((b ^ want) & si5351_readback_mask(reg)) return try_failed(s, 0, reg, want);
        return ++s->k < w->len ? SI5351_MORE : next_row(s);

    case P_LOOK_OPEN:
        if (io->wr(io->ctx, REG_OUT, &off, 1) != 0) {
            no_ack(s);
            if (more_tries(s)) return SI5351_WAIT;
            note(s, SI5351_SILENT, REG_SSC, 0, 0);
        }
        s->k = 0;
        s->phase = P_LOOK;
        return SI5351_WAIT;
    case P_LOOK:
        if (read_open(io, look[s->k], &b) != 0) {
            no_ack(s);
            if (s->k == 0) {
                if (more_tries(s)) return SI5351_WAIT;
                note(s, SI5351_SILENT, REG_SSC, 0, 0);
            }
        }
        s->r.look[s->k] = b;
        if (s->k == 0 && (b & 0x80u)) {     /* spread spectrum on: nothing but the clock chip can say so */
            if (more_tries(s)) { s->phase = P_CLEAR; return SI5351_MORE; }
            note(s, SI5351_WRONG, REG_SSC, b & 0x7Fu, b);
            s->r.wrong |= 0x80u;
        }
        if (++s->k == sizeof look) { s->k = s->tries = 0; s->phase = P_WRITE; }
        return SI5351_MORE;
    case P_CLEAR:
        b = s->r.look[0] & 0x7Fu;
        if (io->wr(io->ctx, REG_SSC, &b, 1) != 0) no_ack(s);   /* read again anyway */
        s->phase = P_LOOK_OPEN;
        return SI5351_MORE;

    case P_OUT:   /* the last write is 0xFC, so bits 0 and 1 show in a read's first byte (the register number, 3) */
        if (read_open(io, REG_OUT, &b) != 0 || io->rd(io->ctx, REG_OUT, &b0, 1) != 0) return try_failed(s, 1, REG_OUT, want);
        b |= b0;
        b0 = (uint8_t)((b ^ want) & si5351_readback_mask(REG_OUT));
        if (!b0) return next_row(s);
        if (s->tries == SI5351_TRIES - 1 && (b0 & b)) {
            note(s, SI5351_WRONG, REG_OUT, want, b);
            s->r.wrong |= b0 & b;
        }
        return try_failed(s, 0, REG_OUT, want);

    case P_AUDIT_OPEN:
        s->at = s->k = s->sweep = 0;
        s->suspect = 0;
        s->phase = P_AUDIT;
        if (io->wr(io->ctx, REG_OUT, &off, 1) != 0) {
            no_ack(s);
            note(s, SI5351_SILENT, REG_OUT, off, 0);
            s->phase = P_LAST;
        }
        return SI5351_WAIT;
    case P_AUDIT:
        return audit(io, s);
    case P_LAST:  /* the outputs on again */
        if (io->wr(io->ctx, REG_OUT, &on, 1) != 0) {
            no_ack(s);
            if (more_tries(s)) return SI5351_WAIT;
            note(s, SI5351_SILENT, REG_OUT, on, 0);
        }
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
