/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for softi2c and expander over a simulated open-drain bus: eight
 * PCA9555 models at 0x20-0x27 and a 24xx EEPROM model answering 0x50-0x57.
 * The models decode the wire (START, STOP and bits from the SCL and SDA levels),
 * so the tests see what a logic analyser would. The EEPROM model counts a write
 * cycle on any STOP that follows a data byte, as a real 24xx starts one; every
 * test fails on a count above zero. A TX-side bit driven off its receive level at
 * any STOP counts as a glitch, and fails too.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "softi2c.h"
#include "expander.h"
#define PMRW (expander_relay_wiring(EXP_PMR171, 0u))   /* fix-26-5: the PMR-171 row */
#include "rfpath.h"
#include "rfp_exp4.h"
#include "rfp_board.h"
#include "rfp_relays.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

#include "simbus.h"

static void raw_bit(int v) { h_sda(0, v); h_scl(0, 1); h_scl(0, 0); }
static void raw_byte(uint8_t v) { for (int i = 7; i >= 0; i--) raw_bit(v >> i & 1); raw_bit(1); }

static void test_models_catch(void)
{
    sim_reset(1);
    h_sda(0, 0), h_scl(0, 0);              /* START */
    raw_byte(0x54 << 1), raw_byte(0x10), raw_byte(0xAB);
    h_sda(0, 0), h_scl(0, 1), h_sda(0, 1); /* STOP */
    CHECK(write_cycles == 1);
    sim_reset(1);                          /* the stock's order: direction first */
    const uint8_t dir[3] = { 6, 0, 0 };
    CHECK(softi2c_write(&bus, 0x21, dir, 3) == SOFTI2C_OK);
    CHECK(glitches > 0);
}

static void test_refusal(void)
{
    const uint8_t d[4] = { 0, 0x10, 0x55, 0xAA };
    uint8_t r[4];
    for (int a = 0; a < 256; a++)
        for (size_t len = 0; len <= 4; len++) {
            int ee = a >= 0x50 && a <= 0x57, res = a < 8 || a > 0x77;
            sim_reset(1);
            softi2c_status_t w = softi2c_write(&bus, (uint8_t)a, d, len);
            if (ee || res)
                CHECK(w == SOFTI2C_REFUSED && hooks == 0);
            sim_reset(1);
            softi2c_status_t wr = softi2c_write_read(&bus, (uint8_t)a, d, len, r, 1);
            if (res || (ee && len > 2))
                CHECK(wr == SOFTI2C_REFUSED && hooks == 0);
            CHECK(write_cycles == 0 && eeprom_bytes_max <= 2);
        }
}

static void test_eeprom_read(void)
{
    uint8_t r[4];
    sim_reset(2);
    const uint8_t a2[2] = { 0x00, 0x10 };
    CHECK(softi2c_write_read(&bus, 0x54, a2, 2, r, 4) == SOFTI2C_OK);
    CHECK(r[0] == devs[8].mem[0x10] && r[3] == devs[8].mem[0x13]);
    sim_reset(1); /* two address bytes to a one-byte-address chip: the 2nd is data */
    CHECK(softi2c_write_read(&bus, 0x50, a2, 2, r, 1) == SOFTI2C_OK);
    sim_reset(1);
    CHECK(softi2c_write_read(&bus, 0x57, a2 + 1, 1, r, 2) == SOFTI2C_OK && r[0] == devs[8].mem[0x10]);
    CHECK(write_cycles == 0);
}

/* The stock's tuner relay start-up as docs/hardware-unknowns.md row 45 lists it: the
 * bus writes to rows 5 (0x20) and 6 (0x21), one per listed step, and the waits
 * (0xFF00 | ms), built here from the row's text. */
static uint16_t xs[512], x5, x6;
static int nxs;
static void xw(unsigned row, uint16_t v)
{
    const uint16_t a = row == 5 ? 0x20 : 0x21;
    if (row == 5) x5 = v; else x6 = v;
    xs[nxs++] = (uint16_t)(a << 8 | 2);
    xs[nxs++] = (uint16_t)(a << 8 | (v & 0xFF));
    xs[nxs++] = (uint16_t)(a << 8 | v >> 8);
}
static void xwait(unsigned ms) { xs[nxs++] = (uint16_t)(0xFF00 | ms); }
static void xpulse(unsigned g, unsigned code, int after)
{
    if (g == 0) { /* exp 6 bit 12 high, bits 0-3 code, exp 5 bit 14 low, 10 ms, high, exp 6 bit 12 high */
        xw(6, x6 | 0x1000); xw(6, (uint16_t)((x6 & ~0x000F) | code)); xw(5, x5 & ~0x4000);
        xwait(10); xw(5, x5 | 0x4000); xw(6, x6 | 0x1000);
    } else if (g == 1) { /* exp 6 bit 13 high, bits 4-7 code, exp 5 bit 10 low, exp 6 bit 13 low */
        xw(6, x6 | 0x2000); xw(6, (uint16_t)((x6 & ~0x00F0) | code << 4)); xw(5, x5 & ~0x0400);
        xw(6, x6 & ~0x2000);
    } else { /* exp 6 bit 14 high, bits 8-11 code, exp 5 bit 10 low, 10 ms, high */
        xw(6, x6 | 0x4000); xw(6, (uint16_t)((x6 & ~0x0F00) | code << 8)); xw(5, x5 & ~0x0400);
        xwait(10); xw(5, x5 | 0x0400);
    }
    if (after)
        xwait(10);
}
static void build_relay_seq(void)
{
    static const uint8_t g0[4] = { 1, 11, 8, 15 }, g1[8] = { 1, 3, 5, 7, 13, 15, 9, 11 },
                         g2[8] = { 0, 2, 4, 6, 12, 14, 8, 10 };
    nxs = 0, x5 = 0x4400, x6 = 0x5AB4;
    xwait(5);                                  /* (1) */
    for (int i = 0; i < 4; i++) xpulse(0, g0[i], 1);  /* (2) */
    xwait(5);                                  /* (3) */
    for (int i = 0; i < 8; i++) xpulse(1, g1[i], 1);  /* (4) */
    for (int i = 0; i < 8; i++) xpulse(2, g2[i], 1);  /* (5) */
    xpulse(0, 6, 0), xpulse(0, 4, 0);         /* (6) */
    xw(5, x5 & ~0x2200);                       /* (7) */
}
static void log_wait(unsigned ms)
{
    if (nlog < 4096)
        wlog[nlog++] = (uint16_t)(0xFF00 | ms);
}

static void test_startup(void)
{
    expander_t ex;
    build_relay_seq();
    /* the row's end state: strobes high, selects 12 and 14 high, 13 low, codes 4, 11, 10 */
    CHECK(x5 == 0x4400 && x6 == 0x5AB4 && nxs == 3 * (6 * 5 + 8 * 4 + 8 * 4 + 1) + 2 + 20 + 6 + 8);
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.started == 0xFF);
    /* fix-26-6: the start-up pulses nothing until the board's row is known; no row or a row with no
     * sequence pulses nothing; the PMR-171's row gives the stock's sequence, bit for bit, as before */
    CHECK(nlog == 8 * 9 && expander_relay_startup(&ex, NULL, log_wait) == EXP_OK && nlog == 8 * 9);
    { exp_relay_wiring_t none = *PMRW; none.startup = NULL;
      CHECK(expander_relay_startup(&ex, &none, log_wait) == EXP_OK && nlog == 8 * 9);
      none = *PMRW; none.n_startup = 0;
      CHECK(expander_relay_startup(&ex, &none, log_wait) == EXP_OK && nlog == 8 * 9); }
    CHECK(expander_relay_wiring(7u, 0u) == NULL && expander_relay_wiring(EXP_PMR171, 2u) == PMRW);
    CHECK(expander_relay_startup(&ex, PMRW, log_wait) == EXP_OK && ex.started == 0xFF);
    int k = 0, ok = nlog == 8 * 9 + nxs;
    if (nlog != 8 * 9 + nxs)
        printf("start-up: %d bus bytes and waits, the stock's sequence gives %d\n", nlog, 8 * 9 + nxs);
    for (unsigned n = 0; n < EXPANDER_COUNT && ok; n++) {
        const expander_init_t *e = &expander_startup[n];
        const uint16_t v[3] = { e->output, e->polarity, e->config };
        CHECK(e->addr7 < 0x50 && !(e->tx_side & e->config));
        for (int r = 0; r < 3; r++) {
            ok &= wlog[k++] == (e->addr7 << 8 | (2 + 2 * r));
            ok &= wlog[k++] == (e->addr7 << 8 | (v[r] & 0xFF));
            ok &= wlog[k++] == (e->addr7 << 8 | v[r] >> 8);
        }
        CHECK(r16(&devs[n], 2) == e->output && r16(&devs[n], 4) == e->polarity);
        CHECK(r16(&devs[n], 6) == e->config && expander_output(&ex, n) == e->output);
    }
    /* after every row's start-up and the board's identity: the tuner relay sequence */
    for (int p = 0; p < nxs && ok; p++, k++)
        if (wlog[k] != xs[p])
            ok = 0, printf("start-up: entry %d is %04x, the stock's sequence gives %04x\n", p, wlog[k], xs[p]);
    CHECK(ok);
    const long lows0 = strobe_lows; /* the sequence's strobe and select moves */
    CHECK(glitches == 0 && write_cycles == 0 && lows0 > 0);
    /* the audit's proposed receive outputs, rows 1-7 */
    static const uint16_t rx_out[EXPANDER_COUNT] = { 0x4000, 0x408E, 0x1840, 0x0C00, 0x1080, 0x4400, 0x5AB4, 0x0803 };
    for (unsigned n = 0; n < EXPANDER_COUNT; n++)
        CHECK(r16(&devs[n], 2) == rx_out[n]);
    /* the strobes stay refused at run time */
    CHECK(expander_set_bit(&ex, 5, 14, 0) == EXP_REFUSED_TX && expander_set_bit(&ex, 5, 10, 0) == EXP_REFUSED_TX);
    CHECK(strobe_lows == lows0 && r16(&devs[5], 2) == 0x4400);
    /* tx-cal-2: the key-up's own bit, exp 5 bit 14 low while keyed, only through expander_key_set */
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_OK && r16(&devs[5], 2) == 0x0400);
    CHECK(expander_key_set(&ex, 5, 0x0400, 0x0000) == EXP_REFUSED_TX && expander_key_set(&ex, 6, 0x1000, 0) == EXP_REFUSED_TX);
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_OK && r16(&devs[5], 2) == 0x4400);
    CHECK(expander_key_set(&ex, 8, 0x4000, 0) == EXP_BADARG && expander_set_bit(&ex, 5, 14, 0) == EXP_REFUSED_TX);
    strobe_lows = lows0;
    /* the variant: row 0's input bits 6-7 give A; row 6's outputs don't matter */
    static const struct { uint16_t in; uint8_t a; rfp_status_t r; } va[4] = {
        { 0x0000, 2, RFP_OK }, { 0x0040, 3, RFP_OK }, { 0x0080, 1, RFP_OK }, { 0x00C0, 9, RFP_BAD_VARIANT } };
    for (int i = 0; i < 4; i++)
        for (uint16_t r6 = 0; r6 < 2; r6++) {
            uint8_t a = 9;
            devs[0].ext = (uint16_t)(0xFF3F | va[i].in);
            devs[6].ext = r6 ? 0x00C0 : 0x0000;
            devs[6].reg[2] = r6 ? 0xC0 : 0x40;
            CHECK(rfp_variant_a_read(&ex, &a) == va[i].r && a == va[i].a);
        }
    devs[6].reg[2] = 0xB4;
    devs[0].absent = 1;
    { uint8_t a = 9; CHECK(rfp_variant_a_read(&ex, &a) == RFP_IO && a == 9); }
    devs[0].absent = 0;
    devs[0].ext = 0x0040; /* bit 6 high, bit 7 low */
    uint16_t pins = 0;
    CHECK(expander_read_inputs(&ex, 0, &pins) == EXP_OK && (pins & 0xC0) == 0x40);
    /* exp 0 bit 5, the panel reset, is an output as in the stock, whose pulse ends high */
    CHECK(expander_startup[0].config == 0x00C0 && r16(&devs[0], 6) == 0x00C0);
    CHECK(expander_set_bit(&ex, 0, 5, 0) == EXP_OK && !(r16(&devs[0], 2) & 0x0020));
    CHECK(expander_set_bit(&ex, 0, 5, 1) == EXP_OK && expander_output(&ex, 0) == 0x4020
          && (r16(&devs[0], 2) & 0x0020));
    /* exp 0 bit 14 high from start-up, as the stock holds it in receive on every band */
    CHECK(expander_startup[0].output == 0x4000 && (r16(&devs[0], 2) & 0x4000));
    /* rows are the stock's objects in memory order; their addresses as read from the stock */
    static const uint8_t stock_addr[EXPANDER_COUNT] = { 0x26, 0x25, 0x22, 0x23, 0x24, 0x20, 0x21, 0x27 };
    for (unsigned n = 0; n < EXPANDER_COUNT; n++)
        CHECK(expander_startup[n].addr7 == stock_addr[n]);
    /* fix-26-6: a failed write in the relay start-up marks row 5 not started (no key-up through it) */
    devs[5].absent = 1;
    CHECK(expander_relay_startup(&ex, PMRW, log_wait) == EXP_IO && !(ex.started & 0x20));
    devs[5].absent = 0;
    CHECK(expander_relay_startup(&ex, PMRW, log_wait) == EXP_NOT_STARTED);
}

/* fix-26-7 (review-26-6 point 2): the relays count as known only after a start-up sequence that ran to its end
 * with every write acked; rows 5 and 6 started is not enough.  A board made known later by the owner's
 * answer (rfp_board_apply) runs no sequence, so its relays stay not known. */
static void test_relays_known(void)
{
    expander_t ex;
    const uint8_t both = 0x60;
    /* the normal start-up: the PMR-171 (saved model 6, A 2, every expander), the sequence runs, relays known */
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && !expander_relays_set(&ex) && !ex.relays_set);
    { rfp_board_inputs_t in = { RFP_OK, 2u, 0u, 6u }; rfp_board_t b;
      CHECK(rfp_board_identify(&in, &b) && rfp_board_known(&b));
      const int n0 = nlog;
      CHECK(rfp_relay_startup(&ex, &in, &b, log_wait) == EXP_OK && nlog > n0 && expander_relays_set(&ex)
            && rfp_board_known(&b) && in.exp_failed == 0u); }
    /* a start-up again (expander_start) forgets it; no row or an empty sequence never sets it, with both rows started */
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && !expander_relays_set(&ex) && (ex.started & both) == both);
    CHECK(expander_relay_startup(&ex, NULL, log_wait) == EXP_OK && !expander_relays_set(&ex));
    { exp_relay_wiring_t none = *PMRW; none.n_startup = 0;
      CHECK(expander_relay_startup(&ex, &none, log_wait) == EXP_OK && !expander_relays_set(&ex)); }
    /* an unknown board (the saved model names another radio): nothing pulsed, not known; the owner's answer
     * then makes the board known, and the relays stay not known, rows 5 and 6 started or not */
    for (unsigned ans = RFP_ASK_IS171; ans <= RFP_ASK_OWNRISK; ans++) {
        sim_reset(1);
        CHECK(expander_start_ms(&ex, &bus, log_wait) == 0);
        rfp_board_inputs_t in = { RFP_OK, 2u, 0u, 3u }; rfp_board_t b;
        CHECK(!rfp_board_identify(&in, &b) && !rfp_board_known(&b));
        const int n0 = nlog;
        CHECK(rfp_relay_startup(&ex, &in, &b, log_wait) == EXP_OK && nlog == n0 && !expander_relays_set(&ex));
        CHECK(rfp_board_apply(&in, (uint8_t)ans, &b) && rfp_board_known(&b));
        CHECK((ex.started & both) == both && !expander_relays_set(&ex) && nlog == n0);
    }
    /* a failed sequence: row 5 counts as failed, the board unknown, the relays not known; a later known board
     * (the answer cannot give one: the PMR-171's row needs every expander) leaves them so */
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0);
    { rfp_board_inputs_t in = { RFP_OK, 2u, 0u, 6u }; rfp_board_t b;
      CHECK(rfp_board_identify(&in, &b));
      devs[5].absent = 1;
      CHECK(rfp_relay_startup(&ex, &in, &b, log_wait) == EXP_IO && !expander_relays_set(&ex) && !ex.relays_set
            && (in.exp_failed & 0x20u) && !rfp_board_known(&b));
      devs[5].absent = 0;
      CHECK(!rfp_board_apply(&in, RFP_ASK_IS171, &b) && !expander_relays_set(&ex)); }
    /* a sequence that ran, then a failed one: not known any more */
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && expander_relay_startup(&ex, PMRW, log_wait) == EXP_OK
          && expander_relays_set(&ex));
    devs[6].absent = 1;
    CHECK(expander_relay_startup(&ex, PMRW, log_wait) == EXP_IO && !expander_relays_set(&ex));
    devs[6].absent = 0;
    CHECK(expander_relays_set(NULL) == 0 && rfp_relay_startup(NULL, NULL, NULL, log_wait) == EXP_BADARG);
}

/* fix-104-2 (#104): the relay writer's pulse at run time is the stock's (hardware-reference.md, Exp 6), the
 * start-up's own steps: the code on the lines, the strobe low 10 ms (relays 4-11 and 12-19: exp 5 bit 10;
 * 4-11 also exp 6 bit 13 low after), then the strobe high, with no code put back.  Ours ends group 1 with
 * bit 10 high too (the stock leaves it low until the next group-2 pulse). */
static void test_relay_pulse(void)
{
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.started == 0xFF);
    static const uint8_t cases[][2] = { { 0, 9 }, { 1, 10 }, { 1, 0xB }, { 2, 11 }, { 2, 0xA }, { 0, 0 } };
    x5 = 0x4400, x6 = 0x5AB4;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const unsigned g = cases[i][0], code = cases[i][1];
        nxs = 0, nlog = 0;
        xpulse(g, code, 0);
        if (g == 1) { xwait(10); xw(5, x5 | 0x0400); }
        CHECK(expander_relay_pulse(&ex, PMRW, g, (uint8_t)code, log_wait) == EXP_OK);
        int same = nlog == nxs;
        for (int k = 0; same && k < nxs; k++) same = wlog[k] == xs[k];
        if (!same) printf("relay pulse %u/%u: %d entries, the stock's steps give %d\n", g, code, nlog, nxs);
        CHECK(same);
        /* the strobe (exp 5 bit 14 for group 0, bit 10 for 1 and 2) goes low, 10 ms pass, it goes high */
        const uint16_t sb = g == 0 ? 0x4000 : 0x0400;
        int low = -1, waited = 0, high = 0, code_put = 0;
        for (int k = 0; k + 2 < nlog; k++) {
            if (wlog[k] == 0xFF0A && low >= 0) waited = 1;
            if ((wlog[k] >> 8) == 0x21 && (wlog[k] & 0xFF) == 2 && low >= 0) {   /* a row-6 write after the low */
                const uint16_t v = (uint16_t)((wlog[k + 1] & 0xFF) | (wlog[k + 2] & 0xFF) << 8);
                code_put |= ((v >> (4 * g)) & 0xF) != code;
                k += 2;
                continue;
            }
            if (wlog[k] != (0x20 << 8 | 2)) continue;
            const uint16_t v = (uint16_t)((wlog[k + 1] & 0xFF) | (wlog[k + 2] & 0xFF) << 8);
            if (!(v & sb) && low < 0) low = k;
            else if ((v & sb) && low >= 0 && waited) high = 1;
            k += 2;
        }
        if (!(low >= 0 && waited && high && !code_put))
            printf("relay pulse %u/%u: low %d, 10 ms %d, high %d, another code %d\n", g, code, low, waited, high, code_put);
        CHECK(low >= 0 && waited && high && !code_put);
        CHECK(expander_output(&ex, 5) == 0x4400 && ((expander_output(&ex, 6) >> (4 * g)) & 0xF) == code
              && (expander_output(&ex, 6) & 0x7000) == 0x5000);
    }
    CHECK(expander_relay_pulse(&ex, PMRW, 3, 0, log_wait) == EXP_BADARG && expander_relay_pulse(&ex, PMRW, 0, 16, log_wait) == EXP_BADARG);
    /* fix-26-5: a model with no wiring row drives no relay */
    CHECK(expander_relay_wiring(7u, 0u) == NULL && expander_relay_pulse(&ex, NULL, 0, 0, log_wait) == EXP_BADARG);
}

/* relay-rest (#227 review, follow-up 1): a NACKed rest write.  The wait inside a pulse, with its strobe low,
 * arms devs[5].nack, so the row-5 writes after it go unanswered, the rest write first. */
static int nack_at, nack_arm, nwaits;
static uint16_t armed_r5, armed_r6;
static void nack_wait(unsigned ms)
{
    (void)ms;
    if (nwaits++ == nack_at) {
        devs[EXP_ROW_STROBE].nack = nack_arm;
        armed_r5 = r16(&devs[5], 2), armed_r6 = r16(&devs[6], 2);
    }
}

static void test_relay_rest(void)
{
    expander_t ex;
    /* A run-time pulse of relay 19 (group 2, code 0xA): its rest write NACKed once, EXP_REST_RETRIES times
     * (the last retry answers), and always (rounds 2 and 3: put back by expander_relay_rest, or by txswitch's
     * expander_key_set, which writes the whole row). */
    static const int arms[4] = { 1, EXP_REST_RETRIES, -1, -1 };
    for (unsigned i = 0; i < 4; i++) {
        sim_reset(1);
        CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.started == 0xFF);
        nwaits = 0, nack_at = 0, nack_arm = arms[i];
        CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, nack_wait) == EXP_IO && nwaits == 1);
        CHECK(armed_r5 == 0x4000 && (armed_r6 & 0x0F00) == 0x0A00 && expander_output(&ex, 5) == 0x4400);
        if (r16(&devs[5], 2) != 0x4400)
            printf("relay rest: pulse rest NACKed %d time(s): row 5 left at %04X\n", arms[i], r16(&devs[5], 2));
        if (arms[i] > 0) {
            CHECK(r16(&devs[5], 2) == 0x4400 && devs[5].nack == 0);
            CHECK(ex.rest_due == 0); /* new state */
            CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_OK && r16(&devs[5], 2) == 0x4400);
            continue;
        }
        /* always: the chip keeps bit 10 low (relay 19's strobe), the row is marked, and every try fails */
        CHECK(r16(&devs[5], 2) == 0x4000 && ex.rest_due == 1u << EXP_ROW_STROBE); /* new state */
        CHECK(expander_relay_rest(&ex) == EXP_IO && ex.rest_due == 1u << EXP_ROW_STROBE); /* new state */
        nlog = 0;
        CHECK(expander_relay_pulse(&ex, PMRW, 0, 9, log_wait) == EXP_IO && nlog == 0 && r16(&devs[6], 2) == 0x5AB4);
        devs[5].nack = 0; /* the bus answers again: the next safe point puts row 5 back at rest */
        if (i == 2)
            CHECK(expander_relay_rest(&ex) == EXP_OK); /* new state */
        else
            CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_OK);
        CHECK(r16(&devs[5], 2) == 0x4400 && ex.rest_due == 0); /* new state */
        CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_OK && r16(&devs[5], 2) == 0x4400);
    }
    /* The start-up: row 5 NACKed from relay 19's strobe-low wait (the 33rd of 36) on.  The six row-5 writes
     * after it fail, then EXP_REST_RETRIES - 1 retries (the last retry answers), or all of them. */
    static const int sarms[2] = { 6 + EXP_REST_RETRIES - 1, -1 };
    for (unsigned i = 0; i < 2; i++) {
        sim_reset(1);
        CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.started == 0xFF);
        nwaits = 0, nack_at = 32, nack_arm = sarms[i];
        CHECK(expander_relay_startup(&ex, PMRW, nack_wait) == EXP_IO && nwaits == 36);
        /* fix-26-6: the failed sequence marks row 5 not started; review-255 3.1: relays not known */
        CHECK(armed_r5 == 0x4000 && (armed_r6 & 0x4F00) == 0x4A00 && ex.started == (0xFF & ~(1u << EXP_ROW_STROBE))
              && !expander_relays_set(&ex));
        if (r16(&devs[5], 2) != 0x4400)
            printf("relay rest: start-up rest NACKed %d time(s): row 5 left at %04X\n", sarms[i], r16(&devs[5], 2));
        if (sarms[i] > 0) {
            CHECK(r16(&devs[5], 2) == 0x4400 && devs[5].nack == 0);
            CHECK(ex.rest_due == 0); /* new state */
            CHECK(expander_relay_restart(&ex) == EXP_OK && ex.started == 0xFF && r16(&devs[5], 2) == 0x4400);
            CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_OK && r16(&devs[5], 2) == 0x4400); /* review-255 3.1 */
            continue;
        }
        CHECK(r16(&devs[5], 2) == 0x4000 && ex.rest_due == 1u << EXP_ROW_STROBE); /* new state */
        nlog = 0;
        CHECK(expander_relay_restart(&ex) == EXP_IO && nlog == 0 && r16(&devs[5], 2) == 0x4000); /* row 5 still silent */
        CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_NOT_STARTED && nlog == 0);
        devs[5].nack = 0;
        CHECK(expander_relay_rest(&ex) == EXP_OK && ex.rest_due == 0 && r16(&devs[5], 2) == 0x4400); /* new state */
        CHECK(expander_relay_restart(&ex) == EXP_OK && ex.started == 0xFF && !expander_relays_set(&ex));
        CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_OK && r16(&devs[5], 2) == 0x4400); /* review-255 3.1 */
    }
}

/* relay-master-2: the rest check takes its strobes from the wiring row in use; the PMR-171's row keeps bits 14 and
 * 10, and a row strobing on bit 10 alone leaves bit 14 out of it */
static void test_relay_rest_row(void)
{
    static const exp_relay_wiring_t one = { 99u, 0u, 1u, { { 8u, EXP_STROBE_HIGH_NIBBLE, EXP_LATCH_SEL(2), 0u, 0u } },
                                            NULL, 0u, 0u, EXP_STROBE_LOW_NIBBLE };   /* relay-follow: the key strobe the old table gave */
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.strobes == 0);
    CHECK(expander_relay_startup(&ex, PMRW, log_wait) == EXP_OK && ex.strobes == 0x4400);
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_OK
          && ex.strobes == 0x4400);
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && expander_relay_startup(&ex, &one, log_wait) == EXP_OK
          && ex.strobes == 0x0400 && r16(&devs[5], 2) == 0x4400);
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_OK && r16(&devs[5], 2) == 0x0400 && ex.rest_due == 0);
    devs[5].nack = 1;   /* bit 14 back high NACKed: not this row's strobe, the shadow keeps it low */
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_IO && ex.rest_due == 1u << EXP_ROW_STROBE
          && expander_output(&ex, 5) == 0x0400);
    CHECK(expander_relay_rest(&ex) == EXP_OK && ex.rest_due == 0 && r16(&devs[5], 2) == 0x0400); /* at rest: bit 10 high */
    devs[5].nack = -1;  /* this row's own strobe: the pulse's rest write NACKed, the row stays due */
    CHECK(expander_relay_pulse(&ex, &one, 0, 0xA, log_wait) == EXP_IO && ex.rest_due == 1u << EXP_ROW_STROBE
          && expander_output(&ex, 5) == 0x0400);
    CHECK(expander_relay_pulse(&ex, &one, 0, 0xA, log_wait) == EXP_IO);
    devs[5].nack = 0;
    CHECK(expander_relay_rest(&ex) == EXP_OK && ex.rest_due == 0 && r16(&devs[5], 2) == 0x0400);
    CHECK(expander_relay_pulse(&ex, &one, 0, 0x5, log_wait) == EXP_OK && r16(&devs[5], 2) == 0x0400
          && (r16(&devs[6], 2) & 0x0F00) == 0x0500);
}

/* relay-gate-2 (review-255): put()'s NACKed strobe-high (2.1), rest_due kept by a strobe-low (4.2), and rows 5 and
 * 6 that didn't start, started again (3.1) */
static void test_relay_gate2(void)
{
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && expander_relay_startup(&ex, PMRW, log_wait) == EXP_OK
          && ex.started == 0xFF && ex.relays_set);
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_OK && r16(&devs[5], 2) == 0x0400 && ex.rest_due == 0);
    devs[5].nack = -1;   /* the unkey's strobe-high NACKed (txswitch.c:321) */
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_IO && r16(&devs[5], 2) == 0x0400);
    CHECK(expander_output(&ex, 5) == 0x4400 && ex.rest_due == 1u << EXP_ROW_STROBE); /* 2.1: the rest due */
    nlog = 0;
    CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_IO && nlog == 0 && r16(&devs[5], 2) == 0x0400);
    devs[5].nack = 0;
    CHECK(expander_relay_rest(&ex) == EXP_OK && ex.rest_due == 0 && r16(&devs[5], 2) == 0x4400);
    devs[5].nack = 1;
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_IO && ex.rest_due == 1u << EXP_ROW_STROBE);
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_OK && ex.rest_due == 1u << EXP_ROW_STROBE); /* 4.2 */
    CHECK(expander_relay_rest(&ex) == EXP_IO && r16(&devs[5], 2) == 0x0400); /* 4.2: shadow strobe low: still due */
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_OK && ex.rest_due == 0 && r16(&devs[5], 2) == 0x4400);
    /* 3.1: row 5 doesn't answer at start-up, then does */
    sim_reset(1);
    devs[5].nack = -1;
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 1u << EXP_ROW_STROBE && ex.started == (0xFF & ~(1u << EXP_ROW_STROBE)));
    CHECK(!expander_relay_rows(&ex));   /* relay-follow */
    CHECK(!ex.relays_set && expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_NOT_STARTED);
    CHECK(expander_relay_restart(&ex) == EXP_IO && !(ex.started & 1u << EXP_ROW_STROBE));
    devs[5].nack = 0;
    CHECK(expander_relay_restart(&ex) == EXP_OK && ex.started == 0xFF && !ex.relays_set);
    CHECK(expander_relay_rows(&ex));   /* relay-follow */
    CHECK(r16(&devs[5], 2) == expander_output(&ex, 5) && r16(&devs[5], 6) == expander_startup[5].config);
    CHECK(expander_relay_pulse(&ex, PMRW, 2, 0xA, log_wait) == EXP_OK && r16(&devs[5], 2) == expander_output(&ex, 5));
    CHECK(expander_relay_restart(&ex) == EXP_OK);
}

/* relay-follow: the key-up's strobe comes from the relay wiring row in use, none before a row is given */
static void test_key_strobe(void)
{
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.started == 0xFF);
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_REFUSED_TX && r16(&devs[5], 2) == 0x4400);
    { exp_relay_wiring_t w = *PMRW; w.startup = NULL; w.key_strobe = 0x0400;
      CHECK(expander_relay_startup(&ex, &w, log_wait) == EXP_OK && ex.key_strobe == 0x0400);
      CHECK(expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_REFUSED_TX && r16(&devs[5], 2) == 0x4400);
      CHECK(expander_key_set(&ex, 5, 0x0400, 0x0000) == EXP_OK && r16(&devs[5], 2) == 0x4000);
      CHECK(expander_key_set(&ex, 5, 0x0400, 0x0400) == EXP_OK && r16(&devs[5], 2) == 0x4400); }
    CHECK(PMRW->key_strobe == EXP_STROBE_LOW_NIBBLE);
    /* relay-follow-2 (#283 review, low 3): one bit, one of the row's group strobes (group 0's, the source latch) */
    CHECK(!(PMRW->key_strobe & (PMRW->key_strobe - 1u)) && (PMRW->key_strobe & PMRW->g[0].strobe));
    CHECK(expander_relay_startup(&ex, PMRW, log_wait) == EXP_OK && expander_key_set(&ex, 5, 0x4000, 0x0000) == EXP_OK);
    CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_OK && r16(&devs[5], 2) == 0x4400);
    CHECK(expander_relay_startup(&ex, NULL, log_wait) == EXP_OK && expander_key_set(&ex, 5, 0x4000, 0) == EXP_REFUSED_TX);
}

/* relay-follow (#255 review, follow-up 3): rows 5 and 6 read back against the shadow; a chip reset (its outputs
 * back to inputs) is marked not started and written again by the restart */
static void test_relay_check(void)
{
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && expander_relay_startup(&ex, PMRW, log_wait) == EXP_OK);
    CHECK(expander_relay_check(&ex) == EXP_OK && ex.started == 0xFF);
    devs[5].nack = 1;   /* a read NACKed: not known, nothing marked */
    CHECK(expander_relay_check(&ex) == EXP_IO && ex.started == 0xFF);
    devs[5].nack = 0;
    devs[5].reg[2] = devs[5].reg[3] = devs[5].reg[6] = devs[5].reg[7] = 0xFF;   /* row 5 reset: all inputs */
    devs[5].ext = 0;
    CHECK(expander_relay_check(&ex) == EXP_IO && ex.started == (0xFF & ~(1u << EXP_ROW_STROBE)));
    CHECK(expander_relay_restart(&ex) == EXP_OK && r16(&devs[5], 2) == expander_output(&ex, 5));
    CHECK(r16(&devs[5], 6) == expander_startup[5].config && expander_relay_check(&ex) == EXP_OK && ex.started == 0xFF);
    /* relay-follow-2 (#283 review, medium 1): a reset chip whose floating inputs read the shadow; its config
     * register says so */
    devs[5].reg[2] = devs[5].reg[3] = devs[5].reg[6] = devs[5].reg[7] = 0xFF;
    devs[5].ext = expander_output(&ex, 5);
    { uint16_t pins; CHECK(expander_read_inputs(&ex, 5, &pins) == EXP_OK && pins == expander_output(&ex, 5)); }
    CHECK(expander_relay_check(&ex) == EXP_IO && !(ex.started & (1u << EXP_ROW_STROBE)) && ex.check_bad == 1);
    CHECK(expander_relay_restart(&ex) == EXP_OK && expander_relay_check(&ex) == EXP_OK && ex.check_bad == 0);
    /* medium 2: a mismatch that persists is written again EXP_CHECK_REWRITES times, then no more, and said */
    for (unsigned k = 1; k <= EXP_CHECK_REWRITES + 2u; k++) {
        devs[5].reg[6] = devs[5].reg[7] = 0xFF;   /* the chip resets again after each rewrite */
        CHECK(expander_relay_check(&ex) == EXP_IO && ex.check_bad == k);
        CHECK(expander_relay_mismatch(&ex) == (k > EXP_CHECK_REWRITES));
        const int n0 = nlog;
        CHECK(expander_relay_restart(&ex) == EXP_OK && (k <= EXP_CHECK_REWRITES ? nlog > n0 : nlog == n0));
    }
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0 && ex.check_bad == 0 && !expander_relay_mismatch(&ex));
    /* low 1: row 6 is started again only once row 5 is up */
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0);
    ex.started &= (uint8_t)~0x60u;
    devs[5].absent = 1;
    { const int n0 = nlog;
      CHECK(expander_relay_restart(&ex) == EXP_IO && !(ex.started & 0x60u) && nlog == n0); }
    devs[5].absent = 0;
    CHECK(expander_relay_restart(&ex) == EXP_OK && (ex.started & 0x60u) == 0x60u);
}

/* relay-follow-2 (#283 review, high): a board the owner's answer makes known runs no relay start-up; its row's
 * key-up strobe is still set (rfp_relay_apply), so the key-up's row 5 strobe isn't refused: with no relay pulse
 * yet (a relays-off build never pulses) and after one (relays on) */
static void test_late_answer(void)
{
    expander_t ex;
    for (unsigned ans = RFP_ASK_IS171; ans <= RFP_ASK_OWNRISK; ans++) {
        sim_reset(1);
        CHECK(expander_start_ms(&ex, &bus, log_wait) == 0);
        rfp_board_inputs_t in = { RFP_OK, 2u, 0u, 3u }; rfp_board_t b;
        CHECK(!rfp_board_identify(&in, &b) && rfp_relay_startup(&ex, &in, &b, log_wait) == EXP_OK);
        CHECK(ex.key_strobe == 0 && expander_key_set(&ex, 5, 0x4000, 0) == EXP_REFUSED_TX);
        { rfp_board_t b2 = b;   /* c52f81a4's path, rfp_board_apply alone: known, and the strobe still refused */
          CHECK(rfp_board_apply(&in, (uint8_t)ans, &b2) && rfp_board_known(&b2) && ex.key_strobe == 0
                && expander_key_set(&ex, 5, 0x4000, 0) == EXP_REFUSED_TX); }
        const int n0 = nlog;
        CHECK(rfp_relay_apply(&ex, &in, (uint8_t)ans, &b) && rfp_board_known(&b) && nlog == n0);
        CHECK(ex.key_strobe == PMRW->key_strobe && ex.strobes == 0x4400 && !expander_relays_set(&ex));
        /* relays off: no pulse ever; the key-up's strobe low and back high */
        CHECK(expander_key_set(&ex, 5, 0x4000, 0) == EXP_OK && r16(&devs[5], 2) == 0x0400);
        CHECK(expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_OK && r16(&devs[5], 2) == 0x4400);
        /* relays on: after the first pulse, the same */
        CHECK(expander_relay_pulse(&ex, PMRW, 0u, 3u, log_wait) == EXP_OK && ex.key_strobe == PMRW->key_strobe);
        CHECK(expander_key_set(&ex, 5, 0x4000, 0) == EXP_OK && expander_key_set(&ex, 5, 0x4000, 0x4000) == EXP_OK);
    }
    /* no answer: the board stays unknown, nothing set */
    sim_reset(1);
    CHECK(expander_start_ms(&ex, &bus, log_wait) == 0);
    { rfp_board_inputs_t in = { RFP_OK, 2u, 0u, 3u }; rfp_board_t b;
      CHECK(!rfp_board_identify(&in, &b) && !rfp_relay_apply(&ex, &in, RFP_ASK_NONE, &b) && ex.key_strobe == 0
            && ex.strobes == 0); }
}

static void test_tx_refused(void)
{
    expander_t ex;
    sim_reset(1);
    expander_start(&ex, &bus);
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        const expander_init_t *e = &expander_startup[n];
        for (unsigned b = 0; b < 16; b++) {
            int rx = e->output >> b & 1;
            long h = hooks;
            if ((e->tx_side & ~expander_rx_band[n]) >> b & 1) {
                CHECK(expander_set_bit(&ex, n, b, !rx) == EXP_REFUSED_TX && hooks == h);
                CHECK(expander_set(&ex, n, 0xFFFF, (uint16_t)(e->output ^ (1u << b))) == EXP_REFUSED_TX);
                CHECK(expander_set_bit(&ex, n, b, rx) == EXP_OK);
            } else if (!(e->config >> b & 1)) {
                CHECK(expander_set_bit(&ex, n, b, !rx) == EXP_OK && (r16(&devs[n], 2) >> b & 1) == !rx);
                CHECK(expander_set_bit(&ex, n, b, rx) == EXP_OK);
            }
        }
        CHECK(r16(&devs[n], 2) == e->output);
    }
    CHECK(glitches == 0);
    /* Receive-band bits (tune records): only expander 2 bits 3 and 4, one at a time. */
    for (unsigned n = 0; n < EXPANDER_COUNT; n++)
        CHECK(expander_rx_band[n] == (n == 2 ? 0x0018 : 0) && !(expander_rx_band[n] & ~expander_startup[n].tx_side));
    CHECK(expander_set(&ex, 2, 0x0018, 0x0008) == EXP_OK && r16(&devs[2], 2) == 0x1848); /* 7.1-145 MHz */
    CHECK(expander_set(&ex, 2, 0x0018, 0x0010) == EXP_OK && r16(&devs[2], 2) == 0x1850); /* 435-1296 MHz */
    CHECK(expander_set(&ex, 2, 0x0018, 0x0018) == EXP_REFUSED_TX && r16(&devs[2], 2) == 0x1850);
    CHECK(expander_set_bit(&ex, 2, 3, 1) == EXP_REFUSED_TX);           /* both high */
    CHECK(expander_set_bit(&ex, 2, 1, 1) == EXP_REFUSED_TX);           /* bits 1, 2 stay locked */
    CHECK(expander_set_bit(&ex, 2, 2, 1) == EXP_REFUSED_TX);
    CHECK(expander_set(&ex, 2, 0x001E, 0x0012) == EXP_REFUSED_TX);     /* a band bit with a locked one */
    CHECK(expander_set_bit(&ex, 1, 2, 0) == EXP_REFUSED_TX && expander_set_bit(&ex, 1, 7, 0) == EXP_REFUSED_TX);
    CHECK(expander_set_bit(&ex, 5, 14, 0) == EXP_REFUSED_TX && expander_set_bit(&ex, 6, 14, 0) == EXP_REFUSED_TX);
    CHECK(expander_set_bit(&ex, 2, 4, 0) == EXP_OK && r16(&devs[2], 2) == 0x1840);      /* back to start-up */
    sim_reset(1); /* an expander that doesn't answer */
    devs[3].absent = 1;
    CHECK(expander_start(&ex, &bus) == 0x08);
    CHECK(expander_set_bit(&ex, 3, 10, 1) == EXP_NOT_STARTED && expander_set_bit(&ex, 0, 5, 1) == EXP_OK);
    devs[0].absent = 1;
    CHECK(expander_set_bit(&ex, 0, 5, 0) == EXP_IO && expander_output(&ex, 0) == 0x4020);
}

static unsigned long rng = 12345;
static unsigned rnd(unsigned m) { rng = rng * 6364136223846793005ul + 1442695040888963407ul; return (unsigned)(rng >> 33) % m; }

static void test_fuzz(void)
{
    expander_t ex;
    uint8_t d[8], r[8];
    long ops = 0, starts = 0, lows = 0;
    sim_reset(1);
    expander_start(&ex, &bus);
    const long per_start = strobe_lows; /* a whole start's strobe and select moves */
    for (int round = 0; round < 40; round++) {
        lows += strobe_lows;
        sim_reset(1 + round % 2);
        expander_start(&ex, &bus), starts++;
        for (int i = 0; i < 5000; i++, ops++) {
            for (int j = 0; j < 8; j++)
                d[j] = (uint8_t)rnd(256);
            uint8_t a = (uint8_t)rnd(256);
            if (a >= 0x20 && a <= 0x27)
                a = (uint8_t)(0x50 + (a & 7)); /* raw bus writes to an expander bypass its
                                                * driver; in the fork only the driver has the bus */
            switch (rnd(9)) {
            case 0: softi2c_write(&bus, a, d, rnd(6)); break;
            case 1: softi2c_write_read(&bus, a, d, rnd(6), r, 1 + rnd(4)); break;
            case 2: expander_set(&ex, rnd(10), (uint16_t)rnd(65536), (uint16_t)rnd(65536)); break;
            case 3: expander_set_bit(&ex, rnd(10), rnd(18), (int)rnd(2)); break;
            case 4: { uint16_t p; expander_read_inputs(&ex, rnd(10), &p); break; }
            case 5: devs[rnd(NDEV)].absent ^= 1; break;
            case 6: if (rnd(50) == 0) expander_start(&ex, &bus), starts++; break;
            case 7: softi2c_write_read(&bus, (uint8_t)(0x50 + rnd(8)), d, rnd(4), r, 1 + rnd(8)); break;
            default: devs[rnd(EXPANDER_COUNT)].ext = (uint16_t)rnd(65536); break;
            }
        }
    }
    lows += strobe_lows;
    CHECK(write_cycles == 0 && glitches == 0 && eeprom_bytes_max <= 2 && lows <= per_start * starts);
    printf("fuzz: %ld calls, %ld write cycles, %ld TX glitches\n", ops, write_cycles, glitches);
}

/* Expander 2 bits 3-4 in receive (rx-bandsel): the stock's records at 7.1, 70, 145 MHz
 * (0x1848) and 435, 1296 MHz (0x1850); the rest from its select routine's 175 MHz edge. */
static void test_exp2_band(void)
{
    static const struct { uint32_t hz; uint16_t out; } f[] = {
        { 1900000u, 0x1848 }, { 7100000u, 0x1848 }, { 14074000u, 0x1848 }, { 28500000u, 0x1848 },
        { 50100000u, 0x1848 }, { 70000000u, 0x1848 }, { 145000000u, 0x1848 }, { 174000000u, 0x1848 },
        { 174999999u, 0x1848 }, { 175000000u, 0x1850 }, { 435000000u, 0x1850 }, { 1296000000u, 0x1850 },
        { 7100000u, 0x1848 },
    };
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start(&ex, &bus) == 0);
    uint16_t before[EXPANDER_COUNT];
    for (unsigned n = 0; n < EXPANDER_COUNT; n++)
        before[n] = r16(&devs[n], 2);
    CHECK(before[2] == 0x1840);
    const long g0 = glitches;
    for (unsigned a = 1; a <= 3; a++) {
        for (unsigned i = 0; i < sizeof f / sizeof f[0]; i++) {
            const rfp_variant_t v = { (uint8_t)a, 6, 0 };
            uint16_t m = 0, val = 0;
            CHECK(rfp_exp2_rx(f[i].hz, &v, &m, &val) == RFP_OK && m == RFP_EXP2_BAND);
            CHECK((val & RFP_EXP2_BAND) != RFP_EXP2_BAND);
            CHECK(expander_set(&ex, 2, m, val) == EXP_OK);
            CHECK(r16(&devs[2], 2) == f[i].out && expander_output(&ex, 2) == f[i].out);
            for (unsigned n = 0; n < EXPANDER_COUNT; n++)   /* every other TX-side bit stays */
                CHECK(((r16(&devs[n], 2) ^ before[n]) & expander_startup[n].tx_side
                       & ~expander_rx_band[n]) == 0);
        }
    }
    CHECK(glitches == g0);
    /* bits 1-2 stay refused in receive: model 3's code doesn't reach them yet */
    CHECK(expander_set_bit(&ex, 2, 1, 1) == EXP_REFUSED_TX && expander_set(&ex, 2, 0x001E, 0x0012) == EXP_REFUSED_TX);
    CHECK(r16(&devs[2], 2) == 0x1848);
    /* model 3: the 4-bit code on bits 2, 1, 4, 3 */
    static const struct { uint32_t hz; uint16_t v; } c[] = {
        { 14074000u, 0x00 }, { 70999999u, 0x00 }, { 71000000u, 0x14 }, { 145000000u, 0x0C },
        { 174999999u, 0x0C }, { 175000000u, 0x0A }, { 299999999u, 0x0A }, { 435000000u, 0x12 },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        const rfp_variant_t v = { 2, 3, 0 };
        uint16_t m = 0, val = 0;
        CHECK(rfp_exp2_rx(c[i].hz, &v, &m, &val) == RFP_OK && m == RFP_EXP2_CODE && val == c[i].v);
    }
    /* model 0-2 on variant A 1 (band index), unknown variants: no row */
    { const rfp_variant_t v = { 1, 2, 0 }; uint16_t m, val; CHECK(rfp_exp2_rx(14074000u, &v, &m, &val) == RFP_BAD_VARIANT); }
    { const rfp_variant_t v = { 2, 2, 0 }; uint16_t m, val; CHECK(rfp_exp2_rx(14074000u, &v, &m, &val) == RFP_OK && val == 0x08); }
    { const rfp_variant_t v = { 4, 6, 0 }; uint16_t m, val; CHECK(rfp_exp2_rx(14074000u, &v, &m, &val) == RFP_BAD_VARIANT); }
    CHECK(rfp_exp2_rx(14074000u, NULL, &(uint16_t){0}, &(uint16_t){0}) == RFP_BAD_VARIANT);
}

#ifdef FRONT_FN
/* the glue's part, as built: the front end on after the first receive tune, and by itself when that failed */
static expander_t pmr171_expanders;
static uint32_t tick;
static uint32_t HAL_GetTick(void) { return tick; }
#define PMR171_FRONT_RETRY_MS 250u
void Pmr171Expander_FrontOn(void);
void Pmr171Expander_FrontRetry(uint32_t ms);
#include FRONT_FN
static void test_front_again(void)
{
    sim_reset(1);
    CHECK(expander_start_front_off(&pmr171_expanders, &bus) == 0);
    tick = 5000u;
    Pmr171Expander_FrontRetry(tick);
    CHECK(pmr171_expanders.front_off && r16(&devs[0], 2) == 0);          /* not before the first tune: the chips aren't set */
    devs[2].nack = -1;
    Pmr171Expander_FrontOn();
    CHECK(pmr171_expanders.front_off && r16(&devs[2], 2) == 0x2040);     /* the chip gone quiet through the whole tune */
    devs[2].nack = 0;
    Pmr171Expander_FrontRetry(5249u);
    CHECK(pmr171_expanders.front_off);
    tick = 5250u;
    Pmr171Expander_FrontRetry(tick);
    CHECK(!pmr171_expanders.front_off && r16(&devs[0], 2) == 0x4000 && r16(&devs[2], 2) == 0x1840);   /* no tune needed */
    const long h = hooks;
    Pmr171Expander_FrontRetry(9000u);
    CHECK(hooks == h);
}
#else
static void test_front_again(void) { }
#endif

/* stock-gaps: the radio's start with the front end off, and on once */
static void test_front(void)
{
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start_front_off(&ex, &bus) == 0 && ex.started == 0xFF && ex.front_off && glitches == 0);
    CHECK(r16(&devs[0], 2) == 0x0000 && r16(&devs[2], 2) == 0x2040);   /* the stock's 0, and 0 0 1 on bits 11-13 */
    for (unsigned n = 0; n < EXPANDER_COUNT; n++)
        CHECK(r16(&devs[n], 2) == (expander_startup[n].output ^ expander_front[n]) && !(expander_front[n] & expander_startup[n].tx_side));
    CHECK(expander_set_bit(&ex, 0, 5, 1) == EXP_OK && r16(&devs[0], 2) == 0x0020);   /* the panel's reset leaves it off */
    devs[2].nack = 1;                                        /* a write lost: the rest is on, the next tune tries again */
    expander_front_on(&ex);
    CHECK(ex.front_off && r16(&devs[0], 2) == 0x4020 && r16(&devs[2], 2) == 0x2040);
    ex.fm_audio = 1;                                         /* broadcast FM holds bit 14: nothing moved */
    expander_front_on(&ex);
    CHECK(ex.front_off && r16(&devs[2], 2) == 0x2040);
    ex.fm_audio = 0;
    expander_front_on(&ex);
    CHECK(!ex.front_off && r16(&devs[0], 2) == 0x4020 && r16(&devs[2], 2) == 0x1840);
    const long h = hooks;
    expander_front_on(&ex);
    CHECK(hooks == h);                                       /* once a start */
    CHECK(expander_start(&ex, &bus) == 0 && !ex.front_off && r16(&devs[0], 2) == 0x4000);   /* the rescue screen: as before */
    /* a write lost in a chip's start, whichever of the three, is made again: the front end comes on at the first tune */
    for (int row = 0; row <= 2; row += 2)
        for (int lost = 1; lost <= 2; lost++) {
            sim_reset(1);
            devs[row].nack = lost;
            CHECK(expander_start_front_off(&ex, &bus) == 0 && ex.started == 0xFF && devs[row].nack == 0);
            for (unsigned n = 0; n < EXPANDER_COUNT; n++)
                CHECK(r16(&devs[n], 2) == (expander_startup[n].output ^ expander_front[n]) && r16(&devs[n], 4) == expander_startup[n].polarity
                      && r16(&devs[n], 6) == expander_startup[n].config);
            expander_front_on(&ex);
            CHECK(!ex.front_off && r16(&devs[0], 2) == 0x4000 && r16(&devs[2], 2) == 0x1840);
        }
    sim_reset(1);
    devs[0].nack = 3;                                        /* three in a row: given up, told */
    CHECK(expander_start_front_off(&ex, &bus) == 1u && ex.started == 0xFE);
    sim_reset(1);
    devs[2].nack = -1;                                       /* a row that never started is not waited for */
    CHECK(expander_start_front_off(&ex, &bus) == 1u << 2);
    expander_front_on(&ex);
    CHECK(!ex.front_off && r16(&devs[0], 2) == 0x4000);
}

int main(void)
{
    test_front();
    test_front_again();
    test_models_catch();
    test_refusal();
    test_eeprom_read();
    test_startup();
    test_relay_pulse();
    test_relay_rest();
    test_relays_known();
    test_tx_refused();
    test_key_strobe();
    test_relay_check();
    test_late_answer();
    test_relay_gate2();
    test_relay_rest_row();
    test_exp2_band();
    test_fuzz();
    if (failures) {
        printf("test_expander: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_expander: all pass\n");
    return 0;
}
