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
#define BAND_MODE_10 9
#define VFO_MEM_MODE_VFO_B 0x80
enum { VFO_A = 0, VFO_B = 1 };
enum { DigitalMode_None = 0, DigitalMode_RTTY = 1, DigitalMode_BPSK = 2, DigitalMode_Num_Modes };
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo bands[2] = { { 0 }, { 1 } };
static struct { uint8_t dmod_mode, digi_lsb, digital_mode, tune, txrx_mode, lsb_usb_auto_select, iq_freq_mode, vfo_mem_mode;
                uint16_t demod_mode_disable; uint32_t flags1, flags2; bool cw_lsb, ptt_req; const BandInfo *band; } ts;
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
static void RadioManagement_SetDemodMode(uint8_t d) { ts.dmod_mode = d; }
static bool is_vfo_b(void) { return (ts.vfo_mem_mode & VFO_MEM_MODE_VFO_B) != 0; }
/* the next three: UHSDR's digital mode box uses them off the PMR-171 only (the side it came from) */
__attribute__((unused)) static bool is_ssb(uint8_t d) { return d == DEMOD_LSB || d == DEMOD_USB; }
__attribute__((unused)) static bool RadioManagement_LSBActive(uint8_t d) { return d == DEMOD_LSB; }
static uint32_t RadioManagement_NextAlternativeDemodMode(uint32_t d) { return d; }
static void RadioManagement_MuteTemporarilyRxAudio(void) { }
static void incr_wrap_uint8(volatile uint8_t *p, uint8_t min, uint8_t max) { *p = *p >= max ? min : (uint8_t)(*p + 1u); }
void UiAction_ChangeDigitalMode(void);   /* UHSDR's digital mode box (ui_driver.c), real */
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
    /* review-333-3 L5: the digital mode box keyed, or with a PTT asked for, changes nothing (as Pmr171Menu_ModeSet):
     * from USB no DIGI, and in DIGI no new codec mid-carrier */
    for (int k = 0; k < 4; k++) {
        const uint8_t m0 = k & 1 ? DEMOD_DIGI : DEMOD_USB, d0 = k & 1 ? DigitalMode_RTTY : DigitalMode_None;
        ts.dmod_mode = m0; ts.digital_mode = d0; ts.digi_lsb = 0; sb_mem[UK_MD_RTTY] = 2u;
        ts.txrx_mode = k < 2 ? TRX_MODE_TX : TRX_MODE_RX; ts.ptt_req = k >= 2;
        UiAction_ChangeDigitalMode();
        CHECK(ts.dmod_mode == m0 && ts.digital_mode == d0 && ts.digi_lsb == 0);
    }
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = false;   /* not keyed: USB into RTTY, on RTTY's pick (LSB), as before */
    ts.dmod_mode = DEMOD_USB; ts.digital_mode = DigitalMode_None; ts.digi_lsb = 0;
    UiAction_ChangeDigitalMode();
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);
    /* the side pick ahead of a mode set: keyed, that set is refused (RadioManagement_SetDemodMode), so the side stays */
    ts.txrx_mode = TRX_MODE_TX; ts.digital_mode = DigitalMode_BPSK; ts.digi_lsb = 1;
    Pmr171ModeKey_DigiStart();
    CHECK(ts.digi_lsb == 1);
    ts.txrx_mode = TRX_MODE_RX;
    Pmr171ModeKey_DigiStart();
    CHECK(ts.digi_lsb == 0);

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
    printf("test_modeset_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
