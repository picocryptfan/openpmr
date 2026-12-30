/* sideband-free round 6 (#72, the 16 Dec review): the real Pmr171ModeKey_Set (pmr171_modekey_glue.c) with the
 * real dial table (uimodes.c), and the channel list's set_mode (pmr171_chanui_glue.c), cut out by the Makefile.
 * Only the user's pick changes a sideband: never UHSDR's side by frequency. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "uikeys.h"
#include "uimodes.h"
#include "uiapps.h"   /* side-lows: the FT8 tile's own rule (ua_ft8_end), real */
#include "sbflip.h"
#include "cat_proto.h"   /* sb-digi: CAT_M_DIGI, a channel record's mode (set_cat_mode) */
#include "cat_dispatch.h"   /* sb-pick: struct cat_rsel, stock CAT's and the link's mode rule */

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
#define MAX_BANDS 3
/* UHSDR's (ui_configuration.h, radio_management.h): its own LSB/USB auto-select, for the real one below */
#define AUTO_LSB_USB_ON 1
#define AUTO_LSB_USB_60M 2
#define USB_FREQ_THRESHOLD (10000000)
#define BAND_MODE_60 1
enum { VFO_A = 0, VFO_B = 1 };
enum { DigitalMode_None = 0, DigitalMode_Gone1, DigitalMode_RTTY, DigitalMode_BPSK, DigitalMode_Num_Modes };   /* radio_management.h: 1 was FreeDV */
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
typedef struct { uint8_t band_mode; } BandInfo;
static const BandInfo bands[3] = { { 0 }, { 1 }, { 2 } };   /* below 10 MHz, to 30 MHz, 6 m and up */
static struct { uint8_t dmod_mode, digi_lsb, digital_mode, tune, txrx_mode, ptt_req, lsb_usb_auto_select, iq_freq_mode, vfo_mem_mode;
                uint16_t demod_mode_disable; uint8_t cat_band_index, xlat, tx_audio_source; uint32_t flags1, flags2; bool cw_lsb; const BandInfo *band; } ts;
static struct { uint32_t tune_new, tune_old; } df;
enum { VFO_MAX = 2 };
typedef struct { uint32_t dial_value; uint16_t decod_mode, digital_mode; } VfoReg;
static struct { VfoReg band[MAX_BANDS]; } vfo[VFO_MAX];
static struct { uint8_t first_time; } nr_params;
static uint8_t sb_mem[UK_MODES];
static uint8_t sb_auto = UK_MODES, sb_auto_lsb;   /* #72: SSTV's start side, not a pick */
static uint32_t sb_old;                            /* sb-pick: modes with an older build's pick */
static uint8_t sb_hold = UK_MODES, sb_hold_lsb;   /* sb-pick: a side a program holds */
static bool sb_by_hand;   /* app-hand */
static uint8_t sb_oth, sb_oth_band;   /* side-lows */
static bool sb_oth_named;
static bool sb_prog;
static uint8_t last_heard = UK_MODES, last_dmod;  /* decoder-side: Now's last look */
static uint16_t pmr171_sb_keep[UK_SB_KEEP_IDS];   /* sb-poweroff: the picks saved with the settings */
static uint8_t voice_dm, voice_band = 0xFFu, sb_back;   /* decoder-side 2 */
#define NO_CHAN 0xFFFFu
static uint16_t on_chan = NO_CHAN, voice_ch = NO_CHAN;   /* dec-chan */
static uint8_t own_dec, own_voice, stop_owed, stop_dm;   /* stop-keyed */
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
static void Pmr171ChanUi_BandSlot(uint32_t *hz, uint8_t *dm, uint8_t *dg) { (void)hz; (void)dm; (void)dg; }   /* no channel here: the VFO's own already */
/* UHSDR's side by frequency, which its DIGI enable used under the LSB/USB auto-select: LSB below 10 MHz */
/* sideband-auto-2: the band list for band_to and UHSDR's auto-select: below 10 MHz band 0, else band 1 */
static const BandInfo *RadioManagement_GetBand(uint32_t hz) { return &bands[hz < 10000000u ? 0 : hz < 30000000u ? 1 : 2]; }
static const BandInfo *band_file(uint32_t hz) { return RadioManagement_GetBand(hz); }
static bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return false; }
static uint8_t Pmr171UiKeys_BandMode(uint32_t hz) { (void)hz; return DEMOD_USB; }
static void tune_to(uint64_t hz) { df.tune_new = (uint32_t)hz; }
static uk_state_t st = { .lo = 100000u, .hi = 500000000u };
static bool ready = true;
uint32_t Pmr171ModeKey_SsbSide(uint32_t hz);
uint16_t Pmr171ModeKey_SideAt(unsigned h, uint16_t dm, uint32_t hz);
uint16_t Pmr171ModeKey_BandDemod(uint16_t dm, uint32_t hz);
uint16_t Pmr171ModeKey_SwapDemod(uint16_t dm, uint32_t hz);
uint16_t Pmr171ModeKey_BandSide(unsigned h, uint16_t dm, uint32_t hz);   /* ssb-band-side */
uint16_t Pmr171ModeKey_BandNew(uint16_t dm, uint32_t hz);
bool RadioManagement_ModeNeedsTranslation(uint8_t mode);   /* the real one, cut out by the Makefile */
/* am-fm-translation: as the real setter (test_ft817mode runs that one) */
static void RadioManagement_SetDemodMode(uint8_t d)
{
    if (RadioManagement_ModeNeedsTranslation(d) && ts.iq_freq_mode == FREQ_IQ_CONV_MODE_OFF) ts.iq_freq_mode = FREQ_IQ_CONV_MODE_DEFAULT;
    ts.dmod_mode = d;
}
static bool is_vfo_b(void) { return (ts.vfo_mem_mode & VFO_MEM_MODE_VFO_B) != 0; }
typedef uint8_t vfo_name_t;
static vfo_name_t get_active_vfo(void) { return is_vfo_b() ? VFO_B : VFO_A; }
/* the next three: UHSDR's digital mode box uses them off the PMR-171 only (the side it came from) */
__attribute__((unused)) static bool is_ssb(uint8_t d) { return d == DEMOD_LSB || d == DEMOD_USB; }
__attribute__((unused)) static bool RadioManagement_LSBActive(uint8_t d) { return d == DEMOD_LSB; }
/* sb-rtty: the real RadioManagement_NextAlternativeDemodMode (the SIDEBAND action), and what its other cases use */
enum { SAM_SIDEBAND_BOTH = 0, SAM_SIDEBAND_LSB, SAM_SIDEBAND_USB, SAM_SIDEBAND_STEREO, SAM_SIDEBAND_MAX };
static struct { uint8_t sam_sideband; } ads;
static bool fm5;
static bool RadioManagement_FmDevIs5khz(void) { return fm5; }
static void RadioManagement_FmDevSet5khz(bool on) { fm5 = on; }
void Pmr171ModeKey_DigiFlip(void);
uint32_t RadioManagement_NextAlternativeDemodMode(uint32_t loc_mode);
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

static uint32_t HAL_GetTick(void) { return 0; }   /* ft8-stall-4: Pmr171ModeKey_Set's timing (mk_set is the body) */
static struct { uint32_t mode_set_ms, demod_ms, freq_set_ms, mode_set_n, demod_n, freq_set_n; } pmr171_linkdiag;
static void Pmr171LinkDiag_Span(volatile uint32_t *max, volatile uint32_t *n, uint32_t t0) { (void)max; (void)t0; (*n)++; }

void Pmr171ModeKey_NotPick(uint16_t ch);
void Pmr171ModeKey_Poll(void);
void Pmr171ModeKey_SbLoad(void);   /* sb-pick: a restart */
int Pmr171ModeKey_Set(unsigned m);
#include RM_FN
#include MKG_FN
#include CHUIG_FN
#include UID_FN
#include UKG_FN
#include UMG_FN   /* pmr171_uimodes_glue.c's mode_now and Pmr171UiModes_Side */
/* sb-pick: a program's own routes as written: stock CAT's sets (pmr171_cat_glue.c), the link's mode set (ModeApply) and the
 * FT-817 set (cat_driver.c: frequency, mode, VFO toggle, the VFO select written to its EEPROM). No channel here
 * (test_chanui_keyed has those) */
#define PMR171_REMOTE_MODE 0u
#define PMR171_REMOTE_BAND 0xFFFFFFFFu
#define BAND_MODE_160 16
#define BAND_MODE_4 10   /* stock-gaps: 0x1D 14 to 16 */
#define BAND_MODE_2200 14
#define BAND_MODE_630 15
#define FLAGS1_CAT_IN_SANDBOX 0x01u
#define TX_AUDIO_DIGIQ 3
#define PMR171_CAT 1
static bool Pmr171PttStop_OnAir(void) { return ts.txrx_mode == TRX_MODE_TX; }
static int Pmr171ChanUi_RemoteSet(uint32_t hz) { (void)hz; return 0; }
static void Pmr171ChanUi_RemoteApply(void) { }
static void Pmr171ChanUi_RemoteB(uint32_t hz, bool split) { (void)hz; (void)split; }
static bool Pmr171ChanUi_SplitSet(void) { return false; }
static uint32_t freq_delta(void) { return 0; }
static uint32_t AudioDriver_GetTranslateFreq(void) { return 0; }
static void sandbox_note(void) { }
static VfoReg *other_vfo(void) { return &vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode]; }
static void UiAction_ToggleVfoAB(void)   /* ui_driver.c's, off a channel */
{
    if (ts.txrx_mode == TRX_MODE_TX) return;
    df.tune_old = df.tune_new;
    RadioManagement_ToggleVfoAB();
    UiDriver_SetDemodMode(ts.dmod_mode);
}
#include CAT_FN
enum { FT817_SET_FREQ = 0x01, FT817_MODE_SET = 0x07, FT817_TOGGLE_VFO = 0x81 };
static struct { uint8_t req[4]; } ft817;
static uint8_t resp[5];
typedef unsigned long po_ulong;
static void ft817_cmd(uint8_t cmd)
{
    int bc = 0;
#define ulong po_ulong
    switch (cmd)
    {
#include FT_FN
    default: break;
    }
#undef ulong
    (void)bc;
}
static bool ft817_ee_vfo(uint8_t v)
{
    uint8_t data_p[1] = { v };
    bool retval = false;
    switch (0x55)
    {
#include FTEE_FN
    default: break;
    }
    return retval;
}
#undef PMR171_CAT

static void reset(uint8_t region, uint32_t hz)
{
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    sb_auto = last_heard = UK_MODES; last_dmod = 0; voice_band = 0xFFu; stop_owed = 0; ts.ptt_req = 0; on_chan = voice_ch = NO_CHAN; own_dec = own_voice = 0;
    for (unsigned i = 0; i < UM_DIAL_ROWS; i++) dial_mem[i] = 0;
    for (unsigned i = 0; i < UM_DIAL_KEEP_IDS; i++) pmr171_dial_keep[i] = 0;
    dial_restored = 1;
    pmr171_ft8_mode = pmr171_decoder = 0;
    pmr171_region = region;
    ts.dmod_mode = DEMOD_USB; ts.digi_lsb = 0; ts.digital_mode = DigitalMode_None; ts.cw_lsb = false;
    ts.tune = 0; ts.txrx_mode = TRX_MODE_RX;
    ts.lsb_usb_auto_select = 1; ts.demod_mode_disable = 0; ts.flags1 = ts.flags2 = 0; ts.iq_freq_mode = 1;
    ts.vfo_mem_mode = 0; ts.band = &bands[0]; ts.cat_band_index = 255;
    df.tune_new = df.tune_old = hz;
}

/* sb-pick (28 Dec 2026): a side set by hand is kept on every band only when it isn't the recommended one at that dial.
 * sbp_*: a band key (the band's memory in the same mode), a typed frequency, the mode left and set again, a restart */
static void sbp_store(void) { for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) pmr171_sb_keep[i] = 0; }
static void sbp_key(uint32_t hz)
{
    const uint8_t b = RadioManagement_GetBand(hz)->band_mode;
    vfo[0].band[b].dial_value = hz; vfo[0].band[b].decod_mode = ts.dmod_mode; vfo[0].band[b].digital_mode = ts.digital_mode;
    band_to(hz, false);
}
static void sbp_restart(void)
{
    uint16_t keep[UK_SB_KEEP_IDS];
    memcpy(keep, pmr171_sb_keep, sizeof keep);
    for (unsigned i = 0; i < UK_MODES; i++) sb_mem[i] = 0;
    sb_auto = last_heard = UK_MODES;
    Pmr171ModeKey_SbLoad();
    CHECK(memcmp(keep, pmr171_sb_keep, sizeof keep) == 0);   /* nothing written at the start */
}
static int sbp_side(unsigned m) { return Pmr171ModeKey_Now() == m ? sb_now(m) : -2; }
static void sbp_flip(int way, unsigned m, int lsb)   /* the MODE key or its row; else UHSDR's SIDEBAND action, not looked at after */
{
    if (sb_now(m) == lsb) return;
    if (way) UiDriver_ChangeToNextDemodMode(true);
    else CHECK(Pmr171ModeKey_Set(lsb ? UK_MD_LSB : UK_MD_USB) == 1);
}
/* every mode with a side, over the bands, by every way to flip and to move, with up to two flips: the modes with one
 * recommended side against the rule before sb-pick (any flip kept), SSTV and RTTY against the new one */
static void sbp_all(void)
{
    static const uint32_t at[] = { 3700000u, 7100000u, 14100000u, 21200000u, 50300000u };
    unsigned n = 0, bad = 0, bad2 = 0;
    for (unsigned m = 0; m < UK_MODES; m++) {
        if (!uk_sb_mode(m) || m == UK_MD_FDV) continue;
        const bool by_band = m == UK_MD_SSTV || m == UK_MD_RTTY;
        for (unsigned c = 0; c < 5u * 5u * 5u * 3u * 3u * 2u * 4u; c++) {
            unsigned x = c;
            const uint32_t hz[3] = { at[x % 5u], at[x / 5u % 5u], at[x / 25u % 5u] };
            x /= 125u;
            const int pick[2] = { (int)(x % 3u) - 1, (int)(x / 3u % 3u) - 1 };   /* -1 none, 0 USB, 1 LSB */
            x /= 9u;
            const int way = (int)(x % 2u);
            const unsigned move = x / 2u;
            reset(UM_RG_ITU2, hz[0]); sbp_store(); ts.band = RadioManagement_GetBand(hz[0]);
            (void)Pmr171ModeKey_Set(m);
            int kept = -1;   /* the rule's own memory */
            for (unsigned i = 0; i < 3; i++) {
                if (sb_now(m) < 0) break;   /* DSC on VHF is FM: no side */
                const int want = kept >= 0 ? kept : uk_sb_rec(m, df.tune_new) == 1;
                n++;
                if (sbp_side(m) != want) { bad++; bad2 += !by_band; if (bad < 6u) printf("sb-pick: mode %u combination %u step %u: side %d, not %d\n", m, c, i, sb_now(m), want); break; }
                if (i == 2) break;
                if (pick[i] >= 0 && pick[i] != want) {
                    kept = by_band && uk_sb_rec(m, df.tune_new) == pick[i] ? -1 : pick[i];
                    sbp_flip(way, m, pick[i]);
                }
                if (move == 0) sbp_key(hz[i + 1]);
                else if (move == 1) band_to(hz[i + 1], true);
                else if (move == 2) { CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1); band_to(hz[i + 1], true); (void)Pmr171ModeKey_Set(m); }
                else { (void)Pmr171ModeKey_Now(); band_to(hz[i + 1], true); sbp_restart(); }
            }
        }
    }
    CHECK(n > 100000u && bad == 0 && bad2 == 0);
    printf("sb-pick: %u sides looked at, %u wrong, %u of them in the modes with one recommended side\n", n, bad, bad2);
    /* the modes with no kept side: voice on its own or the band's, CW, AM, FM, APRS as set, and never a pick */
    static const unsigned none[] = { UK_MD_LSB, UK_MD_USB, UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_APRS };
    for (unsigned k = 0; k < sizeof none / sizeof none[0]; k++)
        for (unsigned c = 0; c < 50u; c++) {
            const unsigned m = none[k];
            const uint32_t a = at[c % 5u], b = at[c / 5u % 5u];
            reset(UM_RG_ITU2, a); sbp_store(); ts.band = RadioManagement_GetBand(a);
            (void)Pmr171ModeKey_Set(m);
            const uint8_t dm = ts.dmod_mode, was = ts.band->band_mode;
            if (c / 25u) sbp_key(b); else band_to(b, true);
            const bool voice = m == UK_MD_LSB || m == UK_MD_USB;
            const uint8_t want = voice && was != ts.band->band_mode ? (uint8_t)(uk_sb_rec(UK_MD_USB, b) == 1 ? DEMOD_LSB : DEMOD_USB) : dm;
            CHECK(ts.dmod_mode == want && !ts.cw_lsb && (voice || Pmr171ModeKey_Now() == m));
            for (unsigned i = 0; i < UK_MODES; i++) CHECK(sb_mem[i] == 0);
        }
}
static void sbp_start(unsigned m, uint32_t hz)
{
    reset(UM_RG_ITU2, hz); sbp_store(); ts.band = RadioManagement_GetBand(hz);
    (void)Pmr171ModeKey_Set(m);
    df.tune_new = hz;
}
/* app-hand: the link's sets made by a person in the app, as set_state makes them (test_setstate_glue: in this order) */
static void app_side(unsigned m, int lsb, int by)
{
    Pmr171ModeKey_Hand(by);
    UiDriver_SetDemodMode(sb_set(m, lsb));   /* as Pmr171Cat_ModeApply, which ends on ProgSide */
    Pmr171ModeKey_ProgSide();
    Pmr171ModeKey_Hand(0);
}
static void app_band(uint32_t hz, int by) { Pmr171ModeKey_Hand(by); Pmr171UiKeys_TuneBand(hz); Pmr171ModeKey_Hand(0); }
static void app_dial(uint32_t hz) { Pmr171ModeKey_Hand(1); Pmr171UiKeys_TuneDial(hz); Pmr171ModeKey_Hand(0); }
/* the same taps on the radio's keys and in the app, in every mode with a side: the side and what is kept agree at each step */
static void app_hand_all(void)
{
    static const uint32_t dial[] = { 3845000u, 7171000u, 5400000u, 14230000u, 50300000u };
    unsigned n = 0, bad = 0;
    for (unsigned m = 0; m < UK_MODES; m++) {
        if (uk_sb_kind(m) == UK_SB_NONE) continue;
        for (unsigned c = 0; c < 5u * 5u * 5u * 9u; c++) {
            int seen[2][3]; uint8_t kept[2][3];
            const uint32_t hz[3] = { dial[c % 5u], dial[c / 5u % 5u], dial[c / 25u % 5u] };
            const unsigned f[2] = { c / 125u % 3u, c / 375u };   /* LSB, USB or no tap before each band */
            for (int app = 0; app < 2; app++) {
                sbp_start(m, hz[0]);
                for (unsigned i = 0; i < 2u; i++) {
                    if (f[i] < 2u && sb_now(m) >= 0) { if (!app)   /* DSC on VHF is FM: the app shows no side to tap */
                        sbp_flip(0, m, f[i] == 0u); else if (sb_now(m) != (int)(f[i] == 0u)) app_side(m, f[i] == 0u, 1); }
                    if (app) app_band(hz[i + 1], 1); else band_to(hz[i + 1], true);
                    seen[app][i] = sbp_side(m); kept[app][i] = sb_mem[m];
                }
                sbp_restart(); seen[app][2] = sbp_side(m); kept[app][2] = sb_mem[m];
            }
            n++;
            if (memcmp(seen[0], seen[1], sizeof seen[0]) || memcmp(kept[0], kept[1], sizeof kept[0])) bad++;
        }
    }
    CHECK(n >= 9000u && bad == 0);
    printf("app-hand: %u runs of taps, %u not as the radio's keys\n", n, bad);
}
static void app_hand_tests(void)
{
    app_hand_all();
    /* the fault: LSB tapped on 80 m, then the 20 m band; and a program that does the same keeps its LSB */
    for (int by = 0; by < 2; by++) {
        sbp_start(UK_MD_SSTV, 3845000u);
        app_side(UK_MD_SSTV, 0, by); app_side(UK_MD_SSTV, 1, by);
        app_band(14230000u, by); CHECK(sbp_side(UK_MD_SSTV) == !by && sb_mem[UK_MD_SSTV] == 0u);
        sbp_start(UK_MD_RTTY, 14080000u);
        app_side(UK_MD_RTTY, 0, by); app_side(UK_MD_RTTY, 1, by);
        app_band(50300000u, by); CHECK(sbp_side(UK_MD_RTTY) == !by && sb_mem[UK_MD_RTTY] == 0u);
    }
    for (int by = 0; by < 2; by++) {   /* voice: the new band's side after either, as before */
        sbp_start(UK_MD_LSB, 3845000u);
        app_side(UK_MD_USB, 0, by); ts.dmod_mode = DEMOD_LSB; app_band(14230000u, by); CHECK(ts.dmod_mode == DEMOD_USB);
        app_band(7171000u, by); CHECK(ts.dmod_mode == DEMOD_LSB);
    }
    /* a program's held side: a frequency typed in the app ends it, as the keypad does; the app's dial, as the knob, moves
     * no side, and leaves it to the program */
    sbp_start(UK_MD_SSTV, 7171000u);
    app_side(UK_MD_SSTV, 0, 0); app_side(UK_MD_SSTV, 1, 0);
    app_dial(7172000u); CHECK(df.tune_new == 7172000u && sbp_side(UK_MD_SSTV) == 1);
    app_band(14230000u, 0); CHECK(sbp_side(UK_MD_SSTV) == 1);
    app_dial(14231000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    app_band(7171000u, 1); app_band(14230000u, 1); CHECK(sbp_side(UK_MD_SSTV) == 0);
    /* LSB against the rule is a pick by either hand, kept on every band */
    app_side(UK_MD_SSTV, 1, 1); CHECK(sb_mem[UK_MD_SSTV] == 2u);
    app_band(50300000u, 1); CHECK(sbp_side(UK_MD_SSTV) == 1);
}
/* a program's routes: 0 stock CAT (Hamlib's PMR-171 driver, WSJT-X), 1 the FT-817 set, 2 the link's STATE_SET */
static void prog_name(int route, unsigned m, int lsb)
{
    if (route == 0) { const uint8_t c = lsb ? CAT_M_LSB : CAT_M_USB; glue_set_mode(is_vfo_b() ? 0xFFu : c, is_vfo_b() ? c : 0xFFu); }
    else if (route == 1) { ft817.req[0] = lsb ? 0u : 1u; ft817_cmd(FT817_MODE_SET); }
    else {
        struct cat_rsel s;
        Pmr171Cat_ModeNow(ts.dmod_mode, &s);
        if (uk_sb_kind(m) == UK_SB_DIGI) { s.mode = CAT_RM_DIGI; s.digi_lsb = (uint8_t)lsb; } else s.mode = lsb ? CAT_RM_LSB : CAT_RM_USB;
        if (ts.txrx_mode != TRX_MODE_TX) (void)Pmr171Cat_ModeApply(&s, 1);
    }
}
static void prog_freq(int route, uint32_t hz)
{
    if (route == 0) glue_set_freq(is_vfo_b() ? 0 : hz, is_vfo_b() ? hz : 0);
    else if (route == 1) {
        uint32_t t = hz / 10u;
        for (int i = 3; i >= 0; i--) { ft817.req[i] = (uint8_t)((t / 10u % 10u) << 4 | t % 10u); t /= 100u; }
        ft817_cmd(FT817_SET_FREQ);
    } else if (ts.txrx_mode != TRX_MODE_TX) Pmr171UiKeys_TuneBand(hz);
}
static void prog_swap(int route, int how)
{
    if (route == 0) glue_select_vfo(!is_vfo_b());
    else if (how) ft817_cmd(FT817_TOGGLE_VFO);
    else CHECK(ft817_ee_vfo(is_vfo_b() ? 0x80u : 0x81u) || ts.txrx_mode == TRX_MODE_TX);
}
static const uint32_t prog_dial[4] = { 3845000u, 5357000u, 14230000u, 50300000u };
static void prog_vfos(void)
{
    static const uint32_t hz[2][3] = { { 7100000u, 14100000u, 50200000u }, { 7171000u, 21340000u, 50110000u } };
    for (unsigned v = 0; v < 2; v++) for (unsigned b = 0; b < 3u; b++) vfo[v].band[b] = (VfoReg){ hz[v][b], DEMOD_USB, DigitalMode_None };
    cat_kept = cat_kept_m[0] = cat_kept_m[1] = 0; ts.vfo_mem_mode = 0;
}
/* every order of four sets by a program: the side it named last stays until the end, on any route; before it names one, the
 * band's own. Then a band key by hand: the pick, else the band's own */
static void prog_all(void)
{
    unsigned n = 0, bad = 0, lost = 0;
    for (int route = 0; route < 3; route++)
        for (unsigned k = 0; k < (route == 2 ? 2u : 1u); k++) {
            const unsigned m = k ? UK_MD_RTTY : UK_MD_SSTV;
            for (unsigned c = 0; c < 4u * 8u * 8u * 8u * 8u * 2u; c++) {
                unsigned x = c / 4u;
                sbp_start(m, prog_dial[c % 4u]); prog_vfos();
                int side = uk_sb_rec(m, df.tune_new) == 1, held = 0, mem = -1, ok = 1;
                for (unsigned i = 0; i < 4u && ok; i++, x /= 8u) {
                    const unsigned op = x % 8u;
                    const uint8_t b0 = ts.band->band_mode;
                    int again = 0;   /* the mode starts again where it lands */
                    if (op < 2u) {
                        const int s = (int)op;
                        if (s != side) mem = uk_sb_rec(m, df.tune_new) == s ? -1 : s;
                        prog_name(route, m, s); side = s; held = 1;
                    } else if (op < 6u) { prog_freq(route, prog_dial[op - 2u]); again = ts.band->band_mode != b0; }
                    else if (route == 2) continue;   /* the link's VFO_CTL is the app's key */
                    else if (route == 0 && op == 7u) { glue_set_band((uint8_t)(1u + (b0 + 1u) % 3u)); again = 1; }
                    else { prog_swap(route, op == 6u); again = 1; }
                    if (again && !held) side = uk_sb_rec(m, df.tune_new) == 1;
                    ok = (x / 8u % 2u ? sbp_side(m) : sb_now(m)) == side;
                    lost += !ok && held;
                    if (!ok && bad < 4u) printf("a program: route %d combination %u step %u: side %d, not %d\n", route, c, i, sb_now(m), side);
                }
                const uint32_t to = prog_dial[ts.band->band_mode == 0 ? 2u : 0u];
                vfo[get_active_vfo()].band[RadioManagement_GetBand(to)->band_mode] = (VfoReg){ to, ts.dmod_mode, ts.digital_mode };
                if (c >= 4u * 4096u) band_to(to, false); else band_to(to, true);
                n++; bad += !ok || sbp_side(m) != (mem >= 0 ? mem : uk_sb_rec(m, to) == 1) || sb_mem[m] != (mem < 0 ? 0u : mem ? 2u : 1u);
            }
        }
    CHECK(n > 100000u && bad == 0);
    printf("a program's sets: %u orders, %u wrong, %u of them its named side lost\n", n, bad, lost);
}
/* side-lows: Hamlib's PMR-171 driver, both VFOs' modes in each frame, the one it doesn't set as it last knew it (ham). The side
 * it names for a VFO, the other one too, is that VFO's at every swap, on the band it was named on */
static uint8_t cat_reads(int b);
static uint8_t ham[2];
static void ham_read(void) { const uint8_t a = cat_reads(0), b = cat_reads(1); ham[0] = a; ham[1] = b; }
static void ham_name(int v, int lsb) { ham[v] = lsb ? CAT_M_LSB : CAT_M_USB; glue_set_mode(ham[0], ham[1]); }
static void ham_all(void)
{
    unsigned n = 0, bad = 0, named = 0;
    for (unsigned c = 0; c < 4u * 9u * 9u * 9u * 9u * 9u; c++) {
        unsigned x = c / 4u;
        sbp_start(UK_MD_SSTV, prog_dial[c % 4u]); prog_vfos();
        for (unsigned b = 0; b < 3u; b++) vfo[1].band[b].decod_mode = c % 3u ? DEMOD_USB : DEMOD_LSB;
        ham_read();
        int told[2] = { -1, -1 }, ok = 1;   /* the side named for each VFO, where the frame can tell it from one sent along */
        for (unsigned i = 0; i < 5u && ok; i++, x /= 9u) {
            const unsigned op = x % 9u;
            const int on = is_vfo_b();
            if (op < 4u) {
                const int v = (int)(op >> 1), s = (int)(op & 1u);
                const uint8_t code = s ? CAT_M_LSB : CAT_M_USB;
                const bool tells = v == on || (ham[v] != code && cat_reads(v) != code);
                ham_name(v, s);
                if (tells) told[v] = s;
            } else if (op == 4u) ham_read();
            else if (op < 7u) glue_select_vfo(op == 6u);
            else {
                const uint8_t b0 = ts.band->band_mode;
                prog_freq(0, prog_dial[op == 7u ? 0u : 2u]);
                if (ts.band->band_mode != b0) told[!on] = -1;   /* each band has its own other VFO */
            }
            const int v = is_vfo_b();
            named += told[v] >= 0;
            ok = told[v] < 0 || sbp_side(UK_MD_SSTV) == told[v];
            if (!ok && bad < 4u) printf("Hamlib's frames: combination %u step %u: VFO %c on side %d, named %d\n", c, i, 'A' + v, sb_now(UK_MD_SSTV), told[v]);
        }
        n++; bad += !ok;
    }
    CHECK(n > 200000u && named > 100000u && bad == 0);
    printf("Hamlib's frames: %u orders, %u looks at a named side, %u wrong\n", n, named, bad);
}
static void ham_tests(void)
{
    ham_all();
    /* the review's case: SSTV, A on 14.230 USB, B on 14.100: B named USB as it was, then LSB, then selected; and back */
    sbp_start(UK_MD_SSTV, 14230000u); ts.band = &bands[1]; prog_vfos(); ham_read();
    ham_name(1, 0); ham_name(1, 1); CHECK(sbp_side(UK_MD_SSTV) == 0);
    CHECK(cat_reads(1) == CAT_M_LSB); glue_select_vfo(true); CHECK(sbp_side(UK_MD_SSTV) == 1 && cat_reads(1) == CAT_M_LSB);
    glue_select_vfo(false); CHECK(sbp_side(UK_MD_SSTV) == 0);
    glue_select_vfo(true); CHECK(sbp_side(UK_MD_SSTV) == 1);
    prog_freq(0, 50300000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 0u);   /* and held over its moves */
    /* B's side only sent along, as it was, is none named for B: the side held stays over the swap, as it did */
    sbp_start(UK_MD_SSTV, 14230000u); ts.band = &bands[1]; prog_vfos(); ham_read(); ham_name(0, 1);
    glue_select_vfo(true); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* finding 3: the mode set after a band move, B's sent along from the band before: A's side in use is held */
    sbp_start(UK_MD_SSTV, 14230000u); ts.band = &bands[1]; prog_vfos(); vfo[1].band[1].decod_mode = DEMOD_LSB; ham_read();
    prog_freq(0, 7171000u); ham_name(0, 1); prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* what ends a side named for B: a hand's band key, a mode picked, a channel, a hand's swap, another band; keyed, nothing moves */
    for (int how = 0; how < 10; how++) {
        sbp_start(UK_MD_SSTV, 14230000u); ts.band = &bands[1]; prog_vfos(); ham_read();
        if (how == 9) ham_name(0, 1);
        ham_name(1, 1);
        if (how == 8) { vfo[1].band[2].decod_mode = DEMOD_LSB; prog_freq(0, 50300000u); }   /* that band's B is on LSB by itself */
        if (how == 9) vfo[1].band[1].decod_mode = DEMOD_USB;   /* set since: A's side held stays, as with none named */
        if (how == 0) { sbp_key(3845000u); sbp_key(14230000u); vfo[1].band[1].decod_mode = DEMOD_LSB; }
        if (how == 1) { (void)Pmr171ModeKey_Set(UK_MD_FM); (void)Pmr171ModeKey_Set(UK_MD_SSTV); }
        if (how == 2) { Pmr171ModeKey_NotPick(3); Pmr171ModeKey_NotPick(NO_CHAN); }
        if (how == 3) { UiAction_ToggleVfoAB(); CHECK(is_vfo_b() && sbp_side(UK_MD_SSTV) == 0); UiAction_ToggleVfoAB(); }
        if (how == 4) prog_freq(0, 50300000u);
        if (how == 5) vfo[1].band[1].decod_mode = DEMOD_USB;   /* A=B, or anything else that set B since */
        if (how == 6) { ts.txrx_mode = TRX_MODE_TX; ham_name(1, 0); glue_select_vfo(true); CHECK(!is_vfo_b() && sbp_side(UK_MD_SSTV) == 0 && cat_reads(1) == CAT_M_LSB); ts.txrx_mode = TRX_MODE_RX; }
        glue_select_vfo(true); CHECK(is_vfo_b() && sbp_side(UK_MD_SSTV) == (how == 6 || how == 7 || how == 9));
    }
    /* a person's side picked after a program named B's, by the MODE key, UHSDR's SIDEBAND (the last one not looked at yet) or a tap in the
     * app: at the program's swap the person's counts, a pick kept or the recommended side back; named after it, the program's */
    for (int by = 0; by < 3; by++) for (int b = 0; b < 2; b++) for (int twice = 0; twice < 2; twice++) for (int after = 0; after < 2; after++) {
        const uint8_t was = b ? DEMOD_USB : DEMOD_LSB;
        sbp_start(UK_MD_SSTV, 14230000u); ts.band = &bands[1]; prog_vfos(); vfo[1].band[1].decod_mode = was; ham_read(); ham_name(1, b);
        for (int k = 0; k <= twice; k++) { if (k) (void)Pmr171ModeKey_Now(); if (by < 2) sbp_flip(by, UK_MD_SSTV, !sb_now(UK_MD_SSTV)); else app_side(UK_MD_SSTV, !sb_now(UK_MD_SSTV), 1); }
        if (after) { vfo[1].band[1].decod_mode = was; ham_read(); ham_name(1, b); }
        glue_select_vfo(true);
        CHECK(is_vfo_b() && sbp_side(UK_MD_SSTV) == (after ? b : !twice) && sb_mem[UK_MD_SSTV] == (twice ? 0u : 2u));
    }
    /* the band moved and back by the program: B of that band is still the one it named */
    sbp_start(UK_MD_SSTV, 14230000u); ts.band = &bands[1]; prog_vfos(); ham_read(); ham_name(1, 1);
    prog_freq(0, 50300000u); prog_freq(0, 14230000u); glue_select_vfo(true); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* voice, and a mode with no side: the VFO's own as stored, nothing held */
    sbp_start(UK_MD_LSB, 14230000u); ts.band = &bands[1]; prog_vfos(); ham_read(); ham_name(1, 0); ham_name(1, 1);
    glue_select_vfo(true); CHECK(ts.dmod_mode == DEMOD_LSB && sb_hold == UK_MODES);
    /* an FT-817 mode the radio refuses names no side: the one in use isn't held */
    sbp_start(UK_MD_SSTV, 7171000u); prog_vfos(); ft817.req[0] = 5u; ft817_cmd(FT817_MODE_SET);
    CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_hold == UK_MODES); prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0);
}
static void prog_tests(void)
{
    prog_all();
    ham_tests();
    /* keyed, no route moves the side */
    for (int route = 0; route < 3; route++) for (int lsb = 0; lsb < 2; lsb++) {
        sbp_start(UK_MD_SSTV, 7171000u); prog_vfos(); prog_name(route, UK_MD_SSTV, lsb);
        ts.txrx_mode = TRX_MODE_TX;
        prog_name(route, UK_MD_SSTV, !lsb); CHECK(sb_now(UK_MD_SSTV) == lsb);
        if (route < 2) { prog_swap(route, 0); prog_swap(route, 1); }
        if (route == 0) glue_set_band(2);
        CHECK(sbp_side(UK_MD_SSTV) == lsb && !is_vfo_b() && ts.band == &bands[0]);
        ts.txrx_mode = TRX_MODE_RX;
        prog_freq(route, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == lsb);
    }
    /* no side named: stock CAT's DIGI, and Hamlib's set of the other VFO's mode with this one's sent along */
    sbp_start(UK_MD_RTTY, 14080000u); prog_vfos();
    glue_set_mode(CAT_M_DIGI, 0xFFu); prog_freq(0, 50300000u); CHECK(sbp_side(UK_MD_RTTY) == 0);
    sbp_start(UK_MD_SSTV, 14230000u); prog_vfos();
    glue_set_mode(CAT_M_USB, CAT_M_LSB); prog_freq(0, 7171000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* a hand's side is never held for a program: tapped in the app, new or in use already; flipped at the radio */
    for (int how = 0; how < 3; how++) {
        sbp_start(UK_MD_SSTV, 7171000u); prog_vfos();
        if (how == 0) { app_side(UK_MD_SSTV, 0, 1); app_side(UK_MD_SSTV, 1, 1); }
        else if (how == 1) app_side(UK_MD_SSTV, 1, 1);
        else { prog_name(0, UK_MD_SSTV, 1); sbp_flip(0, UK_MD_SSTV, 0); sbp_flip(0, UK_MD_SSTV, 1); }
        prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 0u);
    }
    /* a channel ends the hold, and so does the VFO's own coming back; a program's own move off the channel doesn't */
    for (int how = 0; how < 3; how++) {
        sbp_start(UK_MD_SSTV, 7171000u); prog_vfos(); prog_name(0, UK_MD_SSTV, 1);
        if (how == 0) { Pmr171ModeKey_NotPick(3); Pmr171ModeKey_Prog(1); }
        if (how == 2) Pmr171ModeKey_Prog(1);
        Pmr171ModeKey_NotPick(NO_CHAN); Pmr171ModeKey_Prog(0);
        prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == (how == 2));
        sbp_key(3845000u); sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0);
    }
    sbp_start(UK_MD_SSTV, 7171000u); prog_vfos(); prog_name(0, UK_MD_SSTV, 1);   /* recalled inside a program's set: a channel all the same */
    Pmr171ModeKey_Prog(1); Pmr171ModeKey_NotPick(3); Pmr171ModeKey_Prog(0);
    prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0);
    /* a side named on a channel, in use there and not the user's pick, leaves the pick as it is */
    sbp_start(UK_MD_SSTV, 14230000u); prog_vfos(); sbp_flip(0, UK_MD_SSTV, 1);
    ts.dmod_mode = DEMOD_USB; Pmr171ModeKey_NotPick(3); prog_name(0, UK_MD_SSTV, 0);
    prog_freq(0, 3845000u); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 2u);
    prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 2u);
    sbp_key(3845000u); sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* the user's flip not looked at yet goes by the dial it was made at, not the one a program moves to in the same band */
    sbp_start(UK_MD_SSTV, 7171000u); prog_vfos();
    UiDriver_ChangeToNextDemodMode(true); prog_freq(0, 5357000u); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 1u);
    /* an older build's pick: flipped and picked again it is this build's, kept past 80 m */
    sbp_start(UK_MD_SSTV, 14230000u); sb_mem[UK_MD_SSTV] = 2u; uk_sb_keep(pmr171_sb_keep, sb_mem); sbp_restart();
    sbp_flip(0, UK_MD_SSTV, 0); sbp_flip(0, UK_MD_SSTV, 1);
    sbp_key(3845000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 2u);
    sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* one a program names stays over the program's moves, also past the band where the pick itself ends */
    sbp_start(UK_MD_SSTV, 14230000u); prog_vfos(); sb_mem[UK_MD_SSTV] = 2u; uk_sb_keep(pmr171_sb_keep, sb_mem); sbp_restart();
    prog_name(0, UK_MD_SSTV, 1); prog_freq(0, 3845000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 0u);
    prog_freq(0, 14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    sbp_key(3845000u); sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0);
    /* and another mode's pick saved meanwhile doesn't make it this build's: it ends on 80 m, after a restart too */
    sbp_start(UK_MD_SSTV, 14230000u); sb_mem[UK_MD_SSTV] = 2u; uk_sb_keep(pmr171_sb_keep, sb_mem); sbp_restart();
    (void)Pmr171ModeKey_Set(UK_MD_RTTY); sbp_flip(0, UK_MD_RTTY, !sb_now(UK_MD_RTTY)); CHECK(sb_mem[UK_MD_RTTY] != 0u);
    sbp_restart(); (void)Pmr171ModeKey_Set(UK_MD_SSTV); df.tune_new = 14230000u; ts.band = &bands[1];
    CHECK(sbp_side(UK_MD_SSTV) == 1);
    sbp_key(3845000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 0u);
    sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0);
}
static void sb_pick_tests(void)
{
    sbp_all();
    app_hand_tests();
    prog_tests();
    /* the fault: LSB and USB compared on 80 m, then 14.230: USB, after a restart too */
    sbp_start(UK_MD_SSTV, 3845000u);
    CHECK(sbp_side(UK_MD_SSTV) == 1);
    sbp_flip(0, UK_MD_SSTV, 0); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 1u);
    sbp_flip(0, UK_MD_SSTV, 1); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 0u);
    sbp_restart(); CHECK(sbp_side(UK_MD_SSTV) == 1);
    sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 0u);
    /* a pick against the rule holds where it is the recommended side, looked at there, and through a restart there */
    sbp_flip(0, UK_MD_SSTV, 1); CHECK(sb_mem[UK_MD_SSTV] == 2u);
    sbp_key(3845000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 2u);
    sbp_restart(); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 2u);
    sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    sbp_flip(1, UK_MD_SSTV, 0); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 0u);   /* and USB there ends it */
    /* set and not looked at before the band key: by the dial it was set at, not the new band's */
    sbp_flip(1, UK_MD_SSTV, 1); sbp_key(3845000u); CHECK(sb_mem[UK_MD_SSTV] == 2u);
    sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
    /* an older build's saved LSB (no mark): in force on 20 m, over at the first look on 80 m; nothing written before it */
    static const struct { unsigned m; uint32_t off, on; } old[] = { { UK_MD_SSTV, 14230000u, 3845000u }, { UK_MD_RTTY, 50300000u, 7085000u } };
    for (unsigned i = 0; i < 2; i++) {
        const unsigned m = old[i].m;
        sbp_start(m, old[i].off); sb_mem[m] = 2u; uk_sb_keep(pmr171_sb_keep, sb_mem);
        sbp_restart(); CHECK(sbp_side(m) == 1 && sb_mem[m] == 2u);
        sbp_restart(); CHECK(sbp_side(m) == 1 && sb_mem[m] == 2u);
        sbp_key(old[i].on); CHECK(sbp_side(m) == 1 && sb_mem[m] == 0u);
        sbp_key(old[i].off); CHECK(sbp_side(m) == 0);
        sbp_restart(); CHECK(sbp_side(m) == 0 && sb_mem[m] == 0u);
    }
    /* a program (CAT, the link) that sets LSB on 40 m and moves on keeps LSB over its own band changes, as before; nothing
     * is remembered, so a band key, or the mode set again, is on the band's own side */
    for (unsigned again = 0; again < 2; again++) {
        sbp_start(UK_MD_SSTV, 7171000u);
        ts.dmod_mode = DEMOD_USB; Pmr171ModeKey_ProgSide(); CHECK(sb_mem[UK_MD_SSTV] == 1u);
        Pmr171UiKeys_TuneBand(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 0);
        Pmr171UiKeys_TuneBand(7171000u); CHECK(sbp_side(UK_MD_SSTV) == 0);   /* its USB, against the rule, as before */
        ts.dmod_mode = DEMOD_LSB; Pmr171ModeKey_ProgSide();
        Pmr171UiKeys_TuneBand(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
        Pmr171UiKeys_TuneBandKeep(21340000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
        Pmr171UiKeys_TuneBand(50300000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 0u);
        if (again) { CHECK(Pmr171ModeKey_Set(UK_MD_FM) == 1); (void)Pmr171ModeKey_Set(UK_MD_SSTV); }
        else sbp_key(14230000u);
        CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 0u);
    }
    sbp_start(UK_MD_RTTY, 50300000u);   /* RTTY: LSB, then its USB again on 6 m, then HF */
    ts.digi_lsb = 1; Pmr171ModeKey_ProgSide(); ts.digi_lsb = 0; Pmr171ModeKey_ProgSide();
    Pmr171UiKeys_TuneBand(14080000u); CHECK(sbp_side(UK_MD_RTTY) == 0 && sb_mem[UK_MD_RTTY] == 0u);
    sbp_key(50300000u); sbp_key(14080000u); CHECK(sbp_side(UK_MD_RTTY) == 1);
    /* a channel's side isn't a pick, and the user's pick outlives it; a decoder turned on past Set the same */
    sbp_start(UK_MD_SSTV, 14230000u); sbp_flip(0, UK_MD_SSTV, 1);
    ts.dmod_mode = DEMOD_USB; Pmr171ModeKey_NotPick(3); CHECK(sbp_side(UK_MD_SSTV) == 0 && sb_mem[UK_MD_SSTV] == 2u);
    Pmr171ModeKey_NotPick(NO_CHAN);
    sbp_key(3845000u); CHECK(sbp_side(UK_MD_SSTV) == 1 && sb_mem[UK_MD_SSTV] == 2u);
    sbp_key(14230000u); CHECK(sbp_side(UK_MD_SSTV) == 1);
}

/* cat-b9: CW reads back by the code each program named it by, 2 or 3, while that VFO stays in CW */
static uint8_t cat_reads(int b)
{
    const bool on_b = is_vfo_b();
    const VfoReg *o = other_vfo();
    struct { uint8_t mode_a, mode_b; } s;
#include CWF_FN
    return b ? s.mode_b : s.mode_a;
}
static void link_mode(uint8_t m)
{
    struct cat_rsel s;
    Pmr171Cat_ModeNow(ts.dmod_mode, &s);
    if (cat_rsel_from_link(m, &s)) (void)Pmr171Cat_ModeApply(&s, 1);
    Pmr171Cat_CwTold(1, is_vfo_b(), m);
}
static uint8_t ft_reads(void)
{
    int bc;
#include FTRD_FN
    (void)bc;
    return resp[4];
}
static void ft_mode(uint8_t m) { ft817.req[0] = m; ft817_cmd(FT817_MODE_SET); }
static void radio_mode(uint8_t d) { ts.dmod_mode = d; cw_told_pass(); }
static void cw_codes(void)
{
    ts.txrx_mode = TRX_MODE_RX;
    ts.cw_lsb = false;
    for (int b = 0; b < 2; b++) {
        ts.vfo_mem_mode = b ? ts.vfo_mem_mode | VFO_MEM_MODE_VFO_B : ts.vfo_mem_mode & ~VFO_MEM_MODE_VFO_B;
        ts.dmod_mode = other_vfo()->decod_mode = DEMOD_USB;
        cw_told_pass();
#define CATSET(act, oth) glue_set_mode(b ? (oth) : (act), b ? (act) : (oth))
        radio_mode(DEMOD_CW);
        CHECK(cat_reads(b) == 3 && mode_out() == 2 && ft_reads() == 2);                 /* no program named it: CW by each wire's name */
        CATSET(3, 0xFF); CHECK(cat_reads(b) == 3 && mode_out() == 2);                   /* in CW already, by the other code */
        CATSET(2, 0xFF); CHECK(cat_reads(b) == 2);
        CATSET(0, 0xFF); CHECK(cat_reads(b) == 0 && cat_reads(!b) == 0);
        CATSET(3, 0xFF); CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb && cat_reads(b) == 3 && mode_out() == 2 && cat_reads(!b) == 0);
        for (int i = 0; i < 3; i++) { cw_told_pass(); CHECK(cat_reads(b) == 3); }
        CATSET(9, 9); CHECK(cat_reads(b) == 3);                                         /* no mode of the radio's */
        CATSET(3, 2); CHECK(cat_reads(b) == 3 && cat_reads(!b) == 2);                   /* each VFO by its own */
        CATSET(3, 3); CHECK(cat_reads(b) == 3 && cat_reads(!b) == 3);
        CATSET(2, 3); CHECK(cat_reads(b) == 2 && cat_reads(!b) == 3);
        CATSET(2, 1); CHECK(cat_reads(b) == 2 && cat_reads(!b) == 1);
        CATSET(3, 1);
        radio_mode(DEMOD_AM); CHECK(cat_reads(b) == 4);
        radio_mode(DEMOD_CW); CHECK(cat_reads(b) == 3 && ft_reads() == 2);              /* picked on the radio */
        CATSET(2, 1); CHECK(cat_reads(b) == 2 && ft_reads() == 2 && mode_out() == 2);
        CATSET(3, 1);
        link_mode(3); CHECK(cat_reads(b) == 3 && mode_out() == 3 && !ts.cw_lsb);        /* the link's own code */
        link_mode(2); CHECK(cat_reads(b) == 3 && mode_out() == 2);
        CATSET(2, 1); link_mode(3); CHECK(cat_reads(b) == 2 && mode_out() == 3 && ft_reads() == 2);
        ft_mode(3); CHECK(ts.dmod_mode == DEMOD_CW && ft_reads() == 3 && cat_reads(b) == 2);    /* the FT-817's CAT: CW-R */
        cw_told_pass(); CHECK(ft_reads() == 3);
        ft_mode(5); CHECK(ft_reads() == 3);                                             /* no mode of its own: refused */
        ft_mode(2); CHECK(ft_reads() == 2 && mode_out() == 3);
        ft_mode(3); link_mode(2); CHECK(ft_reads() == 3);
        ts.vfo_mem_mode ^= VFO_MEM_MODE_VFO_B; ts.dmod_mode = other_vfo()->decod_mode = DEMOD_CW;
        CHECK(ft_reads() == 2); ts.vfo_mem_mode ^= VFO_MEM_MODE_VFO_B; CHECK(ft_reads() == 3);   /* each VFO by its own */
        other_vfo()->decod_mode = DEMOD_USB;
        ts.txrx_mode = TRX_MODE_TX; ft_mode(2); ts.txrx_mode = TRX_MODE_RX; CHECK(ft_reads() == 3);   /* refused while keyed */
        ft_mode(1); CHECK(ft_reads() == 1); radio_mode(DEMOD_CW); CHECK(ft_reads() == 2);
        ft_mode(3); radio_mode(DEMOD_AM); radio_mode(DEMOD_CW); CHECK(ft_reads() == 2);   /* left and back, no read between */
        CATSET(2, 1); link_mode(3);
        link_mode(1); CHECK(cat_reads(b) == 0 && mode_out() == 1);
        link_mode(2); CHECK(cat_reads(b) == 3 && mode_out() == 2);
        CATSET(3, 1); ts.txrx_mode = TRX_MODE_TX; CATSET(2, 1); CHECK(cat_reads(b) == 3);   /* refused while keyed */
        ts.txrx_mode = TRX_MODE_RX;
        ts.dmod_mode = DEMOD_USB; CHECK(cat_reads(b) == 0);                             /* read before the next pass */
        ts.dmod_mode = DEMOD_CW;
        CATSET(2, 1); CATSET(3, 0); CHECK(cat_reads(b) == 3 && cat_reads(!b) == 0);     /* the other VFO's mode moved with it */
        CATSET(3, 3); link_mode(3);
        radio_mode(DEMOD_AM); radio_mode(DEMOD_CW);                                     /* and back, no program reading between */
        other_vfo()->decod_mode = DEMOD_AM; cw_told_pass(); other_vfo()->decod_mode = DEMOD_CW;
        CHECK(cat_reads(b) == 3 && cat_reads(!b) == 3 && mode_out() == 2);
        ts.dmod_mode = DEMOD_USB; CHECK(cat_reads(b) == 0);
        ts.dmod_mode = DEMOD_CW; CHECK(cat_reads(b) == 3);
    }
    ts.vfo_mem_mode &= ~VFO_MEM_MODE_VFO_B;
}

/* side-lows (known issue 22): every way into CW, from every mode, on the radio's own code, with 7.030 MHz in CW kept wherever the
 * radio keeps a frequency: the band memories of both VFOs, the digital modes' last dials, the VFO's place before the tile.
 * The dial stays where it is. Channels, a scan's end and the A/B swap have a frequency of their own and go there */
static bool Pmr171Tuner_CwHeld(void) { return false; }
static bool Pmr171SwrSweep_CwHeld(void) { return false; }
static void Pmr171UiKeys_Stays(uint32_t hz) { (void)hz; }
#include TILE_FN
enum { CW_KEY, CW_NEXT, CW_CAT2, CW_CAT3, CW_HAM, CW_FT2, CW_FT3, CW_APP, CW_LINK, CW_WAYS };
static const char *const cw_way[CW_WAYS] = { "the MODE key or list", "UHSDR's next mode", "CAT, CW", "CAT, CW-R", "Hamlib's frame", "FT-817, CW", "FT-817, CW-R", "a tap in the app", "the link" };
static void into_cw(int way)
{
    switch (way) {
    case CW_KEY: (void)Pmr171ModeKey_Set(UK_MD_CW); break;
    case CW_NEXT: for (int i = 0; i < 9 && ts.dmod_mode != DEMOD_CW; i++) UiDriver_ChangeToNextDemodMode(false); break;
    case CW_CAT2: glue_set_mode(2, 0xFF); break;
    case CW_CAT3: glue_set_mode(3, 0xFF); break;
    case CW_HAM: ham_read(); ham[0] = 3; glue_set_mode(ham[0], ham[1]); break;
    case CW_FT2: ft_mode(2); break;
    case CW_FT3: ft_mode(3); break;
    default: Pmr171ModeKey_Hand(way == CW_APP); link_mode(2); Pmr171ModeKey_Hand(0); break;
    }
}
static void cw_dial(void)
{
    static const uint32_t at[] = { 3845000u, 7171000u, 14230000u, 21074000u, 50300000u };
    static const char *const from[] = { "", " after the FT8 tile", " after the FT8 tile, the mode before it CW on 7.030", " after the FT8 tile left by MENU held", " after a restart" };
    unsigned n = 0, bad = 0;
    for (unsigned m = 0; m < UK_MODES; m++) for (unsigned d = 0; d < 5u; d++) for (int f = 0; f < 5; f++) for (int way = 0; way < CW_WAYS; way++) {
        if (m == UK_MD_FDV) continue;
        sbp_start(m, at[d]); prog_vfos(); ft8t.on = 0;
        if (f == 2) { (void)Pmr171ModeKey_Set(UK_MD_CW); df.tune_new = 7030000u; ts.band = &bands[0]; }
        if (f >= 1 && f <= 3) CHECK(ft8_open());
        if (f == 3) { ft8_back(true); CHECK(df.tune_new == at[d]); }
        if (f == 4) { (void)Pmr171ModeKey_Now(); sbp_restart(); }
        for (unsigned v = 0; v < 2u; v++) for (unsigned b = 0; b < 3u; b++) vfo[v].band[b] = (VfoReg){ 7030000u, DEMOD_CW, DigitalMode_None };
        for (unsigned i = 0; i < UM_DIAL_ROWS; i++) dial_mem[i] = 7030000u;
        const uint32_t hz = df.tune_new;
        if (way == CW_NEXT && ts.dmod_mode == DEMOD_CW) continue;
        into_cw(way); ft8_back(false);
        const bool ok = ts.dmod_mode == DEMOD_CW && df.tune_new == hz;
        ft8_back(true);                      /* and MENU held after it, the tile long over */
        n++;
        if (!(ok && df.tune_new == hz) && bad++ < 4u) printf("into CW by %s from mode %u%s: %u Hz, not %u\n", cw_way[way], m, from[f], (unsigned)df.tune_new, (unsigned)hz);
    }
    CHECK(n > 4000u && bad == 0);
    printf("into CW: %u ways walked, %u with the dial moved\n", n, bad);
    /* the one that goes to 7.030, the owner's word: FT8's tile opened from CW there and left by MENU held, nothing touched */
    sbp_start(UK_MD_CW, 7030000u); CHECK(ft8_open() && df.tune_new == 7074000u);
    ft8_back(true); CHECK(df.tune_new == 7030000u && ts.dmod_mode == DEMOD_CW);
    /* the TEXT tile's own CW keeps the dial, in and out */
    sbp_start(UK_MD_USB, 14230000u); CHECK(text_open() && ts.dmod_mode == DEMOD_CW && df.tune_new == 14230000u);
    ft8_back(true); CHECK(ts.dmod_mode == DEMOD_USB && df.tune_new == 14230000u);
}

int main(void)
{
    cw_dial();
    sb_pick_tests();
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

    /* sb-rtty: RTTY starts on LSB on the HF bands until the user's first pick, and that start is no pick; USB from
     * 6 m up; PSK on USB. The SIDEBAND action (UHSDR's other-side toggle) is RTTY's pick at once: a band change
     * (DigiStart) before the next look keeps it */
    reset(UM_RG_ITU2, 7085000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 0u);
    UiDriver_ChangeToNextDemodMode(true);
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 0 && sb_mem[UK_MD_RTTY] == 1u);
    df.tune_new = 3580000u; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0 && sb_mem[UK_MD_RTTY] == 1u);
    reset(UM_RG_ITU2, 3580000u); CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && ts.digi_lsb == 1);
    df.tune_new = 50300000u; Pmr171ModeKey_DigiStart(); CHECK(ts.digi_lsb == 0 && sb_mem[UK_MD_RTTY] == 0u);
    reset(UM_RG_ITU2, 50300000u); CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && ts.digi_lsb == 0);
    reset(UM_RG_ITU2, 7040000u); CHECK(Pmr171ModeKey_Set(UK_MD_PSK) == 1 && ts.digi_lsb == 0);
    /* RTTY through the real Set at 7.085 MHz: its own LSB until a pick, never the auto-select's side */
    reset(UM_RG_ITU2, 7085000u);
    ts.digi_lsb = 1;
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_RTTY);
    CHECK(ts.digi_lsb == 1 && Pmr171ModeKey_Now() == UK_MD_RTTY);   /* sb-rtty: RTTY's own LSB on HF, not by the auto-select */
    CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1 && ts.digi_lsb == 0);    /* the user's USB pick */

    /* point 2: leaving the channel list (set_mode) with RTTY on USB at 7.085 MHz under the auto-select keeps USB,
     * the user's pick above (sb-rtty: RTTY's own start side there is LSB) */
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 1u);
    set_mode(DEMOD_DIGI, false);
    CHECK(ts.digi_lsb == 0 && ts.dmod_mode == DEMOD_DIGI);
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 1u);
    /* a user's LSB pick survives it too (the auto side would be USB above 10 MHz) */
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);
    df.tune_new = 14085000u;
    set_mode(DEMOD_DIGI, false);
    CHECK(ts.digi_lsb == 1 && Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 0u);   /* sb-pick: LSB on 40 m is RTTY's own there, no kept pick */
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
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1);   /* Q100: RTTY's own LSB on HF, */
    CHECK(Pmr171ModeKey_Now() == UK_MD_RTTY && sb_mem[UK_MD_RTTY] == 0u);   /* and no pick */
    CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1 && ts.digi_lsb == 0);
    /* the user's LSB pick above 10 MHz holds too (the side by frequency would be USB) */
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);
    df.tune_new = 14085000u; ts.dmod_mode = DEMOD_FM;
    UiDriver_ChangeToNextDemodMode(0);
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1 && sb_mem[UK_MD_RTTY] == 0u);   /* sb-pick: as above */
    /* and the DIGI enable itself never moves the side, either way */
    ts.digi_lsb = 0; df.tune_new = 7085000u; CHECK(RadioManagement_IsApplicableDemodMode(DEMOD_DIGI) && ts.digi_lsb == 0);
    ts.digi_lsb = 1; df.tune_new = 14085000u; CHECK(RadioManagement_IsApplicableDemodMode(DEMOD_DIGI) && ts.digi_lsb == 1);

    /* point 3: RTTY on LSB (the user's pick) on A, PSK with no pick on B: the A/B swap gives PSK its own USB, and
     * back on A RTTY's LSB */
    reset(UM_RG_ITU2, 7085000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && Pmr171ModeKey_Set(UK_MD_USB) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);
    vfo[VFO_B].band[0].dial_value = 7040000u; vfo[VFO_B].band[0].decod_mode = DEMOD_DIGI;
    vfo[VFO_B].band[0].digital_mode = DigitalMode_BPSK;
    RadioManagement_ToggleVfoAB();
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK && ts.digi_lsb == 0);
    CHECK(Pmr171ModeKey_Now() == UK_MD_PSK && sb_mem[UK_MD_PSK] == 0 && sb_mem[UK_MD_RTTY] == 0u);   /* sideband-auto: PSK's start isn't a pick */
    RadioManagement_ToggleVfoAB();
    CHECK(ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1 && Pmr171ModeKey_Now() == UK_MD_RTTY);
    /* a band change from RTTY on LSB to a band last left in PSK: PSK's own side */
    vfo[VFO_A].band[1].dial_value = 14070000u; vfo[VFO_A].band[1].decod_mode = DEMOD_DIGI;
    vfo[VFO_A].band[1].digital_mode = DigitalMode_BPSK;
    UiDriver_SelectBandMemory(VFO_A, 1);
    CHECK(ts.digital_mode == DigitalMode_BPSK && ts.digi_lsb == 0 && ts.band == &bands[1]);
    CHECK(Pmr171ModeKey_Now() == UK_MD_PSK && sb_mem[UK_MD_RTTY] == 0u);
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
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && Pmr171ModeKey_Set(UK_MD_USB) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);   /* RTTY on LSB */
    ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_None; ts.digi_lsb = 0;
    CHECK(Pmr171ModeKey_Now() == UK_MD_DIGI && sb_mem[UK_MD_DIGI] == 0u);                     /* plain DIGI on USB, its own: sb-pick */
    {
        vfo[VFO_A].band[1].dial_value = 14080000u; vfo[VFO_A].band[1].decod_mode = DEMOD_DIGI;
        vfo[VFO_A].band[1].digital_mode = DigitalMode_RTTY;                                    /* left in RTTY */
        const uk_modes_t now = { ts.dmod_mode, ts.digital_mode };
        UiDriver_SelectBandMemory(VFO_A, 1);
        CHECK(ts.digital_mode == DigitalMode_RTTY && ts.digi_lsb == 1);                        /* RTTY's own LSB */
        band_modes(uk_move_modes(1, now, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), true, false);   /* a jump */
        CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_None && ts.digi_lsb == 0);
        CHECK(sb_mem[UK_MD_DIGI] == 0u && sb_mem[UK_MD_RTTY] == 0u && Pmr171ModeKey_Now() == UK_MD_DIGI);
        ts.digi_lsb = 1; CHECK(Pmr171ModeKey_Now() == UK_MD_DIGI && sb_mem[UK_MD_DIGI] == 2u);   /* DIGI on LSB */
        vfo[VFO_A].band[0].dial_value = 7074000u; vfo[VFO_A].band[0].decod_mode = DEMOD_USB;
        vfo[VFO_A].band[0].digital_mode = DigitalMode_None;                                    /* left in USB */
        const uk_modes_t now2 = { ts.dmod_mode, ts.digital_mode };
        UiDriver_SelectBandMemory(VFO_A, 0);
        CHECK(ts.dmod_mode == DEMOD_LSB);   /* ssb-band-side: the band memory's voice USB on 40 m's side, LSB */
        ts.digi_lsb = 0;                                                                       /* a stale USB */
        band_modes(uk_move_modes(1, now2, (uk_modes_t){ ts.dmod_mode, ts.digital_mode }), true, false);
        CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digi_lsb == 1 && sb_mem[UK_MD_DIGI] == 2u);     /* DIGI's LSB kept */
    }
    /* sb-digi round 3 (Aram's review of #206): recalling a channel stored as DIGI (set_cat_mode) starts plain DIGI on
     * its own pick, not the side RTTY left in ts.digi_lsb, and the next look saves no pick the user never made */
    reset(UM_RG_ITU2, 7085000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && Pmr171ModeKey_Set(UK_MD_USB) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.digi_lsb == 1);   /* RTTY on LSB */
    ts.dmod_mode = DEMOD_USB; ts.digital_mode = DigitalMode_None;                                 /* then USB; the flag stays 1 */
    set_cat_mode(CAT_M_DIGI);
    CHECK(ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_None && ts.digi_lsb == 0);   /* DIGI's own USB */
    CHECK(Pmr171ModeKey_Now() == UK_MD_DIGI && sb_mem[UK_MD_DIGI] != 2u && sb_mem[UK_MD_RTTY] == 0u);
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
    /* am-level: a mode a program just set by CAT holds through its next frequency (glue_set_freq's TuneBandKeep), LSB or USB
     * onto a new band, and USB into the air band; the frequency after it picks the band's side, as the link's STATE_SET does */
    reset(UM_RG_ITU2, 14200000u);
    vfo[VFO_A].band[0].dial_value = 7100000u; vfo[VFO_A].band[0].decod_mode = DEMOD_LSB;
    vfo[VFO_A].band[1].dial_value = 14200000u; vfo[VFO_A].band[1].decod_mode = DEMOD_USB;
    ts.dmod_mode = DEMOD_USB;
    Pmr171UiKeys_TuneBandKeep(7150000u);
    CHECK(ts.dmod_mode == DEMOD_USB && df.tune_new == 7150000u && ts.band->band_mode == 0);
    Pmr171UiKeys_TuneBand(14200000u); Pmr171UiKeys_TuneBand(7150000u);
    CHECK(ts.dmod_mode == DEMOD_LSB);
    Pmr171UiKeys_TuneBandKeep(14200000u);
    CHECK(ts.dmod_mode == DEMOD_LSB && ts.band->band_mode == 1);
    ts.dmod_mode = DEMOD_AM; Pmr171UiKeys_TuneBandKeep(7150000u); CHECK(ts.dmod_mode == DEMOD_AM);
    reset(UM_RG_ITU2, 7100000u);                          /* SSTV keeps its own side, kept or not */
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1);
    { const uint8_t h = (uint8_t)Pmr171ModeKey_Now(); Pmr171UiKeys_TuneBandKeep(14230000u);
      CHECK(h == UK_MD_SSTV && ts.dmod_mode == DEMOD_USB); }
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
    /* sideband-auto: a band change in SSTV or FT8 lands on the mode's side for the new band (uk_sb_rows), not the
     * band memory's SSB side, and that start isn't a pick; the user's pick wins; plain SSB keeps the band memory's */
    reset(UM_RG_ITU2, 14100000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB);
    CHECK(Pmr171ModeKey_BandDemod(DEMOD_USB, 3845000u) == DEMOD_LSB && sb_mem[UK_MD_SSTV] == 0);
    ts.dmod_mode = DEMOD_LSB; df.tune_new = 3845000u;
    CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 0);
    CHECK(Pmr171ModeKey_BandDemod(DEMOD_LSB, 14230000u) == DEMOD_USB && sb_mem[UK_MD_SSTV] == 0);
    ts.dmod_mode = DEMOD_USB; df.tune_new = 14230000u;
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.dmod_mode == DEMOD_LSB && sb_mem[UK_MD_SSTV] == 2u);   /* the user's flip */
    CHECK(Pmr171ModeKey_BandDemod(DEMOD_USB, 21340000u) == DEMOD_LSB);   /* kept on 15 m */
    reset(UM_RG_ITU2, 14074000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_FT8) == 1 && ts.dmod_mode == DEMOD_USB);
    CHECK(Pmr171ModeKey_BandDemod(DEMOD_LSB, 7074000u) == DEMOD_USB && sb_mem[UK_MD_FT8] == 0);
    CHECK(Pmr171ModeKey_BandDemod(DEMOD_AM, 7074000u) == DEMOD_AM);
    reset(UM_RG_ITU2, 14200000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1 && Pmr171ModeKey_BandDemod(DEMOD_LSB, 7150000u) == DEMOD_LSB);

    /* sideband-auto-2 (review-239, finding 1): a frequency jump in SSTV across 10 MHz (keypad entry: band_to; CAT's
     * frequency set and the link's STATE_SET: Pmr171UiKeys_TuneBand) lands on the table's side for the new band, the
     * band memory's SSB side or not, and notes no pick; the user's pick then holds across jumps */
    reset(UM_RG_ITU2, 14100000u);
    ts.band = &bands[1];
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB && df.tune_new == 14230000u);
    vfo[VFO_A].band[0].dial_value = 7150000u; vfo[VFO_A].band[0].decod_mode = DEMOD_USB;
    vfo[VFO_A].band[0].digital_mode = DigitalMode_None;
    Pmr171UiKeys_TuneBand(3845000u);                                                            /* CAT, STATE_SET */
    CHECK(df.tune_new == 3845000u && ts.band == &bands[0] && ts.dmod_mode == DEMOD_LSB);
    CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 0);
    vfo[VFO_A].band[1].decod_mode = DEMOD_LSB;                                                  /* 20 m left in LSB */
    band_to(14230000u, true);                                                                   /* keypad entry */
    CHECK(df.tune_new == 14230000u && ts.band == &bands[1] && ts.dmod_mode == DEMOD_USB);
    CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 0);
    vfo[VFO_A].band[0].decod_mode = DEMOD_FM;                                                   /* 80 m left in FM */
    Pmr171UiKeys_TuneBand(3735000u);
    CHECK(df.tune_new == 3735000u && ts.dmod_mode == DEMOD_LSB);
    CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 0);
    CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1 && ts.dmod_mode == DEMOD_USB && sb_mem[UK_MD_SSTV] == 1u);   /* the pick */
    Pmr171UiKeys_TuneBand(14230000u);
    CHECK(ts.dmod_mode == DEMOD_USB && Pmr171ModeKey_Now() == UK_MD_SSTV);
    Pmr171UiKeys_TuneBand(3845000u);
    CHECK(ts.dmod_mode == DEMOD_USB && Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 1u);
    /* ssb-band-side (the owner's yes to #239's question 2, 22 Dec 2026): voice SSB lands on the band's recommended
     * side (uk_sb_rows) on a band change and on a jump into another band (keypad, CAT, the link's STATE_SET), whatever
     * side it left or the band memory holds; a hand pick holds within its band until the band changes */
    reset(UM_RG_ITU2, 14200000u);
    ts.band = &bands[1];
    CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1);
    vfo[VFO_A].band[0].decod_mode = DEMOD_USB;                                                  /* 40 m left in USB */
    Pmr171UiKeys_TuneBand(7150000u);                                                            /* CAT, STATE_SET */
    CHECK(ts.band == &bands[0] && ts.dmod_mode == DEMOD_LSB && Pmr171ModeKey_Now() == UK_MD_LSB);
    CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1 && ts.dmod_mode == DEMOD_USB);                     /* the hand pick */
    band_to(7074000u, true);                                                                    /* keypad, same band */
    CHECK(df.tune_new == 7074000u && ts.dmod_mode == DEMOD_USB);
    Pmr171UiKeys_TuneBand(7200000u);
    CHECK(df.tune_new == 7200000u && ts.dmod_mode == DEMOD_USB && Pmr171ModeKey_Now() == UK_MD_USB);
    vfo[VFO_A].band[1].decod_mode = DEMOD_LSB;                                                  /* 20 m left in LSB */
    band_to(14200000u, true);                                                                   /* keypad, into 20 m */
    CHECK(ts.band == &bands[1] && ts.dmod_mode == DEMOD_USB && Pmr171ModeKey_Now() == UK_MD_USB);
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.dmod_mode == DEMOD_LSB);                     /* LSB picked on 20 m */
    band_to(7150000u, false);                                                                   /* the band list */
    CHECK(ts.band == &bands[0] && ts.dmod_mode == DEMOD_LSB);
    CHECK(vfo[VFO_A].band[1].decod_mode == DEMOD_LSB);                                          /* 20 m's memory: the pick */
    UiDriver_SelectBandMemory(VFO_A, 1);                                                        /* a band key */
    CHECK(ts.band == &bands[1] && ts.dmod_mode == DEMOD_USB);
    ts.dmod_mode = DEMOD_LSB; vfo[VFO_A].band[1].decod_mode = DEMOD_LSB;                        /* picked again */
    UiDriver_SelectBandMemory(VFO_A, 1);                                                        /* the band in use */
    CHECK(ts.dmod_mode == DEMOD_LSB);
    vfo[VFO_B].band[1].dial_value = 14250000u; vfo[VFO_B].band[1].decod_mode = DEMOD_LSB;
    vfo[VFO_B].band[1].digital_mode = DigitalMode_None;
    df.tune_old = df.tune_new;
    RadioManagement_ToggleVfoAB();                                                              /* A/B: same band */
    CHECK(df.tune_new == 14250000u && ts.dmod_mode == DEMOD_LSB);
    /* digital modes keep #239's rule: FT8's LSB pick across a band change; CW stays CW */
    reset(UM_RG_ITU2, 14074000u);
    ts.band = &bands[1];
    CHECK(Pmr171ModeKey_Set(UK_MD_FT8) == 1 && Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.dmod_mode == DEMOD_LSB);
    vfo[VFO_A].band[0].dial_value = 7074000u; vfo[VFO_A].band[0].decod_mode = DEMOD_USB;
    vfo[VFO_A].band[0].digital_mode = DigitalMode_None;
    UiDriver_SelectBandMemory(VFO_A, 0);
    CHECK(ts.dmod_mode == DEMOD_LSB && Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 2u);
    reset(UM_RG_ITU2, 14200000u);
    ts.band = &bands[1];
    CHECK(Pmr171ModeKey_Set(UK_MD_CW) == 1 && ts.dmod_mode == DEMOD_CW);
    band_to(7030000u, true);
    CHECK(ts.dmod_mode == DEMOD_CW && !ts.cw_lsb);

    /* finding 2: the A/B swap in FT8 to a VFO B last left in LSB: FT8's own USB, no pick; the user's LSB pick holds;
     * SSTV from 20 m to a VFO B dial on 80 m left in USB: the table's LSB, no pick */
    reset(UM_RG_ITU2, 14074000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_FT8) == 1 && ts.dmod_mode == DEMOD_USB);
    vfo[VFO_B].band[0].dial_value = 14200000u; vfo[VFO_B].band[0].decod_mode = DEMOD_LSB;
    vfo[VFO_B].band[0].digital_mode = DigitalMode_None;
    df.tune_old = df.tune_new;
    RadioManagement_ToggleVfoAB();
    CHECK(df.tune_new == 14200000u && ts.dmod_mode == DEMOD_USB);
    CHECK(Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 0);
    CHECK(Pmr171ModeKey_Set(UK_MD_LSB) == 1 && ts.dmod_mode == DEMOD_LSB && sb_mem[UK_MD_FT8] == 2u);   /* the pick */
    vfo[VFO_A].band[0].decod_mode = DEMOD_USB;
    df.tune_old = df.tune_new;
    RadioManagement_ToggleVfoAB();
    CHECK(ts.dmod_mode == DEMOD_LSB && Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 2u);
    reset(UM_RG_ITU2, 14100000u);
    CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1 && ts.dmod_mode == DEMOD_USB);
    vfo[VFO_B].band[0].dial_value = 3845000u; vfo[VFO_B].band[0].decod_mode = DEMOD_USB;
    df.tune_old = df.tune_new;
    RadioManagement_ToggleVfoAB();
    CHECK(df.tune_new == 3845000u && ts.dmod_mode == DEMOD_LSB);
    CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == 0);

    /* finding 3: UHSDR's LSB/USB auto-select takes the table's side, 60 m USB under "ON" and "60M" alike, and a
     * channel's stored side (set_mode) stands against it */
    reset(UM_RG_ITU2, 5357000u);
    for (uint8_t a = AUTO_LSB_USB_ON; a <= AUTO_LSB_USB_60M; a++) {
        ts.lsb_usb_auto_select = a;
        CHECK(RadioManagement_SSB_AutoSideBand(5357000u) == DEMOD_USB);
        CHECK(RadioManagement_SSB_AutoSideBand(7150000u) == DEMOD_LSB);
        CHECK(RadioManagement_SSB_AutoSideBand(14200000u) == DEMOD_USB);
    }
    ts.lsb_usb_auto_select = AUTO_LSB_USB_60M; ts.dmod_mode = DEMOD_LSB; df.tune_new = 7150000u;
    set_mode(DEMOD_USB, false);
    CHECK(ts.dmod_mode == DEMOD_USB);
    df.tune_new = 14200000u;
    set_mode(DEMOD_LSB, false);
    CHECK(ts.dmod_mode == DEMOD_LSB);

    /* decoder-side: a decoder turned on past Set (the link's FT8_CTL: 1 FT8, 2 FT4, 8 Olivia; JS8_CTL: 3; WSPR's row: 7)
     * while voice is on 40 m's LSB. That LSB is voice's, not a pick for the decoder: nothing is noted or saved, and
     * a band key to 20 m puts it on USB, where its screen opens (pmr171_uimodes_glue.c mode_now) */
    {
        static const struct { uint8_t v; unsigned m; } on[] = {
            { 1, UK_MD_FT8 }, { 2, UK_MD_FT4 }, { 3, UK_MD_JS8 }, { 7, UK_MD_WSPR }, { 8, UK_MD_OLIVIA } };
        for (unsigned i = 0; i < sizeof on / sizeof on[0]; i++)
            for (int c = 0; c < 3; c++)
            {   /* c 0: no pick; 1: USB picked before; 2: LSB picked once the decoder is on */
                const unsigned m = on[i].m;
                reset(UM_RG_ITU2, 7150000u);
                for (unsigned k = 0; k < UK_SB_KEEP_IDS; k++) pmr171_sb_keep[k] = 0;
                if (c == 1) { uk_sb_note(sb_mem, m, 0); uk_sb_keep(pmr171_sb_keep, sb_mem); }
                const uint8_t had = sb_mem[m];
                ts.dmod_mode = DEMOD_LSB;
                CHECK(Pmr171ModeKey_Now() == UK_MD_LSB);
                pmr171_ft8_mode = on[i].v;
                CHECK(Pmr171ModeKey_Now() == m && Pmr171ModeKey_Now() == m && sb_mem[m] == had && ts.dmod_mode == DEMOD_LSB);
                if (c == 2)
                {   /* the user's own: to USB and back to LSB, both by hand */
                    ts.dmod_mode = DEMOD_USB; CHECK(Pmr171ModeKey_Now() == m && sb_mem[m] == 0u);   /* sb-pick: its own side */
                    ts.dmod_mode = DEMOD_LSB; CHECK(Pmr171ModeKey_Now() == m && sb_mem[m] == 2u);
                }
                vfo[VFO_A].band[1].dial_value = 14074000u; vfo[VFO_A].band[1].decod_mode = DEMOD_USB;
                vfo[VFO_A].band[1].digital_mode = DigitalMode_None;
                UiDriver_SelectBandMemory(VFO_A, 1);
                CHECK(ts.dmod_mode == (c == 2 ? DEMOD_LSB : DEMOD_USB));
                CHECK(Pmr171ModeKey_Now() == m && sb_mem[m] == (c == 2 ? 2u : had));
                uint16_t saved = 0;
                for (unsigned k = 0; k < UK_SB_KEEP_IDS; k++) saved |= pmr171_sb_keep[k];
                CHECK((saved != 0) == (c != 0));
            }
    }

    /* started by a program or a settings row, as those sites do it (Now, the decoder, DecSide): the recommended side at
     * once, nothing noted; the user's own last pick for the mode before it; keyed, left to the next band change */
    {
        static const uint8_t v[] = { 1, 2, 3, 7, 8 };
        for (unsigned i = 0; i < sizeof v; i++)
            for (int c = 0; c < 4; c++)
            {   /* c 0: no pick; 1: LSB picked; 2: keyed; 3: the mode running already, on a side picked by hand */
                reset(UM_RG_ITU2, 7074000u);
                ts.dmod_mode = DEMOD_LSB;
                const unsigned was = Pmr171ModeKey_Now();
                CHECK(was == UK_MD_LSB);
                pmr171_ft8_mode = v[i];
                const unsigned m = uk_mode_of(UK_MD_LSB, v[i]);
                if (c == 1) uk_sb_note(sb_mem, m, 1);
                const uint8_t had = sb_mem[m];
                if (c == 2) ts.txrx_mode = TRX_MODE_TX;
                Pmr171ModeKey_DecSide(was);
                ts.txrx_mode = TRX_MODE_RX;
                CHECK(ts.dmod_mode == (c == 1 || c == 2 ? DEMOD_LSB : DEMOD_USB));
                CHECK(Pmr171ModeKey_Now() == m && sb_mem[m] == had);
                if (c == 3)
                {
                    ts.dmod_mode = DEMOD_LSB;
                    Pmr171ModeKey_DecSide(Pmr171ModeKey_Now());
                    CHECK(ts.dmod_mode == DEMOD_LSB && sb_mem[m] == 2u);
                }
                const unsigned on = Pmr171ModeKey_Now();
                pmr171_ft8_mode = 0;   /* stopped: voice, on the side it is on */
                Pmr171ModeKey_DecSide(on);
                CHECK(ts.dmod_mode == DEMOD_LSB && Pmr171ModeKey_Now() == UK_MD_LSB);
            }
    }

    /* n9-b 1: RTTY on both sides of 30 MHz, each band left in RTTY: band key, keypad and CAT all take the band's side,
     * no pick; the user's pick holds */
    for (int r = 0; r < 2; r++) for (int p = 0; p < 3; p++) {
        reset(UM_RG_ITU2, 14080000u);
        ts.band = &bands[1];
        vfo[VFO_A].band[2].dial_value = 50300000u; vfo[VFO_A].band[2].decod_mode = DEMOD_DIGI;
        vfo[VFO_A].band[2].digital_mode = DigitalMode_RTTY;
        if (p) uk_sb_note(sb_mem, UK_MD_RTTY, p == 2);
        CHECK(Pmr171ModeKey_Set(UK_MD_RTTY) == 1 && ts.digi_lsb == (p != 1));
        vfo[VFO_A].band[1].dial_value = df.tune_new; vfo[VFO_A].band[1].decod_mode = DEMOD_DIGI;
        vfo[VFO_A].band[1].digital_mode = DigitalMode_RTTY;
        if (r) band_to(50300000u, true); else UiDriver_SelectBandMemory(VFO_A, 2);
        CHECK(ts.band == &bands[2] && Pmr171ModeKey_Now() == UK_MD_RTTY && ts.digi_lsb == (p == 2) && sb_mem[UK_MD_RTTY] == p);
        if (r) band_to(14080000u, true); else UiDriver_SelectBandMemory(VFO_A, 1);
        CHECK(ts.band == &bands[1] && Pmr171ModeKey_Now() == UK_MD_RTTY && ts.digi_lsb == (p != 1) && sb_mem[UK_MD_RTTY] == p);
    }
    /* n9-b 2: a tile's end (MENU held, ft8_back): voice on the side before it, the tile's mode off, no pick noted */
    {
        static const struct { unsigned tile, voice; uint32_t hz; } e[] = { { UK_MD_FT8, UK_MD_LSB, 7150000u },
            { UK_MD_FT8, UK_MD_USB, 14200000u }, { UK_MD_RTTY, UK_MD_USB, 14200000u }, { UK_MD_RTTY, UK_MD_LSB, 7150000u } };
        for (unsigned i = 0; i < sizeof e / sizeof e[0]; i++) {
            reset(UM_RG_ITU2, e[i].hz);
            ts.dmod_mode = e[i].voice == UK_MD_LSB ? DEMOD_LSB : DEMOD_USB;
            CHECK(Pmr171ModeKey_Now() == e[i].voice && Pmr171ModeKey_Set(e[i].tile) == 1);
            CHECK(Pmr171ModeKey_Back(e[i].voice) == 1 && Pmr171ModeKey_Now() == e[i].voice && pmr171_ft8_mode == 0u);
            CHECK(sb_mem[e[i].tile] == 0u);
        }
    }
    /* n9-b 3: a channel's side over FT8 or SSTV, and the VFO's back (apply_named's order: Now, the mode, NotPick): no
     * pick, so the next band change is on the mode's own side; the user's pick stands, and a flip after it is a pick */
    for (int p = 0; p < 3; p++) {
        reset(UM_RG_ITU2, 3800000u);
        if (p) uk_sb_note(sb_mem, UK_MD_SSTV, p == 2);
        CHECK(Pmr171ModeKey_Set(UK_MD_SSTV) == 1);
        const uint8_t own = ts.dmod_mode;
        CHECK(own == (p == 1 ? DEMOD_USB : DEMOD_LSB));
        for (int c = 0; c < 2; c++) {
            (void)Pmr171ModeKey_Now(); set_cat_mode(c ? CAT_M_LSB : CAT_M_USB); Pmr171ModeKey_NotPick(7u);
            CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == p && ts.dmod_mode == (c ? DEMOD_LSB : DEMOD_USB));
        }
        set_mode(own, 0); Pmr171ModeKey_NotPick(NO_CHAN);
        CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == p && ts.dmod_mode == own);
        CHECK(Pmr171ModeKey_BandDemod(DEMOD_LSB, 14230000u) == (p == 2 ? DEMOD_LSB : DEMOD_USB));
        Pmr171ModeKey_NotPick(NO_CHAN);   /* BandDemod armed the other band's side: this one's again */
        ts.dmod_mode = own == DEMOD_LSB ? DEMOD_USB : DEMOD_LSB;   /* the user's flip, by any way in */
        CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && sb_mem[UK_MD_SSTV] == (own == DEMOD_LSB ? 1u : 0u));   /* sb-pick: LSB is 80 m's own */
    }
    /* n9-b 7: JS8 on 20 m, a band key to a band left in CW, then to 40 m left in LSB voice: JS8 is heard again, on its
     * own side, and that LSB is no pick */
    reset(UM_RG_ITU2, 14078000u);
    ts.band = &bands[1];
    CHECK(Pmr171ModeKey_Set(UK_MD_JS8) == 1 && ts.dmod_mode == DEMOD_USB);
    vfo[VFO_A].band[2].dial_value = 50100000u; vfo[VFO_A].band[2].decod_mode = DEMOD_CW;
    vfo[VFO_A].band[2].digital_mode = DigitalMode_None;
    vfo[VFO_A].band[0].dial_value = 7150000u; vfo[VFO_A].band[0].decod_mode = DEMOD_LSB;
    vfo[VFO_A].band[0].digital_mode = DigitalMode_None;
    UiDriver_SelectBandMemory(VFO_A, 2);
    CHECK(Pmr171ModeKey_Now() == UK_MD_CW);
    CHECK(Pmr171ModeKey_BandDemod(DEMOD_LSB, 7150000u) == DEMOD_USB && sb_mem[UK_MD_JS8] == 0u);   /* the A/B swap to a VFO in LSB voice */
    UiDriver_SelectBandMemory(VFO_A, 0);
    CHECK(Pmr171ModeKey_Now() == UK_MD_JS8 && ts.dmod_mode == DEMOD_USB && sb_mem[UK_MD_JS8] == 0u);
#define TURN(x) do { const unsigned was_ = Pmr171ModeKey_Now(); x; Pmr171ModeKey_DecSide(was_); } while (0)
    /* n9-b 5, 6: FT8 and the like turned on past Set over 40 m's LSB voice (FT8_CTL, JS8_CTL, the rows): on USB, or the
     * user's own LSB, with the mode's screen either way, and no pick; off again: voice on the side it had; keyed: after it */
    {
        static const struct { uint8_t v; unsigned m; } on[] = {
            { 1, UK_MD_FT8 }, { 2, UK_MD_FT4 }, { 3, UK_MD_JS8 }, { 7, UK_MD_WSPR }, { 8, UK_MD_OLIVIA } };
        for (unsigned i = 0; i < sizeof on / sizeof on[0]; i++) for (int p = 0; p < 3; p++) for (int v = 0; v < 2; v++) {
            const unsigned m = on[i].m;
            reset(UM_RG_ITU2, 7074000u);
            if (p) uk_sb_note(sb_mem, m, p == 2);
            ts.dmod_mode = v ? DEMOD_LSB : DEMOD_USB;
            TURN((void)0); CHECK(ts.dmod_mode == (v ? DEMOD_LSB : DEMOD_USB));   /* voice alone: untouched */
            TURN(pmr171_ft8_mode = on[i].v);
            CHECK(Pmr171ModeKey_Now() == m && sb_mem[m] == p && ts.dmod_mode == (p == 2 ? DEMOD_LSB : DEMOD_USB));
            CHECK(mode_now() == UM_M_FT8);
            TURN(pmr171_ft8_mode = 0);
            CHECK(ts.dmod_mode == (v ? DEMOD_LSB : DEMOD_USB) && sb_mem[m] == p && mode_now() == UM_M_OTHER);
        }
        reset(UM_RG_ITU2, 7150000u);   /* the Decoder row: SSTV on 40 m over a hand USB; FT8 off after a band change */
        ts.dmod_mode = DEMOD_USB; TURN(pmr171_decoder = 6);
        CHECK(Pmr171ModeKey_Now() == UK_MD_SSTV && ts.dmod_mode == DEMOD_LSB && sb_mem[UK_MD_SSTV] == 0u);
        TURN(pmr171_decoder = 0); CHECK(ts.dmod_mode == DEMOD_USB);
        TURN(pmr171_ft8_mode = 1);
        vfo[VFO_A].band[1].dial_value = 14074000u; vfo[VFO_A].band[1].decod_mode = DEMOD_LSB;
        vfo[VFO_A].band[1].digital_mode = DigitalMode_None;
        UiDriver_SelectBandMemory(VFO_A, 1); (void)Pmr171ModeKey_Now(); ts.dmod_mode = DEMOD_LSB;   /* LSB picked in FT8 */
        CHECK(Pmr171ModeKey_Now() == UK_MD_FT8 && sb_mem[UK_MD_FT8] == 2u && mode_now() == UM_M_FT8);
        TURN(pmr171_ft8_mode = 0); CHECK(ts.dmod_mode == DEMOD_USB);
    }

    /* stop-keyed: FT8 or SSTV on over voice, stopped by a program during an over: nothing while keyed, tuning or with a
     * PTT asked for; then voice on the side it had, once, and no pick */
    for (int v = 0; v < 2; v++) for (int k = 0; k < 3; k++) for (int d = 0; d < 2; d++) {
        reset(UM_RG_ITU2, d ? 7150000u : 7074000u);
        const uint8_t own = v ? DEMOD_LSB : DEMOD_USB, dec = d ? DEMOD_LSB : DEMOD_USB;
        ts.dmod_mode = own;
        TURN(if (d) pmr171_decoder = 6; else pmr171_ft8_mode = 1);
        CHECK(ts.dmod_mode == dec);
        if (k == 1) ts.tune = 1; else ts.txrx_mode = TRX_MODE_TX;
        TURN(pmr171_ft8_mode = pmr171_decoder = 0);
        Pmr171ModeKey_Poll(); (void)Pmr171ModeKey_Now(); CHECK(ts.dmod_mode == dec);
        ts.tune = 0; ts.txrx_mode = TRX_MODE_RX;
        if (k == 2) { ts.ptt_req = 1; Pmr171ModeKey_Poll(); CHECK(ts.dmod_mode == dec); ts.ptt_req = 0; }
        Pmr171ModeKey_Poll();
        CHECK(ts.dmod_mode == own && Pmr171ModeKey_Now() == (v ? UK_MD_LSB : UK_MD_USB) && !sb_mem[UK_MD_FT8] && !sb_mem[UK_MD_SSTV]);
        ts.dmod_mode = v ? DEMOD_USB : DEMOD_LSB; Pmr171ModeKey_Poll(); CHECK(ts.dmod_mode != own);   /* a side picked after it holds */
    }
    /* set since the over: a side, a mode, a channel or the decoder again stands, and nothing is owed later */
    for (int c = 0; c < 4; c++) {
        reset(UM_RG_ITU2, 7074000u);
        ts.dmod_mode = DEMOD_LSB;
        TURN(pmr171_ft8_mode = 1); ts.txrx_mode = TRX_MODE_TX;
        TURN(pmr171_ft8_mode = 0);
        if (c == 0) TURN(pmr171_ft8_mode = 1);
        ts.txrx_mode = TRX_MODE_RX;
        if (c == 1) CHECK(Pmr171ModeKey_Set(UK_MD_USB) == 1);
        if (c == 2) { (void)Pmr171ModeKey_Now(); set_cat_mode(CAT_M_USB); Pmr171ModeKey_NotPick(7u); }
        if (c == 3) ts.dmod_mode = DEMOD_CW;
        Pmr171ModeKey_Poll();
        CHECK(ts.dmod_mode == (c == 3 ? DEMOD_CW : DEMOD_USB));
        ts.dmod_mode = DEMOD_USB; Pmr171ModeKey_Poll(); CHECK(ts.dmod_mode == DEMOD_USB);
    }
    /* dec-chan (review-n10 2): a decoder on over voice on the VFO (side v), a channel stored on side s recalled, the
     * decoder stopped on it, in receive or during an over (k): the channel's side, not the VFO's; then back on the VFO
     * (apply_named's order: OwnSave, the channel, NotPick; own_mode, OwnBack, NotPick): voice's own there */
    for (int v = 0; v < 2; v++) for (int s = 0; s < 2; s++) for (int d = 0; d < 2; d++) for (int k = 0; k < 2; k++) for (int b = 0; b < 2; b++) {
        reset(UM_RG_ITU2, b ? 14200000u : 7150000u);
        ts.band = &bands[b];
        const uint8_t own = v ? DEMOD_LSB : DEMOD_USB, ch = s ? DEMOD_LSB : DEMOD_USB;
        ts.dmod_mode = own;
        TURN(if (d) pmr171_decoder = 6; else pmr171_ft8_mode = 1);
        const uint8_t dec = ts.dmod_mode;
        const uint32_t dial = df.tune_new;
        (void)Pmr171ModeKey_Now(); Pmr171ModeKey_OwnSave();
        df.tune_new = b ? 7171000u : 14230000u; set_cat_mode(s ? CAT_M_LSB : CAT_M_USB); Pmr171ModeKey_NotPick(7u);
        (void)Pmr171ModeKey_Now();
        if (k) ts.txrx_mode = TRX_MODE_TX;
        TURN(pmr171_ft8_mode = pmr171_decoder = 0);
        ts.txrx_mode = TRX_MODE_RX; Pmr171ModeKey_Poll();
        CHECK(ts.dmod_mode == ch && Pmr171ModeKey_Now() == (s ? UK_MD_LSB : UK_MD_USB));
        TURN(pmr171_ft8_mode = 1); TURN(pmr171_ft8_mode = 0);   /* once more, now over the channel's voice */
        CHECK(ts.dmod_mode == ch);
        set_mode(dec, 0); df.tune_new = dial; Pmr171ModeKey_OwnBack(); Pmr171ModeKey_NotPick(NO_CHAN);
        CHECK(ts.dmod_mode == own && Pmr171ModeKey_Now() == (v ? UK_MD_LSB : UK_MD_USB));
        CHECK(!sb_mem[UK_MD_FT8] && !sb_mem[UK_MD_SSTV]);
    }
    /* the decoder still on when the VFO is back, whoever started it where: its side there, then voice's own when it stops */
    for (int v = 0; v < 2; v++) for (int c = 0; c < 2; c++) {
        reset(UM_RG_ITU2, 7150000u);
        ts.dmod_mode = v ? DEMOD_LSB : DEMOD_USB;
        const uint8_t own = ts.dmod_mode;
        if (c) TURN(pmr171_ft8_mode = 1);
        const uint8_t kept = ts.dmod_mode;
        (void)Pmr171ModeKey_Now(); Pmr171ModeKey_OwnSave();
        df.tune_new = 14230000u; set_cat_mode(v ? CAT_M_USB : CAT_M_LSB); Pmr171ModeKey_NotPick(7u);
        if (!c) TURN(pmr171_ft8_mode = 1);
        (void)Pmr171ModeKey_Now();
        set_mode(kept, 0); df.tune_new = 7150000u; Pmr171ModeKey_OwnBack(); Pmr171ModeKey_NotPick(NO_CHAN);
        CHECK(ts.dmod_mode == kept && Pmr171ModeKey_Now() == UK_MD_FT8);
        TURN(pmr171_ft8_mode = 0);
        CHECK(ts.dmod_mode == own);
    }
    /* sb-mark: the side after a mode screen's name: DIGI's own, else the demod's; CW, AM and FM show none */
    for (int l = 0; l < 2; l++) for (uint8_t m = 0; m < DEMOD_NUM_MODE; m++) {
        ts.dmod_mode = m; ts.digi_lsb = (uint8_t)l;
        const char *w = m == DEMOD_DIGI ? (l ? "-L" : "-U") : m == DEMOD_LSB ? "-L" : m == DEMOD_USB ? "-U" : "";
        CHECK(!strcmp(Pmr171UiModes_Side(), w));
    }

    /* freedv-out: mode 9 was FreeDV. "Mode" set to it from the app, the cable or a script is refused as a number past
     * the last mode is, from every mode: the mode, side, codec, dial, decoder and every sideband pick stay as they were */
    for (unsigned from = 0; from < UK_MODES; from++) {
        if (from == UK_MD_FDV) continue;
        reset(UM_RG_ITU2, 14100000u);
        CHECK(Pmr171ModeKey_Set(from) != 0);
        const uint8_t dm = ts.dmod_mode, dl = ts.digi_lsb, dg = ts.digital_mode, ft = pmr171_ft8_mode, de = pmr171_decoder, au = sb_auto;
        const uint32_t hz = df.tune_new;
        uint8_t picks[UK_MODES];
        for (unsigned i = 0; i < UK_MODES; i++) picks[i] = sb_mem[i];
        const unsigned no[] = { UK_MD_FDV, UK_MODES };
        for (unsigned k = 0; k < 2; k++) {
            CHECK(Pmr171ModeKey_Set(no[k]) == 0);
            CHECK(ts.dmod_mode == dm && ts.digi_lsb == dl && ts.digital_mode == dg && df.tune_new == hz);
            CHECK(pmr171_ft8_mode == ft && pmr171_decoder == de && sb_auto == au);
            for (unsigned i = 0; i < UK_MODES; i++) CHECK(sb_mem[i] == picks[i]);
        }
    }
    cw_codes();

    printf("test_modeset_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
