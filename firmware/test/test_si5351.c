/* SPDX-License-Identifier: GPL-3.0-or-later
 * The Si5351 on the PMR-171 (docs/hardware-reference.md, Si5351): UHSDR's driver from
 * the fork, built for this board on the host, over firmware/si5351.
 *   - start-up gives the stock's receive state: CLK0 26 MHz and CLK1 22 MHz exactly,
 *     from PLL B, CLK2 disabled and powered down, register 3 0xFC;
 *   - a frequency change through the oscillator interface writes nothing;
 *   - the transmit plan puts CLK2 at 4 x (TX IF + offset), or the stock's third of
 *     that above 270 MHz, within 1 Hz, and leaves PLL B, CLK0 and CLK1 alone. */
#include <stdio.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include SI5351_SRC
#include "si5351_regs.h"

struct test_ts ts;
const OscillatorInterface_t *osc;
static uint8_t regs[256];
static int writes, fails;

int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len)
{
    if (reg + len > sizeof regs) return -1;
    memcpy(regs + reg, val, len);
    writes++;
    return 0;
}

int Pmr171Si5351_Ready(void) { return 0; }

/* AN619: a + b/c = (P1 + 512 + P2 / P3) / 128, as the fraction n/d. */
static void ratio(const uint8_t *r, uint64_t *n, uint64_t *d)
{
    uint64_t p3 = (uint64_t)r[0] << 8 | r[1] | (uint64_t)(r[5] >> 4) << 16;
    uint64_t p1 = (uint64_t)(r[2] & 3) << 16 | (uint64_t)r[3] << 8 | r[4];
    uint64_t p2 = (uint64_t)(r[5] & 15) << 16 | (uint64_t)r[6] << 8 | r[7];
    *n = (p1 + 512) * p3 + p2;
    *d = 128 * p3;
}

/* Output of a multisynth at ms fed by the PLL at pll: xtal x Pn/Pd x Md/Mn / R; *vco
 * gets the PLL's frequency, truncated to 1 Hz. */
static double out_hz(const uint8_t *g, int pll, int ms, uint64_t *vco)
{
    uint64_t pn, pd, mn, md;
    ratio(g + pll, &pn, &pd);
    ratio(g + ms, &mn, &md);
    uint64_t rdiv = 1u << ((g[ms + 2] >> 4) & 7);
    *vco = 0;
    if (pd == 0 || mn == 0) return 0.0; /* registers never written */
    *vco = 26000000ull * pn / pd;
    return 26000000.0 * pn / pd * md / mn / rdiv;
}

static void check(int ok, const char *what, uint32_t f)
{
    if (!ok) { fails++; printf("FAIL %s at %lu Hz\n", what, (unsigned long)f); }
}

/* exact: an integer PLL, and VCO x Md == want x Mn x R with no remainder */
static int exact(const uint8_t *g, int pll, int ms, uint64_t want)
{
    uint64_t pn, pd, mn, md, x, y, t;
    ratio(g + pll, &pn, &pd);
    ratio(g + ms, &mn, &md);
    uint64_t rdiv = 1u << ((g[ms + 2] >> 4) & 7);
    if (pd == 0 || mn == 0 || pn % pd) return 0;
    x = 26000000ull * (pn / pd) * md; y = mn * rdiv;
    t = x / y;
    return x % y == 0 && t == want;
}

/* rx-lines: register 2 is in no plan. Its bits 2-0 are reserved, and it read 0x02 on a radio, not 0. */
static void no_reg2(const si5351_plan_t *p, const char *what, uint32_t f)
{
    check(p->n > 0 && p->n <= SI5351_PLAN_MAX, what, f);
    for (uint8_t k = 0; k < p->n; k++)
        check(p->w[k].len > 0 && (p->w[k].reg > 2 || p->w[k].reg + p->w[k].len <= 2), what, f);
}

static void t_no_reg2(void)
{
    static const uint32_t xtal[] = { 25000000, 25999000, 26000000, 26001000, 27000000 };
    si5351_plan_t p;
    uint32_t out;
    for (size_t i = 0; i < sizeof xtal / sizeof xtal[0]; i++) {
        check(si5351_rx_plan(xtal[i], &p) == 0, "rx plan", xtal[i]);
        no_reg2(&p, "rx plan leaves register 2 alone", xtal[i]);
        si5351_start_t s;   /* clk-start: the start's rows; test_clkregs sends them */
        check(si5351_start_init(xtal[i], &s) == 0, "start rows", xtal[i]);
        for (unsigned r = 0; r < SI5351_ROWS; r++)
            for (unsigned k = 0; k < s.w[r].len; k++) check(s.w[r].reg + k != 2 && s.w[r].reg + k != 183, "the start leaves registers 2 and 183 alone", r);
        unsigned made = 0;
        for (uint32_t f = 100000; f < 250000000; f += 700000)
            if (si5351_tx_plan(xtal[i], f, 0, &p, &out) == 0) { made++; no_reg2(&p, "tx plan leaves register 2 alone", f); }
        check(made > 100, "tx plans made", made);
    }
}

int main(void)
{
    uint64_t n;
    Si5351a_Init();
    check(osc == &osc_si5351a, "probe", 0);
    check(regs[3] == 0xFC, "register 3 0xFC (CLK0, CLK1 on, CLK2 off)", 0);
    check(exact(regs, SI5351_SYNTH_PLL_B, SI5351_SYNTH_MS_0, 26000000), "CLK0 26 MHz exactly", 26000000);
    check(exact(regs, SI5351_SYNTH_PLL_B, SI5351_SYNTH_MS_1, 22000000), "CLK1 22 MHz exactly", 22000000);
    check((regs[SI5351_CLK0_CONTROL] & 0xA0) == 0x20 && (regs[SI5351_CLK1_CONTROL] & 0xA0) == 0x20,
          "CLK0, CLK1 powered, from PLL B", 0);
    check((regs[SI5351_CLK0_CONTROL] & 3) == 2 && (regs[SI5351_CLK1_CONTROL] & 3) == 3,
          "drive 2 on CLK0, 3 on CLK1", 0);
    check(regs[SI5351_CLK2_CONTROL] & 0x80, "CLK2 powered down", 0);
    check(regs[3] & 4, "CLK2 disabled", 0);
    out_hz(regs, SI5351_SYNTH_PLL_B, SI5351_SYNTH_MS_0, &n);
    check(n >= SI5351_MIN_PLL && n <= SI5351_MAX_PLL, "PLL B in range", (uint32_t)n);

    /* a frequency change on this board writes nothing to the Si5351 */
    static const uint32_t dial[] = { 1840000, 7074000, 14074000, 29600000, 50313000 };
    uint8_t before[256];
    memcpy(before, regs, sizeof regs);
    writes = 0;
    osc->setPPM(0);
    for (size_t i = 0; i < sizeof dial / sizeof dial[0]; i++) {
        check(osc->prepareNextFrequency(dial[i], 0) == OSC_OK, "prepare", dial[i]);
        check(osc->changeToNextFrequency() == OSC_OK, "apply", dial[i]);
    }
    check(writes == 0 && memcmp(before, regs, sizeof regs) == 0, "no write on a frequency change", 0);

    /* transmit plan: CLK2 at 4 x (TX IF + offset), the stock's /3 above 270 MHz */
    static const struct { uint32_t txif; int32_t off; } tx[] = {
        { 45000000, 0 }, { 45000000, 6000 }, { 45000000, -12000 }, { 60000000, 0 },
        { 70000000, 6000 }, { 100000000, -6000 }, { 145000000, 0 }, { 200000000, 0 } };
    for (size_t i = 0; i < sizeof tx / sizeof tx[0]; i++) {
        si5351_plan_t p;
        uint32_t asked = 0;
        uint8_t g[256];
        memcpy(g, before, sizeof g);
        uint64_t want4 = 4 * (uint64_t)((int64_t)tx[i].txif + tx[i].off);
        uint64_t want = want4 > 810000000 ? want4 / 5 : want4 > 270000000 ? want4 / 3 : want4;
        check(si5351_tx_plan(26000000, tx[i].txif, tx[i].off, &p, &asked) == 0, "tx plan", tx[i].txif);
        for (uint8_t k = 0; k < p.n; k++) {
            memcpy(g + p.w[k].reg, p.w[k].val, p.w[k].len);
            check(p.w[k].reg + p.w[k].len <= SI5351_SYNTH_PLL_B || p.w[k].reg >= SI5351_SYNTH_MS_2,
                  "tx plan leaves PLL B, MS0, MS1 alone", tx[i].txif);
            check(p.w[k].reg != SI5351_CLK0_CONTROL || p.w[k].len == 1, "tx plan leaves CLK0 alone", tx[i].txif);
        }
        uint32_t f = (uint32_t)want;
        double got = out_hz(g, SI5351_SYNTH_PLL_A, SI5351_SYNTH_MS_2, &n);
        check(asked == want, "asked output", f);
        check(got >= want - 1.0 && got <= want + 1.0, "CLK2 within 1 Hz", f);
        if (got < want - 1.0 || got > want + 1.0) printf("  got %.3f Hz, want %lu Hz\n", got, (unsigned long)want);
        check(g[3] == 0xFA, "register 3 0xFA in transmit", f);
        check((g[SI5351_CLK2_CONTROL] & 0xA0) == 0 && (g[SI5351_CLK2_CONTROL] & 3) == 3,
              "CLK2 powered, PLL A, drive 3", f);
        check(memcmp(g + SI5351_SYNTH_PLL_B, before + SI5351_SYNTH_PLL_B, 16) == 0
              && g[SI5351_CLK0_CONTROL] == before[SI5351_CLK0_CONTROL]
              && g[SI5351_CLK1_CONTROL] == before[SI5351_CLK1_CONTROL], "CLK0, CLK1 kept", f);
    }
    t_no_reg2();
    /* the fraction finder: exact when it fits, else within 1/c^2 */
    uint32_t a, b, c;
    check(si5351_frac(832, 22, &a, &b, &c) == 1 && a == 37 && b == 9 && c == 11, "37 + 9/11", 0);
    check(si5351_frac(1000000007ull, 26000000, &a, &b, &c) == 0 && c <= SI5351_FRAC_MAX, "closest fraction", 0);
    /* the driver reports the board's receive limits (rfp_tune), not its 4x Johnson ones */
    check(osc_si5351a.getMinFrequency() == 100000u, "min frequency is the board's", osc_si5351a.getMinFrequency());
    check(osc_si5351a.getMaxFrequency() == 2000000000u, "max frequency is the board's", osc_si5351a.getMaxFrequency());
    {
        const int before = writes;
        check(osc_si5351a.prepareNextFrequency(2000000000u, 0) == OSC_OK && osc_si5351a.changeToNextFrequency() == OSC_OK
              && writes == before, "the top tunes with nothing written to the Si5351", 2000000000u);
    }
    printf("si5351: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
