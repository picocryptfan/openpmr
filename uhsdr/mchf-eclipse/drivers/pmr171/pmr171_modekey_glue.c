/* SPDX-License-Identifier: GPL-3.0-or-later
 * The MODE key on the radio (pmr171_modekey_glue.h). Each mode keeps its own filter through
 * UHSDR's mode change; the modes glue moves to the mode's home screen when it sees the
 * change. A change during an FT8 send stops it: the FT8 glue's send_tick sees the mode or
 * id 523 change (stop 9, FXR_S_MODE). decoders-mode: the mode picked runs its decoder (523 or 540)
 * and the one left stops; a digital mode starts on um_dial_start's frequency, sideband and
 * filter, and the frequency it is left at is kept for its band (not forced; RAM only, gone at
 * power off). Receive only: refused while sending or tuning, and nothing here keys. */
#include "uhsdr_board.h"
#include "ui_driver.h"
#include "ui_configuration.h"
#include "radio_management.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_modekey_glue.h"
#include "pmr171_keys_glue.h"   /* ft8-stall-2: pmr171_linkdiag */
#include "uikeys.h"
#include "pmr171_dec_glue.h"
#include "pmr171_txpolicy_glue.h"
#include "audio_driver.h"
#include "audio_filter.h"
#include "uimodes.h"
#include "sbflip.h"
#include "pmr171_chanui_glue.h"   // review-251b R2: a frequency set names no channel

_Static_assert(UK_ID_MODE_KEYS == EEPROM_PMR171_MODE_KEYS, "the MODE key's id");
_Static_assert(PMR171_MODE_KEYS_DEF == UK_MODE_KEYS_DEF && PMR171_MODE_KEYS_ALL == UK_MODE_KEYS_ALL, "the press list's bits");

static uint8_t sb_mem[UK_MODES];           /* sideband-free: each mode's last sideband (uk_sb_*) */
uint16_t pmr171_sb_keep[PMR171_SB_KEEP_IDS];   /* sb-poweroff: sb_mem saved with the settings (992-994, uk_sb_keep) */
_Static_assert(UK_SB_KEEP_IDS == PMR171_SB_KEEP_IDS && EEPROM_PMR171_SB_KEEP + PMR171_SB_KEEP_IDS <= EEPROM_FIRST_UNUSED,
               "the kept sidebands' store ids");
static uint8_t sb_auto = UK_MODES, sb_auto_lsb;   /* #72, sideband-auto: a mode on its start side from uk_sb_rows, not
                                                   * a pick, until the user's first; UK_MODES none */
static uint32_t sb_old;                    /* sb-pick: modes whose pick an older build saved (uk_sb_old) */
static uint8_t sb_hold = UK_MODES, sb_hold_lsb;   /* sb-pick: a mode whose side a program named: held (RAM) over the program's
                                                   * own frequency, band and VFO sets; UK_MODES none */
static bool sb_prog;                       /* sb-pick: a program's move is under way (Prog) */
static uint8_t sb_oth, sb_oth_band;        /* side-lows: the other VFO's demod + 1 (LSB or USB, 0 none) as a program left or named it, and
                                            * the band it was on */
static bool sb_oth_named;                  /* side-lows: named by the program for that VFO: held at the program's swap (SwapDemod) */
static bool sb_by_hand;                    /* app-hand: what the link sets now is a person's tap in the app (Hand) */
static uint8_t last_heard = UK_MODES, last_dmod;   /* decoder-side: Now's mode and demod at its last look */
static uint8_t voice_dm, voice_band = 0xFFu;   /* decoder-side 2: voice SSB's last side, and the band it was on */
#define NO_CHAN 0xFFFFu                    /* chanui.h CHANUI_ON_NONE, scan.h SCAN_NO_MEM */
static uint16_t on_chan = NO_CHAN, voice_ch = NO_CHAN;   /* dec-chan: the channel the radio is on (NotPick's); the one voice_dm was on */
static uint8_t own_dec, own_voice;         /* dec-chan: the VFO left for a channel: a decoder was on, and voice's side there */
static uint8_t stop_owed, stop_dm;         /* stop-keyed: a decoder stopped while keyed, voice's side owed after the over; the demod then */
static uint8_t sb_back;                    /* Back: LSB or USB is voice to go back to, not a flip */
static uint8_t last_ft = 1, last_js = 3;   /* id 523's last FT8 or FT4, and last JS8 submode */
static uint32_t dial_mem[UM_DIAL_ROWS];    /* the operator's last frequency per dial row: mode and band */
uint16_t pmr171_dial_keep[UM_DIAL_KEEP_IDS];   /* small-fixes: the most recent of them, saved with the settings (826-873) */
static uint8_t dial_restored;                /* keep put back in dial_mem, once, after the settings load */
_Static_assert(UM_DIAL_KEEP_IDS == PMR171_DIAL_KEEP_IDS && EEPROM_PMR171_DIAL_KEEP + PMR171_DIAL_KEEP_IDS <= EEPROM_FIRST_UNUSED,
               "the kept frequencies' store ids");
_Static_assert((int)UM_RG_ITU1 == (int)TXP_REGION_ITU1 && (int)UM_RG_ITU2 == (int)TXP_REGION_ITU2 && (int)UM_RG_ITU3 == (int)TXP_REGION_ITU3
               && (int)UM_RG_CANADA == (int)TXP_REGION_CANADA && (int)UM_RG_US == (int)TXP_REGION_US, "the regions as txp_region_t");

/* The nearest of UHSDR's filter paths to hz for the mode (as pmr171_oproto_glue.c set_filter). */
static void set_filter(uint32_t hz)
{
    const uint16_t fmode = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);
    uint8_t best = 0;
    uint32_t best_d = UINT32_MAX;
    for (uint8_t p = 1; p < AUDIO_FILTER_PATH_NUM; p++) {
        if (!AudioFilter_IsApplicableFilterPath(PATH_ALL_APPLICABLE, fmode, p))
            continue;
        const uint32_t w = FilterInfo[FilterPathInfo[p].id].width;
        const uint32_t d = w > hz ? w - hz : hz - w;
        if (d < best_d) { best_d = d; best = p; }
    }
    if (best == 0 || best == ts.filter_path)
        return;
    ts.filter_path_mem[fmode][0] = best;
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);
    UiDriver_UpdateDisplayAfterParamChange();
}

static void note(void)
{
    const uint8_t v = pmr171_ft8_mode;
    if (v == 1u || v == 2u) last_ft = v;
    else if (v >= 3u && v <= 6u) last_js = v;
}

/* sb-pick: mode h set to side lsb by hand or a program, at the dial now: a pick, kept and saved at power off, only when
 * it isn't the recommended side there (uk_sb_hand); that side ends the pick and is automatic again */
static void sb_hand(unsigned h, int lsb)
{
    const int kept = uk_sb_hand(sb_mem, h, lsb, df.tune_new);
    sb_old &= ~(1ul << h);
    uk_sb_keep(pmr171_sb_keep, sb_mem);   /* sb-poweroff: and saved at power off */
    uk_sb_mark(pmr171_sb_keep, sb_mem, sb_old);
    sb_auto = kept ? UK_MODES : (uint8_t)h;
    sb_auto_lsb = (uint8_t)lsb;
    sb_oth = 0;   /* picked since a program named the other VFO's side: the pick counts there too (ProgSide puts a program's own back) */
    if (h != sb_hold || lsb != sb_hold_lsb) sb_hold = UK_MODES;   /* another side than a program's: its hold ends (ProgSide holds after this) */
}

/* the side mode m goes on at hz, no pick made: the side a program holds while it moves, else uk_sb_side's. Any other
 * start or band change ends the hold */
static int sb_at(unsigned m, uint32_t hz)
{
    if (!sb_prog) { sb_hold = UK_MODES; sb_oth = 0; }
    const int lsb = m == sb_hold ? sb_hold_lsb : uk_sb_side(sb_mem, m, hz);
    sb_auto = sb_mem[m] && uk_sb_pick(sb_mem, m) == lsb ? UK_MODES : (uint8_t)m;   /* a held side beside the user's pick is none */
    sb_auto_lsb = (uint8_t)lsb;
    return lsb;
}

static int sb_now(unsigned h);
/* the mode heard now (uk_mode), nothing noted (review-239 round 2: SbLoad's too) */
static unsigned heard(void)
{
    unsigned base = UK_MODES;
    switch (ts.dmod_mode)
    {
    case DEMOD_LSB: base = UK_MD_LSB; break;
    case DEMOD_USB: base = UK_MD_USB; break;
    case DEMOD_CW:  base = UK_MD_CW; break;
    case DEMOD_AM:  base = UK_MD_AM; break;
    case DEMOD_FM:  base = UK_MD_FM; break;
    case DEMOD_DIGI:
        base = ts.digital_mode == DigitalMode_RTTY ? UK_MD_RTTY : ts.digital_mode == DigitalMode_BPSK ? UK_MD_PSK
             : ts.digital_mode == DigitalMode_None ? UK_MD_DIGI : UK_MODES;
        break;
    default: break;
    }
    return uk_mode_heard(base, pmr171_ft8_mode, pmr171_decoder);
}

unsigned Pmr171ModeKey_Now(void)
{
    note();
    const unsigned h = heard();
    const int lsb = sb_now(h);
    /* decoder-side: a decoder turned on past Set (the link's FT8_CTL and JS8_CTL, the settings rows) finds the side the
     * mode before it left in the demod: not a pick, so the next band change puts it on uk_sb_side's */
    const bool past = h != last_heard && ts.dmod_mode == last_dmod;
    if ((h == UK_MD_LSB || h == UK_MD_USB) && !stop_owed && !(past && uk_sb_kind(last_heard) == UK_SB_DMOD))
    { voice_dm = ts.dmod_mode; voice_band = (uint8_t)ts.band->band_mode; voice_ch = on_chan; }   /* voice's own side, not one a decoder left */
    if (past && lsb >= 0 && uk_sb_kind(h) == UK_SB_DMOD) { sb_auto = (uint8_t)h; sb_auto_lsb = (uint8_t)lsb; }
    last_heard = (uint8_t)h;
    last_dmod = ts.dmod_mode;
    if (lsb < 0) return h;
    const bool on_pick = h != sb_auto && sb_mem[h] && uk_sb_pick(sb_mem, h) == lsb;
    /* a flip by any way in (STATE_SET, CAT, UHSDR's menu) goes by sb_hand's rule; a start side and a pick in use aren't
     * one, but an older build's pick that is the recommended side here ends */
    if (on_pick ? (sb_old >> h & 1u) && uk_sb_rec(h, df.tune_new) == lsb : !(h == sb_auto && lsb == sb_auto_lsb))
        sb_hand(h, lsb);
    return h;
}

/* sb-pick: a program (CAT, the FT-817 set, the link) named the side now in use, new or in use already: looked at now, at the
 * dial it was set at, and held over the program's own moves */
void Pmr171ModeKey_ProgSide(void)
{
    const uint8_t oth = sb_oth;   /* the side found now is the program's, no pick: what it named for the other VFO stays */
    const unsigned h = Pmr171ModeKey_Now();
    const int lsb = sb_now(h);
    if (sb_by_hand || lsb < 0)
        return;
    sb_oth = oth;
    sb_hold = (uint8_t)h;
    sb_hold_lsb = (uint8_t)lsb;
}

/* side-lows: stock CAT's mode frame has both VFOs' modes: dm the other VFO's demod now, is_new when the frame changed it. A
 * side new to the radio, or the one that VFO was left on when the program swapped away, is that VFO's own, named: held at the
 * program's swap instead of this VFO's */
void Pmr171ModeKey_ProgOther(uint16_t dm, int is_new)
{
    (void)Pmr171ModeKey_Now();   /* the user's own flip since the last look first */
    if (!is_new && !(sb_oth == dm + 1u && sb_oth_band == ts.band->band_mode))
        return;
    sb_oth_named = dm == DEMOD_LSB || dm == DEMOD_USB;
    sb_oth = sb_oth_named ? (uint8_t)(dm + 1u) : 0;
    sb_oth_band = (uint8_t)ts.band->band_mode;
}

/* sb-pick: around a program's own band change or VFO swap: a side it set stays, as it did when every side was a pick */
void Pmr171ModeKey_Prog(int on)
{
    if (on) (void)Pmr171ModeKey_Now();   /* the user's own flip since the last look first */
    sb_prog = on && !sb_by_hand;
}
int Pmr171ModeKey_InProg(void) { return sb_prog; }

/* app-hand: around a STATE_SET that a person made in the app (OPROTO_SET_BY): its side and its moves go by the radio's own
 * keys' rule, not a program's */
void Pmr171ModeKey_Hand(int on)
{
    if (on) (void)Pmr171ModeKey_Now();
    sb_by_hand = on != 0;
}

/* sideband-free part 3: mode h's sideband now, 1 LSB, 0 USB, -1 none (or the demod isn't the one it keeps it in:
 * DSC on VHF and APRS are FM) */
static int sb_now(unsigned h)
{
    switch (uk_sb_kind(h))
    {
    case UK_SB_DMOD: return ts.dmod_mode == DEMOD_LSB ? 1 : ts.dmod_mode == DEMOD_USB ? 0 : -1;
    case UK_SB_DIGI: return ts.dmod_mode == DEMOD_DIGI ? ts.digi_lsb != 0 : -1;
    default:         return -1;
    }
}

/* sideband-free part 3: the side mode m starts on, set where UHSDR keeps it: the user's last pick, else
 * (sideband-auto) uk_sb_rows' side for the band, not noted as a pick; not UHSDR's side by frequency. The
 * demod's modes: Set's own. sb-rtty: RTTY's row is LSB on the HF bands. */
static void sb_start(unsigned m, uint32_t hz)
{
    const int k = uk_sb_kind(m);
    if (k == UK_SB_DIGI)
    {   /* RTTY, PSK, plain DIGI (RTTY's polarity follows it) */
        ts.digi_lsb = (uint8_t)sb_at(m, hz);
    }
    if (m == UK_MD_CW) ts.cw_lsb = false;   /* sideband-free round 5: CW has one side, the upper */
}

/* sideband-free (#72, round 7): RTTY and PSK (sb-digi: plain DIGI too) share ts.digi_lsb, so a way into DIGI that changes ts.digital_mode
 * (the A/B swap, a band change, UHSDR's digital mode box) sets the side to the new mode's own pick, USB until one */
void Pmr171ModeKey_DigiStart(void)
{
    if (ts.txrx_mode == TRX_MODE_TX)
        return;   /* review-333-3 L5: keyed, the mode set after this is refused (RadioManagement_SetDemodMode): the side stays with it */
    if (ts.digital_mode == DigitalMode_RTTY) sb_start(UK_MD_RTTY, df.tune_new);
    else if (ts.digital_mode == DigitalMode_BPSK) sb_start(UK_MD_PSK, df.tune_new);
    else if (ts.digital_mode == DigitalMode_None) sb_start(UK_MD_DIGI, df.tune_new);   /* sb-digi: plain DIGI's own pick */
}

/* sb-rtty: UHSDR's other-side toggle in DIGI (RadioManagement_NextAlternativeDemodMode: the SIDEBAND action,
 * channel mode's MODE held): the side flips and is the mode's pick at once, so a band change, the A/B swap or
 * a CAT mode set before the next look keeps it */
void Pmr171ModeKey_DigiFlip(void)
{
    ts.digi_lsb = !ts.digi_lsb;
    (void)Pmr171ModeKey_Now();
}

/* freedv-out: a radio left in FreeDV, or a band memory that holds it, comes back in plain SSB on the side FreeDV had
 * (its pick in sb_mem, USB with none). After the settings load, before anything sets the mode. */
static void fdv_gone(void)
{
    const uint8_t dm = uk_sb_pick(sb_mem, UK_MD_FDV) ? DEMOD_LSB : DEMOD_USB;
    if (ts.digital_mode == DigitalMode_Gone1)
    {
        ts.digital_mode = DigitalMode_None;
        if (ts.dmod_mode == DEMOD_DIGI) ts.dmod_mode = dm;
    }
    for (unsigned v = 0; v < VFO_MAX; v++)
        for (unsigned b = 0; b < MAX_BANDS; b++)
        {
            VfoReg *r = &vfo[v].band[b];
            if (r->digital_mode != DigitalMode_Gone1) continue;
            r->digital_mode = DigitalMode_None;
            if (r->decod_mode == DEMOD_DIGI) r->decod_mode = dm;
        }
}

/* sb-poweroff: after the settings load (UiConfiguration_LoadEepromValues), the picks saved at power off back in
 * sb_mem, and a start in DIGI (RTTY, PSK, plain DIGI) on its own pick, else uk_sb_rows' side (a new store, a
 * settings reset). Review-239 round 2: a mode that keeps its side in the demod (FT8, SSTV and the like) the same way,
 * at the dial loaded; either start re-arms sb_auto, so the table's side isn't noted as a pick. Voice SSB: untouched */
void Pmr171ModeKey_SbLoad(void)
{
    uk_sb_restore(sb_mem, pmr171_sb_keep);
    sb_old = uk_sb_old(sb_mem, pmr171_sb_keep);
    fdv_gone();
    sb_auto = UK_MODES;
    if (ts.dmod_mode == DEMOD_DIGI) Pmr171ModeKey_DigiStart();
    else ts.dmod_mode = (uint8_t)Pmr171ModeKey_SideAt(heard(), ts.dmod_mode, df.tune_new);
    last_heard = (uint8_t)heard();   /* decoder-side: a decoder turned on before the first Now */
    last_dmod = ts.dmod_mode;
}

/* sideband-free part 3: mode was flipped to side flip (1 LSB, 0 USB), written where UHSDR keeps it; the demod to set */
static uint8_t sb_set(unsigned was, int flip)
{
    const int k = uk_sb_kind(was);
    if (k == UK_SB_DIGI) ts.digi_lsb = (uint8_t)flip;
    return k == UK_SB_DIGI ? DEMOD_DIGI : flip ? DEMOD_LSB : DEMOD_USB;
}

/* sideband-auto: a band change (UiDriver_SelectBandMemory) to the band memory's demod dm at hz. In a mode that keeps
 * its side in the demod (FT8, SSTV, NavTex and the like), the mode's side for the new band: the user's last pick,
 * else uk_sb_rows', not noted as a pick; not the SSB side the band memory holds. Any other mode: dm. */
/* the mode heard once the demod is dm, LSB or USB: one left on in CW, AM or FM is heard again */
static unsigned heard_on(uint16_t dm)
{
    (void)Pmr171ModeKey_Now();   /* a flip not yet looked at is noted first */
    return uk_mode_heard(dm == DEMOD_LSB ? UK_MD_LSB : UK_MD_USB, pmr171_ft8_mode, pmr171_decoder);
}
uint16_t Pmr171ModeKey_BandDemod(uint16_t dm, uint32_t hz)
{
    if (dm != DEMOD_LSB && dm != DEMOD_USB)
        return dm;
    return Pmr171ModeKey_SideAt(heard_on(dm), dm, hz);
}

/* side-lows: BandDemod for the A/B swap (RadioManagement_ToggleVfoAB, ts still on the VFO left): a program's swap to a VFO
 * whose side it named takes that side, and the hold with it; the one left is noted with the side it had. With none named the
 * side held stays, as over the program's other moves. A hand's swap: no program's side */
uint16_t Pmr171ModeKey_SwapDemod(uint16_t dm, uint32_t hz)
{
    const bool named = sb_oth_named && sb_oth == dm + 1u && sb_oth_band == ts.band->band_mode;
    sb_oth = 0;
    sb_oth_named = false;
    if (sb_prog && (dm == DEMOD_LSB || dm == DEMOD_USB))
    {
        const unsigned h = heard_on(dm);
        if (uk_sb_kind(h) == UK_SB_DMOD && sb_now(h) >= 0 && (named || h == sb_hold))
        {
            sb_oth = (uint8_t)(ts.dmod_mode + 1u);
            sb_oth_band = (uint8_t)ts.band->band_mode;
            sb_oth_named = named;
        }
        if (named && uk_sb_kind(h) == UK_SB_DMOD)
        {
            sb_hold = (uint8_t)h;
            sb_hold_lsb = dm == DEMOD_LSB;
        }
    }
    return Pmr171ModeKey_BandDemod(dm, hz);
}

/* sideband-auto-2 (review-239): the demod dm for mode h (Pmr171ModeKey_Now's, taken before the move) at hz: in a mode
 * that keeps its side in the demod, the user's last pick, else uk_sb_rows' side, not noted as a pick; else dm. A
 * frequency jump (band_to) puts it on the demod it keeps, the VFO A/B swap (BandDemod) on VFO B's */
uint16_t Pmr171ModeKey_SideAt(unsigned h, uint16_t dm, uint32_t hz)
{
    if ((dm != DEMOD_LSB && dm != DEMOD_USB) || h >= UK_MODES || uk_sb_kind(h) != UK_SB_DMOD)
        return dm;
    return sb_at(h, hz) ? DEMOD_LSB : DEMOD_USB;
}

/* a decoder stopped: voice's side on this band, or on this channel; a channel recalled with the decoder on keeps the
 * side it was stored with, in the demod now (a recall leaves ts.band on the VFO's); else the band's own */
static uint16_t voice_side(void)
{
    if (voice_band == ts.band->band_mode && voice_ch == on_chan)
        return voice_dm;
    return on_chan != NO_CHAN ? ts.dmod_mode : (uint16_t)Pmr171ModeKey_SsbSide(df.tune_new);
}

/* dec-chan: the VFO is left for a channel or a scan (vfo_snap): voice's side on it, and whether a decoder is on, whose
 * side is then the one the VFO's mode is kept with */
void Pmr171ModeKey_OwnSave(void)
{
    const unsigned h = Pmr171ModeKey_Now();
    own_dec = uk_sb_kind(h) == UK_SB_DMOD || stop_owed;
    own_voice = (uint8_t)((h == UK_MD_LSB || h == UK_MD_USB) && !stop_owed ? ts.dmod_mode : voice_side());
}

/* and the VFO is back with the mode it had (apply_named, after own_mode and its dial): a decoder stopped on the channel
 * left the VFO its side, so voice goes on its own */
void Pmr171ModeKey_OwnBack(void)
{
    const unsigned h = heard();
    if (own_dec && (h == UK_MD_LSB || h == UK_MD_USB) && ts.dmod_mode != own_voice)
        UiDriver_SetDemodMode(own_voice);
    voice_dm = own_voice;   /* and for a decoder still on, stopped on the VFO */
    voice_band = (uint8_t)ts.band->band_mode;
    voice_ch = NO_CHAN;
}

/* the owner, 21 Dec 2026: "Set the side band automatically for the default or recommended side band for each band and mode" */
void Pmr171ModeKey_DecSide(unsigned was)
{
    const unsigned h = Pmr171ModeKey_Now();
    if (h == was)
        return;   /* no other mode */
    const bool stop = uk_sb_kind(was) == UK_SB_DMOD && (h == UK_MD_LSB || h == UK_MD_USB);
    stop_owed = 0;
    if (ts.tune || ts.txrx_mode != TRX_MODE_RX)
    {   /* keyed: a start's side waits for the next band change, a stop's for the over's end (Poll) */
        if (stop) { stop_owed = 1; stop_dm = ts.dmod_mode; }
        return;
    }
    uint16_t dm = Pmr171ModeKey_SideAt(h, ts.dmod_mode, df.tune_new);
    if (stop)
        dm = voice_side();
    if (dm != ts.dmod_mode)
        UiDriver_SetDemodMode(dm);
    last_dmod = ts.dmod_mode;
}

/* stop-keyed: from the main loop (Pmr171UiKeys_Poll): the over ended, voice back on its side. Not when a mode, a decoder
 * or a side was set since: that stands */
void Pmr171ModeKey_Poll(void)
{
    if (!stop_owed || ts.tune || ts.txrx_mode != TRX_MODE_RX || ts.ptt_req)
        return;
    stop_owed = 0;
    const unsigned h = heard();
    if ((h != UK_MD_LSB && h != UK_MD_USB) || ts.dmod_mode != stop_dm)
        return;
    const uint16_t dm = voice_side();
    if (dm != ts.dmod_mode)
        UiDriver_SetDemodMode(dm);
    last_heard = (uint8_t)heard();
    last_dmod = ts.dmod_mode;
}

/* sideband-auto-2 (review-239, finding 3): UHSDR's LSB/USB auto-select (RadioManagement_SSB_AutoSideBand) on
 * uk_sb_rows' voice side at hz, not its own 10 MHz rule: USB on 60 m whatever the setting */
uint32_t Pmr171ModeKey_SsbSide(uint32_t hz)
{
    return uk_sb_rec(UK_MD_USB, hz) == 1 ? DEMOD_LSB : DEMOD_USB;
}

/* ssb-band-side (the owner's yes to #239's question 2, 22 Dec 2026): a band change (BandNew) or a jump into another
 * band (band_to) puts voice SSB on uk_sb_rows' side at hz, whatever side it left or the band memory holds; a hand
 * pick then holds within the band (a jump inside it, the A/B swap, a restart: SideAt and BandDemod leave it).
 * Mode h (Pmr171ModeKey_Now's, before the move) with demod dm: SSTV, FT8 and the like as SideAt, others dm */
uint16_t Pmr171ModeKey_BandSide(unsigned h, uint16_t dm, uint32_t hz)
{
    if ((dm == DEMOD_LSB || dm == DEMOD_USB) && h < UK_MODES && uk_sb_kind(h) != UK_SB_DMOD)
        return (uint16_t)Pmr171ModeKey_SsbSide(hz);
    return Pmr171ModeKey_SideAt(h, dm, hz);
}

/* ssb-band-side: BandDemod for a change to another band (UiDriver_SelectBandMemory), voice SSB on the band's side */
uint16_t Pmr171ModeKey_BandNew(uint16_t dm, uint32_t hz)
{
    if (dm != DEMOD_LSB && dm != DEMOD_USB)
        return dm;
    return Pmr171ModeKey_BandSide(heard_on(dm), dm, hz);
}

/* sideband-free round 5: CW is its own mode with no sideband choice (@picocryptfan, 16 Dec 2026: "Cw is its own
 * mode. Its just a carrier"): it receives on the upper side, after a band change too, never UHSDR's side by
 * frequency (UiDriver_SelectBandMemory's CalculateCWSidebandMode) */
int Pmr171ModeKey_CwLsb(void)
{
    return 0;
}

/* sideband-free round 5: CW's one side (as CwLsb) at power-on, after a CW dial-mode change and UHSDR's menu, not
 * UHSDR's by frequency or a saved CW-L */
void Pmr171ModeKey_CwStart(void)
{
    ts.cw_lsb = false;
}

static int mk_set(unsigned m)
{
    if (m >= UK_MODES || m == UK_MD_FDV || ts.tune || ts.txrx_mode != TRX_MODE_RX)
        return 0;
    const unsigned was = Pmr171ModeKey_Now();   /* note()s too */
    stop_owed = 0;   /* stop-keyed: the user's pick stands */
    const int now = sb_now(was);
    const int flip = now < 0 || sb_back ? -1 : uk_sb_flip(was, now, m);
    if (flip >= 0)
    {   /* sideband-free: LSB or USB picked in a mode that keeps itself: the sideband flips, mode and dial stay */
        sb_hand(was, flip);
        UiDriver_SetDemodMode(sb_set(was, flip));
        return 1;
    }
    const uint32_t hz = df.tune_new;
    sb_auto = sb_hold = UK_MODES;   /* a new mode starts */
    if (!dial_restored)
    {
        um_dial_restore(pmr171_dial_keep, pmr171_region, dial_mem);   /* the last start's, saved at power off */
        dial_restored = 1;
    }
    um_dial_leave(was, pmr171_region, hz, dial_mem);   /* the frequency the old mode is left at, for next time */
    um_dial_keep(pmr171_dial_keep, was, pmr171_region, hz);   /* and kept over power off */
    um_dial_t d = um_dial_digital(m) ? um_dial_start(m, pmr171_region, hz, dial_mem) : (um_dial_t){ 0, 0, UM_SB_USB, 0 };
    uint8_t dm = DEMOD_USB, dig = DigitalMode_None;
    switch (m)
    {
    case UK_MD_LSB: dm = DEMOD_LSB; break;
    case UK_MD_CW:  dm = DEMOD_CW; break;   /* CW keeps its side */
    case UK_MD_AM:  dm = DEMOD_AM; break;
    case UK_MD_FM:  dm = DEMOD_FM; break;
    case UK_MD_DIGI: dm = DEMOD_DIGI; break;   /* no codec: the USB sound card's audio */
    case UK_MD_RTTY: dm = DEMOD_DIGI; dig = DigitalMode_RTTY; break;
    case UK_MD_PSK:  dm = DEMOD_DIGI; dig = DigitalMode_BPSK; break;
    case UK_MD_APRS: dm = DEMOD_FM; break;
    default: break;   /* USB, FT8, FT4, JS8, WSPR, Olivia, NavTex, DSC, Feld Hell, SSTV, WeFax */
    }
    if (d.hz)
        dm = d.sb == UM_SB_LSB ? DEMOD_LSB : d.sb == UM_SB_FM ? DEMOD_FM : DEMOD_USB;
    if (uk_sb_kind(m) == UK_SB_DMOD && (dm == DEMOD_USB || dm == DEMOD_LSB))
    {   /* sideband-free: USB the first time, then the mode's last pick; a table dial moves up 3 kHz on LSB, so
         * the passband holds the same signals (sbflip.h), a remembered one is where the user left it. Round 6:
         * not SSTV's, which isn't mirrored (pmr171_dec_glue.c dec_mirror): its picture is on the side picked.
         * #72 (the owner, 17 Dec 2026): SSTV starts on the table's LSB at 3845, 3735 and 7171 kHz until the
         * user's first pick, USB everywhere else; neither start is noted as a pick. sideband-auto (the owner,
         * 21 Dec 2026): every such mode starts on uk_sb_rows' side where it lands (SSTV: LSB below 10 MHz but
         * 60 m, which holds #72's dials) until the user's first pick, and that start isn't a pick either */
        const bool lsb = sb_at(m, d.hz ? d.hz : hz) != 0;
        if (lsb && d.hz && !d.remembered && dm == DEMOD_USB && m != UK_MD_SSTV) d.hz += SBF_SPAN_HZ;
        dm = lsb ? DEMOD_LSB : DEMOD_USB;
    }
    Pmr171Ft8_SetMode(uk_mode_523(m, last_ft, last_js));
    pmr171_decoder = uk_mode_dec(m, d.hz ? d.hz : hz);   /* 0 stops the one running */
    sb_start(m, d.hz ? d.hz : hz);   /* RTTY, PSK, plain DIGI: the user's last side, the recommended one until the first pick; CW: its one side */
    if (dm == DEMOD_DIGI)
    {
        if (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode != dig)
            UiDriver_SetDemodMode(DEMOD_USB);   /* the old codec off first */
        ts.digital_mode = dig;
    }
    { const uint32_t t0 = HAL_GetTick(); UiDriver_SetDemodMode(dm); Pmr171LinkDiag_Span(&pmr171_linkdiag.demod_ms, &pmr171_linkdiag.demod_n, t0); }
    last_heard = (uint8_t)heard();   /* decoder-side: a flip before the next Now is a pick */
    last_dmod = ts.dmod_mode;
    if (d.hz)
    {
        Pmr171ChanUi_FreqMoved(df.tune_new, d.hz);   /* review-251b R2: the mode's dial */
        df.tune_new = d.hz;
        { const uint32_t t0 = HAL_GetTick(); UiDriver_FrequencyUpdateLOandDisplay(true); Pmr171LinkDiag_Span(&pmr171_linkdiag.freq_set_ms, &pmr171_linkdiag.freq_set_n, t0); }
        if (d.width)
            set_filter(d.width);
    }
    return um_dial_digital(m) && !d.hz ? 2 : 1;
}

/* a side a channel, a scan or the VFO's return set (apply_named), not the user: no pick. Now is called before it. ch:
 * the channel, NO_CHAN for none. A program's own move off a channel (Prog) keeps the side it holds */
void Pmr171ModeKey_NotPick(uint16_t ch)
{
    on_chan = ch;
    const unsigned h = heard();
    const int lsb = sb_now(h);
    last_heard = (uint8_t)h;
    last_dmod = ts.dmod_mode;
    sb_auto = UK_MODES;
    if (!sb_prog || ch != NO_CHAN) { sb_hold = UK_MODES; sb_oth = 0; }
    stop_owed = 0;
    if (lsb >= 0 && !(sb_mem[h] && uk_sb_pick(sb_mem, h) == lsb)) { sb_auto = (uint8_t)h; sb_auto_lsb = (uint8_t)lsb; }
}

/* The FT8 and TEXT tiles' end: the mode before them, LSB and USB as voice, never a flip of the mode being left */
int Pmr171ModeKey_Back(unsigned m)
{
    sb_back = 1;
    const int r = Pmr171ModeKey_Set(m);
    sb_back = 0;
    return r;
}

int Pmr171ModeKey_Set(unsigned m)
{   /* ft8-stall-2: timed for the next radio run (pmr171_linkdiag.mode_set_ms) */
    const uint32_t t0 = HAL_GetTick();
    const int r = mk_set(m);
    Pmr171LinkDiag_Span(&pmr171_linkdiag.mode_set_ms, &pmr171_linkdiag.mode_set_n, t0);
    return r;
}
