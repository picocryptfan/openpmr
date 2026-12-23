/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-amp-test, a test image's part (rxamp.h). */
#include <string.h>
#include "rxamp.h"

const uint32_t rxamp_dials[RXAMP_DIALS] = { 5000000u, 7130000u, 10000000u, 144390000u, 435250000u };

#define OTHERS ((uint16_t)~RXAMP_MASK)
_Static_assert(RXAMP_MASK == 0x0180u && (RXAMP_BYPASS & OTHERS) == 0 && (RXAMP_OFF & OTHERS) == 0
               && (RXAMP_NORMAL & OTHERS) == 0, "bits 7 and 8 only");
_Static_assert(RXAMP_RELAY_BIT == 0x0008u, "bit 3 only");

/* what an experiment may move: the bits of mask, on one chip; normal: their receive level */
typedef struct { uint8_t row, addr7; uint16_t mask, normal; } spot_t;
static const spot_t amp = { RXAMP_ROW, RXAMP_ADDR7, RXAMP_MASK, RXAMP_NORMAL };
static const spot_t relay = { RXAMP_RELAY_ROW, RXAMP_RELAY_ADDR7, RXAMP_RELAY_BIT, RXAMP_RELAY_BIT };

static int reg_read(const expander_t *ex, const spot_t *p, uint8_t reg, uint16_t *v)
{
    uint8_t b[2] = { 0, 0 };
    for (unsigned t = 0; t < RXAMP_TRIES; t++) {
        if (softi2c_write_read(ex->bus, p->addr7, &reg, 1, b, 2) == SOFTI2C_OK) {
            *v = (uint16_t)(b[0] | b[1] << 8);
            return 1;
        }
    }
    *v = 0;
    return 0;
}

static int row_up(const expander_t *ex, const spot_t *p)
{
    return ex->bus && (ex->started & (1u << p->row)) && expander_startup[p->row].addr7 == p->addr7;
}

static int put(const expander_t *ex, const spot_t *p, uint16_t two)
{
    uint16_t now, back;
    if (!row_up(ex, p)) return RXAMP_PUT_NO_ROW;
    int st = RXAMP_PUT_IO;
    for (unsigned t = 0; t < RXAMP_TRIES; t++) {
        if (!reg_read(ex, p, EXP_REG_OUTPUT, &now)) return RXAMP_PUT_IO;
        if ((now ^ ex->output[p->row]) & (uint16_t)~p->mask) return RXAMP_PUT_OTHER;
        const uint16_t next = (uint16_t)((now & (uint16_t)~p->mask) | (two & p->mask));
        const uint8_t w[3] = { EXP_REG_OUTPUT, (uint8_t)next, (uint8_t)(next >> 8) };
        if (softi2c_write(ex->bus, p->addr7, w, sizeof w) != SOFTI2C_OK) { st = RXAMP_PUT_IO; continue; }
        if (reg_read(ex, p, EXP_REG_OUTPUT, &back) && back == next) return RXAMP_PUT_OK;
        st = RXAMP_PUT_NOT_TAKEN;
    }
    return st;
}

int rxamp_put(const expander_t *ex, uint16_t two)
{
    if (!row_up(ex, &amp)) return RXAMP_PUT_NO_ROW;
    if (two != RXAMP_BYPASS && two != RXAMP_OFF) return RXAMP_PUT_VALUE;
    return put(ex, &amp, two);
}

int rxamp_relay_low(const expander_t *ex)
{
    return put(ex, &relay, 0);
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
    const spot_t *on;                        /* what it moves (not C's) */
    uint32_t held_ms, asked, tunes, armed_ms;
    uint16_t two, shadow, out, in;           /* out, in: the row's registers as last read */
} run;

/* a step with the row's two registers as the chip gives them; 1 when both were read */
static int row_step(const rxamp_io_t *io, rxamp_t *r, unsigned what, int st)
{
    rxamp_step_t *s = step(io, r, what, st, 0);
    const int ok = reg_read(io->ex, run.on, EXP_REG_OUTPUT, &s->out) & reg_read(io->ex, run.on, EXP_REG_INPUT, &s->in);
    if (!ok) s->st |= 0x10u;
    run.out = s->out;
    run.in = s->in;
    return ok;
}

static void undo(const rxamp_io_t *io, rxamp_t *r)
{
    r->undo_tries++;
    const spot_t *p = run.on;
    const int st = (int)expander_set(io->ex, p->row, p->mask, p->normal);   /* the driver's whole row */
    const int read = row_step(io, r, RXAMP_S_UNDONE, st);
    r->normal = st == EXP_OK && read && run.out == io->ex->output[p->row] && (run.out & p->mask) == p->normal;
    run.held_ms = r->t_end = io->now_ms(io->ctx);
    r->state = r->normal ? RXAMP_IDLE : RXAMP_UNDO;
}

/* a look at the row: how long since the last, and whether the pins stood as asked for */
static void look(rxamp_t *r, uint32_t t, uint16_t in)
{
    if (t - run.held_ms > r->gap_ms) r->gap_ms = t - run.held_ms;
    if ((in & run.on->mask) != run.two) r->pins_bad++;
    run.held_ms = t;
}

static void finish(const rxamp_io_t *io, rxamp_t *r, uint32_t why)
{
    r->end = why;
    if (r->state != RXAMP_RUN_C) {
        if (io->now_ms(io->ctx) - run.held_ms > r->gap_ms) r->gap_ms = io->now_ms(io->ctx) - run.held_ms;
        undo(io, r);
        return;
    }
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

static uint32_t start(const rxamp_io_t *io, rxamp_t *r, uint32_t q, uint32_t arg, int armed, const rxamp_radio_t *now)
{
    const int any = q == RXAMP_REQ_AL || q == RXAMP_REQ_BL;
    if (q != RXAMP_REQ_A && q != RXAMP_REQ_B && q != RXAMP_REQ_C && q != RXAMP_REQ_E && !any) return RXAMP_BAD_WORD;
    if (q == RXAMP_REQ_E && !armed) return RXAMP_REF_ARM;
    if (any && (arg < 1u || arg > RXAMP_S_MAX)) return RXAMP_REF_ARG;
    const uint32_t no = rxamp_may(now);
    if (no != RXAMP_TAKEN) return no;
    if (q == RXAMP_REQ_C && io->tunes(io->ctx) == 0) return RXAMP_REF_CHIP;
    const spot_t *p = q == RXAMP_REQ_E ? &relay : &amp;
    if (q != RXAMP_REQ_C && !row_up(io->ex, p)) return RXAMP_REF_ROW;
    r->n = r->lost = r->again = r->undo_tries = r->normal = r->tunes = r->end = r->t_end = 0;
    r->dials = r->seen = r->pins_bad = r->gap_ms = 0;
    memset(r->s, 0, sizeof r->s);
    r->exp = q & 0xFFu;             /* each word's last letter */
    r->any_dial = any ? 1u : 0u;
    r->ms = any ? arg * 1000u : r->exp == 'A' ? RXAMP_A_MS : r->exp == 'B' ? RXAMP_B_MS : r->exp == 'C' ? RXAMP_C_MS : RXAMP_E_MS;
    run.on = p;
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
    if (!row_step(io, r, RXAMP_S_BEFORE, 0) || run.out != io->ex->output[p->row]
        || (run.out & p->mask) != p->normal) {
        r->end = RXAMP_END_WRITE;
        r->t_end = r->t_start;
        return RXAMP_REF_ROW;
    }
    r->state = r->exp == 'A' ? RXAMP_RUN_A : r->exp == 'B' ? RXAMP_RUN_B : RXAMP_RUN_E;
    run.two = r->exp == 'A' ? RXAMP_BYPASS : RXAMP_OFF;      /* E: its one bit low */
    const int st = r->state == RXAMP_RUN_E ? rxamp_relay_low(io->ex) : rxamp_put(io->ex, run.two);
    (void)row_step(io, r, RXAMP_S_PUT, st);
    run.shadow = io->ex->output[p->row];
    run.held_ms = io->now_ms(io->ctx);
    look(r, run.held_ms, run.in);
    if (st != RXAMP_PUT_OK) finish(io, r, RXAMP_END_WRITE);
    return RXAMP_TAKEN;
}

/* A, B and E between the start and the end. A band change writes the row's normal levels: A and B put the two bits
 * back; E ends. A long one keeps counts only: its dials would fill the record's places. */
static void hold(const rxamp_io_t *io, rxamp_t *r)
{
    const uint32_t t = io->now_ms(io->ctx);
    const spot_t *p = run.on;
    if (run.shadow == io->ex->output[p->row] && t - run.held_ms < RXAMP_HOLD_MS) return;
    run.shadow = io->ex->output[p->row];
    uint16_t out, in;
    const int read = reg_read(io->ex, p, EXP_REG_OUTPUT, &out) & reg_read(io->ex, p, EXP_REG_INPUT, &in);
    if (read && (out & p->mask) == run.two && ((out ^ run.shadow) & (uint16_t)~p->mask) == 0) {
        look(r, t, in);
        if (out == run.out && in == run.in) return;
        if (r->any_dial) {
            r->seen++;
            run.out = out;
            run.in = in;
        } else (void)row_step(io, r, RXAMP_S_SEEN, 0);
        return;
    }
    if (r->state == RXAMP_RUN_E) { finish(io, r, read ? RXAMP_END_ROW : RXAMP_END_WRITE); return; }
    const int st = rxamp_put(io->ex, run.two);
    r->again++;
    if (!r->any_dial || st != RXAMP_PUT_OK) {
        (void)row_step(io, r, RXAMP_S_AGAIN, st);
        look(r, t, run.in);
    } else if (reg_read(io->ex, p, EXP_REG_OUTPUT, &run.out) & reg_read(io->ex, p, EXP_REG_INPUT, &run.in)) {
        look(r, t, run.in);
    }                                        /* not read: held_ms stays, so the next pass looks again, or the gap shows */
    if (st != RXAMP_PUT_OK) finish(io, r, RXAMP_END_WRITE);
}

static uint32_t why_end(const rxamp_io_t *io, rxamp_t *r, const rxamp_radio_t *now)
{
    static const uint8_t end[] = { [RXAMP_REF_KEYED] = RXAMP_END_KEYED, [RXAMP_REF_UNLOCKED] = RXAMP_END_UNLOCKED,
        [RXAMP_REF_TUNE] = RXAMP_END_TUNE, [RXAMP_REF_SEND] = RXAMP_END_SEND, [RXAMP_REF_VOX] = RXAMP_END_VOX };
    const uint32_t no = rxamp_may(now);
    if (no != RXAMP_TAKEN) return end[no];
    if (now->asked != run.asked) return RXAMP_END_ASKED;
    if (now->dial != r->dial && r->any_dial) {
        r->dial = now->dial;
        r->dials++;
    }
    if (now->dial != r->dial) {
        unsigned i = 0;
        while (i < RXAMP_DIALS && rxamp_dials[i] != now->dial) i++;
        if (r->state == RXAMP_RUN_C || r->state == RXAMP_RUN_E || i == RXAMP_DIALS) return RXAMP_END_DIAL;
        r->dial = now->dial;
        (void)step(io, r, RXAMP_S_DIAL, 0, now->dial);
    }
    return io->now_ms(io->ctx) - r->t_start >= r->ms ? RXAMP_END_TIME : RXAMP_END_NONE;
}

void rxamp_init(rxamp_t *r)
{
    memset(r, 0, sizeof *r);
    r->size = sizeof *r;
    r->magic = RXAMP_MAGIC;
}

void rxamp_loop(const rxamp_io_t *io, rxamp_t *r, const rxamp_radio_t *now)
{
    const uint32_t q = r->req, a = r->arm, arg = r->arg, t = io->now_ms(io->ctx);
    const int armed = r->armed != 0 && t - run.armed_ms < RXAMP_ARM_MS;     /* by an earlier pass */
    if (q != 0) {
        r->req = r->arg = 0;
        r->words++;
    }
    if (a != 0) {
        r->arm = 0;
        run.armed_ms = t;
    }
    /* one word uses it up, whatever word; both at once don't arm; nor does anything while one runs */
    r->armed = q == 0 && r->state == RXAMP_IDLE && (a != 0 ? a == RXAMP_ARM : armed) ? 1u : 0u;
    if (r->state == RXAMP_IDLE) {
        if (q != 0) r->res = start(io, r, q, arg, armed, now);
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
    r->armed = 0;
    if (r->state == RXAMP_UNDO) undo(io, r);
    else if (r->state != RXAMP_IDLE) finish(io, r, RXAMP_END_KEYED);
}
