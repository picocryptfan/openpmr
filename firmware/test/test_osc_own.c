/* SPDX-License-Identifier: GPL-3.0-or-later
 * osc-own (docs/reports/kept-parts.md, H5): our Si5351 glue (the fork's
 * drivers/pmr171/pmr171_osc_glue.c) against UHSDR's osc_si5351a.c, both built for the
 * PMR-171 on the host over firmware/si5351. Every entry point of the oscillator
 * interface must give the same results and the same Si5351 register writes, in the same
 * order: start-up with the Si5351 there and not there, a frequency change at every band
 * the radio tunes (dial and LO, the LO 12 kHz below), the PPM across its limits, the
 * next-step and interrupt answers, the limits, name and type. clk-start: around those writes ours sends the registers
 * UHSDR's leaves out and reads each back; a clock chip proven wrong or silent holds Pmr171Osc_TxOk at false and is sent
 * again from the main loop, 10 rounds 2 s apart, under 8 ms a pass; one that can only not be read doesn't. */
#include <stdio.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include SI5351_SRC
#include "pmr171_osc_glue.h"
#include "si5351_chip.h"

/* the calibration's range in tenths of a ppm (uhsdr_board.h:67, MIN_FREQ_CAL and
 * MAX_FREQ_CAL); the callers pass ts.freq_cal / 10 */
#define CAL_MIN (-1499)
#define CAL_MAX 1499

struct test_ts ts;
const OscillatorInterface_t *osc;
typedef struct { uint8_t reg; size_t len; uint8_t val[16]; } wr_t;
static wr_t wlog[256];
static int nlog, ready_rc, ready_late, waits, fails;
static chip_t chip;
static uint32_t us, reset_us;    /* the clock, which runs while the bus is used too, 90 us a byte; the last PLL reset on it */
static int early;                /* status reads under 20 ms after one */
static uint32_t open_us;         /* the last 0xFF to register 3 */
static int opened, hurried, looked;   /* first reads after one in a round: under 5 ms after it, and all */
static bool ticking;
static uint32_t pass_ms = 10;
static uint32_t off_us, off_most[2]; /* the outputs off in a round, by passes of 1 ms and of 10 */

int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len)
{
    if (ticking && reg == 3 && val[0] == 0xFF && chip.reg[3] != 0xFF) off_us = us;
    us += 90u * ((uint32_t)len + 2u);
    if (ticking && reg == 3 && val[0] != 0xFF && us - off_us > off_most[pass_ms > 1]) off_most[pass_ms > 1] = us - off_us;
    if (reg == 177) reset_us = us;
    if (reg == 3) opened = val[0] == 0xFF;
    if (opened) open_us = us;
    if (nlog < 256) {
        wlog[nlog].reg = reg;
        wlog[nlog].len = len;
        memcpy(wlog[nlog].val, val, len > 16 ? 16 : len);
    }
    nlog++;
    return chip_wr(&chip, reg, val, len);
}

int Pmr171Si5351_Read(uint8_t reg, uint8_t *val, size_t len)
{
    if (reg == 0xFF && us - reset_us < 20000u) early++;
    if (ticking && opened) { looked++; hurried += us - open_us < SI5351_WAIT_MS * 1000u; }
    opened = 0;
    us += 90u * ((uint32_t)len + 3u);
    return chip_rd(&chip, reg, val, len);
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
    us = 0;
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

/* ours, with the rows UHSDR's leaves out and the outputs-off writes taken away, are the old driver's writes in the same
 * order, but both PLLs reset; outputs off comes first, and each of the rest is there */
static int start_writes(const wr_t *o, int no, const wr_t *n, int nn)
{
    static const uint8_t rest[6] = { 9, 15, 22, 23, 24, 165 };
    wr_t want[64], left[64];
    int resets = 0, had = 0, nl = 0;
    if (no > 64 || nn > 256 || n[0].reg != 3 || n[0].val[0] != 0xFF) return 0;
    for (int i = 0; i < nn; i++) {
        int k = 0;
        while (k < 6 && rest[k] != n[i].reg) k++;
        if (k < 6) { had |= 1 << k; continue; }
        if (n[i].reg == 3 && n[i].val[0] == 0xFF) continue;
        if (nl == 64) return 0;
        left[nl++] = n[i];
    }
    memcpy(want, o, sizeof want);
    for (int i = 0; i < no; i++)
        if (want[i].reg == 177 && want[i].len == 1 && want[i].val[0] == 0x80) { want[i].val[0] = 0xA0; resets++; }
    return had == 0x3F && resets == 1 && same_writes(want, no, left, nl);
}

/* main-loop passes of pass_ms from *ms on, until ms_end; the most bus bytes one pass used */
static int passes(uint32_t *ms, uint32_t ms_end, bool may)
{
    int most = 0;
    for (; *ms < ms_end; *ms += pass_ms) {
        const int b = chip.bytes;
        if (us < *ms * 1000u) us = *ms * 1000u;
        ticking = true;
        Pmr171Osc_Tick(us / 1000u, may);
        ticking = false;
        if (chip.bytes - b > most) most = chip.bytes - b;
    }
    return most;
}

/* ui_driver.c's own call, cut out by the Makefile: what it gives as "may" */
enum { TRX_MODE_RX = 0, TRX_MODE_TX };
static int call_may(int mode, bool ptt, bool fm)
{
    const struct { int txrx_mode; bool ptt_req; } ts = { mode, ptt };
    const bool pmr171_fm_open = fm;
    int may = -1;
    (void)ts;
    (void)pmr171_fm_open;
#define HAL_GetTick() 0u
#define Pmr171Osc_Tick(t, m) (may = (int)(may == -1 && (m)))
#include "oscg/tick_call.c"
#undef Pmr171Osc_Tick
    return may;
}

/* the start-up screen's own lines for the clock chip, cut out the same way: 0 for red */
static const char *su_text;
static int su_dim;
enum { SU_SYNTH, SU_RED, SU_DIM };
static void Pmr171_StartupSet(int row, const char *text, int colour) { (void)row; su_text = text; su_dim = colour == SU_DIM; }
static int screen(const char *text, int dim)
{
    su_text = "";
#include "oscg/startup_rows.c"
    return strcmp(su_text, text) == 0 && su_dim == dim;
}

/* every bit stuck at 1 where a 0 belongs, the FM chip hiding each bit in 1 read of 100: once refused, no round lets it key */
static void let_go(void)
{
    static wr_t w[256];
    const OscillatorInterface_t *o;
    int n = 0, proven = 0, keyed = 0;
    for (int rep = 0; rep < 5; rep++)
        for (int r = 3; r < 168; r++)
            for (int bit = 0; bit < 8; bit++) {
                chip_power_on(&chip, 0);
                (void)start(1, w, &o);
                if ((!chip.written[r] && r != 149) || r == 177 || !(si5351_readback_mask((uint8_t)r) & ~chip.reg[r] & (1 << bit))) continue;
                chip.reg[r] |= (uint8_t)(1u << bit);
                chip.stuck[r] = 1;
                chip.hide = 10;
                chip.seed = (uint32_t)++n * 7919u;
                (void)start(1, w, &o);
                if (Pmr171Osc_TxOk()) continue;
                proven++;
                uint32_t ms = 200;
                (void)passes(&ms, 30000, true);
                keyed += Pmr171Osc_TxOk();
            }
    check(n == 219 * 5 && proven >= n - 2 && keyed == 0, "refused, then let key in a round", keyed);
    printf("osc-own: stuck at 1, 1 %% of reads hidden: %d of %d refused at switch-on, %d of them let key in 10 rounds\n", proven, n, keyed);
}

static void rounds(void)
{
    for (int i = 0; i < 8; i++)
        check(call_may(i & 1 ? TRX_MODE_TX : TRX_MODE_RX, i & 2, i & 4) == (i == 0), "the main loop's call: only in receive, no PTT, FM radio closed", i);
    static wr_t w[256];
    const OscillatorInterface_t *o;
    uint32_t ms = 100;
    waits = 0;
    /* right at the start: the status read once, then the main loop leaves the bus alone */
    chip_power_on(&chip, 0);
    (void)start(1, w, &o);
    check(Pmr171Osc_Confirmed() && Pmr171Osc_TxOk() && o == &osc_pmr171 && waits == SI5351_WAIT_MS, "confirmed at the start", waits);
    check(screen("ok", 1), "the start-up screen: ok", su_dim);
    int rd = chip.n_rd;
    us = reset_us = 0;
    for (ms = 0; ms < 21; ms++) { us = ms * 1000u; Pmr171Osc_Tick(ms, true); }
    check(chip.n_rd == rd, "no status read in the first 20 ms", chip.n_rd - rd);
    (void)passes(&ms, 60000, true);
    check(chip.n_rd == rd + 1 && nlog == chip.n_wr && Pmr171Osc_Confirmed(), "then one status read and no write", chip.n_rd - rd);
    check(pmr171_clkstart[0] == PMR171_CLKSTART_MAGIC && pmr171_clkstart[1] == SI5351_ROWS && pmr171_clkstart[4] == 7u && pmr171_clkstart[5] == 0 && pmr171_clkstart[6] == 0, "the record", pmr171_clkstart[4]);

    /* a register that keeps a wrong value: not confirmed, tried again in receive only, 10 rounds, then left alone */
    chip_power_on(&chip, 0);
    chip.reg[15] = 0x0C;
    chip.stuck[15] = 1;
    (void)start(1, w, &o);
    check(!Pmr171Osc_Confirmed() && !Pmr171Osc_TxOk() && o == &osc_pmr171 && chip.reg[3] == SI5351_RX_REG3, "stuck: not confirmed, receive on", 0);
    check((pmr171_clkstart[1] >> 16) == (15u << 8 | SI5351_WRONG) && (pmr171_clkstart[2] & 0xFFFFu) == 0x0C00u, "stuck: the record names it", pmr171_clkstart[2]);
    check(screen("check failed", 0), "the start-up screen: check failed, red", su_dim);
    const uint32_t first1 = pmr171_clkstart[1], first2 = pmr171_clkstart[2];
    ms = 100;
    int wr = chip.n_wr;
    rd = chip.n_rd;
    (void)passes(&ms, 30000, false);
    check(chip.n_wr == wr && chip.n_rd == rd, "keyed, asked to key or FM radio open: the bus left alone", chip.n_wr - wr);
    const int most = passes(&ms, 90000, true);
    check((pmr171_clkstart[4] >> 8 & 0xFF) == 10u && !Pmr171Osc_TxOk(), "10 rounds", pmr171_clkstart[4] >> 8);
    check(chip.reg[3] == SI5351_RX_REG3, "the outputs on after them", chip.reg[3]);
    check(most * 90 <= 8000, "a pass: under 8 ms of bus time", most * 90);
    wr = chip.n_wr;
    (void)passes(&ms, 200000, true);
    check(chip.n_wr == wr, "then given up", chip.n_wr - wr);

    /* it takes the value in a later round: confirmed then; a round once begun ends, whatever the radio does */
    chip_power_on(&chip, 0);
    chip.reg[15] = 0x0C;
    chip.stuck[15] = 1;
    (void)start(1, w, &o);
    ms = 100;
    (void)passes(&ms, 5000, true);
    chip.stuck[15] = 0;
    chip.reg[16] = 0;            /* a second register wrong by then: the first start's record stays */
    chip.stuck[16] = 1;
    (void)passes(&ms, 8000, true);
    check(pmr171_clkstart[1] >> 24 == 16u && pmr171_clkstart[5] == first1 && pmr171_clkstart[6] == first2, "the first failure kept beside the latest", pmr171_clkstart[1] >> 24);
    chip.stuck[16] = 0;
    wr = chip.n_wr;
    while (chip.n_wr == wr && ms < 12000) (void)passes(&ms, ms + 10, true);
    check(chip.reg[3] == 0xFF && !Pmr171Osc_TxOk(), "a round under way, not confirmed yet", chip.reg[3]);
    (void)passes(&ms, ms + 2000, false);
    check(Pmr171Osc_Confirmed() && !Pmr171Osc_TxOk() && chip.reg[3] == SI5351_RX_REG3 && chip.reg[15] == 0, "ended: confirmed once, still refused", chip.reg[15]);
    (void)passes(&ms, ms + 3000, true);
    check(Pmr171Osc_Confirmed() && Pmr171Osc_TxOk(), "confirmed twice: allowed", pmr171_clkstart[4] >> 8);

    /* a good chip the FM chip hides: TX goes on, no round, and the record says which bits */
    chip_power_on(&chip, 0);
    chip.hold = 0x24;
    (void)start(1, w, &o);
    check(Pmr171Osc_TxOk() && !Pmr171Osc_Confirmed(), "hidden: TX allowed, not confirmed", 0);
    check(screen("not checked", 1), "the start-up screen: not checked, not red", su_dim);
    wr = chip.n_wr;
    ms = 100;
    (void)passes(&ms, 30000, true);
    check(chip.n_wr == wr && pmr171_clkstart[4] == (0x240000u | 7u) && (pmr171_clkstart[1] >> 16 & 0xFF) == SI5351_UNSEEN, "hidden: no round, the bits named", pmr171_clkstart[4]);

    /* proven wrong once, then hidden: still refused until a start reads every register right */
    chip_power_on(&chip, 0);
    chip.reg[15] = 0x0C;
    chip.stuck[15] = 1;
    (void)start(1, w, &o);
    chip.stuck[15] = 0;
    chip.hold = 0x08;
    ms = 100;
    pass_ms = 1;
    (void)passes(&ms, 5000, true);
    check((pmr171_clkstart[1] >> 16 & 0xFF) == SI5351_UNSEEN && !Pmr171Osc_TxOk(), "wrong, then hidden: refused", pmr171_clkstart[1] >> 16 & 0xFF);
    pass_ms = 10;
    chip.hold = 0x10;
    (void)passes(&ms, 9000, true);
    check(!Pmr171Osc_TxOk(), "another bit hidden: still refused", 0);
    chip.hold = 0;
    (void)passes(&ms, 15000, true);
    check(Pmr171Osc_TxOk() && Pmr171Osc_Confirmed(), "all seen right: allowed", 0);
    chip.hold = 0x08;                /* a new start forgets it */
    (void)start(1, w, &o);
    check(Pmr171Osc_TxOk() && !Pmr171Osc_Confirmed(), "the next switch-on starts afresh", 0);

    /* a chip that answers late is waited for; a bus that never answers: absent, never confirmed, still bounded */
    chip_power_on(&chip, 0);
    ready_late = 2;
    waits = 0;
    (void)start(1, w, &o);
    check(o == &osc_pmr171 && Pmr171Osc_Confirmed() && waits == 2 + (int)SI5351_WAIT_MS, "late: found", waits);
    /* silent for all three probes, then good: absent at the start, found and allowed by the first round */
    chip_power_on(&chip, 0);
    ready_late = 3;
    (void)start(1, w, &o);
    check(o == NULL && !Pmr171Osc_IsPresent() && !Pmr171Osc_TxOk(), "three probes silent: absent", ready_late);
    ms = 100;
    (void)passes(&ms, 5000, true);
    check(osc == &osc_pmr171 && Pmr171Osc_IsPresent() && Pmr171Osc_Confirmed() && Pmr171Osc_TxOk() && (pmr171_clkstart[4] & 0xFF03u) == 0x0103u,
          "then good: found in the first round, TX back", pmr171_clkstart[4]);
    chip.nack = -1;
    ready_rc = -1;
    (void)start(1, w, &o);
    ms = 100;
    (void)passes(&ms, 90000, true);
    check(o == NULL && !Pmr171Osc_Confirmed() && !Pmr171Osc_TxOk() && (pmr171_clkstart[4] & 3u) == 0, "dead: absent, not confirmed", pmr171_clkstart[4]);
    osc = &osc_pmr171;               /* its isPresent is false now, as osc_dummy's */
    check(screen("not found", 0), "the start-up screen: not found, red", su_dim);
    ready_rc = 0;
    waits = 0;
    (void)start(1, w, &o);          /* the FM chip's probe answers, then nothing */
    check(!Pmr171Osc_TxOk() && waits <= (int)(2 * SI5351_TRIES * SI5351_WAIT_MS), "hangs: refused, bounded", waits);
    check(early == 0, "no status read under 20 ms after a PLL reset", early);
    let_go();
    check(hurried == 0 && looked > 100, "a round waits 5 ms or more after its own steps", hurried);
    check(off_most[0] > 0 && off_most[0] < 200000u && off_most[1] < 400000u, "the outputs off in a round", off_most[0]);
    printf("osc-own: a round has the outputs off up to %.0f ms by passes of 1 ms, %.0f by passes of 10\n", off_most[0] / 1000.0, off_most[1] / 1000.0);
    chip_power_on(&chip, 0);
}

int main(void)
{
    static wr_t wo[256], wn[256];
    const OscillatorInterface_t *oo, *on;
    int no, nn;
    chip_power_on(&chip, 0);

    /* the Si5351 not answering: nothing written, osc left NULL, not present */
    ready_rc = -1;
    no = start(0, wo, &oo);
    nn = start(1, wn, &on);
    check(no == 0 && nn == 0, "absent: no write", nn);
    check(oo == NULL && on == NULL, "absent: osc NULL", 0);
    check(Si5351a_IsPresent() == false && Pmr171Osc_IsPresent() == false, "absent: not present", 0);

    /* answering: the receive-state writes in the same order, after ours, and nothing of the TX clock but off */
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

    rounds();

    printf("osc-own: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
