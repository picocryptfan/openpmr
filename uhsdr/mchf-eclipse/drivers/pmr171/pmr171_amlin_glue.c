/* SPDX-License-Identifier: GPL-3.0-or-later
 * pmr171_amlin_glue: AM's envelope through the PA's measured curve (firmware/amlin; docs/reports/am-bench.md). */
#include "uhsdr_board.h"
#include "ui_configuration.h"
#include "radio_management.h"
#include "amlin.h"
#include "rfp_board.h"
#include "pmr171_expander_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_meters_glue.h"
#include "pmr171_rfpath_glue.h"      /* pmr171_board */
#include "pmr171_txcarrier_glue.h"
#include "pmr171_amlin_glue.h"

/* two maps: the main loop makes the idle one, then one byte store makes it live. All 0 before the first: no output */
static amlin_map_t am_map[2];
static volatile uint8_t am_live;
static amlin_t am;

void Pmr171AmLin_Start(void)
{
    amlin_start(&am);
}

void Pmr171AmLin_Block(float *a, unsigned n)
{
    amlin_run(&am, &am_map[am_live], a, a, n);
}

void Pmr171AmLin_Power(void)
{
    static struct { wattstab_key_t key; float volts, pos; uint8_t made, curve; } last;

    if (ts.dmod_mode != DEMOD_AM)
    {
        return;
    }
    const float idle_v = Pmr171Meters_RxVolts();    /* as read in receive: the same the watts set are worked out with */
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    const int known = rfp_board_known(&pmr171_board) && pmr171_txcal.ok;
    float f25 = 0;          /* the drive goes straight with the step, so the factor is a position (wattstab.h) */
    const float pos = Pmr171EepromCal_HfFactor(hz, 25u, &f25) > 0 && f25 > 0 ? 25.0f * ts.tx_power_factor / f25 : 0;
    const wattstab_key_t key = { pmr171_board.model, pmr171_board.a, known ? pmr171_txcal.range : 0xFFu,
                                 pwrtab_watts_slot(Pmr171EepromCal_TxBandIndex(hz, NULL), hz) };
    const uint8_t curve = Pmr171TxCarrier_CurveOn() != 0;   /* vu-2m-next: 2 m's own curve is undone after this */
    if (last.made && last.curve == curve && last.volts == idle_v && last.pos == pos && last.key.model == key.model
            && last.key.variant == key.variant && last.key.range == key.range && last.key.band == key.band)
    {
        return;
    }
    const uint8_t k = am_live ^ 1u;
    if (curve)
    {
        amlin_map_volts(&am_map[k]);
    }
    else
    {
        (void)amlin_map_build(&am_map[k], key, idle_v, pos);
    }
    __DMB();
    am_live = k;
    last.key = key;
    last.volts = idle_v;
    last.pos = pos;
    last.made = 1u;
    last.curve = curve;
}
