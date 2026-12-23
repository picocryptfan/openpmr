/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171's Si5351 behind UHSDR's oscillator interface, ours in place of UHSDR's
 * osc_si5351a.c (docs/reports/kept-parts.md, row H5), with the same register writes, after
 * the ones that driver leaves out (clk-read: firmware/si5351/si5351_regs.h).
 *
 * On this radio the Si5351 is not the LO and is never retuned: at start-up it gets the
 * stock's receive state, CLK0 26 MHz and CLK1 22 MHz from PLL B, CLK2 powered down
 * (docs/hardware-reference.md, Si5351; the plan is firmware/si5351). A frequency change
 * or a PPM change through the interface writes nothing, and the tuning limits are the
 * board's (firmware/rfpath/rfp_tune). test_osc_own checks every entry point against the
 * old driver. */
#include "pmr171_osc_glue.h"
#include "pmr171_expander_glue.h" /* the Si5351 sits on the PH7/PH8 soft bus */
#include "pmr171_tune_glue.h"
#include "pmr171_clkread_glue.h" /* PMR171_CLK_READ */
#include "si5351_regs.h"

#define PMR171_SI5351_XTAL_HZ 26000000u /* the stock's arithmetic assumes 26 MHz */

static bool pmr171_osc_present;
volatile uint32_t pmr171_clkstart[3] __attribute__((used));

static int osc_rd(void *ctx, uint8_t reg, uint8_t *val)
{
    (void)ctx;
    return Pmr171Si5351_Read(reg, val, 1);
}

static int osc_wr(void *ctx, uint8_t reg, const uint8_t *val, size_t len)
{
    (void)ctx;
    return Pmr171Si5351_Write(reg, val, len);
}

static void osc_wait(void *ctx, unsigned ms)
{
    (void)ctx;
    Pmr171Expander_WaitMs(ms);
}

static const si5351_io_t osc_io = { osc_rd, osc_wr, osc_wait, NULL };

bool Pmr171Osc_IsPresent(void)
{
    return pmr171_osc_present;
}

/* The calibration (ts.freq_cal / 10, in ppm) has nothing to correct here: the crystal
 * figure it would scale feeds only a retune, and the Si5351 is never retuned. */
static void Pmr171Osc_SetPPM(float32_t ppm)
{
    (void)ppm;
}

static Oscillator_ResultCodes_t Pmr171Osc_Prepare(uint32_t freq, int temp_factor)
{
    (void)freq;
    (void)temp_factor;
    return OSC_OK;
}

static Oscillator_ResultCodes_t Pmr171Osc_Change(void)
{
    return OSC_OK;
}

static bool Pmr171Osc_IsNextStepLarge(void)
{
    return false;
}

/* The soft bus has no lock: tune from the main loop only. */
static bool Pmr171Osc_ReadyForIrqCall(void)
{
    return false;
}

static uint32_t Pmr171Osc_MinHz(void)
{
    return Pmr171Tune_Limits().lo_hz;
}

static uint32_t Pmr171Osc_MaxHz(void)
{
    return Pmr171Tune_Limits().hi_hz;
}

const OscillatorInterface_t osc_pmr171 =
{
    .init = Pmr171Osc_Init,
    .isPresent = Pmr171Osc_IsPresent,
    .setPPM = Pmr171Osc_SetPPM,
    .prepareNextFrequency = Pmr171Osc_Prepare,
    .changeToNextFrequency = Pmr171Osc_Change,
    .isNextStepLarge = Pmr171Osc_IsNextStepLarge,
    .readyForIrqCall = Pmr171Osc_ReadyForIrqCall,
    .name = "Si5351a",
    .type = OSC_SI5351A,
    .getMinFrequency = Pmr171Osc_MinHz,
    .getMaxFrequency = Pmr171Osc_MaxHz,
};

int Pmr171Osc_WriteAll(si5351_result_t *r)
{
    si5351_plan_t plan;
    return si5351_rx_plan(PMR171_SI5351_XTAL_HZ, &plan) == 0 ? si5351_start(&osc_io, &plan, 1, r) : -1;
}

#if PMR171_CLK_READ
/* the start before clk-read: each write once, unchecked; only what wasn't acknowledged is counted */
static void osc_plain_start(const si5351_plan_t *plan, si5351_result_t *r)
{
    for (uint8_t i = 0; i < plan->n; i++)
    {
        r->writes++;
        if (Pmr171Si5351_Write(plan->w[i].reg, plan->w[i].val, plan->w[i].len) != 0 && r->fails++ == 0)
        {
            r->first_bad = plan->w[i].reg;
        }
    }
}
#endif

void Pmr171Osc_Init(void)
{
    si5351_plan_t plan;
    si5351_result_t r = { 0, 0, 0, 0 };
    uint32_t probes = 0;
    pmr171_osc_present = false;
    while (!pmr171_osc_present && probes < (PMR171_CLK_READ ? 1u : SI5351_TRIES))
    {
        if (probes++) { Pmr171Expander_WaitMs(1); }
        pmr171_osc_present = Pmr171Si5351_Ready() == 0;
    }
    if (pmr171_osc_present && si5351_rx_plan(PMR171_SI5351_XTAL_HZ, &plan) == 0)
    {
#if PMR171_CLK_READ
        osc_plain_start(&plan, &r);
#else
        (void)si5351_start(&osc_io, &plan, 0, &r);
#endif
    }
    pmr171_clkstart[1] = r.writes | (uint32_t)r.retries << 8 | (uint32_t)r.fails << 16 | (uint32_t)r.first_bad << 24;
    pmr171_clkstart[2] = probes | (uint32_t)pmr171_osc_present << 8;
    pmr171_clkstart[0] = PMR171_CLKSTART_MAGIC;
    osc = pmr171_osc_present ? &osc_pmr171 : NULL;
}
