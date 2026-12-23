/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-cure, a test image's part (pmr171_rxcure_glue.h). */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "cat_driver.h"
#include "rxcure.h"
#include "pmr171_rxcure_glue.h"
#include "pmr171_expander_glue.h" /* Pmr171Si5351_Write alone: the clock chip's address, nothing else on the bus */
#include "pmr171_pll_glue.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_dec_glue.h"
#include "pmr171_fm_glue.h"
#include "pmr171_hop_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_vox_glue.h"

rxcure_t pmr171_rxcure __attribute__((used));   /* read, and its req word written, over SWD by symbol */

static int cure_clk(void *ctx, uint8_t reg, const uint8_t *val, size_t len)
{
    (void)ctx;
    return Pmr171Si5351_Write(reg, val, len);
}

static int cure_word(void *ctx, uint32_t w)
{
    (void)ctx;
    return Pmr171Pll_CureWord(w);
}

static uint32_t cure_retune(void *ctx)
{
    (void)ctx;
    const uint32_t hz = Pmr171Pll_LastHz(), n = Pmr171Pll_Tunes();
    Pmr171Pll_Tune(hz);
    return Pmr171Pll_Tunes() != n ? hz : 0u;
}

static uint32_t cure_now(void *ctx)
{
    (void)ctx;
    return HAL_GetTick();
}

static const rxcure_io_t cure_io = { cure_clk, cure_word, cure_retune, cure_now, NULL, 26000000u };   /* the crystal: pmr171_osc_glue.c */

/* a send on the air, waiting for its slot, or armed */
static uint8_t cure_send(void)
{
#ifndef PMR171_RX_ONLY
    return Pmr171Ft8_Sending() || Pmr171Js8_Sending() || Pmr171Aprs_Sending() || Pmr171Olivia_Sending()
        || Pmr171CwText_Sending() || Pmr171Keyer_Sending() || Pmr171Acall_Sending() || Pmr171Sstv_Sending()
        || Pmr171Sstv_TxAudio() != 0 || pmr171_aprs_int != 0;
#else
    return 0;
#endif
}

void Pmr171RxCure_Loop(void)
{
    if (pmr171_rxcure.magic != RXCURE_MAGIC) { rxcure_init(&pmr171_rxcure); }
    if (pmr171_rxcure.req == 0) { return; }
    txp_settings_t s;
    Pmr171TxPolicy_GetSettings(&s);
    const rxcure_radio_t now = {
        .keyed = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || CatDriver_CatPttActive() || Pmr171Oproto_PttActive(),
        .tx_lock = s.tx_lock,
        .tune = ts.tune || Pmr171Tuner_Busy() || Pmr171SwrSweep_Running() || Pmr171Hop_Running(),
        .send = cure_send(),
        .vox = pmr171_vox_en != 0,
        .fm = pmr171_fm_open != 0,
        .tuned = Pmr171Pll_Tunes() != 0,
    };
    rxcure_loop(&cure_io, &pmr171_rxcure, &now);
}
