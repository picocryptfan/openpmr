/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171's Si5351 behind UHSDR's oscillator interface, ours in place of UHSDR's
 * osc_si5351a.c (docs/reports/kept-parts.md, row H5), with the same register writes, after
 * the registers that driver never wrote, each read back (clk-start: firmware/si5351/si5351_regs.h).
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
#include "si5351_regs.h"

#define PMR171_SI5351_XTAL_HZ 26000000u /* the stock's arithmetic assumes 26 MHz */

static bool pmr171_osc_present;

/* clk-start: the start and its later rounds. A round leaves the outputs off from its first step to its last, 35 to
 * 150 ms by test_clkbus and the passes between, so receive pauses; a round once begun goes to its end. */
#define OSC_ROUNDS   10u      /* rounds after the start's own, then no more until a restart */
#define OSC_ROUND_MS 2000u
#define OSC_STEPS    8u       /* bus steps a pass, each under 1 ms */
#define OSC_LOCK_MS  21u      /* the PLLs reset to the status read: 20 ms or more on a 1 ms clock */
static si5351_start_t osc_start;
static bool osc_sure, osc_tx, osc_busy;
static enum { ST_NEW, ST_LOCKING, ST_READ } osc_status;
static uint8_t osc_rounds, osc_proof;   /* osc_proof: bits proven wrong in any start so far */
static uint32_t osc_next_ms;
volatile uint32_t pmr171_clkstart[7] __attribute__((used));

static int osc_rd(void *ctx, uint8_t reg, uint8_t *val, size_t len) { (void)ctx; return Pmr171Si5351_Read(reg, val, len); }
static int osc_wr(void *ctx, uint8_t reg, const uint8_t *val, size_t len) { (void)ctx; return Pmr171Si5351_Write(reg, val, len); }
static const si5351_io_t osc_io = { osc_rd, osc_wr, NULL };

static void osc_over(void)
{
    const si5351_start_rec_t *r = &osc_start.r;
    const uint8_t result = pmr171_osc_present ? r->result : SI5351_SILENT;
    osc_proof |= r->wrong;
    osc_sure = result == SI5351_OK;
    /* bits proven wrong before have to show now: only then does a start with others hidden say they are right */
    osc_tx = osc_sure || (result == SI5351_UNSEEN && (osc_proof & ~r->open) == 0);
    pmr171_clkstart[1] = SI5351_ROWS | (uint32_t)r->retries << 8 | (uint32_t)result << 16 | (uint32_t)r->reg << 24;
    pmr171_clkstart[2] = r->want | (uint32_t)r->got << 8 | (uint32_t)r->seen << 16 | (uint32_t)r->noack << 24;
    pmr171_clkstart[3] = r->look[0] | (uint32_t)r->look[1] << 8 | (uint32_t)r->look[2] << 16;
    pmr171_clkstart[4] = (pmr171_osc_present ? 1u : 0u) | (osc_tx ? 2u : 0u) | (uint32_t)osc_rounds << 8 | (uint32_t)r->hidden << 16;
    if (osc_rounds == 0)
    {
        pmr171_clkstart[5] = osc_tx ? 0u : pmr171_clkstart[1];
        pmr171_clkstart[6] = osc_tx ? 0u : pmr171_clkstart[2];
    }
    pmr171_clkstart[0] = PMR171_CLKSTART_MAGIC;
}

bool Pmr171Osc_Confirmed(void)
{
    return osc_sure;
}

bool Pmr171Osc_TxOk(void)
{
    return osc_tx;
}

void Pmr171Osc_Tick(uint32_t ms, bool may)
{
    if (!osc_busy && !may) { return; }
    if (!osc_busy && osc_status != ST_READ)   /* once after each start, when the PLLs have had time to lock */
    {
        if (osc_status == ST_NEW)
        {
            osc_status = ST_LOCKING;
            osc_next_ms = ms + OSC_LOCK_MS;
        }
        if ((int32_t)(ms - osc_next_ms) < 0) { return; }
        uint8_t st = 0;
        const int rc = si5351_status(&osc_io, &st);
        pmr171_clkstart[3] = (pmr171_clkstart[3] & 0x00FFFFFFu) | (uint32_t)st << 24;
        pmr171_clkstart[4] |= rc == 0 ? 4u : 0u;
        osc_status = ST_READ;
        osc_next_ms = ms + OSC_ROUND_MS;
        return;
    }
    if ((int32_t)(ms - osc_next_ms) < 0) { return; }   /* between rounds, or the round's own wait */
    if (!osc_busy)
    {
        if (osc_tx || osc_rounds >= OSC_ROUNDS) { return; }
        si5351_start_again(&osc_start);
        osc_rounds++;
        osc_busy = true;
    }
    int st = SI5351_MORE;
    for (uint32_t i = 0; i < OSC_STEPS && st == SI5351_MORE; i++) { st = si5351_start_step(&osc_io, &osc_start); }
    if (st == SI5351_DONE)
    {
        osc_busy = false;
        osc_over();
        osc_status = ST_NEW;
    }
    else if (st == SI5351_WAIT) { osc_next_ms = ms + SI5351_WAIT_MS + 1u; }
}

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

void Pmr171Osc_Init(void)
{
    osc_busy = false;
    osc_status = ST_NEW;
    osc_rounds = osc_proof = 0;
    const int rc = si5351_start_init(PMR171_SI5351_XTAL_HZ, &osc_start);
    pmr171_osc_present = false;
    for (uint32_t i = 0; i < SI5351_TRIES && !pmr171_osc_present; i++)
    {
        if (i != 0) { Pmr171Expander_WaitMs(1); }
        pmr171_osc_present = Pmr171Si5351_Ready() == 0;
    }
    if (pmr171_osc_present && rc == 0)
    {
        for (int st; (st = si5351_start_step(&osc_io, &osc_start)) != SI5351_DONE; )
        {
            if (st == SI5351_WAIT) { Pmr171Expander_WaitMs(SI5351_WAIT_MS); }
        }
    }
    osc_over();
    osc = pmr171_osc_present ? &osc_pmr171 : NULL;
}
