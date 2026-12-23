/* SPDX-License-Identifier: GPL-3.0-or-later
 * osc-own (docs/reports/kept-parts.md, H5): our Si5351 glue (the fork's
 * drivers/pmr171/pmr171_osc_glue.c) against UHSDR's osc_si5351a.c, both built for the
 * PMR-171 on the host over firmware/si5351. Every entry point of the oscillator
 * interface must give the same results and the same Si5351 register writes, in the same
 * order, after the registers UHSDR's leaves out (clk-read, firmware/si5351/si5351_regs.h): start-up with the Si5351 there and not there, a frequency change at every band
 * the radio tunes (dial and LO, the LO 12 kHz below), the PPM across its limits, the
 * next-step and interrupt answers, the limits, name and type. */
#include <stdio.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include SI5351_SRC
#include "pmr171_osc_glue.h"
#include "si5351_regs.h"

/* the calibration's range in tenths of a ppm (uhsdr_board.h:67, MIN_FREQ_CAL and
 * MAX_FREQ_CAL); the callers pass ts.freq_cal / 10 */
#define CAL_MIN (-1499)
#define CAL_MAX 1499

struct test_ts ts;
const OscillatorInterface_t *osc;
typedef struct { uint8_t reg; size_t len; uint8_t val[16]; } wr_t;
static wr_t wlog[64];
static int nlog, ready_rc, ready_late, waits, fails;
static uint8_t chip[256];

int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len)
{
    if (nlog < 64) {
        wlog[nlog].reg = reg;
        wlog[nlog].len = len;
        memcpy(wlog[nlog].val, val, len > 16 ? 16 : len);
    }
    nlog++;
    for (size_t i = 0; i < len; i++) chip[(reg + i) & 0xFF] = val[i];
    return 0;
}

int Pmr171Si5351_Read(uint8_t reg, uint8_t *val, size_t len)
{
    for (size_t i = 0; i < len; i++) val[i] = chip[(reg + i) & 0xFF];
    return 0;
}

void Pmr171Expander_WaitMs(unsigned ms) { waits += (int)ms; }

int Pmr171Si5351_Ready(void)
{
    if (ready_late > 0) { ready_late--; return -1; }
    return ready_rc;
}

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

/* takes the start's extra writes (the table's power-on rows) off the front of w: each one there, in
 * the table's order and at its value, before anything else; returns the writes left */
static int rest_off(wr_t *w, int n)
{
    int k = 0;
    if (PMR171_CLK_READ) return n;   /* the test image: the start before clk-read, no extra write */
    for (unsigned i = 0; i < SI5351_REST_N; i++) {
        if (si5351_rest[i].src != SI5351_SRC_POWER_ON) continue;
        check(k < n && w[k].reg == si5351_rest[i].reg && w[k].len == 1
              && (w[k].val[0] & si5351_rest[i].mask) == si5351_rest[i].val, "the start's extra write", si5351_rest[i].reg);
        k++;
    }
    if (k > n) return 0;
    memmove(w, w + k, (size_t)(n - k) * sizeof *w);
    return n - k;
}

static int same_writes(const wr_t *a, int na, const wr_t *b, int nb)
{
    if (na != nb || na > 64) return 0;
    for (int i = 0; i < na; i++)
        if (a[i].reg != b[i].reg || a[i].len != b[i].len || a[i].len > 16
            || memcmp(a[i].val, b[i].val, a[i].len) != 0) return 0;
    return 1;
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

    /* answering: the same receive-state writes in the same order */
    ready_rc = 0;
    no = start(0, wo, &oo);
    nn = start(1, wn, &on);
    check(no > 0, "present: the old driver writes", no);
    nn = rest_off(wn, nn);
    check(same_writes(wo, no, wn, nn), "present: the same start-up writes", nn);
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
    nn = rest_off(wn, nn);
    check(same_writes(wo, no, wn, nn), "second start-up: the same writes", nn);

    /* clk-read: a chip that answers late is waited for, SI5351_TRIES probes in all; the record says so */
    if (PMR171_CLK_READ) goto end;
    ready_late = (int)SI5351_TRIES - 1;
    waits = 0;
    (void)start(1, wn, &on);
    check(on == &osc_pmr171 && waits == (int)SI5351_TRIES - 1, "late: found", waits);
    check(pmr171_clkstart[0] == PMR171_CLKSTART_MAGIC && pmr171_clkstart[2] == (SI5351_TRIES | 1u << 8)
          && (pmr171_clkstart[1] & 0xFFFFFF00u) == 0 && (pmr171_clkstart[1] & 0xFF) > 0, "late: the record", pmr171_clkstart[1]);
    ready_late = (int)SI5351_TRIES;
    nn = start(1, wn, &on);
    check(on == NULL && nn == 0 && pmr171_clkstart[2] == SI5351_TRIES && pmr171_clkstart[1] == 0, "too late: absent", nn);

end:
    printf("osc-own: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
