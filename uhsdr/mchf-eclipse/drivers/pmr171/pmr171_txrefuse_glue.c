/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a refused key-up says why (pmr171_txrefuse_glue.h). */
#include "uhsdr_board.h"
#include "pmr171_txrefuse_glue.h"
#ifdef USE_FREEDV
#include "pmr171_fdv.h"
#endif
#ifndef PMR171_RX_ONLY
#include "cw_gen.h"
#endif
#ifdef PMR171_CAT
#include "pmr171_oproto_glue.h"
#endif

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
    return (!again && txr_screen((txr_reason_t)r)) ? txr_text((txr_reason_t)r) : shown;
}
