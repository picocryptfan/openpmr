/* cw-r-cat: CW has no side.  Runs the real FT-817 CAT mode set and mode read (cat_driver.c) and the
 * real CW sideband and alternate-mode code (radio_management.c), cut out of their text, over stubs, in
 * every CW offset mode (0-5) and SHIFT mode (6-8).  Built with -DPMR171_BOARD (test_cwside: CW-R, the side
 * flip and an LSB or auto offset mode never set ts.cw_lsb, and CAT reads CW back as CW) and without it
 * (test_cwside_other: other boards keep CW-R).  The carrier's offset and I/Q side are the chain's fix-130
 * code (txcarrier glue), tested in test_txc_glue; the dial offset and LSBActive parts were dropped. */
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
#define TRX_MODE_RX 0
#define TRX_MODE_TX 1

typedef struct { uint8_t dial_mode, sideband_mode; } cw_mode_entry_t;
typedef struct { uint16_t band_mode; } band_info_t;
static struct {
    uint8_t dmod_mode, digi_lsb, cw_offset_mode, stereo_enable, txrx_mode;
    bool cw_lsb, tune;
    uint32_t cw_sidetone_freq, flags1;
    uint16_t cat_band_index;
    const band_info_t *band;
} ts;
static struct { uint8_t sam_sideband; } ads;
static struct { uint32_t tune_new; } df;
#ifdef PMR171_BOARD
static void Pmr171ModeKey_DigiFlip(void) { ts.digi_lsb = !ts.digi_lsb; }   /* pmr171_modekey_glue.c: the flip; the pick it notes is tested in test_modeset_glue */
#endif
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
__attribute__((unused)) static void Pmr171ModeKey_ProgSide(void) { }   /* sb-pick: test_modeset_glue runs the real one */
#define PMR171_REMOTE_MODE 0u
__attribute__((unused)) static int Pmr171ChanUi_RemoteSet(uint32_t hz) { (void)hz; return 0; }   /* scan-remote-stop: no scan here */

#include RM_FRAG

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
        ts.cw_offset_mode = (uint8_t)cur_m;
        /* CW from FT-817 CAT */
        ts.dmod_mode = DEMOD_USB; ts.cw_lsb = false; mode_set(2);
        CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb && resp[0] == 0);
        read_mode(); CHECK(resp[4] == 2);
        /* CW-R from FT-817 CAT */
        mode_set(3);
        CHECK(ts.dmod_mode == DEMOD_CW && resp[0] == 0);
        read_mode();
#ifdef PMR171_BOARD
        CHECK(!ts.cw_lsb && resp[4] == 2);
#else
        CHECK(ts.cw_lsb && resp[4] == 3);
#endif
        /* UHSDR's alternate mode from CW (the side flip) */
        mode_set(2); (void)RadioManagement_NextAlternativeDemodMode(DEMOD_CW);
#ifdef PMR171_BOARD
        CHECK(!ts.cw_lsb);
#else
        CHECK(ts.cw_lsb);
#endif
        /* saved settings, the menu, a band change: the side from the offset mode (LSB 1, 4, 7; auto 2, 5, 8) */
        ts.cw_lsb = RadioManagement_CalculateCWSidebandMode();
#ifdef PMR171_BOARD
        CHECK(!ts.cw_lsb);
#else
        CHECK(ts.cw_lsb == (cur_m % 3 != 0));
#endif
        /* a stale ts.cw_lsb, from any path not listed, read back over FT-817 CAT */
        ts.cw_lsb = true; read_mode();
#ifdef PMR171_BOARD
        CHECK(resp[4] == 2);
#else
        CHECK(resp[4] == 3);
#endif
    }
#ifdef PMR171_BOARD
    printf("cwside (PMR-171): %s, %d failed\n", fails ? "FAIL" : "ok", fails);
#else
    printf("cwside (other boards): %s, %d failed\n", fails ? "FAIL" : "ok", fails);
#endif
    return fails != 0;
}
