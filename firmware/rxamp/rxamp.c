/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-amp-test, a test image's part (rxamp.h). */
#include <string.h>
#include "rxamp.h"

const uint32_t rxamp_dials[RXAMP_DIALS] = { 5000000u, 7130000u, 10000000u, 144390000u, 435250000u };

#define OTHERS ((uint16_t)~RXAMP_MASK)
_Static_assert(RXAMP_MASK == 0x0180u && (RXAMP_BYPASS & OTHERS) == 0 && (RXAMP_OFF & OTHERS) == 0
               && (RXAMP_NORMAL & OTHERS) == 0, "bits 7 and 8 only");

static int reg_read(const expander_t *ex, uint8_t reg, uint16_t *v)
{
    uint8_t b[2] = { 0, 0 };
    for (unsigned t = 0; t < RXAMP_TRIES; t++) {
        if (softi2c_write_read(ex->bus, RXAMP_ADDR7, &reg, 1, b, 2) == SOFTI2C_OK) {
            *v = (uint16_t)(b[0] | b[1] << 8);
            return 1;
        }
    }
    *v = 0;
    return 0;
}

static int row_up(const expander_t *ex)
{
    return ex->bus && (ex->started & (1u << RXAMP_ROW)) && expander_startup[RXAMP_ROW].addr7 == RXAMP_ADDR7;
}

int rxamp_put(const expander_t *ex, uint16_t two)
{
    uint16_t now, back;
    if (!row_up(ex)) return RXAMP_PUT_NO_ROW;
    if (two != RXAMP_BYPASS && two != RXAMP_OFF) return RXAMP_PUT_VALUE;
    int st = RXAMP_PUT_IO;
    for (unsigned t = 0; t < RXAMP_TRIES; t++) {
        if (!reg_read(ex, EXP_REG_OUTPUT, &now)) return RXAMP_PUT_IO;
        if ((now ^ ex->output[RXAMP_ROW]) & OTHERS) return RXAMP_PUT_OTHER;
        const uint16_t next = (uint16_t)((now & OTHERS) | two);
        const uint8_t w[3] = { EXP_REG_OUTPUT, (uint8_t)next, (uint8_t)(next >> 8) };
        if (softi2c_write(ex->bus, RXAMP_ADDR7, w, sizeof w) != SOFTI2C_OK) { st = RXAMP_PUT_IO; continue; }
        if (reg_read(ex, EXP_REG_OUTPUT, &back) && back == next) return RXAMP_PUT_OK;
        st = RXAMP_PUT_NOT_TAKEN;
    }
    return st;
}

static rxamp_step_t *step(const rxamp_io_t *io, rxamp_t *r, unsigned what, int st, uint32_t v)
{
    static rxamp_step_t spare;
    const int during = what == RXAMP_S_SEEN || what == RXAMP_S_AGAIN || what == RXAMP_S_DIAL;
    rxamp_step_t *s = &spare;
    if (r->n < (during ? RXAMP_STEPS - RXAMP_LAST : RXAMP_STEPS)) s = &r->s[r->n++];
    else {
        r->lost++;
        if (!during) s = &r->s[RXAMP_STEPS - 1u];   /* the undo's last try, over the one before */
    }
    memset(s, 0, sizeof *s);
    s->t_ms = io->now_ms(io->ctx);
    s->what = (uint8_t)what;
    s->st = (uint8_t)st;
    s->v = v;
    return s;
}

static struct {
    uint32_t held_ms, asked, tunes;
    uint16_t two, shadow, out, in;           /* out, in: the row's registers as last read */
} run;

/* a step with the row's two registers as the chip gives them; 1 when both were read */
static int row_step(const rxamp_io_t *io, rxamp_t *r, unsigned what, int st)
{
    rxamp_step_t *s = step(io, r, what, st, 0);
    const int ok = reg_read(io->ex, EXP_REG_OUTPUT, &s->out) & reg_read(io->ex, EXP_REG_INPUT, &s->in);
    if (!ok) s->st |= 0x10u;
    run.out = s->out;
    run.in = s->in;
    return ok;
}

static void undo(const rxamp_io_t *io, rxamp_t *r)
{
    r->undo_tries++;
    const int st = (int)expander_set(io->ex, RXAMP_ROW, RXAMP_MASK, RXAMP_NORMAL);   /* the driver's whole row */
    const int read = row_step(io, r, RXAMP_S_UNDONE, st);
    r->normal = st == EXP_OK && read && run.out == io->ex->output[RXAMP_ROW] && (run.out & RXAMP_MASK) == RXAMP_NORMAL;
    run.held_ms = r->t_end = io->now_ms(io->ctx);
    r->state = r->normal ? RXAMP_IDLE : RXAMP_UNDO;
}

static void finish(const rxamp_io_t *io, rxamp_t *r, uint32_t why)
{
    r->end = why;
    if (r->state != RXAMP_RUN_C) { undo(io, r); return; }
    r->tunes = io->tunes(io->ctx) - run.tunes;
    (void)step(io, r, RXAMP_S_WORD, io->word(io->ctx, RXAMP_START) ? 0 : 1, RXAMP_START);
    const uint32_t hz = io->retune(io->ctx);
    (void)step(io, r, RXAMP_S_TUNED, hz ? 0 : 1, hz);
    r->normal = hz != 0;
    r->t_end = io->now_ms(io->ctx);
    r->state = RXAMP_IDLE;
}

uint32_t rxamp_may(const rxamp_radio_t *now)
{
    return now->keyed ? RXAMP_REF_KEYED : !now->tx_lock ? RXAMP_REF_UNLOCKED : now->tune ? RXAMP_REF_TUNE
           : now->send ? RXAMP_REF_SEND : now->vox ? RXAMP_REF_VOX : RXAMP_TAKEN;
}

static uint32_t start(const rxamp_io_t *io, rxamp_t *r, uint32_t q, const rxamp_radio_t *now)
{
    if (q != RXAMP_REQ_A && q != RXAMP_REQ_B && q != RXAMP_REQ_C) return RXAMP_BAD_WORD;
    const uint32_t no = rxamp_may(now);
    if (no != RXAMP_TAKEN) return no;
    if (q == RXAMP_REQ_C && io->tunes(io->ctx) == 0) return RXAMP_REF_CHIP;
    if (q != RXAMP_REQ_C && !row_up(io->ex)) return RXAMP_REF_ROW;
    r->n = r->lost = r->again = r->undo_tries = r->normal = r->tunes = r->end = r->t_end = 0;
    memset(r->s, 0, sizeof r->s);
    r->exp = 'A' + (q - RXAMP_REQ_A);
    r->dial = now->dial;
    run.asked = now->asked;
    r->t_start = io->now_ms(io->ctx);
    if (q == RXAMP_REQ_C) {
        r->state = RXAMP_RUN_C;
        run.tunes = io->tunes(io->ctx);
        const int sent = io->word(io->ctx, RXAMP_STANDBY);
        (void)step(io, r, RXAMP_S_WORD, sent ? 0 : 1, RXAMP_STANDBY);
        if (!sent) finish(io, r, RXAMP_END_WRITE);
        return RXAMP_TAKEN;
    }
    if (!row_step(io, r, RXAMP_S_BEFORE, 0) || run.out != io->ex->output[RXAMP_ROW]
        || (run.out & RXAMP_MASK) != RXAMP_NORMAL) {
        r->end = RXAMP_END_WRITE;
        r->t_end = r->t_start;
        return RXAMP_REF_ROW;
    }
    r->state = q == RXAMP_REQ_A ? RXAMP_RUN_A : RXAMP_RUN_B;
    run.two = q == RXAMP_REQ_A ? RXAMP_BYPASS : RXAMP_OFF;
    const int st = rxamp_put(io->ex, run.two);
    (void)row_step(io, r, RXAMP_S_PUT, st);
    run.shadow = io->ex->output[RXAMP_ROW];
    run.held_ms = io->now_ms(io->ctx);
    if (st != RXAMP_PUT_OK) finish(io, r, RXAMP_END_WRITE);
    return RXAMP_TAKEN;
}

/* A and B between the start and the end: a band change writes the row's normal levels, so put the two bits back */
static void hold(const rxamp_io_t *io, rxamp_t *r)
{
    const uint32_t t = io->now_ms(io->ctx);
    if (run.shadow == io->ex->output[RXAMP_ROW] && t - run.held_ms < RXAMP_HOLD_MS) return;
    run.held_ms = t;
    run.shadow = io->ex->output[RXAMP_ROW];
    uint16_t out, in;
    const int read = reg_read(io->ex, EXP_REG_OUTPUT, &out) & reg_read(io->ex, EXP_REG_INPUT, &in);
    if (read && (out & RXAMP_MASK) == run.two && ((out ^ run.shadow) & OTHERS) == 0) {
        if (out != run.out || in != run.in) (void)row_step(io, r, RXAMP_S_SEEN, 0);
        return;
    }
    const int st = rxamp_put(io->ex, run.two);
    r->again++;
    (void)row_step(io, r, RXAMP_S_AGAIN, st);
    if (st != RXAMP_PUT_OK) finish(io, r, RXAMP_END_WRITE);
}

static uint32_t why_end(const rxamp_io_t *io, rxamp_t *r, const rxamp_radio_t *now)
{
    static const uint8_t end[] = { [RXAMP_REF_KEYED] = RXAMP_END_KEYED, [RXAMP_REF_UNLOCKED] = RXAMP_END_UNLOCKED,
        [RXAMP_REF_TUNE] = RXAMP_END_TUNE, [RXAMP_REF_SEND] = RXAMP_END_SEND, [RXAMP_REF_VOX] = RXAMP_END_VOX };
    const uint32_t no = rxamp_may(now);
    if (no != RXAMP_TAKEN) return end[no];
    if (now->asked != run.asked) return RXAMP_END_ASKED;
    if (now->dial != r->dial) {
        unsigned i = 0;
        while (i < RXAMP_DIALS && rxamp_dials[i] != now->dial) i++;
        if (r->state == RXAMP_RUN_C || i == RXAMP_DIALS) return RXAMP_END_DIAL;
        r->dial = now->dial;
        (void)step(io, r, RXAMP_S_DIAL, 0, now->dial);
    }
    const uint32_t ms = r->state == RXAMP_RUN_A ? RXAMP_A_MS : r->state == RXAMP_RUN_B ? RXAMP_B_MS : RXAMP_C_MS;
    return io->now_ms(io->ctx) - r->t_start >= ms ? RXAMP_END_TIME : RXAMP_END_NONE;
}

void rxamp_init(rxamp_t *r)
{
    memset(r, 0, sizeof *r);
    r->size = sizeof *r;
    r->magic = RXAMP_MAGIC;
}

void rxamp_loop(const rxamp_io_t *io, rxamp_t *r, const rxamp_radio_t *now)
{
    const uint32_t q = r->req;
    if (q != 0) {
        r->req = 0;
        r->words++;
    }
    if (r->state == RXAMP_IDLE) {
        if (q != 0) r->res = start(io, r, q, now);
        return;
    }
    if (q != 0) r->res = RXAMP_WAS_STOP;
    if (r->state == RXAMP_UNDO) {
        if (io->now_ms(io->ctx) - run.held_ms >= RXAMP_HOLD_MS) undo(io, r);
        return;
    }
    const uint32_t why = q != 0 ? (uint32_t)RXAMP_END_WORD : why_end(io, r, now);
    if (why != RXAMP_END_NONE) finish(io, r, why);
    else if (r->state != RXAMP_RUN_C) hold(io, r);
}

void rxamp_keyup(const rxamp_io_t *io, rxamp_t *r)
{
    if (r->state == RXAMP_UNDO) undo(io, r);
    else if (r->state != RXAMP_IDLE) finish(io, r, RXAMP_END_KEYED);
}
