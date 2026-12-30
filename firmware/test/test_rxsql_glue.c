/* SPDX-License-Identifier: GPL-3.0-or-later
 * pmr171_rxsql_glue.c itself, with CAT's and the panels' set and read of "Squelch" cut from pmr171_cat_glue.c: each sets the
 * squelch of the mode the radio is in, and the main view's sign says when it is shut. */
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "audio_driver.h"
#include "pmr171_rxsql_glue.h"

struct ts_s ts;
struct ads_s ads;
static int checks, fails;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

enum { RXP_SQL };
static void set(int c, float f)
{
    switch (c) {
#include SQL_SET
    }
}
static int32_t get(int c)
{
    switch (c) {
#include SQL_GET
    }
    return -1;
}
static uint32_t seed = 7;
static float rnd(void) { float v = 0; for (int k = 0; k < 12; k++) { seed = seed * 1664525u + 1013904223u; v += (float)(seed >> 8) / 16777216.0f; } return v - 6.0f; }
static void noise(float level, unsigned ms)
{
    float x[8];
    for (unsigned n = 0; n < ms * 12u; n += 8) { for (int k = 0; k < 8; k++) x[k] = level * rnd(); Pmr171RxSql_Feed(x, NULL, 8, 12000); }
}

int main(void)
{
    static const BandInfo b40 = { 3 }, b20 = { 5 };
    static const uint8_t other[] = { DEMOD_USB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_DIGI };
    ts.band = &b40;
    /* FM's stays FM's, and the other one is one for the rest */
    ts.dmod_mode = DEMOD_FM;
    set(RXP_SQL, 12);
    CHECK(ts.fm_sql_threshold == 12 && pmr171_rxsql == 0 && get(RXP_SQL) == 12);
    for (unsigned k = 0; k < sizeof other; k++) {
        ts.dmod_mode = other[k];
        CHECK(get(RXP_SQL) == (k ? 5 + (int)k - 1 : 0));
        set(RXP_SQL, (float)(5 + k));
        CHECK(ts.fm_sql_threshold == 12 && pmr171_rxsql == 5 + k && get(RXP_SQL) == 5 + (int)k);
    }
    /* the sign: outside FM */
    ts.dmod_mode = DEMOD_USB;
    set(RXP_SQL, 0);
    noise(100, 2000);
    CHECK(!Pmr171RxSql_Shut());
    set(RXP_SQL, 6);
    noise(100, 2000);
    CHECK(Pmr171RxSql_Shut());
    ts.txrx_mode = TRX_MODE_TX;
    CHECK(!Pmr171RxSql_Shut());          /* sending: nothing about receive */
    ts.txrx_mode = TRX_MODE_RX;
    noise(1000, 100);
    CHECK(!Pmr171RxSql_Shut());          /* 20 dB more: open */
    noise(100, 2500);
    CHECK(Pmr171RxSql_Shut());
    ts.band = &b20;                      /* a band 20 dB louder: learnt again within a second, not three */
    noise(1000, 700);
    CHECK(Pmr171RxSql_Shut());
    set(RXP_SQL, 0);
    CHECK(!Pmr171RxSql_Shut());          /* off counts at once, before the next sound */
    /* and in FM: the squelch, the tone squelch, and open at 0 */
    ts.dmod_mode = DEMOD_FM;
    ads.fm_conf.squelched = true;
    CHECK(Pmr171RxSql_Shut());
    ads.fm_conf.squelched = false;
    CHECK(!Pmr171RxSql_Shut());
    ads.fm_conf.subaudible_tone_det_freq = 88.5f;
    CHECK(Pmr171RxSql_Shut());
    ads.fm_conf.subaudible_tone_detected = true;
    CHECK(!Pmr171RxSql_Shut());
    ads.fm_conf.subaudible_tone_detected = false;
    set(RXP_SQL, 0);
    CHECK(!Pmr171RxSql_Shut());
    printf("rxsql_glue: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
