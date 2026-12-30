/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: our key map on the main screen (pmr171_uikeys_glue.h, firmware/uikeys). */
#include "uhsdr_board.h"
#include "ui_driver.h"
#include "ui_lcd_hy28.h"
#include "radio_management.h"
#include "ui_spectrum.h"
#include "ui_configuration.h"
#include "pmr171_tune_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_meters_glue.h"
#include "pmr171_mainview_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_txcarrier_glue.h"   /* vu-join: Pmr171TxCarrier_VuW */
#include "pmr171_keys_glue.h"   /* pmr171_linkdiag, pmr171_knobdiag */
#include "pmr171_uiapps_glue.h"
#include "pmr171_eepromcal_glue.h"   /* fix-66-4: Q2's step on a band not measured */
#include "mainview.h"                 /* and its text (mv_fmt_unmeasured) */
#include "pmr171_fwupdate_glue.h"
#include "pmr171_uimodes_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_modekey_glue.h"
#if defined(PMR171_CAT)
#include "pmr171_oproto_glue.h"
#endif
#include "pmr171_font.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_cat_glue.h"
#include "pmr171_menu_glue.h"
#include "uikeys.h"
#include "alertline.h"
#include "uitime.h"   /* tune-wire: a tune's end words */
#include "txprotect.h"   /* txpr_one_line */
#include "settings.h"
#include "txpolicy.h"
#include "pmr171_txpolicy_glue.h"
#include "pmr171_txrefuse_glue.h"   /* ft8-stall-3: Pmr171TxRefuse_Keyed */
#include "rxpanel.h"
#include "pmr171_nb.h"
#include "pmr171_chanui_glue.h"
#include "cw_decoder.h"
#include "keys.h"
#include <stdio.h>
#include <string.h>

#ifndef PMR171_RX_ONLY
int Pmr171WsprTx_PanelKey(unsigned key, int is_long, int on_screen);   /* pmr171_wsprtx_glue.h */
int Pmr171Js8_PanelKey(unsigned key, int is_long, int on_screen);   /* pmr171_js8_glue.h, which takes <stdbool.h>: this file has UHSDR's bool */
#endif

#define FONT_SMALL 4   /* 8x8, as the main view's */
#define FONT_BIG   1   /* 16x24, the big frequency's */

static uk_state_t st;
static bool ready, uhsdr_has, bar_shown;
static uint32_t last_tick;
static struct { uint8_t key, is_long; int8_t arg; uint8_t link, kbd, row, slot; } q[8];   /* link: the press was a link's; row, slot: Pmr171UiKeys_Kbd */
static uint8_t kbd_row, kbd_slot;
static bool link_now;           /* the key a screen has is an app's */
static bool kbd_key, kbd_now;   /* the key going in, and the one a screen has, is a USB keyboard's */
static bool key_hand;   /* tune-outside: the press apply() works on is a hand's on the radio, so its let-go is seen */
static bool uk_link;   /* is_long: 0 short, 1 long, 2 double */
static uint8_t qh, qt, last_act = 0xffu;   /* last_act: enc-step part 2, the act apply() gave */
static mv_key_t bar[4];

static void push(unsigned key, uint8_t is_long, int arg)
{
    uint8_t n = (uint8_t)((qh + 1u) & 7u);
    if (n == qt)
    {
        if (key == UK_ENC && !uk_link)
            pmr171_knobdiag.full++;   /* enc-step */
        return;   /* full: the key is dropped */
    }
    q[qh].key = (uint8_t)key;
    q[qh].is_long = is_long;
    q[qh].arg = (int8_t)(arg > 100 ? 100 : arg < -100 ? -100 : arg);
    q[qh].link = uk_link;
    q[qh].kbd = kbd_key;
    q[qh].row = kbd_row;
    q[qh].slot = kbd_slot;
    qh = n;
}

void Pmr171UiKeys_Kbd(bool key, uint8_t row, uint8_t slot)
{
    kbd_key = key;
    kbd_row = row;
    kbd_slot = slot;
}

int Pmr171UiKeys_KbdNoTx(void) { return kbd_now ? 1 : 0; }
int Pmr171UiKeys_KeyLink(void) { return link_now ? 1 : 0; }

void Pmr171UiKeys_FromLink(bool link)
{
    uk_link = link;
}

bool Pmr171UiKeys_Queued(void)
{
    return qt != qh;
}

/* link-stops: the app's keys and turns still queued go, a hand's stay in order */
void Pmr171UiKeys_LinkForget(void)
{
    uint8_t n = qt;
    for (uint8_t i = qt; i != qh; i = (uint8_t)((i + 1u) & 7u))
        if (!q[i].link)
        {
            q[n] = q[i];
            n = (uint8_t)((n + 1u) & 7u);
        }
    qh = n;
}

static void limits(void)
{
    const rfp_tune_limits_t l = Pmr171Tune_Limits();
    st.lo = l.lo_hz;
    st.hi = l.hi_hz;
    const txp_plan_t* p = &txp_plans[pmr171_region < TXP_REGION_COUNT ? pmr171_region : TXP_REGION_NONE];
    st.band_4m = txp_span_in(p->ranges, p->count, UK_4M_LO_HZ, UK_4M_LO_HZ + 1u);   /* band-4m: only where the region has it */
}

static void init_once(void)
{
    if (ready)
        return;
    uk_init(&st, 0, 0);
    limits();
    ready = true;
    last_tick = HAL_GetTick();
}

unsigned Pmr171UiKeys_Who(uint32_t stable)
{
    if (!ts.menu_mode)
        uhsdr_has = false;
    else if (stable == 0)
        uhsdr_has = true;    /* the key that opened the menu is up: UHSDR has the keys */
    return uhsdr_has ? UK_S_UHSDR : ts.menu_mode ? UK_S_OPENING : UK_S_MAIN;
}

void Pmr171UiKeys_Event(bool is_long, uint8_t code)
{
    if (ts.menu_mode && !uhsdr_has)
        return;   /* the key that opened UHSDR's menu: nothing more */
    int a = 0;
    const unsigned k = uk_key_of_code(code, &a);
    if (k < UK_KEYS)
        push(k, is_long ? 1u : 0u, a);
}

void Pmr171UiKeys_ChanKey(bool is_long, uint8_t code)
{
    int a = 0;
    const uk_entry_t *e = uk_map(UK_SCR_CHAN, uk_key_of_code(code, &a));
    switch (e ? (is_long ? e->l : e->s) : UK_A_NONE)
    {
    case UK_A_NEXT_MODE:   UiDriver_Pmr171Action(P171_UA_MODE); break;
    case UK_A_SIDEBAND:    UiDriver_Pmr171Action(P171_UA_SIDEBAND); break;
    case UK_A_NEXT_FILTER: UiDriver_Pmr171Action(P171_UA_FILTER); break;
    case UK_A_TONE_BURST:  UiDriver_Pmr171Action(P171_UA_BURST); break;
    case UK_A_METER:       Pmr171MainView_NextMeter(); break;
    default: break;
    }
}

bool Pmr171UiKeys_BwOpen(void) { return uk_bw_open(&st) != 0; }

void Pmr171UiKeys_Double(uint8_t code)
{
    if (ts.menu_mode)
        return;   /* never given there (Pmr171UiKeys_DoubleCodes) */
    int a = 0;
    const unsigned k = uk_key_of_code(code, &a);
    if (k < UK_KEYS)
        push(k, 2u, a);
}

uint32_t Pmr171UiKeys_DoubleCodes(void)
{
    if (!ready || ts.menu_mode || Pmr171UiApps_Up() || Pmr171UiModes_Up() || !Pmr171MainView_Active())
        return 0;   /* every key immediate there */
    st.asleep = ts.lcd_blanking_flag;
    return uk_double_codes(&st);
}

bool Pmr171UiKeys_TakeTurn(int32_t d)
{
    if (!ready || d == 0 || (ts.menu_mode && !uhsdr_has))
        return false;
    if (ts.menu_mode)
    {
        push(UK_TURN, false, (int)d);   /* UHSDR's menu: the knob moves between rows */
        return true;
    }
    push(UK_TURN, false, (int)d);   /* the key line shows; a typed frequency closes */
    return uk_turn_taken(&st, Pmr171UiApps_Up(), Pmr171UiApps_Linked(), Pmr171UiModes_TakesTurn());   /* a list or panel the knob moves or changes, never tunes; the linked view closes and the dial tunes (encoder-fix) */
}

bool Pmr171UiKeys_Covers(void) { return ready && (st.panel != UK_P_NONE || Pmr171UiApps_Up()); }
void Pmr171UiKeys_Stays(uint32_t hz)
{
    static char t[24];
    if (st.msg != NULL && strcmp(st.msg, UK_MSG_NODIAL) == 0)
        return;   /* it says the dial was not moved already */
    snprintf(t, sizeof t, "stays on %lu.%03lu.%03lu", (unsigned long)(hz / 1000000u),
             (unsigned long)(hz / 1000u % 1000u), (unsigned long)(hz % 1000u));
    st.msg = t;
    st.bar_ms = UK_BAR_MS;
    Pmr171UiModes_Note(t);   /* a mode with a screen of its own says it there */
}
const char* Pmr171UiKeys_Message(void) { return ready ? st.msg : NULL; }
void Pmr171UiKeys_Note(const char* s)
{
    static char t[64];
    if (!ready || s == NULL)
        return;
    snprintf(t, sizeof t, "%s", s);
    for (char* p = t; *p; p++) { if (*p == '\n') { *p = ' '; } }
    st.msg = t;
    st.bar_ms = UK_BAR_MS;
}
bool Pmr171UiKeys_PanelNote(const char* s)
{
    if (!ready || st.panel == UK_P_NONE || s == NULL)
        return false;
    Pmr171UiKeys_Note(s);
    return true;
}
/* another note is on an open panel's key line: one said again every 10 ms while its cause lasts waits till that one's time is out */
bool Pmr171UiKeys_PanelHold(const char* s)
{
    return ready && st.panel != UK_P_NONE && s != NULL && st.msg != NULL && st.bar_ms != 0 && strcmp(st.msg, s) != 0;
}
const char* Pmr171UiKeys_Notice(void) { return ready ? uk_notice(&st) : NULL; }   /* keys-ind */

/* menus: channel mode's key line as last drawn, NULL for the main screen's; Poll follows it at RX only, as the
 * channel line waits while keyed or a key-up is asked (recall-keyed-3) */
static const char* const* chan_bar;
static unsigned chan_bar_n;

const mv_key_t* Pmr171UiKeys_Bar(size_t* n)
{
    if (chan_bar != NULL)
    {   /* menus: channel mode or a scan has the keys: its line, not the main screen's */
        *n = chan_bar_n < 4u ? chan_bar_n : 4u;
        for (size_t i = 0; i < *n; i++) { bar[i].key = chan_bar[2 * i]; bar[i].what = chan_bar[2 * i + 1]; }
        return bar;
    }
    const uk_pair_t* p;
    size_t k = uk_bar(&st, &p);
    if (k > 4)
        k = 4;
    for (size_t i = 0; i < k; i++)
    {
        bar[i].key = p[i].key;
        bar[i].what = p[i].what;
    }
    *n = k;
    return bar;
}

uint32_t Pmr171UiKeys_MicRaw(void)
{
    if (ts.txrx_mode != TRX_MODE_RX)
        return 0;    /* ADC3 also reads the power detectors in TX: leave it to them */
    const uint16_t in7 = Pmr171Meters_Read(3, 7), in10 = Pmr171Meters_Read(3, 10);
    return keys_mic_raw(in7, in10);
}

static uint16_t col(uint32_t rgb) { return mv_rgb565(rgb); }

static void tune_to(uint64_t hz)
{
    if (hz < st.lo) hz = st.lo;
    if (hz > st.hi) hz = st.hi;
    Pmr171ChanUi_FreqMoved(df.tune_new, (uint32_t)hz);   /* chan-txoff (review-251b R1): a typed frequency, only a real move */
    df.tune_new = (uint32_t)hz;
    UiDriver_FrequencyUpdateLOandDisplay(true);
}

/* 7 held (the stock's, and UHSDR's snap): the spectrum code averages 10 passes of the strongest signal in the passband
 * (UiSpectrum_CalculateSnap) and tunes there. As the stock: AM, SAM, CW while a dot or dash is heard, and PSK31 */
static const char *snap_start(void)
{
    if (ts.txrx_mode != TRX_MODE_RX)
        return "Not while sending";
    if (!(ts.dmod_mode == DEMOD_AM || ts.dmod_mode == DEMOD_SAM || ts.dmod_mode == DEMOD_CW
          || (ts.dmod_mode == DEMOD_DIGI && ts.digital_mode == DigitalMode_BPSK)))
        return "7 held tunes in AM, CW and PSK31";
    if (!cw_decoder_config.snap_enable)
        return "CW tune helper is off in Settings";
    sc.n = 0;
    sc.since = ts.sysclock;
    sc.snap = true;
    return "Tuning onto the carrier";
}

uint8_t Pmr171UiKeys_BandMode(uint32_t hz)
{
    /* the band path's glue keeps variant A to itself: the any-A rows answer (all rows are, today) */
    switch (uk_band_mode(pmr171_rfpath_model, UK_BM_ANY, hz)) {
    case UK_BM_FM:  return DEMOD_FM;
    case UK_BM_AM:  return DEMOD_AM;
    case UK_BM_USB: return DEMOD_USB;
    default:        return DEMOD_LSB;
    }
}

/* dial-fix-3: the region's bands (bandInfo) the radio tunes, as edges for uk_band_file;
 * at[] gives each one's bandInfo index. */
static unsigned band_edges(uk_edge_t* e, uint8_t* at)
{
    unsigned n = 0;
    for (unsigned i = 0; i < MAX_BANDS; i++)
    {
        const BandInfo* x = bandInfo[i];
        if (RadioManagement_IsGenericBand(x) || x->band_mode >= MAX_BANDS
            || x->tune < st.lo || x->tune + x->size > st.hi)
            continue;
        e[n].lo = x->tune;
        e[n].hi = x->tune + x->size;
        at[n++] = (uint8_t)i;
    }
    return n;
}

/* dial-fix-3: the band a frequency files under: its own, else (general coverage) the nearest
 * of the region's bands by distance to an edge (radio-check-9: 14.360 MHz goes to 20 m) */
static const BandInfo* band_file(uint32_t hz)
{
    const BandInfo* b = RadioManagement_GetBand(hz);
    if (!RadioManagement_IsGenericBand(b))
        return b;
    uk_edge_t e[MAX_BANDS];
    uint8_t at[MAX_BANDS];
    const int k = uk_band_file(e, band_edges(e, at), hz);
    return k < 0 ? b : bandInfo[at[k]];
}

/* The band list or a typed frequency onto another band: UHSDR's band memory, as its band
 * keys use it (UiDriver_ChangeBand): the old band keeps the dial and mode heard there, the
 * new one loads its own dial and mode (a band the store holds nothing for has
 * Pmr171UiKeys_BandMode's), then the frequency asked for. Not during TX. dial-fix-3: a
 * frequency in general coverage files under the nearest band (band_file), which is then the
 * band moved to. A frequency jump (jump: STATE_SET, CAT 0x09, keypad entry) keeps the mode
 * in use (uk_move_modes), which the new band's memory takes at the next save; the band
 * list's pick brings the band memory's mode. Entering the air band from outside it gives
 * AM, as before. The knob does not come here: tuned out of a band, it keeps that band. */
static void band_modes(uk_modes_t want, bool jump, bool lsb)
{   /* sb-digi: band_to's modes after the band memory's; in DIGI the codec's own pick, not the side the memory left */
    /* #97: CW has no side (the owner, 16 Dec 2026: "Cw is its own mode. Its just a carrier"): a move leaves
     * ts.cw_lsb clear, never puts back the side from before it (lsb); a side cleared here sets the mode again,
     * so the CW receive offset follows */
    const bool side = ts.cw_lsb || (jump && lsb);
    ts.cw_lsb = false;
    if (want.mode != ts.dmod_mode || want.digital != ts.digital_mode || side)
    {
        ts.digital_mode = (uint8_t)want.digital;
        if (want.mode == DEMOD_DIGI)
            Pmr171ModeKey_DigiStart();
        RadioManagement_SetDemodMode((uint8_t)want.mode);
    }
}

static bool mode_kept;   /* am-level: Pmr171UiKeys_TuneBandKeep's */

static void band_go(uint64_t hz, bool jump)
{
    if (hz < st.lo) hz = st.lo;
    if (hz > st.hi) hz = st.hi;
    const BandInfo* nb = band_file((uint32_t)hz);
    const uint32_t was = df.tune_new;
    Pmr171ChanUi_FreqMoved(was, (uint32_t)hz);   /* review-251b R1: before the band memory moves the dial */
    const uk_modes_t now = { ts.dmod_mode, ts.digital_mode };
    const bool lsb = ts.cw_lsb;
    const uint8_t cur = ts.band->band_mode;
    if (ts.txrx_mode != TRX_MODE_TX && nb->band_mode != cur)
    {
        const unsigned heard = jump ? Pmr171ModeKey_Now() : UK_MODES;   /* sideband-auto-2: the mode kept */
        const vfo_name_t v = get_active_vfo();
        if (cur < MAX_BANDS && !RadioManagement_IsGenericBand(ts.band) && ts.cat_band_index == 255)
        {
            uint32_t own_hz = df.tune_new;
            uint8_t own_dm = ts.dmod_mode, own_dg = ts.digital_mode;
            Pmr171ChanUi_BandSlot(&own_hz, &own_dm, &own_dg);   /* review-260h 2: on a channel the VFO's own */
            vfo[v].band[cur].dial_value = own_hz;
            vfo[v].band[cur].decod_mode = own_dm;
            vfo[v].band[cur].digital_mode = own_dg;
        }
        else
            ts.cat_band_index = 255;
        if (!RadioManagement_IsGenericBand(nb) && nb->band_mode < MAX_BANDS)
        {
            UiDriver_SelectBandMemory(v, nb->band_mode);
            uk_modes_t want = uk_move_modes(jump, now, (uk_modes_t){ ts.dmod_mode, ts.digital_mode });
            const bool own = mode_kept && (heard == UK_MD_LSB || heard == UK_MD_USB);
            if (jump && !own)   /* sideband-auto-2 (review-239): SSTV and the like on their side at hz, not the one left;
                         * ssb-band-side: voice SSB on the new band's recommended side, but one a program just set */
                want.mode = Pmr171ModeKey_BandSide(heard, want.mode, (uint32_t)hz);
            band_modes(want, jump, lsb);
        }
    }
    if (ts.txrx_mode != TRX_MODE_TX && !mode_kept && RadioManagement_IsGenericBand(RadioManagement_GetBand((uint32_t)hz))
        && Pmr171UiKeys_BandMode((uint32_t)hz) == DEMOD_AM && Pmr171UiKeys_BandMode(was) != DEMOD_AM)
        RadioManagement_SetDemodMode(DEMOD_AM);
    tune_to(hz);
}

/* ft8-stall-4: every band or typed frequency move timed here, the keys' band_to and band_pick too, not
 * only CAT's and the link's Pmr171UiKeys_TuneBand (Aram: a 0 in freq_set_ms missed the keys' path) */
static void band_to(uint64_t hz, bool jump)
{
    const uint32_t t0 = HAL_GetTick();
    band_go(hz, jump);
    Pmr171LinkDiag_Span(&pmr171_linkdiag.freq_set_ms, &pmr171_linkdiag.freq_set_n, t0);
}

/* dial-fix-3: the band list's pick: the band's memory (dial and mode) when its dial files
 * under the band (inside it, or general coverage nearest to it, uk_band_pick), else the
 * list's frequency with the memory's mode, as before. The band in use has its memory in the
 * live dial. In FT8 (FT4 too) the list's FT8 dial, as before. */
static void band_pick(uint32_t list_hz)
{
    uint32_t hz = list_hz;
    const BandInfo* nb = RadioManagement_GetBand(list_hz);
    if (st.mode_now != UK_MD_FT8 && !RadioManagement_IsGenericBand(nb) && nb->band_mode < MAX_BANDS)
    {
        uk_edge_t e[MAX_BANDS];
        uint8_t at[MAX_BANDS];
        const unsigned n = band_edges(e, at);
        for (unsigned k = 0; k < n; k++)
            if (bandInfo[at[k]] == nb)
                hz = uk_band_pick(e, n, k, nb == ts.band ? df.tune_new
                                  : vfo[get_active_vfo()].band[nb->band_mode].dial_value, list_hz, st.lo, st.hi);
    }
    band_to(hz, false);
}

static void tune_by(int64_t delta)
{
    const int64_t f = (int64_t)df.tune_new + delta;
    tune_to(f < 0 ? 0 : (uint64_t)f);
}

/* dial-fix: the link's STATE_SET as a typed frequency: the band memory moves with it (band_to),
 * so the saves go to the band tuned (radio-check-8 row 1: 14.360 MHz saved in 80 m's memory) */
void Pmr171UiKeys_TuneBand(uint32_t hz)
{
    if (!ready) { df.tune_new = hz; return; }   /* before the key line's start: as before */
    Pmr171ModeKey_Prog(1);    /* sb-pick: a side the program set stays */
    band_to(hz, true);   /* ft8-stall-4: timed inside */
    Pmr171ModeKey_Prog(0);
}

/* app-hand: the app's dial, dragged or stepped: as the radio's knob, the mode, its side and the band memory in use stay */
void Pmr171UiKeys_TuneDial(uint32_t hz)
{
    if (!ready) { df.tune_new = hz; return; }
    tune_to(hz);
}

/* am-level: the same for a frequency a program sets by CAT right after a mode (glue_set_freq): that mode holds */
void Pmr171UiKeys_TuneBandKeep(uint32_t hz)
{
    mode_kept = true;
    Pmr171UiKeys_TuneBand(hz);
    mode_kept = false;
}

static void set_step(void)
{
    df.tuning_step = uk_steps[st.step];
    for (unsigned i = 0; i < T_STEP_MAX_STEPS; i++)
        if (tune_steps[i] == df.tuning_step)
            df.selected_idx = i;
    UiDriver_DisplayFreqStepSize();
    Pmr171MainView_StepMark();
}

/* SET's step row: the step only; the main view shows it when it is back. */
void Pmr171UiKeys_SetStep(unsigned i)
{
    if (i >= UK_STEPS)
        return;
    st.step = (uint8_t)i;
    df.tuning_step = uk_steps[i];
    for (unsigned j = 0; j < T_STEP_MAX_STEPS; j++)
        if (tune_steps[j] == df.tuning_step)
            df.selected_idx = j;
}

/* The typed frequency, in the big frequency's place. */
static void draw_entry(void)
{
    const mv_layout_t* m = Pmr171MainView_Layout();
    if (m == NULL)
        return;
    char t[UK_ENTRY_MAX + 2];
    snprintf(t, sizeof t, "%s_", st.entry);
    /* bigFreq's entry: the digits in 28 px semibold amber, "kHz" 11 px dim on the same baseline;
     * drawn over in place, fills only where no text goes (a clear first flashes) */
    const uint8_t fb = P171_FONT_28B, fk = P171_FONT_14;
    const uint16_t bg = col(m->col->bg), fh = Pmr171Font_Height(fb), kh = Pmr171Font_Height(fk);
    const uint16_t kt = m->freq.y + Pmr171Font_Ascent(fb) - Pmr171Font_Ascent(fk), right = m->freq.x + m->freq.w;
    const uint16_t x = Pmr171Font_Print(m->freq.x, m->freq.y, t, col(m->col->amb), bg, fb);
    UiLcdHy28_DrawFullRect(x, m->freq.y, fh, 4, bg);
    const uint16_t ke = Pmr171Font_Print(x + 4, kt, "kHz", col(m->col->dim), bg, fk);
    UiLcdHy28_DrawFullRect(x + 4, m->freq.y, kt - m->freq.y, ke - x - 4, bg);
    UiLcdHy28_DrawFullRect(x + 4, kt + kh, m->freq.y + fh - kt - kh, ke - x - 4, bg);
    if (ke < right)
        UiLcdHy28_DrawFullRect(ke, m->freq.y, fh, right - ke, bg);
}

static int list_top;   /* the first row shown, of a list or a panel */
static int list_drawn = -1;   /* the row drawn as selected; -1 while no list or panel is drawn */

/* the cell top that puts a font's baseline at base rows into a band y0, h tall, the cell inside it */
static int band_top(int y0, int h, int base, uint8_t f)
{
    int top = y0 + base - Pmr171Font_Ascent(f);
    if (top + Pmr171Font_Height(f) > y0 + h)
        top = y0 + h - Pmr171Font_Height(f);
    return top < y0 ? y0 : top;
}

/* One row of the band list or a panel, drawn over in place: fills only where no text goes. */
static void pop_row(const mv_colours_t* c, int i, int x, int y, int w, int rh, const char* label, const char* t, int red)
{
    const int yy = y + 18 + i * rh;
    const bool sel = i == st.row;
    const uint16_t bg = sel ? col(c->ambd) : col(c->panel);
    char nm[40];
    const uint8_t f = sel ? P171_FONT_14B : P171_FONT_14;   /* the mockup's 10 px, semibold on the chosen row */
    const int fh = Pmr171Font_Height(f), ty = band_top(yy, rh, rh - 4, f);
    const int cw = Pmr171Font_Width("0000000000000000", f) / 16 + 1, fx = x + w - 8 - Pmr171Font_Width(t, f);
    int n = cw > 0 ? (fx - (x + 8)) / cw : 0;
    if (n > 38) n = 38;
    if (n < 0) n = 0;
    snprintf(nm, sizeof nm, "%-*s", n, label);
    const int nx = x + 8 + Pmr171Font_Width(nm, f);
    if (ty > yy)
        UiLcdHy28_DrawFullRect(x + 2, yy, ty - yy, w - 4, bg);
    if (ty + fh < yy + rh)
        UiLcdHy28_DrawFullRect(x + 2, ty + fh, yy + rh - ty - fh, w - 4, bg);
    UiLcdHy28_DrawFullRect(x + 2, ty, fh, 6, bg);
    UiLcdHy28_DrawFullRect(x + w - 8, ty, fh, 6, bg);
    if (fx > nx)
        UiLcdHy28_DrawFullRect(nx, ty, fh, fx - nx, bg);
    Pmr171Font_Print(x + 8, ty, nm, col(c->fg), bg, f);
    Pmr171Font_Print(fx, ty, t, red ? col(c->red) : sel ? col(c->amb) : col(c->dim), bg, f);   /* steps-30: red */
}

static void mode_row(const mv_colours_t* c, int i, int x, int y, int w, int rh)
{
    char t[24];
    const unsigned m = st.md[i];   /* row i's mode (mode-list-hide: the rows shown): its bit and name */
    snprintf(t, sizeof t, "%s", m == st.mode_now ? "now" : "");
    pop_row(c, i, x, y, w, rh, uk_mode_name[m], t, 0);
}

static void list_row(const mv_colours_t* c, int i, int x, int y, int w, int rh)
{
    if (st.panel == UK_P_MODES) { mode_row(c, i, x, y, w, rh); return; }
    if (st.panel == UK_P_KEYDIR) { pop_row(c, i, x, y, w, rh, uk_keydir[i].key, uk_keydir[i].what, 0); return; }   /* menus-fix */
    const uk_band_t* b = &uk_bands[st.band[i]];
    char t[24];
    const bool now = df.tune_new >= b->lo && df.tune_new <= b->hi;
    const uint32_t hz = uk_band_hz(st.band[i], st.mode_now);   /* in FT8 the band's FT8 dial */
    snprintf(t, sizeof t, "%lu.%03lu%s", (unsigned long)(hz / 1000000u),
             (unsigned long)(hz / 1000u % 1000u), now ? "  now" : "");
    pop_row(c, i, x, y, w, rh, b->name, t, 0);
}

/* drawPop's top for n rows rh tall */
static int pop_y(int n, int rh)
{
    const int y = 224 - (18 + n * rh + 4);   /* ends above the key bar at 224 */
    return y > 56 ? 56 : y < 18 ? 18 : y;
}

static void uncover_flush(void);
/* drawPop's frame and title bar */
static void pop_frame(const mv_colours_t* c, int n, int rh, const char* title, const char* right)
{
    const int h = 18 + n * rh + 4, x = 24, w = 272, y = pop_y(n, rh);
    uncover_flush();   /* linked-off-2: a staged uncover done first, under the panel */
    Pmr171MainView_AlertClear();
    Pmr171MainView_Popup(true);   /* the main view's parts stop until uncover() */
    UiLcdHy28_DrawFullRect(x - 1, y - 1, h + 2, w + 2, col(c->amb));
    UiLcdHy28_DrawFullRect(x, y, h, w, col(c->panel));
    UiLcdHy28_DrawFullRect(x, y, 16, w, col(c->amb));
    Pmr171Font_Print(x + 6, band_top(y, 16, 12, P171_FONT_14B), title, col(c->bg), col(c->amb), P171_FONT_14B);   /* drawPop's title, baseline 12 */
    Pmr171Font_PrintRight(x + w - 6, band_top(y, 16, 12, P171_FONT_14), right, col(c->bg), col(c->amb), P171_FONT_14);
}

#define PANEL_VIS ((224 - 56 - 22) / PANEL_RH)   /* the rows between the frequency and the key bar, as LIST_VIS */
#define PANEL_RH 16   /* keys-ind-2: a panel row is the font's 16 px cell, as LIST_RH; 14 let six rows overlap */

/* steps-30-fix-4 (#214 review point 6): the PA panel's step row and Tune power, here and in Settings, offer
 * steps up to the board's top for its variant and mode only */
uint8_t uk_step_top(void) { return RadioManagement_PowerStepTop(); }
/* watts-screen: the power row in watts */
int uk_pwr_watts(void) { return Pmr171EepromCal_ByWatts(RadioManagement_GetTXDialFrequency()); }
int32_t uk_pwr_next(int dir) { return Pmr171EepromCal_PwrNext(dir); }

/* vu-join: 2 m and 70 cm: the watts the step gives, 0.1 W, by the last key-up near there or what the drive rule aims at; 0 elsewhere */
static uint16_t vu_dw(uint8_t step, int *raised)
{
    return (uint16_t)(Pmr171TxCarrier_VuW(Pmr171UiKeys_KeyUpHz(), RadioManagement_PowerStepUse(step), raised) * 10.0f + 0.5f);
}

/* What the row shows, as one number: a change of it draws the row again */
static int16_t pwr_shown(void)
{
    uint16_t dw, asked;
    int raised;
    const uint16_t vu = vu_dw(RadioManagement_PowerStepSet(), &raised);
    if (vu != 0u && !uk_pwr_watts() && !Pmr171EepromCal_PwrWOn(RadioManagement_GetTXDialFrequency()))
        return (int16_t)vu;
    const wattset_show_t k = Pmr171EepromCal_PwrShow(RadioManagement_GetTXDialFrequency(), &dw, &asked);
    return k == WATTSET_SHOW_STEP ? 0 : (int16_t)((unsigned)k << 12 | (asked != 0u ? 0x800u : 0u) | (wattset_shown(k, dw) & 0x7FFu));
}

static int16_t pwr_seen;    /* pwr_shown at the last load */
static int16_t held_seen;   /* full-power: and what held it, with the PA's degrees */
static int16_t held_shown(void)
{
    int8_t c;
    const uint8_t by = Pmr171EepromCal_HeldBy(RadioManagement_GetTXDialFrequency(), &c);
    return (int16_t)(by << 8 | (uint8_t)c);
}
static int16_t pwr_load(unsigned i)
{
    pwr_seen = pwr_shown();
    held_seen = held_shown();
    return uk_pwr_watts() ? pwr_seen : (int16_t)uk_row_step(&st, st.panel, i, RadioManagement_PowerStepShown(), 0);
}

/* The power's words on the main screen, the Power panel and in Settings: "5W, no TX" where a key-up is refused for it */
const char* Pmr171UiKeys_PwrText(char* t, size_t n)
{
    if (Pmr171EepromCal_PwrText(t, n) != NULL)
        return t;
    return Pmr171EepromCal_PwrWBad(RadioManagement_GetTXDialFrequency()) == 0 ? NULL
         : wattset_text(WATTSET_SHOW_NOTX, pmr171_pwr_w, 0, t, (unsigned)n);
}

/* The row's words: watts, or the step and why the band has no watts */
static const char* pwr_text(const uk_row_t* r, int32_t v, char* t, size_t n)
{
    int raised;
    const uint16_t vu = vu_dw((uint8_t)v, &raised);     /* the row is in steps there: no watts to set */
    const uint32_t hz = RadioManagement_GetTXDialFrequency();
    if (vu != 0u && !uk_pwr_watts() && !Pmr171EepromCal_PwrWOn(hz))
    {   /* "step 5, ~3W MIN": the step asks for less than the least the band is keyed at */
        char w[12];
        snprintf(t, n, "step %u, %s%s", (unsigned)v, wattset_text(WATTSET_SHOW_ABOUT, vu, 0, w, sizeof w), raised ? " MIN" : "");
        return "Power";
    }
    if (Pmr171UiKeys_PwrText(t, n) != NULL)
    {   /* vu-watts: "about 3W MIN": less is asked than the least the band is keyed at */
        const size_t l = strlen(t);
        if (Pmr171EepromCal_VuRaised(hz)) snprintf(t + l, n - l, " MIN");
        return "Power";
    }
    const uint8_t unm = Pmr171EepromCal_PwrUnmeasuredStep();   /* fix-66-4 (Q2): watts set, a step in use */
    if (pmr171_pwr_by && unm == 0u)
    {
        uk_row_text(r, v, t, n);
        return r->label;
    }
    const char* why = Pmr171EepromCal_NoWatts(RadioManagement_GetTXDialFrequency());
    if (why == NULL && unm != 0u) why = "not measured";
    snprintf(t, n, "step %u%s%s", unm != 0u ? unm : uk_pwr_watts() ? RadioManagement_PowerStepShown() : (unsigned)v,
             why != NULL ? ", " : "", why != NULL ? why : "");
    return "Power";
}

/* Under the protections' limits: said when the power set changed (the panel, the POWER key, CAT) */
void Pmr171UiKeys_PowerNote(void)
{
    static uint16_t last;
    uint8_t most;
    const uint16_t dw = Pmr171EepromCal_KeyedDw(RadioManagement_GetTXDialFrequency(), &most);
    if (dw != last) Pmr171UiKeys_Note(Pmr171Tuner_PowerNote());
    last = dw;
}

/* The POWER key in watts: a stop down, from the lowest round to the most. 0: in steps, the caller's */
int Pmr171UiKeys_PowerKey(void)
{
    static char no[48];
    if (!uk_pwr_watts())
        return 0;
    uint16_t dw = Pmr171EepromCal_PwrNext(-1);
    if (dw == 0u) dw = Pmr171EepromCal_PwrNext(99);
    const char* why = dw != 0u ? Pmr171EepromCal_SetPwrW(dw, no, sizeof no) : NULL;
    if (why != NULL) Pmr171UiKeys_Note(why);
    else Pmr171UiKeys_PowerNote();
    return 1;
}
int32_t st_step_top(void) { return RadioManagement_PowerStepTop(); }

/* steps-30: the Power step row above 25, and the Tune power row at a step above 25, drawn red */
static int step_red(const uk_row_t* r, int32_t v)
{
    if (r->src == UK_SRC_PWR && uk_pwr_watts())   /* watts-screen: a saved step above 25 keeps its drive, and its red */
        return Pmr171EepromCal_PwrSetDw(RadioManagement_GetTXDialFrequency()) == 0u && mv_pstep_red(RadioManagement_PowerStepShown(), RadioManagement_PowerStepStock());
    if (r->src == UK_SRC_PWR && r->ctl == UK_PWR_STEP)
        return v > 0 && mv_pstep_red((unsigned)v, RadioManagement_PowerStepStock());
    if (r->src == UK_SRC_SET && r->ctl == UK_SET_TUNE_PWR)
        return v >= 0 && v < PA_LEVEL_TUNE_KEEP_CURRENT && mv_pstep_red((unsigned)(PMR171_POWER_STEPS - v), RadioManagement_PowerStepStock());
    return 0;
}

/* One panel row; a value with nothing behind it in this image is marked with a star
 * (the Spectrum panel's rows drive UHSDR's own settings: no star). */
static void panel_row(const mv_colours_t* c, const uk_panel_t* p, int i, int y)
{
    char t[36];
    const char* label = p->row[i].label;
    if (p->row[i].src == UK_SRC_PWR)
    {
        label = pwr_text(&p->row[i], st.val[st.panel][i], t, sizeof t - 2);
        char hw[16];
        const char* const held = Pmr171EepromCal_HeldWord(hw, sizeof hw);     /* full-power: "9W (20), hot 52C" */
        const size_t l = strlen(t);
        if (held != NULL) snprintf(t + l, sizeof t - 2 - l, ", %s", held);
    }
    else if (p->row[i].src == UK_SRC_MENU)
        Pmr171Menu_ModeText(p->row[i].ctl, t, sizeof t - 2);   /* UHSDR's own words (SV, the tone in Hz) */
    else if (p->row[i].src == UK_SRC_SET && st_find(uk_set_key(p->row[i].ctl)) >= 0)   /* menus-fix: the Settings row's own words ("off", 1.5) */
        st_text((unsigned)st_find(uk_set_key(p->row[i].ctl)), st.val[st.panel][i], t, sizeof t - 2);
    else
        uk_row_text(&p->row[i], st.val[st.panel][i], t, sizeof t - 2);
    if (st.panel == UK_P_DSP && p->row[i].src == UK_SRC_RX && p->row[i].ctl == RXP_NB)
    {   /* the NB's live pulse count beside its threshold */
        const size_t l = strlen(t);
        snprintf(t + l, sizeof t - 2 - l, "  %lu pulses", (unsigned long)pmr171_nb_pulses);
    }
    if (p->row[i].src == UK_SRC_NONE)
        strcat(t, " *");
    if (i == st.row && st.edit)
    {   /* menus-fix: the row entered: the knob steps this value */
        char e[40];
        snprintf(e, sizeof e, "< %s >", t);
        snprintf(t, sizeof t, "%s", e);
    }
    pop_row(c, i, 24, y, 272, PANEL_RH, label, t, step_red(&p->row[i], st.val[st.panel][i]));
}

/* A panel, as the mockup's drawPop. Opened: the whole panel; then only the row whose
 * value changed (only >= 0) and the two rows a row move changes, each drawn over. */
/* menus: a row drawn again in place, cleared first as draw_list does: its text changes weight and its value width */
static void panel_row_again(const mv_colours_t* c, const uk_panel_t* p, int i, int y)
{
    UiLcdHy28_DrawFullRect(26, y + 18 + i * PANEL_RH, PANEL_RH, 268, col(i == st.row ? c->ambd : c->panel));
    panel_row(c, p, i, y);
}

static void draw_panel(int only)
{
    const mv_layout_t* m = Pmr171MainView_Layout();
    const uk_panel_t* p = uk_panel(st.panel);
    if (m == NULL || p == NULL)
        return;
    /* menus: at most PANEL_VIS rows, scrolled as the lists are, so ten rows (Power, DSP) never cover the frequency */
    const int n = p->nrows, v = n < PANEL_VIS ? n : PANEL_VIS, y = pop_y(v, PANEL_RH);
    const bool drawn = list_drawn >= 0 && list_drawn < n;
    const int top0 = drawn ? list_top : 0;
    const int top = st.row < top0 ? st.row : st.row >= top0 + v ? st.row - v + 1 : top0;
    const int yb = y - top * PANEL_RH;   /* row i at yb + 18 + i * PANEL_RH */
    list_top = top;
    if (drawn && top == top0)
    {
        if (only >= top && only < top + v)
            panel_row_again(m->col, p, only, yb);
        if (list_drawn != st.row)
        {
            panel_row_again(m->col, p, list_drawn, yb);
            panel_row_again(m->col, p, st.row, yb);
        }
        list_drawn = st.row;
        return;
    }
    if (drawn)
        UiLcdHy28_DrawFullRect(26, y + 18, v * PANEL_RH + 3, 268, col(m->col->panel));   /* scrolled: every row, over a cleared area */
    else
    {
        char rt[32];   /* fix-359-2: more rows than show: how many */
        if (p->nrows > v) snprintf(rt, sizeof rt, "%u rows, hold: back", (unsigned)p->nrows);
        else snprintf(rt, sizeof rt, "hold: back");
        pop_frame(m->col, v, PANEL_RH, p->title, rt);
    }
    for (int i = top; i < top + v; i++)
        panel_row(m->col, p, i, yb);
    list_drawn = st.row;
}

/* The Spectrum panel's settings in UHSDR, as its menu sets them. */
static int32_t spec_get(unsigned ctl)
{
    return ctl == UK_SPEC_SPAN ? sd.magnify : ctl == UK_SPEC_RANGE ? ts.spectrum_db_scale : ts.waterfall.speed;
}

static void spec_set(unsigned ctl, int32_t v)
{
    const int32_t u = uk_spec_to_uhsdr(ctl, v);
    if (ctl == UK_SPEC_SPAN && u >= MAGNIFY_MIN && u <= MAGNIFY_MAX && sd.magnify != (uint8_t)u)
    {
        sd.magnify = (uint8_t)u;
        UiDriver_SpectrumChangeLayoutParameters();
    }
    else if (ctl == UK_SPEC_RANGE && u >= DB_DIV_ADJUST_MIN && u <= DB_DIV_ADJUST_MAX && ts.spectrum_db_scale != (uint8_t)u)
    {
        ts.spectrum_db_scale = (uint8_t)u;
        UiDriver_SpectrumChangeLayoutParameters();
    }
    else if (ctl == UK_SPEC_WFSPEED && u > WATERFALL_SPEED_MIN && u <= WATERFALL_SPEED_MAX)
    {
        ts.waterfall.speed = (uint8_t)u;
    }
}

/* A panel opened: its bound rows read from UHSDR, kept in the row's range. */
/* dead-keys: a Settings row's value, by its config id (UK_SRC_SET) */
static int32_t set_get(unsigned ctl)
{
    const int row = st_find(uk_set_key(ctl));
    return row >= 0 ? Pmr171UiApps_RowGet((unsigned)row) : 0;
}

/* dead-keys: R/X's RIT into UHSDR, from the key, the panel, CAT and the app; XIT is read at the next key-up.
 * rit-heard: heard at once. The dial stands still, so the receiver is asked for here (as scan_retune does) and the main
 * loop (STATE_UPDATE_FREQUENCY) moves it; it moved only with the next turn of the dial. In TX nothing is asked: the
 * return to receive tunes with RIT in. */
static void rx_apply(void)
{
    ts.rit_value = uk_rx_rit_steps(&st.rx);
    ts.dial_moved = 1;
    if (ts.txrx_mode == TRX_MODE_RX)
        ts.tune_freq_req = RadioManagement_Dial2TuneFrequency(df.tune_new, TRX_MODE_RX);
}

static void panel_load(void)
{
    const uk_panel_t* p = uk_panel(st.panel);
    for (unsigned i = 0; p != NULL && i < p->nrows; i++)
    {
        const uk_row_t* r = &p->row[i];
        if (r->src == UK_SRC_RX || r->src == UK_SRC_CW)
        {
            const int32_t v = r->src == UK_SRC_RX ? Pmr171Cat_RxGet(r->ctl) : Pmr171Cat_CwGet(r->ctl);
            st.val[st.panel][i] = (int16_t)uk_row_step(&st, st.panel, i, v, 0);
        }
        else if (r->src == UK_SRC_SPEC)
        {
            st.val[st.panel][i] = (int16_t)uk_spec_from_uhsdr(r->ctl, spec_get(r->ctl));
        }
        else if (r->src == UK_SRC_MENU)
        {
            st.val[st.panel][i] = (int16_t)uk_row_step(&st, st.panel, i, Pmr171Menu_ModeGet(r->ctl), 0);
        }
        else if (r->src == UK_SRC_PWR)   /* pa-panel: the step in use (0, not in steps, shows as 1) */
        {
            st.val[st.panel][i] = pwr_load(i);
        }
        else if (r->src == UK_SRC_RXO)   /* dead-keys: the RIT or XIT offset */
        {
            st.val[st.panel][i] = r->ctl == UK_RXO_XIT ? uk_rx_hz(st.rx.xit) : uk_rx_hz(st.rx.rit);
        }
        else if (r->src == UK_SRC_SET)   /* dead-keys: the Settings row's value */
        {
            st.val[st.panel][i] = (int16_t)uk_row_step(&st, st.panel, i, set_get(r->ctl), 0);
        }
    }
}

/* A value changed: applied as CAT applies it; a row with nothing behind it is stored only. */
/* Returns true when other rows may have changed with it (the DSP states, NB on): redraw them all. */
static bool panel_set(unsigned i)
{
    const uk_panel_t* p = uk_panel(st.panel);
    if (p == NULL || i >= p->nrows)
        return false;
    const uk_row_t* r = &p->row[i];
    if (r->src == UK_SRC_RX)
        Pmr171Cat_RxSet(r->ctl, st.val[st.panel][i]);
    else if (r->src == UK_SRC_CW)
        Pmr171Cat_CwSet(r->ctl, st.val[st.panel][i]);
    else if (r->src == UK_SRC_SPEC)
    {   /* menus-fix: Span and Range re-init the spectrum (UiSpectrum_Init clears its window), under the panel */
        spec_set(r->ctl, st.val[st.panel][i]);
        return r->ctl != UK_SPEC_WFSPEED;
    }
    else if (r->src == UK_SRC_PWR)
    {   /* pa-panel: the link's STATE_SET setter, then what the radio took */
        static char no[48];
        const int16_t ask = st.val[st.panel][i];
        const char *why = NULL;
        if (!uk_pwr_watts()) (void)RadioManagement_SetPowerStep((uint8_t)ask);
        else if (ask > 0) why = Pmr171EepromCal_SetPwrW((uint16_t)ask, no, sizeof no);   /* 0: no stop that way */
        st.val[st.panel][i] = pwr_load(i);
        if (why == NULL) why = Pmr171Tuner_PowerNote();   /* watts-screen: too low for the protections */
        if (why != NULL) st.msg = why;
    }
    else if (r->src == UK_SRC_RXO)
    {   /* dead-keys: the offset, to 20 Hz; RIT heard at once, XIT at the next key-up (every TX check sees it) */
        const int16_t hz = uk_rx_hz(st.val[st.panel][i]);
        if (r->ctl == UK_RXO_XIT)
            st.rx.xit = hz;
        else
            st.rx.rit = hz;
        st.val[st.panel][i] = hz;
        rx_apply();
    }
    else if (r->src == UK_SRC_SET)
    {   /* dead-keys: set as the link sets a Settings row (a TX row is refused while TX is on), then what it took */
        const int row = st_find(uk_set_key(r->ctl));
        if (row >= 0)
        {
            const char *note;
            if (Pmr171UiApps_RowSetLink((unsigned)row, st.val[st.panel][i]) != 0 && Pmr171UiApps_LinkWhy(&note))
                st.msg = note;   /* fix-66-4 (Q10): why the watts were refused, on the key line */
        }
        st.val[st.panel][i] = (int16_t)uk_row_step(&st, st.panel, i, set_get(r->ctl), 0);
    }
    else if (r->src == UK_SRC_MENU)
    {
        Pmr171Menu_ModeSet(r->ctl, st.val[st.panel][i]);
        st.val[st.panel][i] = (int16_t)uk_row_step(&st, st.panel, i, Pmr171Menu_ModeGet(r->ctl), 0);   /* what UHSDR took */
        if (r->ctl == UK_MENU_NB_ON || r->ctl >= UK_MENU_ANOTCH)
        {
            panel_load();
            return true;
        }
    }
    return false;
}

/* The band list or the Modes list, as the mockup's drawPop for a list. At most
 * LIST_VIS rows show, from y 56 (below the frequency) to the key bar at 224: a longer
 * list scrolls a row at a time. Opened: the whole list; a row move: the two rows that
 * changed, each cleared, upper first; a scroll or a jump: every row, over a cleared area. A row
 * is the font's 16 px cell, so no fill or print reaches into the next row. */
#define LIST_RH  16   /* the font's 16 px cell: each row's fill and print stay inside it */
#define LIST_VIS ((224 - 56 - 22) / LIST_RH)

static void draw_list(void)
{
    const mv_layout_t* m = Pmr171MainView_Layout();
    if (m == NULL)
        return;
    const mv_colours_t* c = m->col;
    const bool modes = st.panel == UK_P_MODES, keydir = st.panel == UK_P_KEYDIR;
    const int n = modes ? (int)st.nm : keydir ? (int)uk_keydir_count : st.nb;
    const int v = n < LIST_VIS ? n : LIST_VIS;
    const int rh = LIST_RH, x = 24, w = 272, y = pop_y(v, rh);
    const int top0 = list_drawn >= 0 && list_drawn < n ? list_top : 0;
    int top = top0;
    if (st.row < top) top = st.row;
    if (st.row >= top + v) top = st.row - v + 1;
    if (top > n - v) top = n - v;
    if (top < 0) top = 0;
    list_top = top;
    const int yb = y - top * rh;   /* row i at yb + 18 + i * rh */
    if (list_drawn >= 0 && list_drawn < n)
    {
        if (list_drawn == st.row)
            return;
        const int lo = list_drawn < st.row ? list_drawn : st.row, hi = list_drawn ^ st.row ^ lo;
        if (top == top0 && hi - lo == 1)
        {
            /* each of the two cleared first: its text changes weight, so is not drawn over in place */
            const int fh = rh;
            UiLcdHy28_DrawFullRect(x + 2, yb + 18 + lo * rh, fh, w - 4, col(lo == st.row ? c->ambd : c->panel));
            list_row(c, lo, x, yb, w, rh);
            UiLcdHy28_DrawFullRect(x + 2, yb + 18 + hi * rh, fh, w - 4, col(hi == st.row ? c->ambd : c->panel));
            list_row(c, hi, x, yb, w, rh);
            list_drawn = st.row;
            return;
        }
        UiLcdHy28_DrawFullRect(x + 2, y + 18, v * rh + 3, w - 4, col(c->panel));
    }
    else if (modes) pop_frame(c, v, rh, "Modes", "hold: back");   /* fix-359-2: the way out stays once the key line has gone */
    else if (keydir)
    {   /* more rows than show: how many */
        char rt[32];
        snprintf(rt, sizeof rt, "%u rows, MENU closes", uk_keydir_count);
        pop_frame(c, v, rh, "Keys", rt);
    }
    else pop_frame(c, v, rh, "Band", "press: go, hold: back");
    for (int i = top; i < top + v; i++)
        list_row(c, i, x, yb, w, rh);
    list_drawn = st.row;
}

/* The DSP panel's NB pulse count: its row redrawn at most once a second while the count moves. */
static void nb_count_poll(void)
{
    static uint32_t shown, at;
    const uk_panel_t* p = uk_panel(st.panel);
    if (st.panel != UK_P_DSP || p == NULL || list_drawn < 0 || ts.menu_mode || HAL_GetTick() - at < 1000u)
        return;
    const uint32_t n = pmr171_nb_pulses;
    if (n == shown)
        return;
    for (int i = 0; i < p->nrows; i++)
        if (p->row[i].src == UK_SRC_RX && p->row[i].ctl == RXP_NB)
            draw_panel(i);
    shown = n;
    at = HAL_GetTick();
}

/* ctl-rx: an open Audio or RF and IF panel follows Volume, RF gain, Squelch and Preamp (preamp-row) set elsewhere (the app, CAT). */
static void rx_follow_poll(void)
{
    const uk_panel_t* p = uk_panel(st.panel);
    if ((st.panel != UK_P_AF && st.panel != UK_P_RF) || p == NULL || list_drawn < 0 || ts.menu_mode)
        return;
    for (int i = 0; i < p->nrows; i++)
    {
        const uk_row_t* r = &p->row[i];
        if (r->src != UK_SRC_RX || (r->ctl != RXP_SVOL && r->ctl != RXP_RFG && r->ctl != RXP_SQL && r->ctl != RXP_AMP))
            continue;
        const int16_t v = (int16_t)uk_row_step(&st, st.panel, (unsigned)i, Pmr171Cat_RxGet(r->ctl), 0);
        if (v != st.val[st.panel][i])
        {
            st.val[st.panel][i] = v;
            draw_panel(i);
        }
    }
}

/* pa-panel: the Power panel follows a step set elsewhere (the app, CAT) while it is open. */
static void pwr_poll(void)
{
    const uk_panel_t* p = uk_panel(st.panel);
    if (st.panel != UK_P_PA || p == NULL || list_drawn < 0 || ts.menu_mode)
        return;
    for (int i = 0; i < p->nrows; i++)
    {
        if (p->row[i].src != UK_SRC_PWR)
            continue;
        const int16_t was = pwr_seen, by = held_seen, v = pwr_load((unsigned)i);
        if (v != st.val[st.panel][i] || was != pwr_seen || by != held_seen)
        {
            st.val[st.panel][i] = v;
            draw_panel(i);
        }
    }
}

/* SET's CW keyer row: a quick panel over the home screen, as right on CW in the Modes list. */
void Pmr171UiKeys_OpenPanel(unsigned panel)
{
    init_once();
    uk_panel_open(&st, panel);
    if (st.panel != panel)
        return;
    UiDriver_LcdBlankingStartTimer();
    list_drawn = -1;
    panel_load();
    draw_panel(-1);
    Pmr171MainView_SetKeyBar(true);
    bar_shown = true;
}

/* linked-off-2: the main view put back a part a main-loop pass (uk_uncover_step), each part timed */
static uk_uncover_t uc;      /* part UK_UC_NONE: nothing staged */
static uint16_t uc_x, uc_w;  /* its clear's columns */

static void uncover_part(void)
{
    int y = 0, h = 0;
    const uint32_t t0 = HAL_GetTick();
    const int was = uc.part;
    const int p = uk_uncover_step(&uc, (int)UiLcdHy28_BandRows(), 240, Pmr171MainView_Covers(), ts.menu_mode ? 1 : 0, &y, &h);
    switch (p)
    {
    case UK_UC_CLEAR: UiLcdHy28_DrawFullRect(uc_x, (uint16_t)y, (uint16_t)h, uc_w, Black); break;
    case UK_UC_FRAME: Pmr171MainView_Popup(false); Pmr171MainView_DrawFramePart(0); break;   /* linked-off-3: DrawFrame in two parts, */
    case UK_UC_SCALE: Pmr171MainView_DrawFramePart(1); break;                               /* the scale once, as a normal start draws it */
    case UK_UC_REFRESH: Pmr171MainView_Refresh(); break;                                    /* (DrawFrame's own Refresh is this one) */
    case UK_UC_FREQ: UiDriver_FrequencyUpdateLOandDisplay(true); break;
    case UK_UC_SPEC_START: uk_uncover_rows(&uc, (int)UiSpectrum_InitStart()); break;      /* UiSpectrum_Init in three parts */
    case UK_UC_SPEC_FILL: Pmr171Scope_ClearRows((uint16_t)y, (uint16_t)h); break;
    case UK_UC_SPECTRUM: Pmr171Scope_ClearEnd(); UiSpectrum_InitEnd(); break;
    default: break;
    }
#if defined(PMR171_CAT)
    const uint32_t d = HAL_GetTick() - t0;
    volatile pmr171_linkdiag_t* g = &pmr171_linkdiag;
    if (p != UK_UC_NONE && d > g->uc_max_ms) { g->uc_max_ms = d; }
    switch (p)
    {
    case UK_UC_CLEAR: if (y == 0) { g->uc_clear_ms = 0; } g->uc_clear_ms += d; break;
    case UK_UC_FRAME: g->uc_frame_ms = d; break;
    case UK_UC_SCALE: g->uc_scale_ms = d; break;
    case UK_UC_REFRESH: g->uc_refresh_ms = d; break;
    case UK_UC_SPEC_START: g->uc_start_ms = d; break;
    case UK_UC_SPEC_FILL: if (y == 0) { g->uc_fill_ms = 0; } if (d > g->uc_fill_ms) { g->uc_fill_ms = d; } break;
    case UK_UC_FREQ: g->uc_freq_ms = d; break;
    case UK_UC_SPECTRUM: g->uc_spec_ms = d; g->uc_done++; break;
    default:
        if (was != UK_UC_NONE && uc.part == UK_UC_NONE) { g->uc_cancels++; }
        else if (was != UK_UC_NONE) { g->uc_menu++; }
        break;
    }
#else
    (void)t0; (void)was;
#endif
}

static void uncover_from(int clear, uint16_t x, uint16_t w)
{
    list_drawn = -1;
    if (Pmr171Update_Up())   /* stock-back-4: what closes under the update's question draws nothing over it; the question's end uncovers */
    {
        uc.part = UK_UC_NONE;
        return;
    }
    if (Pmr171ChanUi_ListUp())   /* chan-draw: a page over the channels list closed (a mode's screen, the update's question): the list again, not the main view */
    {
        uc.part = UK_UC_NONE;
        Pmr171MainView_Popup(false);   /* a panel's key line stops too; the list hides the main view again */
        Pmr171ChanUi_Redraw();
        return;
    }
    if (clear) { Pmr171MainView_Hide(true); }   /* nothing of the main view draws under its clear */
    uc_x = x;
    uc_w = w;
    uk_uncover_start(&uc, clear, Pmr171MainView_Covers());
}

static void uncover(void) { uncover_from(0, 0, 0); }

/* A panel opening over the main view mid-way: the rest at once, so the panel sits on the main view whole */
static void uncover_flush(void)
{
    if (uc.part == UK_UC_NONE)
        return;
#if defined(PMR171_CAT)
    pmr171_linkdiag.uc_flushes++;
#endif
    for (int i = 0; i < 600 && uc.part != UK_UC_NONE; i++)   /* 240 one-row bands twice (the clear, the spectrum's rows) and the parts at most; UHSDR's menu up holds it */
        uncover_part();
}

void Pmr171UiKeys_Uncover(void) { uncover(); }
/* stock-back-4: the update's question is coming up: a panel, a list or a typed frequency closes, and a mode's screen, which
 * draws by itself, too (it opens again when the main view is back). The channels list stays under it (pmr171_chanui_glue.c). */
void Pmr171UiKeys_Yield(void)
{
    st.panel = UK_P_NONE;
    st.edit = 0;
    st.entry_on = 0;
    Pmr171UiModes_Cover();
}
void Pmr171UiKeys_Redraw(void)   /* screens-fix: after a note over it; menus: the lists (Band, Modes, the key directory) too */
{
    if (!ready || st.panel == UK_P_NONE || Pmr171UiApps_Up())
        return;
    list_drawn = -1;
    if (uk_panel(st.panel) != NULL) draw_panel(-1);
    else draw_list();
}
void Pmr171UiKeys_UncoverClear(uint16_t x, uint16_t w) { uncover_from(1, x, w); }
int Pmr171UiKeys_Uncovering(void) { return uc.part != UK_UC_NONE; }   /* int: ui_spectrum.c declares it so */

/* chan-draw-2: a protection's trip, a refused key-up and "TX is on" show at once, whatever is open. The page draws
 * Pmr171UiKeys_AlertText() in its line (Apps pages, the linked view, a question and a panel the bottom 16 rows, the
 * channels list its last line, a mode's screen its message line) and has its own line back when that is NULL; what
 * shows and for how long is firmware/uikeys/alertline.h's. With no page up a trip or a refusal is the main screen's
 * note over its spectrum, by the same rule (chan-draw-3; UiDriver_TripNote draws it). */
static uk_alert_t al;
static char al_raw[80];                   /* the text as given: the watt trip's two lines, for the main screen */
static bool main_seen(void) { return !Pmr171MainView_Covered() && uc.part == UK_UC_NONE; }
static char al_shown[UK_ALERT_MAX + 1];   /* as last put on the open page */
static bool mode_page(void) { return st.panel == UK_P_NONE && Pmr171UiModes_Up() && !Pmr171UiApps_Up() && !Pmr171ChanUi_ListUp(); }
const char *Pmr171UiKeys_AlertText(void)
{
    return !Pmr171MainView_Covered() || uc.part != UK_UC_NONE ? NULL : uk_alert_text(&al, mode_page() && Pmr171UiModes_ShowsTx());
}
static void alert_poll(void)
{
    uk_alert_tx(&al, ts.txrx_mode == TRX_MODE_TX);
    const char *t = Pmr171UiKeys_AlertText();
    if (strcmp(t ? t : "", al_shown) == 0)
        return;
    snprintf(al_shown, sizeof al_shown, "%s", t ? t : "");
    if (!Pmr171MainView_Covered() || uc.part != UK_UC_NONE)
        return;   /* the page is gone, its line with it */
    if (Pmr171UiApps_Up()) Pmr171UiApps_AlertDraw();
    else if (Pmr171ChanUi_ListUp()) Pmr171ChanUi_AlertDraw();
    else if (mode_page()) Pmr171UiModes_AlertDraw();
    else Pmr171MainView_SetKeyBar(bar_shown);   /* a panel: over its key line */
}
void Pmr171UiKeys_Alert(const char *txt)
{
    char line[UK_ALERT_MAX + 1];
    const bool warn = strcmp(txt, TXPR_WATT_PASS_TEXT) == 0 || strcmp(txt, TXPR_HOT_MIN_TEXT) == 0
                      || strncmp(txt, TXPR_LONG_TX, sizeof TXPR_LONG_TX - 1u) == 0;   /* the texts given while keyed, again and again */
    if (strcmp(txt, UK_ALERT_LOST) == 0)
        snprintf(line, sizeof line, "%s", UK_ALERT_LOST_LINE);
    else
        txpr_one_line(txt, line, sizeof line);
    if (uk_alert_note(&al, line, warn, HAL_GetTick()))
    {
        snprintf(al_raw, sizeof al_raw, "%s", txt);
        if (!warn)
            UiDriver_LcdBlankingStartTimer();   /* a dark screen lights */
    }
    alert_poll();
}
static bool note_key, note_mode;   /* tune-wire: a key since the main loop last asked; a tune's end words are on a mode's screen */
void Pmr171UiKeys_AlertKey(void) { uk_alert_key(&al, HAL_GetTick()); note_key = true; note_mode = false; }
bool Pmr171UiKeys_NoteKey(void) { const bool k = note_key; note_key = false; return k; }
int Pmr171UiKeys_MainAlert(const char **txt)
{
    *txt = al_raw;
    return uk_alert_main(&al, main_seen());
}
static bool words_up;   /* tune-wire: a tune's end words are over the main screen's spectrum */
void Pmr171UiKeys_WordsUp(bool on) { words_up = on; }
int Pmr171UiKeys_TripUp(void) { return al.main || words_up; }
int Pmr171UiKeys_TripOn(void) { return al.on; }
void Pmr171UiKeys_SpectrumStarted(void) { uk_alert_wiped(&al); }

/* chan-draw: the other red notes (a save refused, a tune's end) are the main screen's, over its spectrum. With a page
 * up they never draw there: they go in the page's own message line where it has one, else (a panel, the linked view,
 * a question, the main view coming back) wait for the main screen; there they wait while a trip or a refusal is up. */
static char note_raw[80], note_line[80];
static bool note_held;
static uint32_t note_ms;     /* 0: none given to a page */
#define NOTE_KEPT_MS 30000u  /* a held note older than this is dropped: minutes later it would read as news */
bool Pmr171UiKeys_PageNote(const char *txt)
{
    const bool on_main = main_seen();
    if (on_main && !al.on)
        return false;
    const uint32_t now = HAL_GetTick();
    if (note_ms != 0 && now - note_ms < UK_BAR_MS && strncmp(txt, note_raw, sizeof note_raw - 1) == 0)
        return true;   /* the same one again while it shows or waits */
    snprintf(note_raw, sizeof note_raw, "%s", txt);
    snprintf(note_line, sizeof note_line, "%s", txt);
    for (char *p = note_line; *p; p++) if (*p == '\n') *p = ' ';   /* a page's line is one */
    note_ms = now ? now : 1u;
    note_held = note_mode = false;
    if (on_main) note_held = true;
    else if (Pmr171UiApps_Up()) note_held = !Pmr171UiApps_Note(note_line);
    else if (Pmr171ChanUi_ListUp()) Pmr171ChanUi_Note(note_line);
    else if (st.panel == UK_P_NONE && Pmr171UiModes_Up()) { Pmr171UiModes_Note(note_line); note_mode = Pmr171Tuner_EndWords(txt) != 0; }
    else note_held = true;
    return true;
}
const char *Pmr171UiKeys_HeldNote(void)
{
    const uint32_t age = HAL_GetTick() - note_ms;
    if (note_mode && !Pmr171UiModes_Up())   /* tune-wire: the radio's own tune keys in CW, so its end words went to the CW screen, which
                                             * closes as the user's mode comes back: they go on the main screen instead */
    {
        note_mode = false;
        note_held = age < UITIME_WORDS_MS;
        if (!note_held) { note_ms = 0; }
    }
    if (note_held && age >= NOTE_KEPT_MS && (int32_t)age > 0)   /* below 0: given at tick 0, kept as 1 */
    {
        note_held = false;
        note_ms = 0;
    }
    if (Pmr171MainView_Covered() || uc.part != UK_UC_NONE)
        return NULL;
    if (!note_held || al.on)   /* a trip or a refusal first */
        return NULL;
    note_held = false;
    note_ms = 0;
    return note_raw;
}


#ifndef PMR171_RX_ONLY
/* The panel's FT8 run ends at any key. True when it ended one. (dot-carrier, 21 Dec 2026: the
 * DOT hold's carrier and its stops are gone; a held DOT never keys TX.) */
static bool tx_watch(uint32_t dt, bool key)
{
    (void)dt;
    if (key && Pmr171Ft8_PanelStop())
    {
        st.msg = "FT8 send stopped";
        st.bar_ms = UK_BAR_MS;   /* fix-364d: this key goes no further, so the note needs its own time */
        return true;
    }
    return false;
}
#endif

/* Any key but the PTT's, on any route, ends a panel FT8 run before it does anything else (merge-review 1: a BAND
 * hold went straight to channel mode, stopped nothing, and every key after it went there too). A carrier (TUNE,
 * the tuner's tune, the sweep) isn't ended here: the PTT and its own key end it.
 * Called from the key scan, in the main loop as Poll is. True when the key was the stop. */
bool Pmr171UiKeys_TxStop(void)
{
#ifndef PMR171_RX_ONLY
    return tx_watch(0u, true);
#else
    return false;
#endif
}

#define KP_SPAN(w, call) do { const uint32_t t0_ = HAL_GetTick(); call; \
    Pmr171LinkDiag_Span(&pmr171_linkdiag.w##_ms, &pmr171_linkdiag.w##_n, t0_); } while (0)   /* ft8-stall-4 */

/* ft8-stall-4: a key that opened or closed a list, panel or the apps grid, all of it */
static void kp_time(bool was, uint32_t t0)
{
    const bool now = Pmr171UiKeys_Covers();
    if (now && !was) Pmr171LinkDiag_Span(&pmr171_linkdiag.kp_open_ms, &pmr171_linkdiag.kp_open_n, t0);
    else if (was && !now) Pmr171LinkDiag_Span(&pmr171_linkdiag.kp_close_ms, &pmr171_linkdiag.kp_close_n, t0);
}

static void apply(unsigned key, uint8_t kind, int arg, uint8_t row, uint8_t slot)   /* row, slot: a USB keyboard's, else 0 */
{
    st.asleep = ts.lcd_blanking_flag;
    st.hz_now = df.tune_new;
    const int si = uk_step_index(df.tuning_step);
    if (si >= 0)
        st.step = (uint8_t)si;
    limits();
    st.mode_now = (uint8_t)Pmr171ModeKey_Now();
    st.mode_hide = uk_mode_hidden((ts.demod_mode_disable & DEMOD_CW_DISABLE) == 0,
                                  (ts.demod_mode_disable & DEMOD_DIGI_DISABLE) == 0);   /* mode-list-hide: the "on Mode" rows; AM always (am-fm-always) */
    if (slot > 4u)
        arg = 4;   /* the stock's keyboard has A-CALL 5 too, the keypad 1-4: the same key job, its slot below */
    const uk_out_t o = kind == 2u ? uk_double(&st, key, arg) : uk_press(&st, key, kind == 1u, arg);
    last_act = (uint8_t)o.act;
    UiDriver_LcdBlankingStartTimer();
    if (uk_covered(&st) && Pmr171UiModes_Up())
        KP_SPAN(kp_cover, Pmr171UiModes_Cover());   /* a mode's screen closes (and uncovers) before the list or panel draws, not after: nothing of the list under its clear */
    else if (o.closed == 1 || o.closed == 3)
        KP_SPAN(kp_uncover, uncover());
    else if (o.closed == 2)
        UiDriver_FrequencyUpdateLOandDisplay(true);
#ifdef PMR171_RX_ONLY
    if (o.tx)
        return;   /* nothing sends in the receive-only image: the key line says so */
#endif
    switch (o.act)
    {
    case UK_A_TUNE:   /* ◀ ▶: one step, as the stock; the knob tunes through UHSDR's own dial path */
        if (key == UK_LR) tune_by((int64_t)o.arg * (int64_t)uk_steps[st.step]);
        break;
    case UK_A_NONE: case UK_A_WAKE: case UK_A_CLOSE:
    case UK_A_ENTRY_CANCEL: case UK_A_BAD_FREQ:
        break;   /* the knob tunes through UHSDR's own dial path */
    case UK_A_TUNE10:   tune_by((int64_t)o.arg * 10 * (int64_t)uk_steps[st.step]); break;
    case UK_A_TUNE100:  tune_by((int64_t)o.arg * 100 * (int64_t)uk_steps[st.step]); break;
    case UK_A_NEXT_STEP: set_step(); break;
    case UK_A_ENTRY: case UK_A_ENTRY_EDIT: draw_entry(); break;
    case UK_A_SET_FREQ:   /* ft8-stall-3: keyed or tuning, no move to another band (as MODE and CAT's band set); ft8-stall-4:
                           * the band of the frequency the radio is on, which the dial and the memories move without ts.band */
        if (txr_band_busy(Pmr171TxRefuse_Keyed(), RadioManagement_GetBand(o.hz) == RadioManagement_GetBand(df.tune_new))) { st.msg = "No band change while sending"; break; }
        band_to(o.hz, true);
        break;
    case UK_A_SET_BAND:   /* in FT8 o.hz is the band's FT8 dial, and FT8 stays over the new band's memory */
        if (txr_band_busy(Pmr171TxRefuse_Keyed(), RadioManagement_GetBand(o.hz) == RadioManagement_GetBand(df.tune_new))) { st.msg = "No band change while sending"; break; }
        band_pick(o.hz);
        if (st.mode_now == UK_MD_FT8 && Pmr171ModeKey_Now() != UK_MD_FT8)
            (void)Pmr171ModeKey_Set(UK_MD_FT8);
        break;
    case UK_A_LIST_ROW: draw_list(); break;
    case UK_A_PANEL_ROW: draw_panel(-1); break;
    case UK_A_PANEL_SET:   /* menus-fix: a change that moved other rows, or redrew the spectrum under the panel (Span, Range), draws it whole */
        if (panel_set((unsigned)o.arg)) list_drawn = -1;
        draw_panel((int)o.arg);
        break;
    case UK_A_PANEL_EDIT: draw_panel((int)o.arg); break;   /* menus-fix: the row entered or left */
    case UK_A_NR:          /* NR key: NR on or off, the auto notch kept (none in FM) */
        Pmr171Menu_ModeSet(UK_MENU_NR, !Pmr171Menu_ModeGet(UK_MENU_NR));
        st.msg = Pmr171Menu_ModeGet(UK_MENU_NR) ? "NR on" : "NR off";
        break;
    case UK_A_NR_OFF:      /* long DSP: NR and the notches off; held again (menus-fix), back to the state it turned off */
    {
        static int32_t dsp_was = DSP_SWITCH_NR;   /* never on since the start: NR */
        const int32_t now = Pmr171Menu_ModeGet(UK_MENU_DSP_MODE);
        if (now != DSP_SWITCH_OFF) { dsp_was = now; Pmr171Menu_ModeSet(UK_MENU_DSP_MODE, DSP_SWITCH_OFF); }
        else Pmr171Menu_ModeSet(UK_MENU_DSP_MODE, dsp_was);
        st.msg = Pmr171Menu_ModeGet(UK_MENU_DSP_MODE) != DSP_SWITCH_OFF ? "DSP on" : "DSP off";
        break;
    }
    case UK_A_PANEL:
        if (st.panel == UK_P_BAND || st.panel == UK_P_MODES || st.panel == UK_P_KEYDIR) { list_drawn = -1; KP_SPAN(kp_list, draw_list()); }   /* opened: the whole list */
        else if (uk_panel(st.panel))
        {
            if (row != 0u && row < uk_panel(st.panel)->nrows)
                st.row = row;   /* a USB keyboard's F5: the RF and IF panel at IF gain */
            list_drawn = -1; KP_SPAN(kp_panel, panel_load(); draw_panel(-1));
        }
        else st.msg = "That panel comes in a later image";
        break;
    case UK_A_APPS:        /* the apps grid (pmr171_uiapps_glue.c) */
        if (key == UK_MENU && kind == 0u && ts.txrx_mode == TRX_MODE_TX)
            st.msg = "Not while sending";   /* fix-359-2: a press never covers the TX meters; only the knob's hold, as before */
        else
            KP_SPAN(kp_apps, Pmr171UiApps_Open());
        break;
    case UK_A_MODE_LIST:   list_drawn = -1; KP_SPAN(kp_list, draw_list()); break;   /* MODE: the Modes list */
    case UK_A_SET_MODE:    /* the mode list's pick, set up as a press's */
    {
        const int r = Pmr171ModeKey_Set((unsigned)o.arg);
        if (!r) st.msg = "No mode change while sending";
        else if (r == 2) { st.msg = UK_MSG_NODIAL; Pmr171UiModes_Note(UK_MSG_NODIAL); }   /* decoders-mode: stays put, says so; owner-asks: on the mode's screen too */
    }
        break;
    case UK_A_NEXT_FILTER: UiDriver_Pmr171Action(P171_UA_FILTER); break;
    case UK_A_BW_STEP:     UiDriver_Pmr171FilterTurn(o.arg); break;   /* bw-cycle part 2: the knob on the open width */
    case UK_A_BW_OPEN:     case UK_A_BW_CLOSE: break;                 /* the strip draws the width in the amber while open */
    case UK_A_SWAP_AB:     UiDriver_Pmr171Action(P171_UA_SWAP); break;
    case UK_A_COPY_AB:     UiDriver_Pmr171Action(P171_UA_COPY); break;
    case UK_A_VFO_MEM:     UiDriver_Pmr171Action(P171_UA_VFOMEM); break;
    case UK_A_DISPLAY:     UiDriver_Pmr171Action(P171_UA_DISPLAY); break;
    case UK_A_METER:       Pmr171MainView_NextMeter(); break;
    case UK_A_SNAP:        st.msg = snap_start(); break;
    case UK_A_POWER_OFF:   break;   /* keys-fix: the power glue switches off at 3 s; nothing before */
    case UK_A_TUNER:       st.msg = Pmr171Tuner_Key(0); break;   /* TUNE: the tuner on or off, or stops a tune */
    case UK_A_TUNE_TX:     /* long TUNE: a tune (the stock's), or stops one; tune-outside: or the outside tuner's carrier */
        st.msg = key_hand ? Pmr171Tuner_Key(PMR171_TUNE_KEY_HELD) : Pmr171Tuner_KeyFrom(Pmr171Oproto_KeyTunes());   /* a link's: a keyboard has no TUNE */
        break;
#ifndef PMR171_RX_ONLY
    case UK_A_AUTOCALL:    /* long 1-4 (the stock's): A-CALL's slot through A-CALL's own start, its TX check and its reasons */
        if (o.arg >= 1 && o.arg <= 4)
            Pmr171UiApps_AcallSlot(slot ? slot - 1u : (unsigned)(o.arg - 1));
        break;
    case UK_A_RIT:         /* R/X (the stock's): RIT, XIT, off; R/X held sets the offsets; the strip shows it */
        rx_apply();
        st.msg = o.arg == UK_RX_RIT ? "RIT on: hold R/X to set it" : o.arg == UK_RX_XIT ? "XIT on: TX moves, hold R/X to set it" : "RIT and XIT off";
        Pmr171MainView_Refresh();
        break;
    case UK_A_SPLIT:       /* SPLIT (the stock's): split on or off through CAT's setter: TX on the other VFO */
        if (ts.txrx_mode == TRX_MODE_TX)
        {
            st.msg = "Not while sending";
            break;
        }
        Pmr171Cat_SetSplit(!is_splitmode());
        st.msg = is_splitmode() ? "Split on: TX on the other VFO" : "Split off";
        Pmr171MainView_Refresh();
        break;
    case UK_A_TX_LOCK:   /* keys-ind: PA held, the TX lock row set as the link sets it, so Settings and the app agree */
    {
        const int r = Pmr171UiApps_RowSetLink(ST_R_TXLOCK, o.arg ? 1 : 0);
        st.tx_off = Pmr171UiApps_RowGet(ST_R_TXLOCK) != 0;
        st.msg = r == 7 ? "Not while sending" : r != 0 ? "TX lock not changed" : st.tx_off ? "TX off" : "TX on";
        break;
    }
    case UK_A_DMR:         st.msg = "DMR settings: no DMR app yet"; break;   /* the stock's: DMR settings, with the module */
#endif
    case UK_A_CHANNELS:    /* BAND held (fix-359-2): what was open is closed above; channel mode takes the hold at its next tick */
        if (!ts.menu_mode) Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, KEY_BAND);
        break;
    case UK_A_SCAN:        Pmr171ChanUi_KeyEvent(KEYS_EV_LONG, o.arg > 0 ? KEY_RIGHT : KEY_LEFT); break;   /* the scan engine (chanui) */
    case UK_A_MUTE:
        /* keys-ind: mute is volume 0; unmute to the last volume above 0 (uk_unmute_vol), kept by uk_vol_seen */
        uk_vol_seen(&st, Pmr171Cat_RxGet(RXP_SVOL));
        Pmr171Cat_RxSet(RXP_SVOL, o.arg ? 0 : uk_unmute_vol(&st));
        uk_vol_seen(&st, Pmr171Cat_RxGet(RXP_SVOL));
        st.msg = st.muted ? "Muted" : "Unmuted";
        break;
    default:               st.msg = "Not in this image yet"; break;
    }
}

void Pmr171UiKeys_Poll(void)
{
    init_once();
    if (uc.part != UK_UC_NONE)
        uncover_part();   /* linked-off-2: one part of a staged uncover a pass, the keys after it */
    Pmr171ModeKey_Poll();
    alert_poll();
    uk_vol_seen(&st, Pmr171Cat_RxGet(RXP_SVOL));   /* keys-ind: volume 0 is mute, whatever set it (AF panel, CAT, the app) */
#ifndef PMR171_RX_ONLY
    st.tx_off = Pmr171UiApps_RowGet(ST_R_TXLOCK) != 0;   /* keys-ind: the notice follows the TX lock row, whoever set it */
#endif
    const uint32_t now = HAL_GetTick();
    const uint32_t dt = now - last_tick;
    uk_tick(&st, dt);
    last_tick = now;
#ifndef PMR171_RX_ONLY
    bool pressed = tx_watch(dt, false);
#else
    bool pressed = false;
#endif
    while (qt != qh)
    {
        const unsigned k = q[qt].key;
        const uint8_t kind = q[qt].is_long;
        const bool l = kind == 1u;
        const int a = q[qt].arg;
        const bool from_link = q[qt].link != 0;
        const uint8_t row = q[qt].row, slot = q[qt].slot;
        kbd_now = q[qt].kbd != 0;
        link_now = from_link;
        qt = (uint8_t)((qt + 1u) & 7u);
#ifndef PMR171_RX_ONLY
        if (tx_watch(0u, true))
        {
            pressed = true;
            if (k == UK_ENC && !from_link)
                pmr171_knobdiag.stop++;   /* enc-step */
            continue;   /* the key was the stop */
        }
        if (Pmr171WsprTx_PanelKey(k, l, Pmr171UiModes_Up() && !Pmr171UiApps_Up()))
        {
            pressed = true;
            st.msg = "WSPR beacon stopped";
            continue;
        }
        if (Pmr171Js8_PanelKey(k, l, Pmr171UiModes_Up() && !Pmr171UiApps_Up()))   /* js8-keypad: before the wake, a screen or a panel */
        {
            pressed = true;
            st.msg = "JS8 send stopped";
            continue;
        }
#endif
        if (k == UK_ENC && !from_link)
            pmr171_knobdiag.acted++;   /* enc-step: a screen has it from here */
        if (from_link && Pmr171Update_Up())
            continue;   /* a link's key queued before the update's question came up: dropped */
        if (from_link && Pmr171UiApps_ResetStoreUp())
            continue;   /* store-v2-fix-5 2: Reset store's question takes only the radio's own keys */
        if ((kbd_now || slot != 0u) && ((Pmr171Update_Up() && !Pmr171Update_NoticeUp()) || Pmr171UiApps_ResetStoreUp()) && !(k == UK_LR && !l && a < 0))
            continue;   /* nor a USB keyboard's, but for its LEFT, a no: the yes is the radio's own key's */
        if ((kbd_now || slot != 0u) && Pmr171UiApps_ModelAskUp())
            continue;   /* nor the board question's: ENTER is MENU, which answers it, and the answer is kept */
        if (Pmr171Update_Key(k, l, a))
            continue;   /* the firmware update's confirm takes every key: its own restarts, any other cancels */
#if defined(PMR171_CAT)
        if (k == UK_LR && !l && Pmr171Oproto_Asking() && Pmr171Oproto_PanelKey(a > 0))
            continue;   /* a link's or the mic's prompt is up: the radio's short RIGHT or LEFT answers it before any screen takes the key */
#endif
        if (slot != 0u && (Pmr171UiApps_AcallKey(slot) || Pmr171UiKeys_TextOpen()))
            continue;   /* ALT+F1-F5 with an apps screen up: A-CALL's own slot key there, nothing on another, nor in a text entry */
        const bool over_mode = Pmr171UiModes_Up() && !Pmr171UiApps_Up() && !uk_covered(&st);   /* read first: the screen closes as it passes a key on */
        if (over_mode && !Pmr171UiModes_Key(k, l, a))
            continue;   /* the text or FT8 screen's own key (pmr171_uimodes_glue.c); else its main-screen job */
        const bool kp_was = Pmr171UiKeys_Covers();   /* ft8-stall-4 */
        const uint32_t kp_t0 = HAL_GetTick();
        if (Pmr171UiApps_Up())
        {
            if (!Pmr171UiApps_Key(k, l, a))
            {
                kp_time(kp_was, kp_t0);
                continue;
            }   /* the apps screens' own key; else the linked view closed and the key goes on */
        }
#if defined(PMR171_CAT)
        else if (k == UK_LR && !l && Pmr171Oproto_PanelKey(a > 0))
            continue;   /* a link's accept, refusal or take-back: the link code checks the press */
#endif
        last_act = 0xffu;
        key_hand = !from_link && !kbd_now;   /* tune-outside */
        apply(over_mode ? uk_over_mode(k, l) : k, kind, a, row, slot);   /* menus: a mode's screen: MENU held is the Apps grid */
        kp_time(kp_was, kp_t0);
        if (k == UK_ENC && !from_link)   /* enc-step part 2: what the press did and the step it left */
        {
            pmr171_knobdiag.stepped += last_act == (uint8_t)UK_A_NEXT_STEP;
            pmr171_knobdiag.woke += last_act == (uint8_t)UK_A_WAKE;
            pmr171_knobdiag.last_act = last_act;
            pmr171_knobdiag.step_hz = df.tuning_step;
        }
        if (uk_covered(&st))
            Pmr171UiModes_Cover();   /* the list or panel the key opened shows over a mode's screen, and takes its keys */
        pressed = true;
    }
    kbd_now = link_now = false;
    st.bar_always = pmr171_key_labels;
    nb_count_poll();
    pwr_poll();
    rx_follow_poll();
    /* fix-359-2: nor while channel mode's list is up or about to open: a mode's screen came back under it */
    const bool home_free = !ts.menu_mode && st.panel == UK_P_NONE && !st.entry_on && Pmr171MainView_Active()
                           && !Pmr171ChanUi_ListUp() && !Pmr171ChanUi_KeysWaiting();
    Pmr171UiApps_Poll(home_free);
    Pmr171UiModes_Poll(home_free && !Pmr171UiApps_Up());
    if (Pmr171UiModes_Up())
        return;   /* its own key line */
    if (ts.menu_mode || !Pmr171MainView_Active() || Pmr171UiApps_Up())
        return;
    if (ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req)
    {   /* menus: channel mode's keys on the line all the while it has them */
        const char* const* const was = chan_bar;
        chan_bar = Pmr171ChanUi_Bar(&chan_bar_n);
        pressed |= chan_bar != was;
    }
    const bool on = uk_bar_on(&st) || chan_bar != NULL;
    static char note[48];
    if (uk_note_new(&st, note, sizeof note) || pressed || on != bar_shown)   /* fix-364c: an open panel's note came or ended */
    {
        bar_shown = on;
        Pmr171MainView_SetKeyBar(on);
    }
}

bool Pmr171UiKeys_TextOpen(void)
{
    return ready && !ts.menu_mode && (Pmr171UiApps_Up() ? Pmr171UiApps_TextOpen() : st.entry_on != 0 || Pmr171UiModes_TextOpen());
}

void Pmr171UiKeys_Char(char c)
{
    if (!Pmr171UiKeys_TextOpen())
        return;
    if (Pmr171UiApps_Up())
    {
        (void)Pmr171UiApps_Key(UK_CHAR, false, c);
        return;
    }
    if (st.entry_on == 0)               /* the JS8 message being written */
    {
        (void)Pmr171UiModes_Key(UK_CHAR, false, c);
        return;
    }
    if (c >= '0' && c <= '9')          /* the typed frequency: the keypad's own keys */
        push(UK_NUM, 0u, c - '0');
    else if (c == '.')
        push(UK_DOT, 0u, 0);
    else if (c == '\b')
    {
        UiDriver_LcdBlankingStartTimer();
        if (uk_entry_back(&st))
            draw_entry();
        else
            UiDriver_FrequencyUpdateLOandDisplay(true);
    }
}

/* dead-keys: R/X's XIT for the key-up (RadioManagement_SwitchTxRx), 0 unless XIT is picked */
int32_t Pmr171UiKeys_UnmuteVol(void) { return uk_unmute_vol(&st); }
void Pmr171UiKeys_SetUnmuteVol(int32_t vol) { if (vol > 0) st.vol_last = (int16_t)vol; }

int32_t Pmr171UiKeys_XitHz(void)
{
    return ready ? uk_rx_xit_hz(&st.rx) : 0;
}

/* fix-333-13 (review-333-5 L1, L2, point B): the frequency a TX pre-check asks at, as RadioManagement_SwitchTxRx sets
 * it: split's TX VFO (RadioManagement_GetTXDialFrequency), then XIT. Keyed, the dial holds XIT already (added at the
 * key-up), so it isn't added twice. The clamp stays the chain's. */
uint32_t Pmr171UiKeys_KeyUpHz(void)
{
    return txp_tx_hz(RadioManagement_GetTXDialFrequency(), ts.txrx_mode == TRX_MODE_TX ? 0 : Pmr171UiKeys_XitHz());
}

/* dead-keys: the strip's RIT or XIT and its offset, "" when off */
void Pmr171UiKeys_RxText(char* buf, size_t n)
{
    if (ready)
        uk_rx_text(&st.rx, buf, n);
    else if (n)
        buf[0] = 0;
}

/* dead-keys: CAT's RIT (UHSDR's 20 Hz steps): R/X's RIT offset, RIT picked while nonzero as before */
/* cat-fill: CAT 0x2A's XIT, as R/X held sets it: read at the next key-up, where every TX check sees it */
void Pmr171UiKeys_SetXit(int16_t steps)
{
    init_once();
    st.rx.xit = uk_rx_hz((int32_t)steps * UK_RX_STEP_HZ);
    if (steps != 0)
        st.rx.sel = UK_RX_XIT;
    else if (st.rx.sel == UK_RX_XIT)
        st.rx.sel = UK_RX_OFF;
    rx_apply();
}

void Pmr171UiKeys_SetRit(int16_t steps)
{
    init_once();
    st.rx.rit = uk_rx_hz((int32_t)steps * UK_RX_STEP_HZ);
    if (steps != 0)
        st.rx.sel = UK_RX_RIT;
    else if (st.rx.sel == UK_RX_RIT)
        st.rx.sel = UK_RX_OFF;
    rx_apply();
}
