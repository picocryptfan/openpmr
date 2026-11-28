/* SPDX-License-Identifier: GPL-3.0-or-later
 * UHSDR's Si5351 driver (the fork's osc_si5351a.c, built as for the PMR-171) on the
 * host: for a few HF frequencies, the registers it writes must give CLK2 at 4x the
 * frequency within 1 Hz, from the 26 MHz crystal, with CLK0 and CLK1 off. The stock
 * drives CLK2 at 4x the value it is given (docs/hardware-reference.md, Si5351). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include SI5351_SRC

struct test_ts ts;
const OscillatorInterface_t *osc;
static uint8_t regs[256];
static int fails;

int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len)
{
    if (reg + len > sizeof regs) return -1;
    memcpy(regs + reg, val, len);
    return 0;
}

int Pmr171Si5351_Ready(void) { return 0; }

/* AN619: a + b/c = (P1 + 512 + P2 / P3) / 128 for a PLL or a multisynth at base. */
static double ratio(int base)
{
    const uint8_t *r = regs + base;
    uint32_t p3 = (uint32_t)r[0] << 8 | r[1] | (uint32_t)(r[5] >> 4) << 16;
    uint32_t p1 = (uint32_t)(r[2] & 3) << 16 | (uint32_t)r[3] << 8 | r[4];
    uint32_t p2 = (uint32_t)(r[5] & 15) << 16 | (uint32_t)r[6] << 8 | r[7];
    return (p1 + 512.0 + (p3 ? (double)p2 / p3 : 0.0)) / 128.0;
}

static void check(int ok, const char *what, uint32_t f)
{
    if (!ok) { fails++; printf("FAIL %s at %lu Hz\n", what, (unsigned long)f); }
}

int main(void)
{
    static const uint32_t hf[] = { 1840000, 3573000, 7074000, 10136000, 14074000,
                                   18100000, 21074000, 24915000, 28074000, 29600000 };
    Si5351a_Init();
    check(osc == &osc_si5351a, "probe", 0);
    osc->setPPM(0);
    for (size_t i = 0; i < sizeof hf / sizeof hf[0]; i++) {
        uint32_t f = hf[i];
        check(osc->prepareNextFrequency(f, 0) == OSC_OK, "prepare", f);
        check(osc->changeToNextFrequency() == OSC_OK, "apply", f);
        double vco = SI5351_XTAL_FREQ * ratio(SI5351_SYNTH_PLL_A);
        double div = ratio(SI5351_SYNTH_MS_2) * (1u << ((regs[SI5351_SYNTH_MS_2 + 2] >> 4) & 7));
        double out = vco / div, want = 4.0 * f;
        check(fabs(out - want) <= 1.0, "CLK2 within 1 Hz of 4x", f);
        if (fabs(out - want) > 1.0) printf("  got %.3f Hz, want %.0f Hz\n", out, want);
        check(vco >= SI5351_MIN_PLL && vco <= SI5351_MAX_PLL, "VCO range", f);
        check(regs[SI5351_CLK2_CONTROL] == SI5351_OUTPUT_ON, "CLK2 on from PLL A", f);
        check(regs[SI5351_CLK0_CONTROL] == SI5351_OUTPUT_OFF
              && regs[SI5351_CLK1_CONTROL] == SI5351_OUTPUT_OFF, "CLK0, CLK1 off", f);
    }
    printf("si5351: %s (%d failures)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
