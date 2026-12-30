/* SPDX-License-Identifier: GPL-3.0-or-later
 * See pmr171_rxsql_glue.h. */
#include "uhsdr_board.h"
#include "audio_driver.h"
#include "radio_management.h"   /* BandInfo */
#include "pmr171_rxsql_glue.h"
#include "rxsql.h"

uint8_t pmr171_rxsql;
_Static_assert(PMR171_RXSQL_MAX == RXSQL_MAX, "the setting's range");
static rxsql_t rxsql_st = { .open = true, .gain = 1.0f };

void Pmr171RxSql_Feed(const float *i, const float *q, uint32_t n, uint32_t fs)
{
    const uint32_t band = ts.band ? (uint32_t)ts.band->band_mode : 0u;
    const bool am = ts.dmod_mode == DEMOD_AM || ts.dmod_mode == DEMOD_SAM;
    rxsql_feed(&rxsql_st, (uint32_t)ts.dmod_mode << 24 | band << 16 | ts.filter_path, pmr171_rxsql, am, (float)fs, i, q, n);
}

uint8_t Pmr171RxSql_Cut(const float *l, const float *r, float *cut_l, float *cut_r, uint32_t n)
{
    return rxsql_cut(&rxsql_st, l, r, cut_l, cut_r, n, 384u);   /* 8 ms at 48 kHz */
}

volatile uint8_t *Pmr171RxSql_Now(void) { return ts.dmod_mode == DEMOD_FM ? &ts.fm_sql_threshold : &pmr171_rxsql; }

uint8_t Pmr171RxSql_Shut(void)
{
    if (ts.txrx_mode != TRX_MODE_RX)
        return 0;
    if (ts.dmod_mode != DEMOD_FM)
        return pmr171_rxsql != 0 && !rxsql_open(&rxsql_st);
    /* as audio_driver.c mutes FM: with the squelch at 0 it is open, the tone squelch too */
    return ts.fm_sql_threshold != 0
        && (ads.fm_conf.squelched || (ads.fm_conf.subaudible_tone_det_freq != 0 && !ads.fm_conf.subaudible_tone_detected));
}
