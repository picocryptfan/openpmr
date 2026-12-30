/* SPDX-License-Identifier: GPL-3.0-or-later
 * osc-own (docs/reports/kept-parts.md, H5): our Si5351 glue (the fork's
 * drivers/pmr171/pmr171_osc_glue.c) against UHSDR's osc_si5351a.c, both built for the
 * PMR-171 on the host over firmware/si5351. Every entry point of the oscillator
 * interface must give the same results and the same Si5351 register writes, in the same
 * order: start-up with the Si5351 there and not there, a frequency change at every band
 * the radio tunes (dial and LO, the LO 12 kHz below), the PPM across its limits, the
 * next-step and interrupt answers, the limits, name and type. */
#include <stdio.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include SI5351_SRC
#include "pmr171_osc_glue.h"

/* the calibration's range in tenths of a ppm (uhsdr_board.h:67, MIN_FREQ_CAL and
 * MAX_FREQ_CAL); the callers pass ts.freq_cal / 10 */
#define CAL_MIN (-1499)
#define CAL_MAX 1499

struct test_ts ts;
const OscillatorInterface_t *osc;
typedef struct { uint8_t reg; size_t len; uint8_t val[16]; } wr_t;
static wr_t wlog[64];
static int nlog, ready_rc, fails;

static int lose_at, lose_n;   /* from the lose_at-th write on, lose_n go unanswered */
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len)
{
    if (nlog < 64) {
        wlog[nlog].reg = reg;
        wlog[nlog].len = len;
        memcpy(wlog[nlog].val, val, len > 16 ? 16 : len);
    }
    nlog++;
    if (lose_at == nlog) { lose_at = lose_n > 1 ? nlog + 1 : 0; lose_n--; return -1; }
    return 0;
}

int Pmr171Si5351_Ready(void) { return ready_rc; }
static int wait_at;
void Pmr171Pll_DelayUs(uint32_t us) { wait_at = us == 100u ? nlog : -1; }

static void check(int ok, const char *what, double v)
{
    if (!ok) { fails++; printf("FAIL %s (%.1f)\n", what, v); }
}

/* start-up through one driver: its writes in *w, their count returned, osc in *o */
static int start(int ours, wr_t *w, const OscillatorInterface_t **o)
{
    nlog = 0;
    osc = NULL;
    if (ours) Pmr171Osc_Init(); else Si5351a_Init();
    memcpy(w, wlog, sizeof wlog);
    *o = osc;
    return nlog;
}

static int same_writes(const wr_t *a, int na, const wr_t *b, int nb)
{
    if (na != nb || na > 64) return 0;
    for (int i = 0; i < na; i++)
        if (a[i].reg != b[i].reg || a[i].len != b[i].len || a[i].len > 16
            || memcmp(a[i].val, b[i].val, a[i].len) != 0) return 0;
    return 1;
}

/* rx-lines: ours are 9 and 15 to 0, then the old driver's writes in the same order, but both PLLs reset */
static int start_writes(const wr_t *o, int no, const wr_t *n, int nn)
{
    static const uint8_t rest[2] = { 9, 15 };
    wr_t want[64];
    int resets = 0;
    if (nn != no + 2 || nn > 64) return 0;
    for (int i = 0; i < 2; i++)
        if (n[i].reg != rest[i] || n[i].len != 1 || n[i].val[0] != 0) return 0;
    memcpy(want, o, sizeof want);
    for (int i = 0; i < no; i++)
        if (want[i].reg == 177 && want[i].len == 1 && want[i].val[0] == 0x80) { want[i].val[0] = 0xA0; resets++; }
    return resets == 1 && same_writes(want, no, n + 2, no);
}

int main(void)
{
    static wr_t wo[64], wn[64];
    const OscillatorInterface_t *oo, *on;
    int no, nn;

    /* the Si5351 not answering: nothing written, osc left NULL, not present */
    ready_rc = -1;
    no = start(0, wo, &oo);
    nn = start(1, wn, &on);
    check(no == 0 && nn == 0, "absent: no write", nn);
    check(oo == NULL && on == NULL, "absent: osc NULL", 0);
    check(Si5351a_IsPresent() == false && Pmr171Osc_IsPresent() == false, "absent: not present", 0);
    Pmr171Osc_RxAgain();
    check(nlog == 0, "absent: no write before a tune", nlog);

    /* answering: the receive-state writes in the same order, after the two, and nothing of the TX clock but off */
    ready_rc = 0;
    no = start(0, wo, &oo);
    nn = start(1, wn, &on);
    check(no > 0, "present: the old driver writes", no);
    check(start_writes(wo, no, wn, nn), "present: the start-up writes", nn);
    check(oo == &osc_si5351a && on == &osc_pmr171, "present: osc set", 0);
    check(Si5351a_IsPresent() && Pmr171Osc_IsPresent(), "present", 0);
    check(oo->isPresent() == on->isPresent(), "isPresent", 0);
    check(oo->isNextStepLarge() == on->isNextStepLarge(), "isNextStepLarge", 0);
    check(oo->readyForIrqCall() == on->readyForIrqCall(), "readyForIrqCall", 0);
    check(oo->getMinFrequency() == on->getMinFrequency(), "min frequency", on->getMinFrequency());
    check(oo->getMaxFrequency() == on->getMaxFrequency(), "max frequency", on->getMaxFrequency());
    check(strcmp(oo->name, on->name) == 0 && oo->type == on->type, "name and type", 0);
    check(oo->init == Si5351a_Init && on->init == Pmr171Osc_Init, "init entry", 0);

    /* every band the radio tunes (board limits 100 kHz to 2 GHz, rfp_tune), each as the
     * dial and as the LO 12 kHz below, and just outside the limits */
    static const uint32_t dial[] = {
        100000, 136000, 475000, 530000, 1000000, 1840000, 3573000, 5357000, 7074000,
        10136000, 14074000, 18100000, 21074000, 24915000, 27185000, 28074000, 29600000,
        50313000, 70100000, 88100000, 118000000, 144174000, 156800000, 222100000,
        432100000, 446000000, 902000000, 1296000000, 2000000000, 99999, 2000000001 };
    for (size_t i = 0; i < sizeof dial / sizeof dial[0]; i++) {
        for (int k = 0; k < 2; k++) {
            uint32_t f = k ? dial[i] - 12000 : dial[i];
            for (int t = -1; t <= 1; t++) {
                nlog = 0;
                Oscillator_ResultCodes_t po = oo->prepareNextFrequency(f, t), co = oo->changeToNextFrequency();
                int wo_n = nlog;
                nlog = 0;
                Oscillator_ResultCodes_t pn = on->prepareNextFrequency(f, t), cn = on->changeToNextFrequency();
                check(po == pn && co == cn, "frequency change: the same results", f);
                check(wo_n == 0 && nlog == 0, "frequency change: no write", f);
                check(oo->isNextStepLarge() == on->isNextStepLarge(), "next step after a change", f);
            }
        }
    }

    /* the PPM across its limits: no write from either, and tuning unchanged after */
    static const int cal[] = { CAL_MIN, CAL_MIN + 1, -100, -1, 0, 1, 100, CAL_MAX - 1, CAL_MAX };
    for (size_t i = 0; i < sizeof cal / sizeof cal[0]; i++) {
        nlog = 0;
        oo->setPPM((float32_t)cal[i] / 10.0f);
        on->setPPM((float32_t)cal[i] / 10.0f);
        check(nlog == 0, "PPM: no write", cal[i]);
        nlog = 0;
        check(oo->prepareNextFrequency(14074000, 0) == on->prepareNextFrequency(14074000, 0)
              && oo->changeToNextFrequency() == on->changeToNextFrequency() && nlog == 0,
              "PPM: tuning after", cal[i]);
    }

    /* a second start-up (after the PPM and changes) writes the same again */
    no = start(0, wo, &oo);
    nn = start(1, wn, &on);
    check(start_writes(wo, no, wn, nn), "second start-up: the start-up writes", nn);

    /* stock-gaps: before a receive tune, the stock's four: register 3, 100 us, PLL B, CLK1's divider and its control
     * byte, each as the start wrote it, no PLL reset; 26 bytes with the address and register ones, 9 bits of 10 us each */
    static const struct { uint8_t reg; size_t len; } again[4] = { { 3, 1 }, { 34, 8 }, { 50, 8 }, { 17, 1 } };
    size_t bytes = 0;
    nlog = 0;
    wait_at = 0;
    Pmr171Osc_RxAgain();
    check(nlog == 4 && wait_at == 1, "before a tune: four writes, the wait after the first", nlog);
    for (int i = 0; i < 4; i++) {
        int found = 0;
        bytes += wlog[i].len + 2u;
        check(wlog[i].reg == again[i].reg && wlog[i].len == again[i].len, "before a tune: the stock's order", i);
        for (int j = 0; j < nn; j++)
            if (wn[j].reg <= wlog[i].reg && wn[j].reg + wn[j].len >= wlog[i].reg + wlog[i].len
                && memcmp(wn[j].val + (wlog[i].reg - wn[j].reg), wlog[i].val, wlog[i].len) == 0) found = 1;
        check(found, "before a tune: the start's own values", wlog[i].reg);
    }
    /* a write unanswered is made again, 3 tries in all, and the rest follow */
    for (int at = 1; at <= 4; at++)
        for (int n = 1; n <= 4; n++) {
            const int tries = n > 2 ? 3 : n + 1;
            nlog = 0;
            lose_at = at; lose_n = n > 3 ? 3 : n;
            Pmr171Osc_RxAgain();
            check(nlog == 3 + tries, "before a tune: an unanswered write again", nlog);
            for (int k = 0, i = 0; k < nlog && nlog <= 64; k++) {
                check(wlog[k].reg == again[i].reg, "before a tune: the order with one lost", wlog[k].reg);
                if (i != at - 1 || k == at - 1 + tries - 1) i++;
            }
            lose_at = lose_n = 0;
        }
    check(wlog[0].val[0] == 0xFC && bytes == 26u, "before a tune: register 3 and the byte count", (double)bytes);

    printf("osc-own: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
