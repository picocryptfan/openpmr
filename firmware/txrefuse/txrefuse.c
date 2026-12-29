/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the key-up refusal reasons' table (txrefuse.h). */
#include <stdio.h>
#include "txrefuse.h"
#include "vu_open.h"
#ifndef TXR_SPUR_2M_SHUT
#define TXR_SPUR_2M_SHUT   (!(PMR171_VU_OPEN & VU_2M_SB))
#endif
/* vu-open: 70 says FM alone until sideband opens on a band: from then on it is a mode this band is shut in; 80 is then sideband's too */
#if PMR171_VU_OPEN & VU_2M_SB
#define SPUR_SAYS "TX off: stray signals, 10/6 m"
#else
#define SPUR_SAYS "TX off: stray signals, 10/6/2 m"
#endif
#if PMR171_VU_OPEN & (VU_2M_SB | VU_70_SB)
#define VU_MODE_SAYS "TX off: mode not on this band"
#define VU_MIC_SAYS "TX off: needs mic audio here"
#else
#define VU_MODE_SAYS "TX off: FM only on this band"
#define VU_MIC_SAYS "TX off: 70 cm needs mic audio"
#endif

_Static_assert(TXR_NO_CALIB == (int)TXP_REFUSED_NO_CALIB && TXR_STORE == (int)TXP_REFUSED_STORE
               && TXP_REFUSED_STORE + 1 == TXP_RESULT_COUNT,
               "the TX policy's reasons are txr's first, in the same numbers");
_Static_assert(TXR_WATT_HIGH - TXR_VSWR_HIGH + 2 == (int)TXPR_PA_DUTY && TXPR_NO_POWER == TXPR_PA_DUTY + 1
               && TXPR_VU_LOW == TXPR_NO_POWER + 1 && TXPR_VU_LOW + 1 == TXPR_REASON_COUNT,
               "every TX protection reason has its txr reason (pa-derate, tx-guards: TXPR_PA_DUTY's is TXR_PA_DUTY, TXPR_NO_POWER's TXR_NO_POWER, TXPR_VU_LOW's TXR_VU_LOW)");

/* vu-watts-3: TXR_VU_WATT's text, with its two figures (txr_vu_watt) */
static char vu_watt[40] = "TX off: watt limit too low here";

static const struct { const char *text; uint8_t screen; } tab[TXR_COUNT] = {
    [TXR_NONE]            = { "", 0 },
    [TXR_HW_BOUND]        = { "TX off: outside the filters", 1 },
    [TXR_TX_LOCK]         = { "TX lock is on", 1 },
    [TXR_NO_REGION]       = { "TX off: pick a region first", 1 },
    [TXR_REGION_BAND]     = { "TX off: outside your TX range", 1 },
    [TXR_BAD_MODE]        = { "TX off: this mode can't send", 1 },
    [TXR_BAD_REGION]      = { "TX off: unknown region", 1 },
    [TXR_WIDE]            = { "TX off: outside wide open", 1 },
    [TXR_BAD_RANGE]       = { "TX off: unknown TX range", 1 },
    [TXR_FILTER_UNKNOWN]  = { "TX off: filter board unknown", 1 },
    [TXR_FILTER_UNTIED]   = { "TX off: no filter for this freq", 1 },
    [TXR_FILTER_MISMATCH] = { "TX off: filter mismatch", 1 },
    [TXR_LPF_MISMATCH]    = { "TX off: low-pass mismatch", 1 },
    [TXR_DMR_PATH]        = { "TX off: DMR TX not traced yet", 1 },
    [TXR_RX_ONLY]         = { "TX off: receive-only firmware", 1 },
    [TXR_BOARD_UNKNOWN]   = { "TX off: model not known", 1 },
    [TXR_NO_CALIB]        = { "TX off: no calibration loaded", 1 },
    [TXR_STORE]           = { "TX off: store", 1 },
    [TXR_VSWR_HIGH]       = { "TX off: SWR too high", 0 },
    [TXR_TOT]             = { "TX off: TX timer ran out", 0 },
    [TXR_HIGH_TEMP]       = { "TX off: PA too hot", 0 },
    [TXR_LOW_VOLTAGE]     = { "TX off: battery low", 0 },
    [TXR_HIGH_VOLTAGE]    = { "TX off: supply too high", 0 },
    [TXR_NO_MODEL]        = { "TX off: no limits for model", 0 },
    [TXR_NO_BAND]         = { "TX off: TX frequency unknown", 0 },
    [TXR_NO_TEMP]         = { "TX off: PA temp unknown", 0 },
    [TXR_NO_VOLTAGE]      = { "TX off: battery unknown", 0 },
    [TXR_BAD_SETTING]     = { "TX off: SWR/timer/watt setting", 0 },
    [TXR_NO_CLOCK]        = { "TX off: audio clock stopped", 0 },
    [TXR_NO_SWR]          = { "TX off: no SWR reading", 0 },
    [TXR_TX_NOT_KNOWN]    = { "TX off: TX values not known", 0 },
    [TXR_TX_PATH_UNKNOWN] = { "TX off: TX path not known here", 0 },
    [TXR_WATT_HIGH]       = { "TX off: over the watt limit", 0 },
    [TXR_FM_OPEN]         = { "TX off: FM broadcast is open", 1 },
    [TXR_FREQ]            = { "TX off: can't tune that freq", 1 },
    [TXR_TX_DISABLED]     = { "TX off: TX is disabled", 1 },
    [TXR_BUSY]            = { "TX off: busy, press again", 1 },
    [TXR_HOP]             = { "TX off: no TX while hopping", 0 },
    [TXR_CRYPT]           = { "TX off: Crypt can't seal mode", 0 },
    [TXR_SWITCH_FAILED]   = { "TX off: TX switching failed", 1 },
    [TXR_UNKEY_FAILED]    = { "TX off: unkey failed, restart", 1 },
    [TXR_TX_IF_UNKNOWN]   = { "TX off: TX IF not known", 1 },
    [TXR_VU_UNKNOWN]      = { "TX off: V/UHF drive not known", 1 },
    [TXR_FM_HI_UNKNOWN]   = { "TX off: FM direct path not known", 1 },
    [TXR_PWR_CAL_UNKNOWN] = { "TX off: meter cal not known", 1 },
    [TXR_PRACTICE]        = { "TX off: CW practice", 1 },
    [TXR_PATH_MISMATCH]   = { "TX off: band filter not set", 1 },
    [TXR_TUNER_WAIT]      = { "TX off: tuner relays busy", 1 },
    [TXR_TUNER_RELAYS]    = { "TX off: tuner relays unknown", 1 },
    [TXR_CHAN_TX_OFF]     = { "TX off: set off for channel", 1 },
    [TXR_TUNER_PINS]      = { "TX off: relay pins mismatch", 1 },
    [TXR_PA_DUTY]         = { "TX off: duty limit, PA cooling", 0 },
    [TXR_FM_PATH_MOVE]    = { "TX off: FM path changes here", 1 },
    [TXR_FM_IQ_UNKNOWN]   = { "TX off: FM IF path not known", 1 },
    [TXR_CAT_IDLE]        = { "TX off: no CAT poll for 120 s", 1 },
    [TXR_VU_MODE]         = { VU_MODE_SAYS, 1 },
    [TXR_SWEEP_SPLIT]     = { "TX off: turn split off to sweep", 1 },
    [TXR_RESCUE_START]    = { "TX off: crashed, turn off and on", 1 },
    [TXR_PTT_LATE]        = { "TX off: PTT on came too late", 1 },
    [TXR_FDV_SHUT]        = { "TX off: 700D shut, use 1600", 1 },   /* sent by no image since freedv-out */
    [TXR_SPUR]            = { SPUR_SAYS, 1 },   /* spur-guard */
    [TXR_NO_POWER]        = { "TX off: no power measured", 0 },   /* tx-guards: the protection shows its own two lines */
    [TXR_VU_LOW]          = { "TX off: too little power here", 0 },   /* vu-join: the protection shows its own two lines */
    [TXR_VU_MIC]          = { VU_MIC_SAYS, 1 },
    [TXR_VU_NARROW]       = { "TX off: 70 cm: narrow FM only", 1 },
    [TXR_VU_WATT]         = { vu_watt, 1 },
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    [TXR_VUB_LEVEL]       = { "TX off: level needs gain 0, 2 m", 1 },
#endif
    [TXR_IMAGE_CUT]       = { "TX off: firmware not complete", 1 },   /* join-6: write it again */
};
_Static_assert(TXR_WIRE_OTHER == 48u && TXR_AT(48) == TXR_FM_OPEN, "TXR_AT counts as txr_wire does");

txr_reason_t txr_from_txp(txp_result_t r)
{
    if (r == TXP_REFUSED_VU_MODE)
        return TXR_VU_MODE;   /* vu-join: 70 */
    if (r == TXP_REFUSED_SPUR)
        return TXR_SPUR;      /* vu-2m-fix: 76 */
    return (r > TXP_OK && r < TXP_RESULT_COUNT) ? (txr_reason_t)r : TXR_NONE;
}

txr_reason_t txr_from_txpr(txpr_reason_t r)
{
    if (r > TXPR_OK && r <= TXPR_WATT_HIGH)
        return (txr_reason_t)(TXR_VSWR_HIGH + (int)r - 1);
    if (r == TXPR_NO_POWER)
        return TXR_NO_POWER;   /* tx-guards: 77 */
    if (r == TXPR_VU_LOW)
        return TXR_VU_LOW;     /* vu-join: 79 */
    return r == TXPR_PA_DUTY ? TXR_PA_DUTY : TXR_NONE;   /* pa-derate: 33-47 are full, so it takes 66 */
}

void txr_vu_watt(uint8_t limit_w, float need_w)
{
    unsigned n = need_w > 0.0f && need_w < 99.0f ? (unsigned)need_w : 0u;
    if ((float)n < need_w)      /* the limit is set in whole watts: the lowest that is enough */
        n++;
    snprintf(vu_watt, sizeof vu_watt, "TX off: watt limit %uW, needs %uW", (unsigned)limit_w, n);
}

const char *txr_text(txr_reason_t r)
{
    return ((unsigned)r < TXR_COUNT && tab[r].text) ? tab[r].text : "";
}

uint8_t txr_wire(txr_reason_t r)
{
    if (r <= TXR_NONE || r >= TXR_COUNT)
        return 0;
    if (r <= TXR_STORE)
        return (uint8_t)r;
    if (!tab[r].text)
        return 0;   /* fix-328: a gap, a code another branch holds */
    if (r <= TXR_WATT_HIGH)
        return (uint8_t)(TXR_WIRE_PROTECT + 1u + (unsigned)(r - TXR_VSWR_HIGH));
    return (uint8_t)(TXR_WIRE_OTHER + (unsigned)(r - TXR_FM_OPEN));
}

int txr_screen(txr_reason_t r)
{
    return ((unsigned)r < TXR_COUNT) ? tab[r].screen : 0;
}

int txr_spur(uint32_t tx_hz)
{
    return (tx_hz >= TXR_SPUR_10M_LO_HZ && tx_hz <= TXR_SPUR_10M_HI_HZ) ||
           (tx_hz >= TXR_SPUR_6M_LO_HZ && tx_hz <= TXR_SPUR_6M_HI_HZ) ||
           txr_spur_shut(tx_hz);     /* vu-open: 2 m only while it is shut */
}

int txr_spur_shut(uint32_t tx_hz)
{
    return TXR_SPUR_2M_SHUT && tx_hz >= TXR_SPUR_2M_LO_HZ && tx_hz <= TXR_SPUR_2M_HI_HZ;
}

int txr_keyed(const txr_keyed_t *k)
{
    return k->tx || k->ptt_req || k->cat_ptt || k->link_ptt || k->bt_ptt || k->vox || k->keyer || k->tune;
}

int txr_mode_busy(int keyed, unsigned want, unsigned now)
{
    return keyed && want != 0u && want != now;
}

int txr_band_busy(int keyed, int same_band)
{
    return keyed && !same_band;
}
