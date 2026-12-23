/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-amp-test, a test image's part (pmr171_rxamp_glue.h). */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "cat_driver.h"
#include "rxamp.h"
#include "pmr171_rxamp_glue.h"
#include "pmr171_expander_glue.h"
#include "pmr171_pll_glue.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_dec_glue.h"
#include "pmr171_hop_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_txrefuse_glue.h"
#include "pmr171_vox_glue.h"

rxamp_t pmr171_rxamp __attribute__((used));

static int amp_word(void *ctx, uint32_t w)
{
    (void)ctx;
    return Pmr171Pll_RxWord(w);
}

static uint32_t amp_retune(void *ctx)
{
    (void)ctx;
    const uint32_t hz = Pmr171Pll_LastHz(), n = Pmr171Pll_Tunes();
    Pmr171Pll_Tune(hz);
    return Pmr171Pll_Tunes() != n ? hz : 0u;
}

static uint32_t amp_tunes(void *ctx)
{
    (void)ctx;
    return Pmr171Pll_Tunes();
}

static uint32_t amp_now(void *ctx)
{
    (void)ctx;
    return HAL_GetTick();
}

static const rxamp_io_t amp_io = { &pmr171_expanders, amp_word, amp_retune, amp_tunes, amp_now, NULL };

/* a send on the air, waiting for its slot, or armed: a picture armed by the link and the APRS beacon's timer too */
static uint8_t amp_send(void)
{
#ifndef PMR171_RX_ONLY
    return Pmr171Ft8_Sending() || Pmr171Js8_Sending() || Pmr171Aprs_Sending() || Pmr171Olivia_Sending()
        || Pmr171CwText_Sending() || Pmr171Keyer_Sending() || Pmr171Acall_Sending() || Pmr171Sstv_Sending()
        || Pmr171Sstv_TxAudio() != 0 || pmr171_aprs_int != 0;
#else
    return 0;
#endif
}

void Pmr171RxAmp_Loop(void)
{
    if (pmr171_rxamp.magic != RXAMP_MAGIC) { rxamp_init(&pmr171_rxamp); }
    if (pmr171_rxamp.state == RXAMP_IDLE && pmr171_rxamp.req == 0 && pmr171_rxamp.arm == 0 && pmr171_rxamp.armed == 0) { return; }
    txp_settings_t s;
    Pmr171TxPolicy_GetSettings(&s);
    const rxamp_radio_t now = {
        .keyed = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req || CatDriver_CatPttActive() || Pmr171Oproto_PttActive(),
        .tx_lock = s.tx_lock,
        .tune = ts.tune || Pmr171Tuner_Busy() || Pmr171SwrSweep_Running() || Pmr171Hop_Running(),
        .send = amp_send(),
        .vox = pmr171_vox_en != 0,
        .asked = pmr171_txr_count,   /* with the TX lock on every key-up asked for is refused, and counted here */
        .dial = df.tune_new,
    };
    rxamp_loop(&amp_io, &pmr171_rxamp, &now);
}

void Pmr171RxAmp_KeyUp(void)
{
    if (pmr171_rxamp.magic == RXAMP_MAGIC) { rxamp_keyup(&amp_io, &pmr171_rxamp); }
}
