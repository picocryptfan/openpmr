/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a refused key-up says why (pmr171_txrefuse_glue.h). */
#include "uhsdr_board.h"
#include "pmr171_txrefuse_glue.h"
#include "pmr171_osc_glue.h"
#ifdef USE_FREEDV
#include "pmr171_fdv.h"
#endif
#ifndef PMR171_RX_ONLY
#include "cw_gen.h"
#endif
#ifdef PMR171_CAT
#include "pmr171_oproto_glue.h"
#include "cat_driver.h"
#include "pmr171_bt_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_keyer_glue.h"
#endif

int Pmr171TxRefuse_Keyed(void)
{
    const txr_keyed_t k = {
        .tx = ts.txrx_mode == TRX_MODE_TX, .ptt_req = ts.ptt_req != 0, .tune = ts.tune != 0,
#ifdef PMR171_CAT
        .cat_ptt = CatDriver_CatPttActive() != 0, .link_ptt = Pmr171Oproto_PttActive() != 0,
        .bt_ptt = Pmr171Bt_PttActive() != 0, .vox = Pmr171Vox_Holding() != 0, .keyer = Pmr171Keyer_Holding() != 0,
#endif
    };
    return txr_keyed(&k);
}

volatile uint32_t pmr171_txr_count;
volatile uint8_t  pmr171_txr_last;
static volatile uint8_t pending;   /* a refusal: txr_reason_t, TXR_NONE for none */
static volatile uint8_t tripped;   /* a trip, a slot of its own so no Note can replace it before the tick
                                    * (fix-157); told even within the quiet time.  TXR_NONE for none */
static uint8_t  told;              /* the last reason shown and told */
static uint32_t told_ms;

void Pmr171TxRefuse_Note(uint8_t reason)
{
    if (reason == TXR_NONE || reason >= TXR_COUNT)
        return;
    pending = reason;
    pmr171_txr_last = reason;
    pmr171_txr_count++;
#ifndef PMR171_RX_ONLY
    CwGen_AbortSending();   /* refusal-ends-send: the refused send ends; a press starts a new one */
#endif
}

void Pmr171TxRefuse_Trip(uint8_t txpr_reason)
{
    const txr_reason_t r = txr_from_txpr((txpr_reason_t)txpr_reason);
    if (r == TXR_NONE)
        return;
    if (r == TXR_WATT_HIGH)
    {
        pmr171_txr_last = r;           /* power-limit: counted, as before */
        pmr171_txr_count++;
    }
    tripped = r;
}

const char *Pmr171TxRefuse_Tick(void)
{
    __disable_irq();
    const uint8_t r = pending;
    pending = TXR_NONE;
    const uint8_t t = tripped;
    tripped = TXR_NONE;
    __enable_irq();
    if (r == TXR_NONE && t == TXR_NONE)
        return NULL;
    const uint32_t now = HAL_GetTick();
    const char *shown = NULL;
    if (t != TXR_NONE)                 /* the trip first, always told */
    {
        told = t;
        told_ms = now;
#ifdef PMR171_CAT
        Pmr171Oproto_TxRefusedAll(txr_wire((txr_reason_t)t), 1);
#endif
        shown = txr_screen((txr_reason_t)t) ? txr_text((txr_reason_t)t) : NULL;
    }
    if (r == TXR_NONE)
        return shown;
    const int again = r == told && (uint32_t)(now - told_ms) < PMR171_TXREFUSE_QUIET_MS;
    if (!again)
    {
        told = r;
        told_ms = now;
    }
#ifdef PMR171_CAT
    Pmr171Oproto_TxRefusedAll(txr_wire((txr_reason_t)r), !again);
#endif
#ifdef USE_FREEDV
    if (!again && r == TXR_FDV_SHUT && Pmr171Fdv700_TxText() != NULL)
        return Pmr171Fdv700_TxText();   /* flash-700d: which mode to turn off */
#endif
    if (!again && r == TXR_FREQ && !Pmr171Osc_Confirmed())
        return PMR171_TXREFUSE_CLOCK;   /* clk-start: 49, and what stands behind it */
    return (!again && txr_screen((txr_reason_t)r)) ? txr_text((txr_reason_t)r) : shown;
}
