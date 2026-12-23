/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-amp-test: the three receive experiments (firmware/rxamp/rxamp.h) over the real expander driver and soft
 * I2C, on chips in RAM. Every register write on the bus is watched: but for a band change's own, only bits 7
 * and 8 of chip 0x24's output register may ever move, whatever word is asked for; for E, armed, bit 3 of 0x26's. */
#include <stdio.h>
#include <string.h>
#include "rxamp.h"

static int fails, checks;
static void check(int ok, const char *what, long v)
{
    checks++;
    if (!ok) { fails++; if (fails < 30) printf("FAIL %s (%ld)\n", what, v); }
}

/* the bus: chips decoded from the lines; an expander's pins follow its output register */
static uint8_t reg[128][256], there[128];
static int m_scl = 1, m_sda = 1, s_sda = 1, bit, active, rw, n_byte, addr, watch, relay_may, deaf;   /* deaf: a write acknowledged, not taken */
static uint8_t sh, ptr;
static long writes, strays, eights;      /* data bytes written; those that moved anything else; bit 8 set */

static void put_byte(void)
{
    const uint8_t was = reg[addr][ptr];
    writes++;
    if (watch) {
        const uint8_t may = relay_may ? (addr == 0x26 && ptr == 2 ? 0x08 : 0) : addr == 0x24 && ptr == 2 ? 0x80 : addr == 0x24 && ptr == 3 ? 0x01 : 0;
        if ((was ^ sh) & ~may) strays++;
        if (addr == 0x24 && ptr == 3 && (sh & 1)) eights++;
    }
    if (deaf) { ptr++; return; }
    reg[addr][ptr] = sh;
    if (ptr == 2 || ptr == 3) reg[addr][ptr - 2] = sh;
    ptr++;
}
static int line(void) { return m_sda && s_sda; }
static void scl(void *c, int v)
{
    (void)c;
    if (v == m_scl) return;
    m_scl = v;
    if (!active) return;
    if (v) {
        if (bit < 8) { if (!(rw && n_byte > 0)) sh = (uint8_t)(sh << 1 | line()); }
        else if (rw && n_byte > 0 && line()) active = 0;
        bit++;
        return;
    }
    if (bit == 8) {
        if (n_byte == 0) {
            addr = sh >> 1; rw = sh & 1;
            if (!there[addr]) active = 0;
            s_sda = !there[addr];
        } else if (!rw) {
            if (n_byte == 1) ptr = sh; else put_byte();
            s_sda = 0;
        } else s_sda = 1;
    } else if (bit == 9) {
        bit = 0; n_byte++; sh = 0; s_sda = 1;
        if (rw) s_sda = reg[addr][ptr] >> 7 & 1;
    } else if (rw && n_byte > 0 && bit < 8) {
        s_sda = reg[addr][ptr] >> (7 - bit) & 1;
    }
    if (rw && n_byte > 0 && bit == 8) ptr++;
}
static void sda(void *c, int v)
{
    (void)c;
    if (m_scl && m_sda && !v) { active = 1; bit = 0; n_byte = 0; rw = 0; sh = 0; s_sda = 1; }
    if (m_scl && !m_sda && v) { active = 0; s_sda = 1; }
    m_sda = v;
}
static int sda_read(void *c) { (void)c; return line(); }
static void delay(void *c) { (void)c; }
static const softi2c_bus_t bus = { scl, sda, sda_read, delay, NULL };

static expander_t ex;
static uint32_t ms, sent[8], sent_at[8], n_sent, retunes, n_tunes, word_ok;
static int word(void *c, uint32_t w)
{
    (void)c;
    if (!word_ok) return 0;
    if (n_sent < 8) { sent[n_sent] = w; sent_at[n_sent] = ms; }
    n_sent++;
    return 1;
}
static uint32_t dial_hz;
static uint32_t retune(void *c) { (void)c; retunes++; n_tunes++; return dial_hz; }
static uint32_t tunes(void *c) { (void)c; return n_tunes; }
static uint32_t now_ms(void *c) { (void)c; return ms; }
static const rxamp_io_t io = { &ex, word, retune, tunes, now_ms, NULL };
static struct { uint32_t before; rxamp_t r; uint32_t after; } box;
#define R (&box.r)
static rxamp_radio_t rx;

static uint16_t out4(void) { return (uint16_t)(reg[0x24][2] | reg[0x24][3] << 8); }
static uint16_t out0(void) { return (uint16_t)(reg[0x26][2] | reg[0x26][3] << 8); }
static int normal(void)
{
    return out4() == ex.output[4] && (out4() & RXAMP_MASK) == RXAMP_NORMAL && out0() == ex.output[0] && (out0() & 0x0008u) != 0;
}
static void pass(uint32_t step) { ms += step; rxamp_loop(&io, R, &rx); }
static void dial(uint32_t hz, uint16_t code)       /* the radio's own dial change: row 4's band code, by the driver */
{
    dial_hz = rx.dial = hz;
    n_tunes++;
    watch = 0;
    (void)expander_set(&ex, 4, 0x0600, code);
    watch = 1;
}
static void fresh(uint32_t t)
{
    watch = 0;
    memset(there, 0, sizeof there);
    memset(reg, 0, sizeof reg);
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) there[expander_startup[n].addr7] = 1;
    check(expander_start(&ex, &bus) == 0, "the expanders start", 0);
    ms = t; n_sent = retunes = 0; n_tunes = 1; word_ok = 1;
    rx = (rxamp_radio_t){ .tx_lock = 1, .asked = 7 };
    dial(7132000, 0x0200);
    watch = relay_may = 0;
    check(expander_set_bit(&ex, 0, 3, 1) == EXP_OK, "the receive level of the relay's line", 0);
    box.before = box.after = 0xC3C3C3C3u;
    rxamp_init(R);
    writes = strays = eights = 0;
    watch = 1;
}
static void ask(uint32_t q) { R->req = q; pass(1); }
/* any of the six, with what goes before its word */
static void ask_any(uint32_t q)
{
    if (q == RXAMP_REQ_AL || q == RXAMP_REQ_BL) R->arg = 30;
    if (q == RXAMP_REQ_E) {
        const rxamp_radio_t was = rx;
        relay_may = 1;
        R->arm = RXAMP_ARM;
        pass(1);
        rx = was;
    }
    ask(q);
}
static const rxamp_step_t *last(void) { return &R->s[R->n - 1u]; }

int main(void)
{
    static const uint32_t word_of[6] = { RXAMP_REQ_A, RXAMP_REQ_B, RXAMP_REQ_C, RXAMP_REQ_AL, RXAMP_REQ_BL, RXAMP_REQ_E };

    /* A, over the tick's wrap too */
    for (int w = 0; w < 2; w++) {
        fresh(w ? 0xFFFFE000u : 5000u);
        const uint16_t was = out4();
        for (int i = 0; i < 100; i++) pass(10);
        check(writes == 0, "nothing without a word", writes);
        ask(RXAMP_REQ_A);
        check(R->res == RXAMP_TAKEN && R->req == 0 && R->state == RXAMP_RUN_A && R->exp == 'A', "A taken", (long)R->res);
        check(out4() == ((was & ~0x0180) | 0x0100) && ex.output[4] == was, "A: 7 low, 8 high, the driver's own unchanged", out4());
        check(R->n == 2 && R->s[0].what == RXAMP_S_BEFORE && R->s[0].out == was && R->s[0].in == was
              && R->s[1].what == RXAMP_S_PUT && R->s[1].st == 0 && R->s[1].out == out4() && R->s[1].in == out4(), "A: the record", (long)R->n);
        const uint32_t t0 = R->t_start;
        while (ms - t0 < RXAMP_A_MS - 7u) { pass(7); check(!normal(), "A: held", (long)(ms - t0)); }
        pass(7);
        check(normal() && out4() == was && R->state == RXAMP_IDLE && R->end == RXAMP_END_TIME && R->normal == 1, "A: undone after 20 s", (long)R->end);
        check(last()->what == RXAMP_S_UNDONE && last()->out == was && last()->in == was && R->t_end - t0 >= RXAMP_A_MS, "A: the undo recorded", last()->what);
        const long w0 = writes;
        for (int i = 0; i < 100; i++) pass(500);
        check(writes == w0 && R->words == 1, "A: once a word", writes - w0);
        check(strays == 0 && n_sent == 0 && retunes == 0, "A: nothing else moved", strays);
    }
    /* a pin that doesn't follow its register shows in the record */
    fresh(100);
    ask(RXAMP_REQ_A);
    reg[0x24][1] ^= 1;
    pass(RXAMP_HOLD_MS);
    check(R->n == 3 && last()->what == RXAMP_S_SEEN && last()->in == (last()->out ^ 0x0100), "a pin's change seen", (long)R->n);

    /* B: bit 8 never high */
    fresh(100);
    ask(RXAMP_REQ_B);
    check(R->state == RXAMP_RUN_B && (out4() & RXAMP_MASK) == 0, "B: both low", out4());
    while (ms - R->t_start < RXAMP_B_MS - 1u) { pass(1); if (out4() & RXAMP_MASK) break; }
    check((out4() & RXAMP_MASK) == 0 && ms - R->t_start == RXAMP_B_MS - 1u, "B: low for 5 s", out4());
    pass(1);
    check(normal() && R->end == RXAMP_END_TIME && R->normal && eights == 0 && strays == 0, "B: high again", eights);

    /* C: two words and a tune, no expander */
    fresh(100);
    ask(RXAMP_REQ_C);
    check(n_sent == 1 && sent[0] == 0x000000 && retunes == 0 && R->state == RXAMP_RUN_C, "C: standby", (long)n_sent);
    while (R->state == RXAMP_RUN_C && ms < 9000) pass(3);
    check(n_sent == 2 && sent[1] == 0x00000E && sent_at[1] - sent_at[0] >= 1000 && sent_at[1] - sent_at[0] < 1010, "C: 1 s, the start word", (long)(sent_at[1] - sent_at[0]));
    check(retunes == 1 && R->normal && R->end == RXAMP_END_TIME && writes == 0 && last()->what == RXAMP_S_TUNED && last()->v == 7132000u, "C: the dial's words", (long)retunes);
    fresh(100); n_tunes = 0;
    ask(RXAMP_REQ_C);
    check(R->res == RXAMP_REF_CHIP && n_sent == 0, "C: a chip never tuned", (long)R->res);
    fresh(100); word_ok = 0;
    ask(RXAMP_REQ_C);
    check(R->end == RXAMP_END_WRITE && retunes == 1 && R->state == RXAMP_IDLE, "C: the word not sent", (long)R->end);

    /* each guard: refused at the start; ends it at the next pass */
    static const struct { rxamp_radio_t s; uint32_t ref, end; } g[] = {
        { { .keyed = 1, .tx_lock = 1, .asked = 7 }, RXAMP_REF_KEYED, RXAMP_END_KEYED }, { { .tx_lock = 0, .asked = 7 }, RXAMP_REF_UNLOCKED, RXAMP_END_UNLOCKED },
        { { .tx_lock = 1, .tune = 1, .asked = 7 }, RXAMP_REF_TUNE, RXAMP_END_TUNE }, { { .tx_lock = 1, .send = 1, .asked = 7 }, RXAMP_REF_SEND, RXAMP_END_SEND },
        { { .tx_lock = 1, .vox = 1, .asked = 7 }, RXAMP_REF_VOX, RXAMP_END_VOX }, { { .tx_lock = 1, .asked = 8 }, 0, RXAMP_END_ASKED } };
    for (unsigned q = 0; q < 6; q++) {
        for (unsigned i = 0; i < sizeof g / sizeof g[0]; i++) {
            const long id = (long)(q * 10 + i);
            fresh(100);
            if (g[i].ref) {
                rx = g[i].s; rx.dial = dial_hz;
                ask_any(word_of[q]);
                check(R->res == g[i].ref && R->state == RXAMP_IDLE && writes == 0 && n_sent == 0 && R->n == 0, "refused, nothing written", id);
                pass(100);
                check(writes == 0 && n_sent == 0, "and not kept for later", id);
            }
            fresh(100);
            ask_any(word_of[q]);
            check(R->state != RXAMP_IDLE, "started", id);
            pass(20);
            rx = g[i].s; rx.dial = dial_hz;
            pass(1);
            check(R->state == RXAMP_IDLE && R->end == g[i].end && normal() && R->normal, "ended at once", id);
            check(q == 2 || q == 5 || (out4() & RXAMP_MASK) == RXAMP_NORMAL, "the two bits back", id);
            check(q == 2 ? n_sent == 2 && sent[1] == RXAMP_START && retunes == 1 : n_sent == 0, "C's too", id);
            check(strays == 0, "nothing else moved", id);
        }
        /* any word while one runs ends it, and starts nothing */
        for (unsigned k = 0; k < 7; k++) {
            fresh(100);
            ask_any(word_of[q]);
            R->arg = 30;
            R->arm = RXAMP_ARM;
            pass(1);
            check(R->armed == 0 && R->state != RXAMP_IDLE, "an arming word while one runs", (long)k);
            R->arm = RXAMP_ARM;                      /* neither starts one, nor arms, while one runs */
            ask(k < 6 ? word_of[k] : 1u);
            check(R->armed == 0 && R->arm == 0, "not armed while one runs", (long)k);
            check(R->end == RXAMP_END_WORD && R->res == RXAMP_WAS_STOP && R->state == RXAMP_IDLE && normal(), "a word ends it", (long)k);
            pass(100);
            check(R->state == RXAMP_IDLE && normal(), "and starts none", (long)k);
        }
        /* the TX switch's hook: undone inside the call */
        fresh(100);
        ask_any(word_of[q]);
        rxamp_keyup(&io, R);
        check(R->state == RXAMP_IDLE && R->end == RXAMP_END_KEYED && normal() && (q != 2 || (n_sent == 2 && retunes == 1)), "undone before a key-up", q);
        const long w0 = writes;
        rxamp_keyup(&io, R);
        check(writes == w0, "nothing to undo: nothing written", q);
        /* a dial that isn't one of the five; for a long one any goes on */
        fresh(100);
        ask_any(word_of[q]);
        rx.dial += 10;
        pass(1);
        if (q == 3 || q == 4) {
            check(R->state != RXAMP_IDLE && !normal() && R->dial == rx.dial && R->dials == 1, "long: any dial", q);
            continue;
        }
        check(R->end == RXAMP_END_DIAL && normal() && R->state == RXAMP_IDLE, "another dial ends it", q);
    }
    /* the five dials: held over the band's own writes, others' bits the driver's; C ends on them */
    fresh(100);
    ask(RXAMP_REQ_A);
    for (unsigned i = 0; i < 10; i++) {
        dial(rxamp_dials[i % 5], (uint16_t)((i % 4) << 9));
        check(normal(), "the band's write is the normal one", (long)i);
        pass(1);
        check(R->state == RXAMP_RUN_A && out4() == ((ex.output[4] & ~0x0180) | 0x0100) && R->dial == rxamp_dials[i % 5], "one of the five: held", (long)i);
        watch = 0; (void)expander_set(&ex, 4, 0x0600, (uint16_t)((i % 4) << 9)); watch = 1;     /* the same code again */
        pass(RXAMP_HOLD_MS);
        check((out4() & RXAMP_MASK) == RXAMP_BYPASS, "the same write again: held", (long)i);
    }
    check(R->again == 20 && strays == 0, "put back, counted", (long)R->again);
    dial(7132000, 0x0200);
    pass(1);
    check(R->end == RXAMP_END_DIAL && normal(), "the old dial ends it", (long)R->end);
    fresh(100);
    ask(RXAMP_REQ_C);
    dial(rxamp_dials[0], 0);
    pass(1);
    check(R->end == RXAMP_END_DIAL && R->tunes == 1 && n_sent == 2, "C: any dial ends it", (long)R->end);

    /* long: 1 to 600 s and no other; held over any band's writes; counts, no steps */
    static const uint32_t secs[] = { 1, 7, 600 }, bad[] = { 0, 601, 0x80000001u, 0xFFFFFFFFu, 4294968u };
    for (unsigned q = 3; q < 5; q++) {
        const uint16_t two = q == 3 ? RXAMP_BYPASS : RXAMP_OFF;
        for (unsigned i = 0; i < 5; i++) {
            fresh(100);
            R->arg = bad[i];
            ask(word_of[q]);
            check(R->res == RXAMP_REF_ARG && R->state == RXAMP_IDLE && writes == 0 && R->arg == 0, "not 1 to 600: refused", (long)i);
        }
        for (unsigned i = 0; i < 3; i++) {
            fresh(i == 2 ? 0xFFFF0000u : 100u);
            R->arg = secs[i];
            ask(word_of[q]);
            check(R->res == RXAMP_TAKEN && R->exp == (q == 3 ? 'A' : 'B') && R->any_dial == 1 && R->ms == secs[i] * 1000u && R->arg == 0, "long: taken", (long)i);
            const uint32_t t0 = R->t_start;
            unsigned k = 0;
            uint32_t behind = 0;
            for (; ms - t0 < secs[i] * 1000u - 40u; k++) {
                if (k % 3 == 0) dial(3000000u + k * 40000u, (uint16_t)((k / 3 % 4) << 9));
                if (k % 7 == 0) { watch = 0; (void)expander_set(&ex, 4, 0x0600, ex.output[4]); watch = 1; }   /* the same code: no change to see */
                pass(20);
                behind = (out4() & RXAMP_MASK) == two ? 0 : behind + 20;
                check(behind < RXAMP_HOLD_MS + 20u && R->state != RXAMP_IDLE, "long: held on every dial", (long)k);
            }
            check(R->dials == (k + 2) / 3 && R->dial == rx.dial && R->again > 0 && R->n == 2 && R->lost == 0, "long: counts, no steps", (long)R->n);
            check(R->pins_bad == 0 && R->gap_ms >= 20 && R->gap_ms <= RXAMP_HOLD_MS + 20u, "long: the gap", (long)R->gap_ms);
            while (ms - t0 < secs[i] * 1000u - 1u) pass(1);
            check(R->state != RXAMP_IDLE, "long: not before its time", (long)i);
            pass(1);
            check(R->state == RXAMP_IDLE && R->end == RXAMP_END_TIME && normal() && R->normal && R->n == 3 && strays == 0, "long: undone at its time", (long)R->end);
            if (q == 4) check(eights == 0, "B long: bit 8 never high", eights);
            R->arg = 0;
            ask(word_of[q]);
            check(R->res == RXAMP_REF_ARG && normal(), "the seconds aren't kept", (long)i);
        }
        /* a pass that came late shows as the gap; pins that don't follow are counted; a gone chip ends it */
        fresh(100);
        R->arg = 60;
        ask(word_of[q]);
        pass(700);
        check(R->gap_ms == 700, "a late pass shows", (long)R->gap_ms);
        reg[0x24][1] ^= 1;
        pass(RXAMP_HOLD_MS);
        check(R->pins_bad == 1 && R->seen == 1 && R->n == 2, "a pin off its level: counted", (long)R->pins_bad);
        pass(300);
        rx.tx_lock = 0;
        pass(900);
        check(R->gap_ms == 900 && normal(), "the last gap counts too", (long)R->gap_ms);
        fresh(100);
        R->arg = 60;
        ask(word_of[q]);
        there[0x24] = 0;
        pass(RXAMP_HOLD_MS);
        check(R->end == RXAMP_END_WRITE && R->state == RXAMP_UNDO, "long: the chip gone", (long)R->end);
        there[0x24] = 1;
        pass(RXAMP_HOLD_MS);
        check(normal() && R->state == RXAMP_IDLE, "long: undone once it answers", (long)R->state);
    }
    /* the five-dial forms take no seconds */
    fresh(100);
    R->arg = 600;
    ask(RXAMP_REQ_B);
    check(R->any_dial == 0 && R->ms == RXAMP_B_MS && R->arg == 0, "B: its own time", (long)R->ms);

    /* E: only its bit, 2 s, and only after its arming word */
    fresh(100);
    const uint16_t was0 = out0(), was4 = out4();
    ask(RXAMP_REQ_E);
    check(R->res == RXAMP_REF_ARM && writes == 0 && R->state == RXAMP_IDLE, "E: not armed", (long)R->res);
    R->arm = RXAMP_ARM;
    ask(RXAMP_REQ_E);
    check(R->res == RXAMP_REF_ARM && writes == 0 && R->armed == 0 && R->arm == 0, "E: both words at once", (long)R->res);
    pass(1);
    ask(RXAMP_REQ_E);
    check(R->res == RXAMP_REF_ARM && writes == 0, "E: and that armed nothing", (long)R->res);
    for (unsigned i = 0; i < 33; i++) {
        R->arm = i < 32 ? RXAMP_ARM ^ 1u << i : RXAMP_REQ_E;
        pass(1);
        check(R->armed == 0, "E: another word doesn't arm", (long)i);
        ask(RXAMP_REQ_E);
        check(R->res == RXAMP_REF_ARM && writes == 0, "E: nor start it", (long)i);
    }
    for (int w = 0; w < 2; w++) {
        fresh(w ? 0xFFFFE000u : 100u);
        R->arm = RXAMP_ARM;
        pass(1);
        check(R->armed == 1 && R->arm == 0, "E: armed", (long)R->armed);
        pass(RXAMP_ARM_MS - 2u);
        check(R->armed == 1, "E: still", (long)R->armed);
        ms += 1;
        ask(RXAMP_REQ_E);
        check(R->res == RXAMP_REF_ARM && writes == 0, "E: 10 s later, not", (long)R->res);
    }
    fresh(100);
    R->arm = RXAMP_ARM;
    pass(1);
    pass(RXAMP_ARM_MS);
    check(R->armed == 0, "E: the arming runs out by itself", (long)R->armed);
    fresh(100);
    R->arm = RXAMP_ARM;
    pass(1);
    ask(0x1234u);
    ask(RXAMP_REQ_E);
    check(R->res == RXAMP_REF_ARM && writes == 0, "E: another word between uses it up", (long)R->res);
    R->arm = RXAMP_ARM;
    pass(1);
    rxamp_keyup(&io, R);
    ask(RXAMP_REQ_E);
    check(R->res == RXAMP_REF_ARM && writes == 0, "E: a key-up disarms", (long)R->res);

    fresh(100);
    ask_any(RXAMP_REQ_E);
    check(R->res == RXAMP_TAKEN && R->state == RXAMP_RUN_E && R->exp == 'E' && R->armed == 0, "E taken", (long)R->res);
    check(out0() == (was0 & ~0x0008) && out4() == was4 && ex.output[0] == was0 && writes == 2, "E: bit 3 low, nothing else", out0());
    check(R->n == 2 && R->s[0].out == was0 && R->s[1].out == out0() && R->s[1].in == out0() && R->pins_bad == 0, "E: the record", (long)R->n);
    while (ms - R->t_start < RXAMP_E_MS - 1u) { pass(1); if (out0() & 8) break; }
    check((out0() & 8) == 0 && ms - R->t_start == RXAMP_E_MS - 1u, "E: low for 2 s", (long)(ms - R->t_start));
    pass(1);
    check(out0() == was0 && normal() && R->normal && R->end == RXAMP_END_TIME && strays == 0 && writes == 4, "E: high again", (long)R->end);
    ask(RXAMP_REQ_E);
    check(R->res == RXAMP_REF_ARM && writes == 4, "E: once an arming", (long)R->res);
    fresh(100);
    ask_any(RXAMP_REQ_E);
    dial(rxamp_dials[0], 0);
    pass(1);
    check(R->end == RXAMP_END_DIAL && normal(), "E: any dial ends it", (long)R->end);
    fresh(100);
    ask_any(RXAMP_REQ_E);
    watch = 0; (void)expander_set_bit(&ex, 0, 2, 1); watch = 1;       /* the driver's own write of its row */
    pass(1);
    check(R->end == RXAMP_END_ROW && normal() && R->again == 0 && out0() == (was0 | 4), "E: the driver's write ends it", (long)R->end);
    for (int k = 0; k < 5; k++) {
        fresh(100);
        relay_may = 1;
        R->arm = RXAMP_ARM;
        pass(1);
        if (k == 0) reg[0x26][2] ^= 8; else if (k == 1) reg[0x26][3] ^= 1; else if (k == 2) there[0x26] = 0;
        else if (k == 3) ex.started &= (uint8_t)~1u;
        else { watch = 0; (void)expander_set_bit(&ex, 0, 3, 0); watch = 1; writes = 0; }     /* the driver has it low */
        ask(RXAMP_REQ_E);
        check(R->res == RXAMP_REF_ROW && writes == 0 && R->state == RXAMP_IDLE, "E: the row not ours", k);
    }
    fresh(100);
    ask_any(RXAMP_REQ_E);
    there[0x26] = 0;
    pass(RXAMP_HOLD_MS);
    check(R->end == RXAMP_END_WRITE && R->state == RXAMP_UNDO, "E: the chip gone", (long)R->end);
    there[0x26] = 1;
    pass(RXAMP_HOLD_MS);
    check(normal() && R->state == RXAMP_IDLE && R->normal, "E: undone once it answers", (long)R->state);
    fresh(100);
    relay_may = 1;
    reg[0x26][3] ^= 0x80;
    check(rxamp_relay_low(&ex) == RXAMP_PUT_OTHER && writes == 0, "E: another bit isn't the driver's: refused", writes);

    /* the record's places: many dial changes, and the undo is still kept */
    fresh(100);
    ask(RXAMP_REQ_A);
    for (unsigned i = 0; i < 300; i++) { dial(rxamp_dials[i % 5], (uint16_t)((i % 4) << 9)); pass(1); }
    rx.tx_lock = 0;
    pass(1);
    check(R->lost > 0 && R->n == RXAMP_STEPS - RXAMP_LAST + 1u && last()->what == RXAMP_S_UNDONE && normal() && box.before == 0xC3C3C3C3u && box.after == 0xC3C3C3C3u, "a full record", (long)R->n);

    /* the row not as our receive levels: refused, nothing written */
    for (int k = 0; k < 4; k++) {
        fresh(100);
        if (k == 0) reg[0x24][3] ^= 1; else if (k == 1) reg[0x24][2] ^= 4; else if (k == 2) there[0x24] = 0; else ex.started &= (uint8_t)~0x10u;
        ask(RXAMP_REQ_A);
        check(R->res == RXAMP_REF_ROW && writes == 0 && R->state == RXAMP_IDLE, "the row not ours", k);
    }
    /* the chip gone at the undo: tried until it answers, and nothing starts meanwhile */
    fresh(100);
    ask(RXAMP_REQ_A);
    there[0x24] = 0;
    rx.tx_lock = 0;
    pass(1);
    check(R->state == RXAMP_UNDO && !R->normal, "the undo not acknowledged", (long)R->state);
    rx.tx_lock = 1;
    for (int i = 0; i < 500; i++) pass(20);
    ask(RXAMP_REQ_B);
    check(R->state == RXAMP_UNDO && R->res == RXAMP_WAS_STOP && R->undo_tries > 100, "still trying", (long)R->undo_tries);
    there[0x24] = 1;
    check((out4() & RXAMP_MASK) == RXAMP_BYPASS, "still off", out4());
    pass(RXAMP_HOLD_MS);
    check(R->state == RXAMP_IDLE && R->normal && normal() && last()->st == 0 && box.after == 0xC3C3C3C3u, "undone once it answers", (long)R->state);
    fresh(100);
    ask(RXAMP_REQ_A);
    there[0x24] = 0;
    pass(RXAMP_HOLD_MS);
    check(R->end == RXAMP_END_WRITE && R->state == RXAMP_UNDO, "gone in the hold: ended", (long)R->end);
    there[0x24] = 1;
    rxamp_keyup(&io, R);
    check(normal() && R->state == RXAMP_IDLE && R->end == RXAMP_END_WRITE, "a key-up tries the undo at once", (long)R->state);
    fresh(100);
    deaf = 1;
    ask(RXAMP_REQ_A);
    deaf = 0;
    check(R->end == RXAMP_END_WRITE && R->s[1].st == RXAMP_PUT_NOT_TAKEN && normal(), "a write not taken: ended", R->s[1].st);
    /* another bit of the chip not the driver's in the hold: ended, and the driver's row written */
    fresh(100);
    ask(RXAMP_REQ_A);
    reg[0x24][2] ^= 0x04; reg[0x24][0] ^= 0x04;
    watch = 0; pass(RXAMP_HOLD_MS); watch = 1;
    check(R->end == RXAMP_END_WRITE && normal(), "another bit moved: ended", (long)R->end);

    /* rxamp_put: every value of its argument; only the two, only those bits */
    for (uint32_t v = 0; v < 0x10000u; v++) {
        if ((v & 0xFFFu) == 0) fresh(100);
        const uint16_t was = out4();
        const long w0 = writes;
        const int st = rxamp_put(&ex, (uint16_t)v), ok = v == RXAMP_BYPASS || v == RXAMP_OFF;
        check(ok ? st == RXAMP_PUT_OK && out4() == ((was & ~0x0180u) | v) : st == RXAMP_PUT_VALUE && writes == w0, "a value", (long)v);
    }
    check(strays == 0, "no other bit", strays);
    fresh(100);
    reg[0x24][3] ^= 0x80;                          /* bit 15 not the driver's */
    check(rxamp_put(&ex, RXAMP_BYPASS) == RXAMP_PUT_OTHER && writes == 0, "another bit isn't the driver's: refused", writes);

    /* any word: only the five start one (E is never armed here), and nothing but the two bits ever moves */
    uint32_t x = 1, starts = 0;
    fresh(100);
    static uint8_t was[128][256];
    memcpy(was, reg, sizeof reg);
    for (uint32_t i = 0; i < 300000u; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        const uint32_t q = i < 0x10000u ? i : i < 0x100C0u ? word_of[(i - 0x10000u) / 32u] ^ 1u << (i & 31u) : i % 500u == 0 ? word_of[i / 500u % 6u] : x;
        const uint32_t arg = x >> 9 & 1u ? x % 700u : x;
        R->arg = arg;
        R->arm = x == RXAMP_ARM ? 0 : x;
        const int longs = (q == RXAMP_REQ_AL || q == RXAMP_REQ_BL) && arg >= 1u && arg <= 600u;
        const int one = q == word_of[0] || q == word_of[1] || q == word_of[2] || longs, idle = R->state == RXAMP_IDLE;
        ask(q);
        starts += R->state != RXAMP_IDLE;
        check((R->state != RXAMP_IDLE) == (one && idle), "only the words", (long)i);
    }
    ask(1);
    check(strays == 0 && starts > 200 && normal() && memcmp(was, reg, sizeof reg) == 0, "any word: nothing else moved", strays);

    printf("rxamp: %s (%d checks, %d failures)\n", fails ? "FAIL" : "ok", checks, fails);
    return fails != 0;
}
