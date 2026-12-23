/* sideband-free round 6 (#72, the 16 Dec review): the real Pmr171ModeKey_Set (pmr171_modekey_glue.c) with the
 * real dial table (uimodes.c), and the channel list's set_mode (pmr171_chanui_glue.c), cut out by the Makefile.
 * Only the user's pick changes a sideband: never UHSDR's side by frequency. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "uikeys.h"
#include "uimodes.h"
#include "sbflip.h"
#include "cat_proto.h"   /* sb-digi: CAT_M_DIGI, a channel record's mode (set_cat_mode) */

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define PMR171_BOARD 1   /* the PMR-171 image's side of UHSDR's #ifdefs */
/* UHSDR's own values (uhsdr_board.h): the MODE key steps through them in this order */
enum { DEMOD_USB = 0, DEMOD_LSB, DEMOD_CW, DEMOD_AM, DEMOD_SAM, DEMOD_FM, DEMOD_DIGI, DEMOD_NUM_MODE };
#define DEMOD_MAX_MODE (DEMOD_NUM_MODE - 1)
#define DEMOD_AM_DISABLE 0x0001
#define DEMOD_CW_DISABLE 0x0002
#define DEMOD_DIGI_DISABLE 0x0004
#define FLAGS1_SAM_ENABLE 0x0001
#define FLAGS2_FM_MODE_ENABLE 0x0001
#define FREQ_IQ_CONV_MODE_OFF 0
#define FREQ_IQ_CONV_MODE_DEFAULT 4
#define BAND_MODE_10 9
#define VFO_MEM_MODE_VFO_B 0x80
enum { VFO_A = 0, VFO_B = 1 };
enum { DigitalMode_None = 0, DigitalMode_RTTY = 1, DigitalMode_BPSK = 2 };
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo bands[2] = { { 0 }, { 1 } };
static struct { uint8_t dmod_mode, digi_lsb, digital_mode, tune, txrx_mode, lsb_usb_auto_select, iq_freq_mode, vfo_mem_mode;
                uint16_t demod_mode_disable; uint32_t flags1, flags2; bool cw_lsb; const BandInfo *band; } ts;
static struct { uint32_t tune_new, tune_old; } df;
static struct { struct { uint32_t dial_value; uint16_t decod_mode, digital_mode; } band[2]; } vfo[2];
static struct { uint8_t first_time; } nr_params;
static uint8_t sb_mem[UK_MODES];
static uint8_t sb_auto = UK_MODES, sb_auto_lsb;   /* #72: SSTV's start side, not a pick */
static uint16_t pmr171_sb_keep[UK_SB_KEEP_IDS];   /* sb-poweroff: the picks saved with the settings */
static uint8_t last_ft = 1, last_js = 3;
static uint32_t dial_mem[UM_DIAL_ROWS];
static uint16_t pmr171_dial_keep[UM_DIAL_KEEP_IDS];
static uint8_t dial_restored;
static uint8_t pmr171_ft8_mode, pmr171_decoder, pmr171_region;
static uint32_t filter_hz;
static void set_filter(uint32_t hz) { filter_hz = hz; }
static void UiDriver_SetDemodMode(uint8_t d) { ts.dmod_mode = d; }
static void UiDriver_FrequencyUpdateLOandDisplay(bool full) { (void)full; }
static void Pmr171Ft8_SetMode(uint8_t v) { pmr171_ft8_mode = v; }
static void Pmr171ChanUi_FreqMoved(uint32_t f, uint32_t t) { (void)f; (void)t; }
/* UHSDR's side by frequency, which its DIGI enable used under the LSB/USB auto-select: LSB below 10 MHz */
static uint8_t RadioManagement_SSB_AutoSideBand(uint32_t hz) { return hz < 10000000u ? DEMOD_LSB : DEMOD_USB; }
bool RadioManagement_ModeNeedsTranslation(uint8_t mode);   /* the real one, cut out by the Makefile */
/* am-fm-translation: as the real setter (test_ft817mode runs that one) */
static void RadioManagement_SetDemodMode(uint8_t d)
{
    if (RadioManagement_ModeNeedsTranslation(d) && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF) ts.iq_freq_mode = FREQ_IQ_CONV_MODE_DEFAULT;
    ts.dmod_mode = d;
}
static bool is_vfo_b(void) { return (ts.vfo_mem_mode & VFO_MEM_MODE_VFO_B) != 0; }
/* the next three: UHSDR's digital mode box uses them off the PMR-171 only (the side it came from) */
__attribute__((unused)) static bool is_ssb(uint8_t d) { return d == DEMOD_LSB || d == DEMOD_USB; }
__attribute__((unused)) static bool RadioManagement_LSBActive(uint8_t d) { return d == DEMOD_LSB; }
static uint32_t RadioManagement_NextAlternativeDemodMode(uint32_t d) { return d; }
static void RadioManagement_MuteTemporarilyRxAudio(void) { }
static const BandInfo *RadioManagement_GetBandInfo(uint8_t i) { return &bands[i]; }
static void UiDriver_UpdateDisplayAfterParamChange(void) { }
__attribute__((unused)) static void UiDriver_UpdateDemodSpecificDisplayAfterParamChange(void) { }
static void UiVk_Redraw(void) { }
static int sb_now(unsigned h);
void Pmr171ModeKey_DigiStart(void);
int Pmr171ModeKey_CwLsb(void);
bool RadioManagement_IsApplicableDemodMode(uint32_t demod_mode);

#include RM_FN
#include MKG_FN
#include CHUIG_FN
#include UID_FN
#include UKG_FN

static void reset(uint8_t region, uint32_t hz)
{
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    sb_auto = UK_MODES;
    for (unsigned i = 0; i < UM_DIAL_ROWS; i++) dial_mem[i] = 0;
    for (unsigned i = 0; i < UM_DIAL_KEEP_IDS; i++) pmr171_dial_keep[i] = 0;
    dial_restored = 1;
    pmr171_ft8_mode = pmr171_decoder = 0;
    pmr171_region = region;
    ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0; ts.digital_mode = DigitalMode_None; ts.cw_lsb = false;
    ts.tune = 0; ts.txrx_mode = TRX_MODE_RX;
    ts.lsb_usb_auto_select = 1; ts.demod_mode_disable = 0; ts.flags1 = ts.flags2 = 0; ts.iq_freq_mode = 1;
    ts.vfo_mem_mode = 0; ts.band = &bands[0];
    df.tune_new = df.tune_old = hz;
}

int main(void)
{
    /* point 1, the 80 m and 40 m SSTV dials (3845, 3735, 7171 kHz; the table says LSB): the owner's rule (#72,
     * 17 Dec 2026): SSTV starts there on the table's LSB until the user's first pick, USB everywhere else. The
     * table's LSB isn't a pick: back on 20 m SSTV starts on USB, and on the low dial on LSB again */
    const struct { uint8_t rg; uint32_t from, dial; } lo[] = {
        { UM_RG_ITU2, 3800000u, 3845000u }, { UM_RG_ITU1, 3700000u, 3735000u }, { UM_RG_ITU2, 7100000u, 7171000u } };
    for (unsigned i = 0; i < sizeof lo / sizeof lo[0]; i++) {
        reset(lo[i].rg, lo[i].from);
        CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1);
        CHECK(df.tune_new == lo[i].dial && ts.dmod_mode == DEMOD_LSB);
        CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 0);
        CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1 && ts.dmod_mode == DEMOD_FM && sb_mem[UK_MD_SSTV] == 0);
        df.tune_new = 14100000u;
        CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB && df.tune_new != lo[i].dial);
        CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1);
        df.tune_new = lo[i].from;
        CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_LSB && df.tune_new == lo[i].dial);
    }

    /* the user's later USB pick at those dials is kept: the flip, then leaving and coming back to the same dial */
    for (unsigned i = 0; i < sizeof lo / sizeof lo[0]; i++) {
        reset(lo[i].rg, lo[i].from);
        CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_LSB);
        CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1 && ts.dmod_mode == DEMOD_USB && df.tune_new == lo[i].dial);
        CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && ts.dmod_mode == DEMOD_USB);
        CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1);
        df.tune_new = lo[i].from;
        CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB && df.tune_new == lo[i].dial);
    }
    /* and a USB flip by another way in (CAT, UHSDR's menu: the demod changed under it) is a pick too */
    reset(UM_RG_ITU2, 3800000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_LSB);
    ts.dmod_mode = DEMOD_USB;
    CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1);
    df.tune_new = 3800000u;
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB && df.tune_new == 3845000u);

    /* point 1, 20 m SSTV after an LSB pick: SSTV isn't mirrored, so its table dial stays put (no 3 kHz move) */
    reset(UM_RG_ITU2, 14100000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB && df.tune_new == 14230000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.dmod_mode == DEMOD_LSB && df.tune_new == 14230000u);   /* the pick */
    CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1 && ts.dmod_mode == DEMOD_FM);
    df.tune_new = 14100000u;
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1);
    CHECK(df.tune_new == 14230000u && ts.dmod_mode == DEMOD_LSB);
    /* and on 80 m the pick holds too, at the table's dial */
    CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1);
    df.tune_new = 3600000u;
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_LSB && df.tune_new == 3845000u);

    /* a mirrored mode (FT8) still moves up 3 kHz on LSB, so the passband holds the same signals (sbflip.h) */
    reset(UM_RG_ITU2, 14000000u);
    const um_dial_t ft = um_dial_start(UK_MD_FT8, UM_RG_ITU2, 14000000u, NULL);
    CHECK(ft.hz != 0 && ft.sb == UM_SB_USB);
    CHECK(Pmr171ModeKey_Set(UK_MD_FT8) == 1 && df.tune_new == ft.hz && ts.dmod_mode == DEMOD_USB);
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.dmod_mode == DEMOD_LSB);
    CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1);
    df.tune_new = 14000000u;
    for (unsigned i = 0; i < UM_DIAL_ROWS; i++) dial_mem[i] = 0;
    CHECK(Pmr171ModeKey_Set(UK_MD_FT8) == 1 && df.tune_new == ft.hz + SBF_SPAN_HZ && ts.dmod_mode == DEMOD_LSB);

    /* RTTY through the real Set at 7.085 MHz: USB until a pick, never the side by frequency */
    reset(UM_RG_ITU2, 7085000u);
    ts.digi_lsb = 1;
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY);
    CHECK(ts.digi_lsb == 0 && Pmr171ModeKey_Now() == UK_MD_RTTY);

    /* point 2: leaving the channel list (set_mode) with RTTY on USB at 7.085 MHz under the auto-select keeps USB,
     * and the user's pick stays USB */
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 1u);
    set_mode(DEMOD_DIGI, false);
    CHECK(ts.digi_lsb == 0 && ts.dmod_mode == DEMOD_DIGI);
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 1u);
    /* a user's LSB pick survives it too (the auto side would be USB above 10 MHz) */
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);
    df.tune_new = 14085000u;
    set_mode(DEMOD_DIGI, false);
    CHECK(ts.digi_lsb == 1 && Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 2u);
    /* PSK the same */
    ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 0; df.tune_new = 7040000u;
    set_mode(DEMOD_DIGI, false);
    CHECK(ts.digi_lsb == 0);
    /* set_mode from DIGI to USB: the mode changes, the DIGI side is left alone */
    /* (the auto-select off: under it UHSDR's real enable refuses USB below 10 MHz, its own setting's rule) */
    ts.digi_lsb = 0; df.tune_new = 7040000u; ts.lsb_usb_auto_select = 0;
    set_mode(DEMOD_USB, false);
    CHECK(ts.dmod_mode == DEMOD_USB && ts.digi_lsb == 0);

    /* round 7 (Aram's review of 109daec1, point 1): the MODE key's next mode, UHSDR's real one, stepping from FM
     * into RTTY at 7.085 MHz under the LSB/USB auto-select: USB until a pick, and that stays the pick */
    reset(UM_RG_ITU2, 7085000u);
    ts.dmod_mode = DEMOD_FM; ts.digital_mode = DigitalMode_RTTY;
    UiDriver_ChangeToNextDemodMode(0);
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0);
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 1u);
    /* the user's LSB pick above 10 MHz holds too (the side by frequency would be USB) */
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);
    df.tune_new = 14085000u; ts.dmod_mode = DEMOD_FM;
    UiDriver_ChangeToNextDemodMode(0);
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1 && sb_mem[UK_MD_RTTY] == 2u);
    /* and the DIGI enable itself never moves the side, either way */
    ts.digi_lsb = 0; df.tune_new = 7085000u; CHECK(RadioManagement_IsApplicableDemodMode(DEMOD_DIGI) && ts.digi_lsb == 0);
    ts.digi_lsb = 1; df.tune_new = 14085000u; CHECK(RadioManagement_IsApplicableDemodMode(DEMOD_DIGI) && ts.digi_lsb == 1);

    /* point 3: RTTY on LSB (the user's pick) on A, PSK with no pick on B: the A/B swap gives PSK its own USB, and
     * back on A RTTY's LSB */
    reset(UM_RG_ITU2, 7085000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);
    vfo[VFO_B].band[0].dial_value = 7040000u; vfo[VFO_B].band[0].decod_mode = DEMOD_DIGI;
    vfo[VFO_B].band[0].digital_mode = DigitalMode_BPSK;
    RadioManagement_ToggleVfoAB();
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK && ts.digi_lsb == 0);
    CHECK(Pmr171ModeKey_Now() == UK_MD_PSK && sb_mem[UK_MD_PSK] == 1u && sb_mem[UK_MD_RTTY] == 2u);
    RadioManagement_ToggleVfoAB();
    CHECK(ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1 && Pmr171ModeKey_Now() == UK_MD_RTTY);
    /* a band change from RTTY on LSB to a band last left in PSK: PSK's own side */
    vfo[VFO_A].band[1].dial_value = 14070000u; vfo[VFO_A].band[1].decod_mode = DEMOD_DIGI;
    vfo[VFO_A].band[1].digital_mode = DigitalMode_BPSK;
    UiDriver_SelectBandMemory(VFO_A, 1);
    CHECK(ts.digital_mode == DigitalMode_BPSK && ts.digi_lsb == 0 && ts.band == &bands[1]);
    CHECK(Pmr171ModeKey_Now() == UK_MD_PSK && sb_mem[UK_MD_RTTY] == 2u);
    /* UHSDR's digital mode box from LSB voice into RTTY: RTTY's pick (LSB), and into PSK from LSB: PSK's (USB) */
    ts.dmod_mode = DEMOD_LSB; ts.digital_mode = DigitalMode_RTTY; ts.digi_lsb = 0;
    UiDriver_ToggleDigitalMode();
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
    ts.dmod_mode = DEMOD_LSB; ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 1;
    UiDriver_ToggleDigitalMode();
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0);

    /* refused while sending or tuning */
    reset(UM_RG_ITU2, 14100000u);
    ts.txrx_mode = TRX_MODE_TX; CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 0 && df.tune_new == 14100000u);
    ts.txrx_mode = TRX_MODE_RX; ts.tune = 1; CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 0 && df.tune_new == 14100000u);

    /* sb-digi round 2: a band move (band_to) that keeps plain DIGI starts it on DIGI's own pick, not the side the new
     * band's memory left (RTTY's LSB here, or a stale one), and notes no new pick */
    reset(UM_RG_ITU2, 7085000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);   /* RTTY on LSB */
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_None; ts.digi_lsb = 0;
    CHECK(Pmr171ModeKey_Now() == UK_MD_DIGI && sb_mem[UK_MD_DIGI] == 1u);                     /* plain DIGI on USB */
    {
        vfo[VFO_A].band[1].dial_value = 14080000u; vfo[VFO_A].band[1].decod_mode = DEMOD_DIGI;
        vfo[VFO_A].band[1].digital_mode = DigitalMode_RTTY;                                    /* left in RTTY */
        const uk_modes_t now = { ts.dmod_mode, ts.digital_mode };
        UiDriver_SelectBandMemory(VFO_A, 1);
        CHECK(ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);                        /* RTTY's own LSB */
        band_modes(uk_move_modes(1, now, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), true, false);   /* a jump */
        CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_None && ts.digi_lsb == 0);
        CHECK(sb_mem[UK_MD_DIGI] == 1u && sb_mem[UK_MD_RTTY] == 2u && Pmr171ModeKey_Now() == UK_MD_DIGI);
        ts.digi_lsb = 1; CHECK(Pmr171ModeKey_Now() == UK_MD_DIGI && sb_mem[UK_MD_DIGI] == 2u);   /* DIGI on LSB */
        vfo[VFO_A].band[0].dial_value = 7074000u; vfo[VFO_A].band[0].decod_mode = DEMOD_USB;
        vfo[VFO_A].band[0].digital_mode = DigitalMode_None;                                    /* left in USB */
        const uk_modes_t now2 = { ts.dmod_mode, ts.digital_mode };
        UiDriver_SelectBandMemory(VFO_A, 0);
        CHECK(ts.dmod_mode == DEMOD_USB);
        ts.digi_lsb = 0;                                                                       /* a stale USB */
        band_modes(uk_move_modes(1, now2, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), true, false);
        CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1 && sb_mem[UK_MD_DIGI] == 2u);     /* DIGI's LSB kept */
    }
    /* sb-digi round 3 (Aram's review of #206): recalling a channel stored as DIGI (set_cat_mode) starts plain DIGI on
     * its own pick, not the side RTTY left in ts.digi_lsb, and the next look saves no pick the user never made */
    reset(UM_RG_ITU2, 7085000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);   /* RTTY on LSB */
    ts.dmod_mode = DEMOD_USB; ts.digital_mode = DigitalMode_None;                                 /* then USB; the flag stays 1 */
    set_cat_mode(CAT_M_DIGI);
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_None && ts.digi_lsb == 0);   /* DIGI's own USB */
    CHECK(Pmr171ModeKey_Now() == UK_MD_DIGI && sb_mem[UK_MD_DIGI] != 2u && sb_mem[UK_MD_RTTY] == 2u);
    sb_mem[UK_MD_DIGI] = 2u; ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0;                          /* DIGI's own LSB */
    set_cat_mode(CAT_M_DIGI); CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
    ts.digital_mode = DigitalMode_RTTY; ts.digi_lsb = 0;                                         /* in RTTY already: kept */
    set_cat_mode(CAT_M_DIGI); CHECK(ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 0);
    /* fm-recall (the owner's Q114, 22 Dec 2026): a channel stored as FM comes back in FM on 2 m and on 70 cm with
     * "FM on Mode" off (its default; the row is hidden) */
    for (unsigned k = 0; k < 2u; k++) {
        reset(UM_RG_ITU2, k ? 446006250u : 146520000u);
        CHECK(ts.flags2 == 0u && ts.band->band_mode != BAND_MODE_10 && ts.dmod_mode == DEMOD_USB);
        set_cat_mode(CAT_M_NFM); CHECK(ts.dmod_mode == DEMOD_FM);
    }
    reset(UM_RG_ITU2, 146520000u); ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;
    /* am-fm-translation (review-339-3, medium 3): Freq. translation off doesn't hold FM or AM back: the mode set turns
     * it on, as for CW; an LSB channel leaves it off */
    set_cat_mode(CAT_M_LSB); CHECK(ts.dmod_mode == DEMOD_LSB && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF);
    set_cat_mode(CAT_M_NFM); CHECK(ts.dmod_mode == DEMOD_FM && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_DEFAULT);
    reset(UM_RG_ITU2, 146520000u); ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;
    set_cat_mode(CAT_M_AM); CHECK(ts.dmod_mode == DEMOD_AM && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_DEFAULT);
    /* am-fm-always (the owner, 22 Dec 2026, yes to Q119): a radio upgraded with AM on Mode and FM on Mode saved off
     * (both bits off) still steps to AM and FM with the channel screen's MODE key on HF, 2 m and 70 cm, and recalls an
     * AM channel in AM and an FM channel in FM */
    static const uint32_t af_hz[3] = { 7100000u, 146520000u, 446006250u };
    for (unsigned k = 0; k < 3u; k++) {
        reset(UM_RG_ITU2, af_hz[k]);
        ts.demod_mode_disable = DEMOD_AM_DISABLE; ts.flags2 = 0u;
        CHECK(ts.band->band_mode != BAND_MODE_10);
        unsigned seen = 0;
        for (unsigned i = 0; i < 2u * DEMOD_NUM_MODE; i++) {
            UiDriver_ChangeToNextDemodMode(0);
            seen |= 1u << ts.dmod_mode;
        }
        CHECK((seen >> DEMOD_AM) & 1u);
        CHECK((seen >> DEMOD_FM) & 1u);
        CHECK(!((seen >> DEMOD_SAM) & 1u));   /* SAM on Mode still steers it: off */
        reset(UM_RG_ITU2, af_hz[k]); ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;   /* translation off: FM is still a stop */
        CHECK(RadioManagement_IsApplicableDemodMode(DEMOD_FM) && RadioManagement_IsApplicableDemodMode(DEMOD_AM));
        reset(UM_RG_ITU2, af_hz[k]);
        ts.demod_mode_disable = DEMOD_AM_DISABLE; ts.flags2 = 0u;
        set_cat_mode(CAT_M_AM); CHECK(ts.dmod_mode == DEMOD_AM);
        set_cat_mode(CAT_M_NFM); CHECK(ts.dmod_mode == DEMOD_FM);
        set_cat_mode(CAT_M_AM); CHECK(ts.dmod_mode == DEMOD_AM);
    }
    /* q117-recall (the owner, 22 Dec 2026, yes to Q117): with CW on Mode and Digital on Mode off, a channel stored in
     * CW, CW-R or DIGI comes back in that mode on HF, 2 m and 70 cm (set_cat_mode: the channel screen, CAT 0x42 and
     * the link's channel mode, the memory scan); the MODE key still skips CW and DIGI */
    static const uint32_t q_hz[3] = { 7030000u, 146520000u, 446006250u };
    static const uint8_t q_cat[3] = { CAT_M_CWL, CAT_M_CWR, CAT_M_DIGI };
    static const uint8_t q_dmod[3] = { DEMOD_CW, DEMOD_CW, DEMOD_DIGI };
    for (unsigned k = 0; k < 3u; k++) {
        for (unsigned m = 0; m < 3u; m++) {
            reset(UM_RG_ITU2, q_hz[k]);
            ts.demod_mode_disable = DEMOD_CW_DISABLE | DEMOD_DIGI_DISABLE;
            set_cat_mode(q_cat[m]);
            CHECK(ts.dmod_mode == q_dmod[m]);
            if (q_dmod[m] == DEMOD_DIGI) CHECK(ts.digital_mode == DigitalMode_None);
            if (q_dmod[m] == DEMOD_CW) CHECK(ts.cw_lsb == false);
        }
        reset(UM_RG_ITU2, q_hz[k]);
        ts.demod_mode_disable = DEMOD_CW_DISABLE | DEMOD_DIGI_DISABLE;
        unsigned seen = 0;
        for (unsigned i = 0; i < 2u * DEMOD_NUM_MODE; i++) {
            UiDriver_ChangeToNextDemodMode(0);
            seen |= 1u << ts.dmod_mode;
        }
        CHECK(!((seen >> DEMOD_CW) & 1u));     /* the MODE key still honours the rows */
        CHECK(!((seen >> DEMOD_DIGI) & 1u));
    }
    /* the band memory recall (UiDriver_SelectBandMemory) has its own path and never read the rows: CW comes back */
    reset(UM_RG_ITU2, 7030000u);
    ts.demod_mode_disable = DEMOD_CW_DISABLE | DEMOD_DIGI_DISABLE;
    vfo[VFO_A].band[0].dial_value = 7030000u; vfo[VFO_A].band[0].decod_mode = DEMOD_CW;
    vfo[VFO_A].band[0].digital_mode = DigitalMode_None;
    UiDriver_SelectBandMemory(VFO_A, 0);
    CHECK(ts.dmod_mode == DEMOD_CW);
    /* #97: CW has no side (the owner, 16 Dec 2026: "Cw is its own mode. Its just a carrier"). A band move (band_to:
     * SelectBandMemory, then band_modes with the side from before the move) leaves CW on its one side, the one the
     * receive offset takes as normal (ts.cw_lsb 0, RadioManagement_GetCWDialOffset), never a side left before */
    reset(UM_RG_ITU2, 7030000u);
    ts.dmod_mode = DEMOD_CW; ts.cw_lsb = true;                                       /* a CW-R side left before */
    {
        vfo[VFO_A].band[1].dial_value = 14030000u; vfo[VFO_A].band[1].decod_mode = DEMOD_CW;
        vfo[VFO_A].band[1].digital_mode = DigitalMode_None;                              /* the new band in CW */
        const uk_modes_t now = { ts.dmod_mode, ts.digital_mode };
        const bool lsb = ts.cw_lsb;
        UiDriver_SelectBandMemory(VFO_A, 1);
        band_modes(uk_move_modes(1, now, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), true, lsb);   /* a jump */
        CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);
        /* a jump in CW into a band memory stored as USB: CW kept, on its one side */
        vfo[VFO_A].band[0].dial_value = 7200000u; vfo[VFO_A].band[0].decod_mode = DEMOD_USB;
        vfo[VFO_A].band[0].digital_mode = DigitalMode_None;
        ts.cw_lsb = true;
        const uk_modes_t now2 = { ts.dmod_mode, ts.digital_mode };
        UiDriver_SelectBandMemory(VFO_A, 0);
        band_modes(uk_move_modes(1, now2, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), true, true);
        CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);
        /* the band list's pick (not a jump) from USB into a band memory stored as CW, a side left before */
        ts.dmod_mode = DEMOD_USB; ts.cw_lsb = true;
        const uk_modes_t now3 = { ts.dmod_mode, ts.digital_mode };
        UiDriver_SelectBandMemory(VFO_A, 1);
        band_modes(uk_move_modes(0, now3, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), false, true);
        CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);
    }
    /* #97: the channel list: a channel stored as CW-R or CW-L recalls as CW; leaving the list (set_mode with the side
     * saved on entry) and a recall in another mode clear a side left before */
    reset(UM_RG_ITU2, 7030000u);
    ts.cw_lsb = true; set_cat_mode(CAT_M_CWR); CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);
    ts.dmod_mode = DEMOD_USB; ts.cw_lsb = true; set_cat_mode(CAT_M_CWL); CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);
    set_mode(DEMOD_CW, true); CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);         /* the list's restore of a side */
    ts.cw_lsb = true; set_mode(DEMOD_LSB, ts.cw_lsb); CHECK(ts.dmod_mode == DEMOD_LSB && !ts.cw_lsb);   /* LSB: the auto-select refuses USB below 10 MHz */
    ts.dmod_mode = DEMOD_CW; ts.cw_lsb = true; set_mode(DEMOD_CW, false); CHECK(!ts.cw_lsb);   /* same mode */
    /* chan-mode (#315, 22 Dec 2026, radio-260-2 and chan-mode-debug on the radio), under #98's rule: a channel's mode
     * applies exactly, not by UHSDR's Mode-key list. The radio read AM off in that list (demod_mode_disable 1), "FM on
     * Mode" off (flags2 bit 0 clear) and the LSB/USB auto-select on */
    reset(UM_RG_ITU2, 100000u);
    ts.demod_mode_disable = DEMOD_AM_DISABLE; ts.flags2 = 0; ts.lsb_usb_auto_select = 2; ts.iq_freq_mode = 4;
    set_cat_mode(CAT_M_NFM); CHECK(ts.dmod_mode == DEMOD_FM);    /* channel 999, FM, after a USB channel at 100 kHz */
    set_cat_mode(CAT_M_AM);  CHECK(ts.dmod_mode == DEMOD_AM);    /* channel 998, AM */
    df.tune_new = 145500000u;
    set_cat_mode(CAT_M_LSB); CHECK(ts.dmod_mode == DEMOD_LSB);   /* LSB left from 145.5 MHz (the auto side USB) */
    df.tune_new = 7130000u; ts.dmod_mode = DEMOD_LSB;
    set_cat_mode(CAT_M_USB); CHECK(ts.dmod_mode == DEMOD_USB);   /* USB left from 7.13 MHz (the auto side LSB) */
    set_mode(DEMOD_FM, false); CHECK(ts.dmod_mode == DEMOD_FM);  /* the VFO's own FM back (own_mode, A=B) */
    ts.dmod_mode = DEMOD_USB; ts.iq_freq_mode = FREQ_IQ_CONV_MODE_OFF;
    set_cat_mode(CAT_M_NFM); CHECK(ts.dmod_mode == DEMOD_FM && ts.iq_freq_mode != FREQ_IQ_CONV_MODE_OFF);   /* turned on */
    ts.iq_freq_mode = 4; ts.demod_mode_disable = DEMOD_CW_DISABLE | DEMOD_DIGI_DISABLE;
    set_cat_mode(CAT_M_CWR); CHECK(ts.dmod_mode == DEMOD_CW);    /* CW skipped by the Mode key only: the channel's CW */
    set_cat_mode(CAT_M_DIGI); CHECK(ts.dmod_mode == DEMOD_DIGI); /* DIGI the same */
    printf("test_modeset_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
