/* cw-r-cat: CW has no side.  Runs the real FT-817 CAT mode set and mode read (cat_driver.c) and the
 * real CW dial offset, CW sideband and alternate-mode code (radio_management.c), cut out of their
 * text, over stubs, in every CW offset mode (0-5) and SHIFT mode (6-8).  Built with -DPMR171_BOARD
 * (test_cwside: CW-R, the side flip, an LSB or auto offset mode and a stale ts.cw_lsb leave the
 * carrier where CW puts it) and without it (test_cwside_other: other boards keep CW-R).
 * Round 2: the real RadioManagement_LSBActive and TxProcessor_CW (tx_processor.c) too, so the carrier is
 * checked whole: the LO (dial + CW dial offset) and the I/Q side of the tone TxProcessor_CW sends. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static int fails, cur_m;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d offset mode %d: %s\n", __FILE__, __LINE__, cur_m, #c); fails++; } } while (0)

enum { DEMOD_USB, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI };
enum { SAM_SIDEBAND_BOTH, SAM_SIDEBAND_LSB, SAM_SIDEBAND_USB, SAM_SIDEBAND_STEREO, SAM_SIDEBAND_MAX };
enum { CW_OFFSET_USB_TX, CW_OFFSET_LSB_TX, CW_OFFSET_AUTO_TX, CW_OFFSET_USB_RX, CW_OFFSET_LSB_RX,
       CW_OFFSET_AUTO_RX, CW_OFFSET_USB_SHIFT, CW_OFFSET_LSB_SHIFT, CW_OFFSET_AUTO_SHIFT };
enum { CW_OFFSET_TX, CW_OFFSET_RX, CW_OFFSET_SHIFT };
enum { CW_SB_USB, CW_SB_LSB, CW_SB_AUTO };
enum { FT817_MODE_SET = 0x07 };
#define USB_FREQ_THRESHOLD 10000000u
#define BAND_MODE_60 5
#define BAND_MODE_40 6
#define FLAGS1_CAT_IN_SANDBOX 0x01u

typedef struct { uint8_t dial_mode, sideband_mode; } cw_mode_entry_t;
typedef struct { uint16_t band_mode; } band_info_t;
static struct {
    uint8_t dmod_mode, digi_lsb, cw_offset_mode, stereo_enable;
    bool cw_lsb, tune;
    uint32_t cw_sidetone_freq, flags1;
    uint16_t cat_band_index;
    const band_info_t *band;
} ts;
static struct { uint8_t sam_sideband; } ads;
static struct { uint32_t tune_new; } df;
static struct { uint8_t req[5]; } ft817;
static uint8_t resp[5];
static int bc;
static bool fm5 = true;

/* radio_management.c's table (cw_offset_modes): USB, LSB and auto for TX, RX and SHIFT */
static const cw_mode_entry_t *RadioManagement_CWConfigValueToModeEntry(uint8_t m)
{
    static const cw_mode_entry_t t[9] = {
        { CW_OFFSET_TX, CW_SB_USB }, { CW_OFFSET_TX, CW_SB_LSB }, { CW_OFFSET_TX, CW_SB_AUTO },
        { CW_OFFSET_RX, CW_SB_USB }, { CW_OFFSET_RX, CW_SB_LSB }, { CW_OFFSET_RX, CW_SB_AUTO },
        { CW_OFFSET_SHIFT, CW_SB_USB }, { CW_OFFSET_SHIFT, CW_SB_LSB }, { CW_OFFSET_SHIFT, CW_SB_AUTO } };
    return &t[m];
}
static const band_info_t *RadioManagement_GetBand(uint32_t f) { (void)f; return ts.band; }
static bool RadioManagement_FmDevIs5khz(void) { return fm5; }
static void RadioManagement_FmDevSet5khz(bool on) { fm5 = on; }
static void RadioManagement_SetDemodMode(uint8_t m) { ts.dmod_mode = m; }
static void UiDriver_UpdateDisplayAfterParamChange(void) { }

#include RM_FRAG

/* TxProcessor_CW's world: the CW generator and the TUNE DDS both give one complex tone at the sidetone */
typedef float float32_t;
#define BLK 64
#define FS 48000.0
#define TWO_PI 6.283185307179586
typedef float32_t audio_block_t[BLK];
typedef struct { float32_t i_buffer[BLK], q_buffer[BLK]; } iq_buffer_t;
static void tone_iq(float32_t *i, float32_t *q, uint16_t n)
{
    for (uint16_t k = 0; k < n; k++) {
        i[k] = (float32_t)cos(TWO_PI * ts.cw_sidetone_freq * k / FS);
        q[k] = (float32_t)sin(TWO_PI * ts.cw_sidetone_freq * k / FS);
    }
}
static void softdds_runIQ(float32_t *i, float32_t *q, uint16_t n) { tone_iq(i, q, n); }
static bool CwGen_Process(float32_t *i, float32_t *q, uint16_t n) { tone_iq(i, q, n); return true; }
static void arm_copy_f32(const float32_t *s, float32_t *d, uint32_t n) { memcpy(d, s, n * sizeof *d); }

#include TX_FRAG

/* the signed tone of the I/Q pair in Hz (its sign is the I/Q side, in this test's own convention) */
static double tone_hz(const float32_t *i, const float32_t *q)
{
    double a = 0;
    for (int k = 0; k + 1 < BLK; k++)
        a += atan2((double)i[k] * q[k + 1] - (double)q[k] * i[k + 1], (double)i[k] * i[k + 1] + (double)q[k] * q[k + 1]);
    return a / (BLK - 1) * FS / TWO_PI;
}
typedef struct { int32_t lo; double tone; audio_block_t a; bool on; } cwtx_t;
/* one CW TX block: the LO the dial and CW dial offset give, and the tone TxProcessor_CW sends around it */
static cwtx_t cw_tx(bool lsb, bool tune)
{
    cwtx_t r;
    iq_buffer_t iq;
    memset(&iq, 0, sizeof iq);
    ts.dmod_mode = DEMOD_CW; ts.cw_lsb = lsb; ts.tune = tune;
    r.lo = (int32_t)df.tune_new + RadioManagement_GetCWDialOffset();
    r.on = TxProcessor_CW(r.a, &iq, BLK);
    r.tone = tone_hz(iq.i_buffer, iq.q_buffer);
    return r;
}

static void read_mode(void)
{
#include CAT_READ
}
static void mode_set(uint8_t m)
{
    ft817.req[0] = m;
    switch (FT817_MODE_SET)
    {
#include CAT_SET
    }
}

int main(void)
{
    static const band_info_t b40 = { BAND_MODE_40 };
    ts.band = &b40; ts.cw_sidetone_freq = 650; df.tune_new = 7030000u;   /* 40 m: the auto modes pick LSB */
    for (cur_m = 0; cur_m <= 8; cur_m++) {
        int32_t cw;
        const int shift = cur_m >= 6;
        ts.cw_offset_mode = (uint8_t)cur_m;
        /* CW from FT-817 CAT: the carrier every other path must keep */
        ts.dmod_mode = DEMOD_USB; ts.cw_lsb = false; mode_set(2);
        CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb && resp[0] == 0);
        cw = RadioManagement_GetCWDialOffset();
        CHECK(cw == (shift ? -650 : 0));
        read_mode(); CHECK(resp[4] == 2);
        /* CW-R from FT-817 CAT */
        mode_set(3);
        CHECK(ts.dmod_mode == DEMOD_CW && resp[0] == 0);
        read_mode();
#ifdef PMR171_BOARD
        CHECK(!ts.cw_lsb && RadioManagement_GetCWDialOffset() == cw && resp[4] == 2);
#else
        CHECK(ts.cw_lsb && RadioManagement_GetCWDialOffset() == -cw && resp[4] == 3);
#endif
        /* UHSDR's alternate mode from CW (the side flip) */
        mode_set(2); (void)RadioManagement_NextAlternativeDemodMode(DEMOD_CW);
#ifdef PMR171_BOARD
        CHECK(!ts.cw_lsb && RadioManagement_GetCWDialOffset() == cw);
#else
        CHECK(ts.cw_lsb);
#endif
        /* saved settings, the menu, a band change: the side from the offset mode (LSB 1, 4, 7; auto 2, 5, 8) */
        ts.cw_lsb = RadioManagement_CalculateCWSidebandMode();
#ifdef PMR171_BOARD
        CHECK(!ts.cw_lsb && RadioManagement_GetCWDialOffset() == cw);
#else
        CHECK(ts.cw_lsb == (cur_m % 3 != 0));
#endif
        /* the carrier whole, through TxProcessor_CW: ts.cw_lsb true against false, keyed and in TUNE */
        for (int tune = 0; tune <= 1; tune++) {
            const cwtx_t u = cw_tx(false, tune), l = cw_tx(true, tune);
            CHECK(u.on && l.on && fabs(fabs(u.tone) - 650.0) < 1.0);
#ifdef PMR171_BOARD
            CHECK(l.lo == u.lo && l.tone == u.tone);             /* LO, I/Q side, carrier: all the same */
            CHECK(memcmp(l.a, u.a, sizeof u.a) == 0);            /* and the sidetone audio */
#else
            CHECK(fabs(l.tone + u.tone) < 1e-6);                 /* the I/Q side flips in every mode */
            CHECK(l.lo - u.lo == (shift ? 2 * 650 : 0));         /* and only SHIFT moves the LO to match */
#endif
        }
        /* a stale ts.cw_lsb, from any path not listed */
        ts.cw_lsb = true;
#ifdef PMR171_BOARD
        CHECK(RadioManagement_GetCWDialOffset() == cw);
#else
        CHECK(RadioManagement_GetCWDialOffset() == -cw);
#endif
    }
#ifdef PMR171_BOARD
    printf("cwside (PMR-171): %s, %d failed\n", fails ? "FAIL" : "ok", fails);
#else
    printf("cwside (other boards): %s, %d failed\n", fails ? "FAIL" : "ok", fails);
#endif
    return fails != 0;
}
