/* SPDX-License-Identifier: GPL-3.0-or-later
 * uikeys: the key maps and key state (uikeys.h). */
#include <string.h>
#include "uikeys.h"
#include "keys.h"
#include "rxpanel.h"
#include "cwpanel.h"
#include <stdio.h>
#include <string.h>

#define E(s_, sp_, l_, lp_, tx_, st_) { UK_A_##s_, UK_A_##l_, UK_P_##sp_, UK_P_##lp_, tx_, st_, UK_A_NONE }
#define ED(s_, sp_, l_, lp_, tx_, st_, d_) { UK_A_##s_, UK_A_##l_, UK_P_##sp_, UK_P_##lp_, tx_, st_, UK_A_##d_ }

/* The main screen, in the mockup's ORDER. Where the mockup's MAIN differs from the stock,
 * the stock's job is here (docs/reports/ui-keys.md lists each). */
static const uk_entry_t map_main[UK_KEYS] = {
    [UK_TURN]  = E(TUNE,        NONE,  TUNE,        NONE,  0, 1),
    [UK_ENC]   = E(NEXT_STEP,   NONE,  APPS,        NONE,  0, 0),  /* short: the mockup's; long: the stock's menu */
    [UK_MENU]  = E(APPS,        NONE,  PANEL,       KEYDIR, 0, 0), /* menus-fix (the owner, 21 Dec 2026): short the menu (the Apps grid), held what every key does */
    [UK_UD]    = E(TUNE10,      NONE,  TUNE10,      NONE,  0, 0),  /* hold: 10 steps each repeat while held (keys' repeat) */
    [UK_LR]    = E(TUNE,        NONE,  SCAN,        NONE,  0, 0),  /* press: one step, as the stock; hold: scan (the owner's) */
    [UK_NUM]   = E(ENTRY,       NONE,  AUTOCALL,    NONE,  1, 1),
    [UK_MODE]  = E(MODE_LIST,   NONE,  MODE_PAGE,   NONE,  0, 1),  /* press: the Modes list; hold: the mode's settings (the owner, 2 Dec 2026) */
    [UK_BAND]  = E(PANEL,       BAND,  CHANNELS,    NONE,  0, 0),  /* hold: channel mode; the CW keyer: Modes list, CW, ▶ */
    [UK_BW]    = E(BW_OPEN,     NONE,  PANEL,       SPAN,  0, 1),   /* bw-cycle part 2: opens the width for the knob */
    [UK_AB]    = E(SWAP_AB,     NONE,  COPY_AB,     NONE,  0, 1),
    [UK_SPLIT] = E(SPLIT,       NONE,  PANEL,       CTCSS, 0, 1),  /* press: split on or off; hold: the stock's CTCSS panel */
    [UK_AF]    = E(PANEL,       AF,    MUTE,        NONE,  0, 0),
    [UK_RF]    = E(PANEL,       RF,    PANEL,       USBA,  0, 1),
    [UK_RX]    = E(RIT,         NONE,  PANEL,       RIT,   0, 1),
    [UK_NR]    = E(NR,          NONE,  DISPLAY,     NONE,  0, 1),
    [UK_DSP]   = E(PANEL,       DSP,   NR_OFF,      NONE,  0, 1),
    [UK_PA]    = E(PANEL,       PA,    TX_LOCK,     NONE,  0, 1),  /* hold: TX off or on, the TX lock setting (keys-ind, the owner 15 Dec 2026) */
    [UK_TUNE]  = E(TUNER,       NONE,  TUNE_TX,     NONE,  1, 1),
    [UK_DOT]   = E(DMR,         NONE,  NONE,        NONE,  0, 1),  /* hold: nothing; no carrier (the owner, 21 Dec 2026: TUNE gives one) */
    [UK_PWR]   = E(METER,       NONE,  POWER_OFF,   NONE,  0, 1),
};

static const char *const o_onoff[] = {"off", "on"};
static const char *const o_agc[] = {"I", "II", "III", "IV", "V", "OFF"}, *const o_ab[] = {"A", "B"};
/* the Spectrum panel: UHSDR's magnify (48 kHz >> c), its dB a division (DB_DIV_5 to S_3_DIV) */
static const char *const o_span[] = {"48 kHz", "24 kHz", "12 kHz", "6 kHz", "3 kHz", "1.5 kHz"};
static const char *const o_range[] = {"5 dB/div", "7.5 dB/div", "10 dB/div", "15 dB/div", "20 dB/div", "1 S/div", "2 S/div", "3 S/div"};
static const char *const o_wfs[] = {"slow", "medium", "fast"};
static const char *const o_key[] = {"iambic", "iambic, reversed", "straight"};
static const char *const o_bkin[] = {"semi", "full", "off"};
static const char *const o_burst[] = {"off", "1750 Hz", "2135 Hz"};   /* Settings row 303, the stock's L-Voice */
static const char *const o_usbfmt[] = {"receive audio", "I/Q for SDR"};   /* Settings row 436, the stock's USB or SDR */
static const char *const o_nrt[] = {"SPECTRAL", "LMS"};
static const char *const o_fmdev[] = {"2.5 kHz", "5 kHz"}, *const o_none[] = {"none of its own yet"};
static const char *const o_offon[] = {"off", "on"}, *const o_side[] = {"USB", "LSB"};
/* keys-ind: the Settings rows' own choices (settings.c o_range, o_tunepwr: the level index is 30 - step, steps-30) */
static const char *const o_txrange[] = {"filters", "regional", "wide open"};
static const char *const o_tunepwr[] = {"30", "29", "28", "27", "26", "25", "24", "23", "22", "21", "20", "19", "18", "17", "16", "15", "14", "13",
    "12", "11", "10", "9", "8", "7", "6", "5", "4", "3", "2", "1", "as TX power"};
#define NUM(l, u, lo, hi, st, d, src, c) { l, u, NULL, lo, hi, st, d, 0, 0, UK_SRC_##src, c }
#define OPT(l, o, d, src, c) { l, "", o, 0, (int16_t)(sizeof o / sizeof o[0] - 1), 1, d, 0, 1, UK_SRC_##src, c }
/* The mockup's POP, its rows and words; the bound rows take rxpanel's and cwpanel's
 * ranges and the stock's names (AGC I-V, A/B) in place of the mockup's. */
/* On the radio, read only from the main loop: flash sectors 8-9 (the PMR-171 linker script's .bank2_ro, layout check 5). */
#if defined(PMR171_BOARD) && defined(__arm__)
#define UK_BANK2 __attribute__((section(".bank2_ro.uikeys")))
#else
#define UK_BANK2
#endif
/* A panel's rows are an array of their own, as long as its count: the table held 10 rows a panel, 3 in 4 empty. */
#define UK_ROWS(n) n, (const uk_row_t[(n) <= UK_ROWS_MAX ? (n) : -1])
static const uk_panel_t panels[UK_PANELS] UK_BANK2 = {
    [UK_P_AF] = { "Audio", UK_AF, UK_ROWS(4) {   /* dead-keys: Speaker removed (development/hidden-settings.md) */
        NUM("Volume", "", 0, 30, 1, 16, RX, RXP_SVOL),
        NUM("Line out", "", 1, 80, 1, 1, SET, UK_SET_LINE_OUT),   /* Settings' Line out level, its range */
        NUM("Treble", " dB", -20, 20, 2, 0, RX, RXP_TRB), NUM("Bass", " dB", -20, 20, 2, 2, RX, RXP_BAS) } },
    [UK_P_RF] = { "RF and IF", UK_RF, UK_ROWS(5) {   /* dead-keys: Attenuator removed (development/hidden-settings.md) */
        NUM("RF gain", "", 0, 100, 2, 40, RX, RXP_RFG), OPT("AGC", o_agc, 2, RX, RXP_AGC),
        { "IF gain", "", NULL, -20, 60, 5, 20, 20, 0, UK_SRC_RX, RXP_IFG },
        NUM("Squelch", "", 0, 20, 1, 12, RX, RXP_SQL), OPT("Preamp A/B", o_ab, 0, RX, RXP_AMP) } },
    [UK_P_SPAN] = { "Spectrum", UK_BW, UK_ROWS(3) {   /* UHSDR's scope sets its own level: no fixed reference */
        OPT("Span", o_span, 0, SPEC, UK_SPEC_SPAN), OPT("Range", o_range, 4, SPEC, UK_SPEC_RANGE),
        OPT("Waterfall speed", o_wfs, 1, SPEC, UK_SPEC_WFSPEED) } },
    [UK_P_DSP] = { "DSP", UK_DSP, UK_ROWS(10) {   /* the noise tools' menu items; the mockup's AFC has no setting yet */
        OPT("NR", o_onoff, 0, MENU, UK_MENU_NR), OPT("NR type", o_nrt, 0, MENU, UK_MENU_NR_TYPE), NUM("NR strength", "", 1, 200, 5, 160, RX, RXP_NR),
        OPT("NB", o_onoff, 0, MENU, UK_MENU_NB_ON), NUM("NB threshold", "", 0, 15, 1, 0, RX, RXP_NB),
        OPT("Auto notch", o_onoff, 0, MENU, UK_MENU_ANOTCH), OPT("Manual notch", o_onoff, 0, MENU, UK_MENU_MNOTCH),
        NUM("Notch", " Hz", 200, 5000, 5, 800, MENU, UK_MENU_NOTCH_F),          /* the menu's bounds and step */
        NUM("Notch width", " Hz", 10, 600, 10, 80, MENU, UK_MENU_NOTCH_W),
        OPT("TONE", o_onoff, 0, MENU, UK_MENU_PEAK) } },
    [UK_P_PA] = { "Power", UK_PA, UK_ROWS(11) {   /* pa-panel: the real step, as the app's; Range and Drive had nothing behind them */
        NUM("Power step", "", 1, 30, 1, 5, PWR, UK_PWR_STEP),
        /* keys-ind: the Transmit group's power rows, their ranges and defaults (settings.c 673, 490, 313); watt-protect: one watt row */
        NUM("Watt protection", " W", 1, 50, 1, 20, SET, UK_SET_WATT), OPT("TX range", o_txrange, 0, SET, UK_SET_TX_RANGE),
        OPT("Tune power", o_tunepwr, 30, SET, UK_SET_TUNE_PWR),
        /* menus-fix (the owner, 21 Dec 2026): the protections and the tuner, the Settings rows themselves (one config id each,
         * settings.c 426, 437, 878, 566-568, their stored ranges, shown in their own words by the glue). def is only what shows
         * before the panel first reads the rows: the Settings value replaces it at each open. */
        NUM("SWR trip", ":1", 2, 10, 1, 2, SET, UK_SET_SWR_TRIP), NUM("TX timer", " s", 40, 65, 1, 61, SET, UK_SET_TX_TIMER),
        NUM("PA temp limit", " C", 40, 70, 1, 40, SET, UK_SET_PA_TEMP), NUM("PA throttle from", " C", 40, 66, 1, 50, SET, UK_SET_PA_THROTTLE),   /* full-power */
        OPT("Antenna tuner", o_offon, 0, SET, UK_SET_ATU),
        NUM("Auto tune at SWR", "", 14, 80, 1, 14, SET, UK_SET_ATU_AUTO), NUM("Tuner accepts SWR", "", 15, 80, 1, 15, SET, UK_SET_ATU_ACCEPT) } },
    [UK_P_CW] = { "CW keyer", UK_BAND, UK_ROWS(4) {
        NUM("Speed", " WPM", 5, 48, 1, 22, CW, CWP_SPEED), OPT("Keyer", o_key, 0, CW, CWP_KEY),
        NUM("Pitch", " Hz", 400, 2000, 10, 600, CW, CWP_STF), OPT("Break-in", o_bkin, 0, NONE, 0) } },
    /* dead-keys: SPLIT held, the stock's T-CTSS, R-CTSS L-Voice and L-Time: the FM panel's tone items,
     * Settings' FM tone burst and, since stock-small M15, its length (10 ms units, as the stock's) */
    [UK_P_CTCSS] = { "CTCSS", UK_SPLIT, UK_ROWS(4) {
        NUM("TX tone", "", 0, 56, 1, 0, MENU, UK_MENU_TONE_TX), NUM("RX tone", "", 0, 56, 1, 0, MENU, UK_MENU_TONE_RX),
        OPT("Tone burst", o_burst, 0, SET, UK_SET_BURST), NUM("Burst length", "0 ms", 50, 300, 1, 100, SET, UK_SET_BURST_T) } },
    /* dead-keys: RF held, the stock's USB or SDR; the line in jack's gain (Settings 79): since usb-gain-fix USB TX
     * takes the computer's level, so the row is the line in gain alone (settings-app-fix) */
    [UK_P_USBA] = { "USB audio", UK_RF, UK_ROWS(2) {
        OPT("Format", o_usbfmt, 0, SET, UK_SET_USB_FMT), NUM("Line in gain", "", 3, 31, 1, 3, SET, UK_SET_LINE_IN) } },
    /* dead-keys: R/X held, the stock's RIT and XIT offsets (value x 20 Hz, -60..60) */
    [UK_P_RIT] = { "RIT and XIT", UK_RX, UK_ROWS(2) {
        NUM("RIT", " Hz", -1200, 1200, 20, 0, RXO, UK_RXO_RIT), NUM("XIT", " Hz", -1200, 1200, 20, 0, RXO, UK_RXO_XIT) } },
    /* each mode's own settings, right on its Modes row; the UHSDR rows take ui_menu.c's ranges */
    [UK_P_M_SSB] = { "LSB and USB", UK_BAND, UK_ROWS(3) {
        OPT("AGC", o_agc, 2, RX, RXP_AGC), NUM("Compressor", "", -1, 13, 1, 2, MENU, UK_MENU_COMP),
        NUM("Mic gain", "", 2, 99, 1, 15, MENU, UK_MENU_MIC) } },
    [UK_P_M_AM] = { "AM", UK_BAND, UK_ROWS(2) {
        OPT("AGC", o_agc, 2, RX, RXP_AGC), NUM("Mic gain", "", 2, 99, 1, 15, MENU, UK_MENU_MIC) } },
    [UK_P_M_FM] = { "FM", UK_BAND, UK_ROWS(5) {
        NUM("Squelch", "", 0, 20, 1, 12, RX, RXP_SQL), OPT("Deviation", o_fmdev, 1, MENU, UK_MENU_FMDEV),
        NUM("TX tone", "", 0, 56, 1, 0, MENU, UK_MENU_TONE_TX), NUM("RX tone", "", 0, 56, 1, 0, MENU, UK_MENU_TONE_RX),
        NUM("Mic gain", "", 2, 99, 1, 15, MENU, UK_MENU_MIC) } },
    [UK_P_M_RTTY] = { "RTTY", UK_BAND, UK_ROWS(1) { OPT("Settings", o_none, 0, NOTE, 0) } },
    [UK_P_M_PSK] = { "PSK31", UK_BAND, UK_ROWS(1) { OPT("Settings", o_none, 0, NOTE, 0) } },
    [UK_P_M_FT8] = { "FT8", UK_BAND, UK_ROWS(1) { OPT("Settings", o_none, 0, NOTE, 0) } },
    [UK_P_M_JS8] = { "JS8", UK_BAND, UK_ROWS(1) { OPT("Settings", o_none, 0, NOTE, 0) } },
    [UK_P_M_WSPR] = { "WSPR", UK_BAND, UK_ROWS(1) { OPT("Settings", o_none, 0, NOTE, 0) } },
    [UK_P_M_DIGI] = { "DIGI", UK_BAND, UK_ROWS(2) {   /* UHSDR's DIGI with no decoder: its sideband (ts.digi_lsb, USB first) and AGC */
        OPT("Sideband", o_side, 0, MENU, UK_MENU_DIGI_SB), OPT("AGC", o_agc, 2, RX, RXP_AGC) } },
};

/* the waterfall's speed: UHSDR draws a line every speed x 10 ticks (150 / speed lines a second) */
static const uint8_t wf_speed[3] = { 20, 10, 5 };   /* slow, medium (UHSDR's default), fast */

int32_t uk_spec_to_uhsdr(unsigned ctl, int32_t v)
{
    switch (ctl) {
    case UK_SPEC_SPAN:    return v < 0 ? 0 : v > 5 ? 5 : v;
    case UK_SPEC_RANGE:   return (v < 0 ? 0 : v > 7 ? 7 : v) + 1;
    case UK_SPEC_WFSPEED: return wf_speed[v < 0 ? 0 : v > 2 ? 2 : v];
    default:              return 0;
    }
}

int32_t uk_spec_from_uhsdr(unsigned ctl, int32_t u)
{
    switch (ctl) {
    case UK_SPEC_SPAN:    return u < 0 ? 0 : u > 5 ? 5 : u;
    case UK_SPEC_RANGE:   return u < 1 ? 4 : u > 8 ? 7 : u - 1;   /* out of range: the PMR-171 default, 20 dB (drawSpec's 80 dB in 60 rows) */
    case UK_SPEC_WFSPEED: return u <= 0 || u > 14 ? 0 : u > 7 ? 1 : 2;   /* 0 (off) shows as slow */
    default:              return 0;
    }
}

unsigned uk_set_key(unsigned ctl)
{
    static const uint16_t key[UK_SETS] = { 372, 303, 508, 436, 79, 673, 490, 313, 426, 437, 878, 637, 566, 567, 568 };   /* Line out level, FM tone burst and its length, USB to the PC, Line in gain;
                                                                    * keys-ind: Watt protection (watt-protect), TX range, Tune power;
                                                                    * menus-fix: SWR trip, TX timer, PA temp limit, PA throttle from (full-power), Antenna tuner, Auto tune at SWR, Tuner accepts SWR */
    return ctl < UK_SETS ? key[ctl] : 0u;
}

unsigned uk_rx_next(uk_rx_t *r)
{
    r->sel = (uint8_t)(r->sel >= UK_RX_XIT ? UK_RX_OFF : r->sel + 1u);
    return r->sel;
}

int16_t uk_rx_hz(int32_t hz)
{
    if (hz > UK_RX_MAX_HZ) hz = UK_RX_MAX_HZ;
    if (hz < -UK_RX_MAX_HZ) hz = -UK_RX_MAX_HZ;
    const int32_t h = UK_RX_STEP_HZ / 2;
    return (int16_t)((hz >= 0 ? (hz + h) / UK_RX_STEP_HZ : -((-hz + h) / UK_RX_STEP_HZ)) * UK_RX_STEP_HZ);
}

int16_t uk_rx_rit_steps(const uk_rx_t *r)
{
    return r->sel == UK_RX_RIT ? (int16_t)(uk_rx_hz(r->rit) / UK_RX_STEP_HZ) : 0;
}

int32_t uk_rx_xit_hz(const uk_rx_t *r)
{
    return r->sel == UK_RX_XIT ? uk_rx_hz(r->xit) : 0;
}

void uk_rx_text(const uk_rx_t *r, char *buf, size_t n)
{
    if (n == 0) return;
    if (r->sel == UK_RX_RIT || r->sel == UK_RX_XIT)
        snprintf(buf, n, "%s %+d", r->sel == UK_RX_RIT ? "RIT" : "XIT", r->sel == UK_RX_RIT ? uk_rx_hz(r->rit) : uk_rx_hz(r->xit));
    else
        buf[0] = 0;
}

const uk_panel_t *uk_panel(unsigned panel)
{
    return panel < UK_PANELS && panels[panel].nrows ? &panels[panel] : NULL;
}

void uk_row_text(const uk_row_t *r, int32_t v, char *buf, size_t n)
{
    if (r->opt) snprintf(buf, n, "%s", v >= r->lo && v <= r->hi ? r->opt[v] : "?");
    else snprintf(buf, n, "%ld%s", (long)(v + r->add), r->unit);
}

/* Channel mode: its codes go to the channel code (uk_chan_codes); MODE and BW keep the jobs
 * UHSDR's old buttons gave them there. */
static const uk_entry_t map_chan[UK_KEYS] = {
    [UK_MODE]  = E(NEXT_MODE,   NONE,  SIDEBAND,    NONE,  0, 0),
    [UK_BW]    = E(NEXT_FILTER, NONE,  TONE_BURST,  NONE,  0, 0),
    [UK_PWR]   = E(METER,       NONE,  NONE,        NONE,  0, 0),   /* fix-359-2: held, the power glue's */
};

static const uk_entry_t *const maps[UK_SCREENS] = { [UK_SCR_MAIN] = map_main, [UK_SCR_CHAN] = map_chan };

const uk_entry_t *uk_map(unsigned screen, unsigned key)
{
    if (screen >= UK_SCREENS || key >= UK_KEYS || maps[screen] == NULL)
        return NULL;
    return &maps[screen][key];
}

unsigned uk_key_of_code(uint8_t code, int *arg)
{
    int a = 0;
    unsigned k = UK_KEYS;
    switch (code) {
    case KEY_RF:    k = UK_RF; break;
    case KEY_PA:    k = UK_PA; break;
    case KEY_BAND:  k = UK_BAND; break;
    case KEY_BW:    k = UK_BW; break;
    case KEY_RIGHT: k = UK_LR; a = 1; break;
    case KEY_LEFT:  k = UK_LR; a = -1; break;
    case KEY_AF:    k = UK_AF; break;
    case KEY_MENU:  k = UK_MENU; break;
    case KEY_KNOB:  k = UK_ENC; break;
    case 11:        k = UK_NR; break;     /* the mic's # (keys_map.c, likely) */
    case 14:        k = UK_TUNE; break;   /* the mic's * (likely) */
    case KEY_MODE:  k = UK_MODE; break;
    case KEY_UP:    k = UK_UD; a = 1; break;
    case KEY_DOWN:  k = UK_UD; a = -1; break;
    case 2:         k = UK_DSP; break;    /* the panel keys the owner tapped (keys_map.c, likely) */
    case 5:         k = UK_RX; break;
    case 9:         k = UK_SPLIT; break;
    case 12:        k = UK_AB; break;
    case 29:        k = UK_DOT; break;
    case 16:        k = UK_PWR; break;    /* the power key, PC8 (hold-trace.md); short: meter, never off */
    default:
        if (code >= KEY_DIGIT0 && code < KEY_DIGIT0 + 10) { k = UK_NUM; a = code - KEY_DIGIT0; }
        break;
    }
    if (arg)
        *arg = a;
    return k;
}

/* The mockup's BANDS, then 2 m and 70 cm, which the radio covers; each kept only when
 * the model's tuning limits hold it. */
const uk_band_t uk_bands[] = {
    {"160m",   1840000,   1800000,   2000000}, {"80m",    3573000,   3500000,   4000000},
    {"60m",    5357000,   5330000,   5410000}, {"40m",    7074000,   7000000,   7300000},
    {"30m",   10136000,  10100000,  10150000}, {"20m",   14074000,  14000000,  14350000},
    {"17m",   18100000,  18068000,  18168000}, {"15m",   21074000,  21000000,  21450000},
    {"12m",   24915000,  24890000,  24990000}, {"10m",   28074000,  28000000,  29700000},
    {"6m",    50313000,  50000000,  54000000}, {"4m",    70154000,  70000000,  70500000},
    {"2m",   145000000, 144000000, 148000000},
    {"70cm", 433000000, 420000000, 450000000},
};
const unsigned uk_band_count = sizeof uk_bands / sizeof uk_bands[0];
/* WSJT-X's WSPR dials; 60 m's 5287.2 kHz is outside the list's 60 m, so none there */
const uint32_t uk_wspr_dial_hz[] = {
    1836600, 3568600, 0, 7038600, 10138700, 14095600, 18104600, 21094600, 24924600, 28124600,
    50293000, 70091000, 144489000, 0,
};
_Static_assert(sizeof uk_wspr_dial_hz / sizeof uk_wspr_dial_hz[0] == sizeof uk_bands / sizeof uk_bands[0], "a WSPR dial per band");
const uint32_t uk_ft8_dial_hz[] = {
    1840000, 3573000, 5357000, 7074000, 10136000, 14074000, 18100000, 21074000, 24915000, 28074000,
    50313000, 70154000, 144174000, 0,
};
_Static_assert(sizeof uk_ft8_dial_hz / sizeof uk_ft8_dial_hz[0] == sizeof uk_bands / sizeof uk_bands[0], "an FT8 dial per band");
uint32_t uk_ft8_dial(uint32_t hz)
{
    for (unsigned i = 0; i < uk_band_count; i++)
        if (hz >= uk_bands[i].lo && hz <= uk_bands[i].hi) return uk_ft8_dial_hz[i];
    return 0;
}
uint32_t uk_band_hz(unsigned band, unsigned mode)
{
    if (band >= uk_band_count) return 0;
    return mode == UK_MD_FT8 && uk_ft8_dial_hz[band] ? uk_ft8_dial_hz[band] : uk_bands[band].hz;
}
uint32_t uk_wspr_dial(uint32_t hz)
{
    for (unsigned i = 0; i < uk_band_count; i++)
        if (hz >= uk_bands[i].lo && hz <= uk_bands[i].hi) return uk_wspr_dial_hz[i];
    return 0;
}

unsigned uk_band_list(uint32_t lo, uint32_t hi, uint8_t *idx, unsigned max)
{
    unsigned n = 0;
    for (unsigned i = 0; i < uk_band_count && n < max; i++)
        if (uk_bands[i].lo >= lo && uk_bands[i].hi <= hi)
            idx[n++] = (uint8_t)i;
    return n;
}

int uk_band_file(const uk_edge_t *b, unsigned n, uint32_t hz)
{
    int best = -1;
    uint32_t bd = 0;
    for (unsigned i = 0; i < n; i++)
    {
        const uint32_t d = hz < b[i].lo ? b[i].lo - hz : hz > b[i].hi ? hz - b[i].hi : 0;
        if (best < 0 || d < bd) { best = (int)i; bd = d; }
    }
    return best;
}

uint32_t uk_band_pick(const uk_edge_t *b, unsigned n, unsigned want, uint32_t mem_hz, uint32_t list_hz,
                      uint32_t lo, uint32_t hi)
{
    if (mem_hz == 0 || mem_hz < lo || mem_hz > hi)
        return list_hz;
    if (uk_band_file(b, n, mem_hz) == (int)want)
        return mem_hz;
    return list_hz;
}

uk_modes_t uk_move_modes(int jump, uk_modes_t now, uk_modes_t band)
{
    if (jump)
        return now;
    return band;
}

const uk_bmode_row_t uk_bmode_rows[] = {
    /* the PMR-171's; every model and variant until the others are traced */
    { UK_BM_ANY, UK_BM_ANY, 144000000u, 148000000u, UK_BM_FM },
    { UK_BM_ANY, UK_BM_ANY, 420000000u, 450000000u, UK_BM_FM },
    /* vhf-ui: the rest of VHF and UHF FM, for any band memory there: 1.25 m, the VHF services
     * (MURS, marine, weather radio) and the UHF ones (FRS/GMRS) */
    { UK_BM_ANY, UK_BM_ANY, 148000001u, 174000000u, UK_BM_FM },
    { UK_BM_ANY, UK_BM_ANY, 219000000u, 225000000u, UK_BM_FM },
    { UK_BM_ANY, UK_BM_ANY, 450000001u, 470000000u, UK_BM_FM },
    { UK_BM_ANY, UK_BM_ANY, 118000000u, 137000000u, UK_BM_AM },   /* the air band */
};
const unsigned uk_bmode_row_count = sizeof uk_bmode_rows / sizeof uk_bmode_rows[0];

uint8_t uk_band_mode(uint8_t model, uint8_t a, uint32_t hz)
{
    int best = 0;
    uint8_t mode = uk_sb_rec(UK_MD_USB, hz) == 1 ? UK_BM_LSB : UK_BM_USB;   /* sideband-auto: SSB's side, uk_sb_rows */
    for (unsigned i = 0; i < uk_bmode_row_count; i++) {
        const uk_bmode_row_t *r = &uk_bmode_rows[i];
        if (hz < r->lo || hz > r->hi) continue;
        int rank = r->model == UK_BM_ANY ? 1 : r->model != model ? 0 : r->a == a ? 3 : r->a == UK_BM_ANY ? 2 : 0;
        if (rank > best) { best = rank; mode = r->mode; }
    }
    return mode;
}

const uint32_t uk_steps[UK_STEPS] = {1, 10, 50, 100, 1000, 10000, 100000, 1000000};   /* enc-step: 50 Hz (the owner) */

int uk_step_index(uint32_t hz)
{
    for (unsigned i = 0; i < UK_STEPS; i++)
        if (uk_steps[i] == hz)
            return (int)i;
    return -1;
}

uint32_t uk_step_kept(uint32_t hz)
{
    return uk_step_index(hz) >= 0 ? hz : uk_steps[UK_STEP_DEF];
}

void uk_init(uk_state_t *s, uint32_t lo, uint32_t hi)
{
    *s = (uk_state_t){0};
    s->modes = UK_MODE_KEYS_DEF;
    s->step = UK_STEP_DEF;   /* enc-step: 100 Hz */
    s->lo = lo;
    s->hi = hi;
    s->bar_ms = UK_BAR_MS;
    for (unsigned p = 0; p < UK_PANELS; p++)
        for (unsigned i = 0; i < panels[p].nrows; i++)
            s->val[p][i] = panels[p].row[i].def;
}

uint32_t uk_entry_hz(const char *e)
{
    uint64_t khz = 0, frac = 0;
    unsigned nf = 0, digits = 0;
    int point = 0;
    for (; *e; e++) {
        if (*e == '.') { if (point) return 0; point = 1; continue; }
        if (*e < '0' || *e > '9') return 0;
        digits++;
        if (!point) khz = khz * 10 + (uint64_t)(*e - '0');
        else if (nf < 3) { frac = frac * 10 + (uint64_t)(*e - '0'); nf++; }
    }
    if (digits == 0) return 0;
    while (nf < 3) { frac *= 10; nf++; }
    uint64_t hz = khz * 1000u + frac;
    return hz > 0xffffffffu ? 0 : (uint32_t)hz;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

const char *const uk_mode_name[UK_MODES] = { "LSB", "USB", "CW", "AM", "FM", "RTTY", "PSK31", "FT8", "JS8", "-" /* was FreeDV */, "WSPR", "DIGI",
    "FT4", "Olivia", "NavTex", "DSC", "Feld Hell", "APRS", "SSTV", "WeFax" };
const uint8_t uk_mode_list[UK_MODE_ROWS] = {
    UK_MD_LSB, UK_MD_USB, UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_DIGI, UK_MD_RTTY, UK_MD_PSK, UK_MD_FT8, UK_MD_WSPR, UK_MD_JS8,
    UK_MD_FT4, UK_MD_OLIVIA, UK_MD_NAVTEX, UK_MD_DSC, UK_MD_HELL, UK_MD_APRS, UK_MD_SSTV, UK_MD_WEFAX };

unsigned uk_mode_row(unsigned m)
{
    for (unsigned r = 0; r < UK_MODE_ROWS; r++)
        if (uk_mode_list[r] == m) return r;
    return 0;
}
uint8_t uk_mode_523(unsigned mode, uint8_t last_ft, uint8_t last_js)
{
    (void)last_ft;   /* decoders-mode: FT4 is a mode of its own */
    if (mode == UK_MD_FT8) return 1u;
    if (mode == UK_MD_FT4) return 2u;
    if (mode == UK_MD_OLIVIA) return 8u;
    if (mode == UK_MD_JS8) return last_js >= 3u && last_js <= 6u ? last_js : 3u;
    if (mode == UK_MD_WSPR) return 7u;
    return 0;
}

unsigned uk_mode_of(unsigned base, uint8_t v523)
{
    const int sb = base == UK_MD_USB || base == UK_MD_LSB;   /* sideband-free: either sideband keeps the mode */
    if (sb && v523 == 1u) return UK_MD_FT8;
    if (sb && v523 == 2u) return UK_MD_FT4;
    if (sb && v523 == 8u) return UK_MD_OLIVIA;
    if (sb && v523 >= 3u && v523 <= 6u) return UK_MD_JS8;
    if (sb && v523 == 7u) return UK_MD_WSPR;
    switch (base) {
    case UK_MD_LSB: case UK_MD_USB: case UK_MD_CW: case UK_MD_AM: case UK_MD_FM: case UK_MD_FDV:
    case UK_MD_RTTY: case UK_MD_PSK: case UK_MD_DIGI: return base;
    default: return UK_MODES;
    }
}

int uk_sb_kind(unsigned m)
{
    switch (m) {
    case UK_MD_FT8: case UK_MD_FT4: case UK_MD_JS8: case UK_MD_WSPR: case UK_MD_OLIVIA:
    case UK_MD_NAVTEX: case UK_MD_DSC: case UK_MD_HELL: case UK_MD_SSTV: case UK_MD_WEFAX: return UK_SB_DMOD;
    case UK_MD_RTTY: case UK_MD_PSK: case UK_MD_DIGI: case UK_MD_FDV: return UK_SB_DIGI;   /* sb-digi: plain DIGI; FreeDV's old pick is read once, at the start (fdv_gone) */
    default: return UK_SB_NONE;
    }
}

int uk_sb_mode(unsigned m) { return uk_sb_kind(m) != UK_SB_NONE; }

int uk_sb_pick(const uint8_t *mem, unsigned m) { return m < UK_MODES && mem[m] == 2u; }

void uk_sb_note(uint8_t *mem, unsigned m, int lsb)
{
    if (uk_sb_mode(m)) mem[m] = lsb ? 2u : 1u;
}

_Static_assert(UK_SB_KEEP_IDS * 8u >= UK_MODES, "the kept sidebands' ids");

void uk_sb_keep(uint16_t *keep, const uint8_t *mem)
{
    for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) keep[i] = 0;
    for (unsigned m = 0; m < UK_MODES; m++)
        if (uk_sb_mode(m) && (mem[m] == 1u || mem[m] == 2u))
            keep[m / 8u] |= (uint16_t)((unsigned)mem[m] << (2u * (m % 8u)));
}

void uk_sb_restore(uint8_t *mem, const uint16_t *keep)
{
    for (unsigned m = 0; m < UK_MODES; m++)
    {
        const unsigned v = ((unsigned)keep[m / 8u] >> (2u * (m % 8u))) & 3u;
        mem[m] = uk_sb_mode(m) && (v == 1u || v == 2u) ? (uint8_t)v : 0u;
    }
}

int uk_sb_flip(unsigned was, int lsb_now, unsigned m)
{
    if (!uk_sb_mode(was) || (m != UK_MD_LSB && m != UK_MD_USB)) return -1;
    const int lsb = m == UK_MD_LSB;
    return lsb == !!lsb_now ? -1 : lsb;
}

#define SBM(m) (1ul << UK_MD_##m)
_Static_assert(UK_MODES <= 32u, "a bit per mode in uk_sb_rows");
/* sideband-auto: SSB voice and SSTV (sent in the voice segments) follow the IARU Region 1 HF band plan's
 * "Sideband usage"; the data modes are USB on every band (WSJT-X's guide, PSK31's practice) */
const uk_sb_row_t uk_sb_rows[] = {
    { SBM(LSB) | SBM(USB) | SBM(SSTV),   5250000u,    5450000u, 0 },   /* 60 m: USB, the plan's exception */
    { SBM(LSB) | SBM(USB) | SBM(SSTV),         0u,    9999999u, 1 },   /* below 10 MHz: LSB */
    { SBM(LSB) | SBM(USB) | SBM(SSTV),  10000000u, 0xFFFFFFFFu, 0 },   /* 10 MHz and up: USB */
    { SBM(RTTY),                         1800000u,   29999999u, 1 },   /* sb-rtty (the owner, 22 Dec 2026, Q100): LSB on 160 m to 10 m */
    { SBM(RTTY),                               0u, 0xFFFFFFFFu, 0 },   /* and USB from 6 m up */
    { SBM(FT8) | SBM(FT4) | SBM(JS8) | SBM(WSPR) | SBM(OLIVIA) | SBM(PSK) | SBM(DIGI) | SBM(FDV)
      | SBM(NAVTEX) | SBM(DSC) | SBM(HELL) | SBM(WEFAX),     0u, 0xFFFFFFFFu, 0 },   /* data: USB */
};
const unsigned uk_sb_row_count = sizeof uk_sb_rows / sizeof uk_sb_rows[0];

int uk_sb_rec(unsigned m, uint32_t hz)
{
    if (m >= UK_MODES) return -1;
    for (unsigned i = 0; i < uk_sb_row_count; i++) {
        const uk_sb_row_t *r = &uk_sb_rows[i];
        if ((r->modes >> m & 1u) && hz >= r->lo && hz <= r->hi) return r->lsb;
    }
    return -1;
}

int uk_sb_side(const uint8_t *mem, unsigned m, uint32_t hz)
{
    if (m < UK_MODES && (mem[m] == 1u || mem[m] == 2u)) return mem[m] == 2u;
    return uk_sb_rec(m, hz) == 1;
}

int uk_sb_hand(uint8_t *mem, unsigned m, int lsb, uint32_t hz)
{
    if (!uk_sb_mode(m)) return 0;
    if (uk_sb_rec(m, hz) == !!lsb) { mem[m] = 0; return 0; }
    uk_sb_note(mem, m, lsb);
    return 1;
}

static const uint8_t sb_marked[] = { UK_MD_SSTV, UK_MD_RTTY };   /* bits 0 and 1 of LSB's pair */
_Static_assert(UK_MD_LSB == 0 && sizeof sb_marked <= 2u, "LSB's pair: the first id's low two bits");

uint32_t uk_sb_old(const uint8_t *mem, const uint16_t *keep)
{
    uint32_t old = 0;
    for (unsigned m = 0; m < UK_MODES; m++)
        if (mem[m]) old |= 1ul << m;
    for (unsigned i = 0; i < sizeof sb_marked; i++)
        if (keep[0] >> i & 1u) old &= ~(1ul << sb_marked[i]);
    return old;
}

void uk_sb_mark(uint16_t *keep, const uint8_t *mem, uint32_t old)
{
    for (unsigned i = 0; i < sizeof sb_marked; i++)
        if (mem[sb_marked[i]] && !(old >> sb_marked[i] & 1u)) keep[0] |= (uint16_t)(1u << i);
}

uint8_t uk_mode_dec(unsigned mode, uint32_t hz)
{
    switch (mode) {
    case UK_MD_NAVTEX: return 1u;
    case UK_MD_DSC:    return hz >= 30000000u ? 3u : 2u;
    case UK_MD_HELL:   return 4u;
    case UK_MD_APRS:   return 5u;
    case UK_MD_SSTV:   return 6u;
    case UK_MD_WEFAX:  return 7u;
    default:           return 0u;
    }
}

unsigned uk_mode_heard(unsigned base, uint8_t v523, uint8_t vdec)
{
    static const uint8_t of_dec[8] = { UK_MODES, UK_MD_NAVTEX, UK_MD_DSC, UK_MD_DSC, UK_MD_HELL, UK_MD_APRS, UK_MD_SSTV, UK_MD_WEFAX };
    if (vdec >= 1u && vdec <= 7u) return of_dec[vdec];
    return uk_mode_of(base, v523);
}

int uk_entry_back(uk_state_t *s)
{
    const size_t n = s->entry_on ? strlen(s->entry) : 0u;
    if (n > 0)
        s->entry[n - 1] = 0;
    if (n <= 1)
        s->entry_on = 0;
    return s->entry_on;
}

int uk_covered(const uk_state_t *s) { return s->panel != UK_P_NONE || s->entry_on; }

int uk_turn_taken(const uk_state_t *s, int apps_up, int linked, int modes)
{
    return s->bw_open || s->panel != UK_P_NONE || (apps_up && !linked) || modes;
}

uint32_t uk_mode_hidden(int cw_on, int digi_on)
{
    uint32_t h = 0;   /* am-fm-always (the owner, 22 Dec 2026): AM and FM never hidden */
    if (!cw_on) h |= 1u << UK_MD_CW;
    if (!digi_on) h |= 1u << UK_MD_DIGI | 1u << UK_MD_RTTY | 1u << UK_MD_PSK;   /* UHSDR's DIGI */
    return h;
}

void uk_modes_open(uk_state_t *s)
{
    s->panel = UK_P_MODES;
    s->nm = 0;
    s->row = 0;
    for (unsigned r = 0; r < UK_MODE_ROWS; r++) {   /* mode-list-hide: the hidden left out, but never the mode heard */
        const unsigned m = uk_mode_list[r];
        if (m != s->mode_now && ((s->mode_hide >> m) & 1u))
            continue;
        if (m == s->mode_now)
            s->row = s->nm;
        s->md[s->nm++] = (uint8_t)m;
    }
    s->bar_ms = UK_BAR_MS;
}

static const uint8_t mode_panel[UK_MODES] = {
    UK_P_M_SSB, UK_P_M_SSB, UK_P_CW, UK_P_M_AM, UK_P_M_FM, UK_P_M_RTTY, UK_P_M_PSK, UK_P_M_FT8, UK_P_M_JS8, UK_P_NONE, UK_P_M_WSPR, UK_P_M_DIGI,
    UK_P_M_FT8, UK_P_M_SSB, UK_P_M_SSB, UK_P_M_SSB, UK_P_M_SSB, UK_P_M_FM, UK_P_M_SSB, UK_P_M_SSB };   /* decoders-mode: the sideband's page; APRS FM's */

unsigned uk_mode_panel(unsigned m) { return m < UK_MODES ? mode_panel[m] : UK_P_NONE; }

void uk_panel_open(uk_state_t *s, unsigned panel)
{
    if (uk_panel(panel) == NULL)
        return;
    s->panel = (uint8_t)panel;
    s->row = 0;
    s->edit = 0;
    s->back = UK_P_NONE;
    s->bar_ms = UK_BAR_MS;
}

/* The press list view's keys: 1 when the key was the view's. */
static int modes_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    const int n = s->nm ? s->nm : 1;   /* the rows shown (uk_modes_open) */
    const unsigned md = s->nm ? s->md[s->row < s->nm ? s->row : 0] : uk_mode_list[0];   /* the row's mode */
    const unsigned mp = uk_mode_panel(md);
    if (k == UK_LR && a > 0 && uk_panel(mp) != NULL) {   /* right on a mode: its own settings, as on CW (the owner, 2 Dec 2026) */
        const uint8_t row = s->row;
        uk_panel_open(s, mp);
        s->back = UK_P_MODES;   /* menus-fix: its hold goes back to this row of the Modes list */
        s->back_row = row;
        o->act = UK_A_PANEL;
        o->panel = (uint8_t)mp;
        o->closed = 1;
        return 1;
    }
    if (k == UK_TURN || k == UK_LR || k == UK_UD) {
        s->row = (uint8_t)clampi((int)s->row + (k == UK_UD ? -a : a), 0, n - 1);
        o->act = UK_A_LIST_ROW;
        o->arg = s->row;
        return 1;
    }
    if ((k == UK_MENU || k == UK_ENC) && !is_long) {   /* the pick: set up as a MODE press's */
        s->panel = UK_P_NONE;
        o->act = UK_A_SET_MODE;
        o->arg = (int32_t)md;
        o->closed = 1;
        return 1;
    }
    if (k == UK_MENU || k == UK_ENC || k == UK_MODE) {
        s->panel = UK_P_NONE;
        o->act = UK_A_CLOSE;
        o->closed = 1;
        return 1;
    }
    s->panel = UK_P_NONE;
    return 0;
}

static void open_list(uk_state_t *s, uk_out_t *o)
{
    s->nb = (uint8_t)uk_band_list(s->lo, s->hi, s->band, UK_LIST_MAX);
    if (!s->band_4m) {   /* band-4m: listed only where the region's plan has it */
        unsigned n = 0;
        for (unsigned i = 0; i < s->nb; i++)
            if (uk_bands[s->band[i]].lo != UK_4M_LO_HZ) s->band[n++] = s->band[i];
        s->nb = (uint8_t)n;
    }
    if (s->nb == 0) { o->act = UK_A_NONE; s->msg = UK_MSG_NONE; return; }
    s->row = 0;
    for (unsigned i = 0; i < s->nb; i++)
        if (s->hz_now >= uk_bands[s->band[i]].lo && s->hz_now <= uk_bands[s->band[i]].hi)
            s->row = (uint8_t)i;
    s->panel = UK_P_BAND;
    s->band_tip = s->band_tip ? 2 : 1;
}

/* The mockup's popKey for the list: 1 when the key was the list's. */
static int list_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    const int n = s->nb;
    if (k == UK_TURN || k == UK_LR || k == UK_UD) {
        s->row = (uint8_t)clampi((int)s->row + (k == UK_UD ? -a : a), 0, n - 1);
        o->act = UK_A_LIST_ROW;
        o->arg = s->band[s->row];
        return 1;
    }
    if (k == UK_MENU || k == UK_ENC || (k == UK_BAND && !is_long)) {
        s->panel = UK_P_NONE;
        if (k != UK_BAND && !is_long) {
            o->act = UK_A_SET_BAND;
            o->arg = s->band[s->row];
            o->hz = uk_band_hz(s->band[s->row], s->mode_now);   /* in FT8 the band's FT8 dial */
        } else {
            o->act = UK_A_CLOSE;
        }
        o->closed = 1;
        return 1;
    }
    s->panel = UK_P_NONE;
    return 0;
}

__attribute__((weak)) uint8_t uk_step_top(void) { return 0; }
__attribute__((weak)) int uk_pwr_watts(void) { return 0; }
__attribute__((weak)) int32_t uk_pwr_next(int dir) { (void)dir; return 0; }

int32_t uk_row_step(const uk_state_t *s, unsigned panel, unsigned row, int32_t v, int dir)
{
    (void)s;   /* pa-panel: no row's range hangs on another row's value now (was the PA range) */
    const uk_panel_t *p = uk_panel(panel);
    if (p == NULL || row >= p->nrows) return v;
    const uk_row_t *r = &p->row[row];
    int32_t lo = r->lo, hi = r->hi;
    /* steps-30-fix-4 (#214 review point 6): the step row and Tune power stop at the board's top step for its
     * variant and mode (uk_step_top); Tune power's level is 30 - step, its 30 "as TX power" */
    const int32_t top = uk_step_top();
    const int step_row = r->src == UK_SRC_PWR && r->ctl == UK_PWR_STEP;
    const int tune_row = r->src == UK_SRC_SET && r->ctl == UK_SET_TUNE_PWR;
    if (step_row && uk_pwr_watts()) return dir != 0 ? uk_pwr_next(dir) : v;
    if (top > 0 && ((step_row && top < hi) || (tune_row && hi - top > lo))) {
        if (step_row) hi = top; else lo = hi - top;
        v = v < lo ? lo : v > hi ? hi : v;
    }
    const int32_t n = hi - lo + 1;
    if (r->opt) return lo + (((v - lo + dir) % n) + n) % n;
    int32_t w = v + (int32_t)dir * r->step;
    if (r->wrap && dir != 0) return w > hi ? lo : w < lo ? hi : w;
    return w > hi ? hi : w < lo ? lo : w;
}

/* The mockup's popKey for a panel: 1 when the key was the panel's. */
static int panel_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    const uk_panel_t *p = uk_panel(s->panel);
    o->panel = s->panel;
    /* menus-fix (the owner, 21 Dec 2026): turning moves between rows; a press enters the row and turning
     * then steps its value; another press leaves it; a hold goes back a page (the Modes list it came from,
     * else the main screen). ◀ ▶ still step the value and ▲ ▼ still move between rows. */
    if ((k == UK_ENC || k == UK_MENU) && !is_long) {
        s->edit = !s->edit;
        o->act = UK_A_PANEL_EDIT;
        o->arg = s->row;
        return 1;
    }
    if ((k == UK_ENC || k == UK_MENU) && is_long) {
        s->edit = 0;
        o->closed = 3;
        if (s->back == UK_P_MODES) {
            const uint8_t row = s->back_row;
            uk_modes_open(s);
            s->row = row < s->nm ? row : s->row;   /* the list may be shorter now (mode-list-hide) */
            o->act = UK_A_MODE_LIST;
            o->panel = UK_P_MODES;
            return 1;
        }
        s->panel = UK_P_NONE;
        o->act = UK_A_CLOSE;
        return 1;
    }
    if (k == UK_TURN && !s->edit) {
        s->row = (uint8_t)clampi((int)s->row + a, 0, p->nrows - 1);
        o->act = UK_A_PANEL_ROW;
        o->arg = s->row;
        return 1;
    }
    if (k == UK_TURN || k == UK_LR) {
        int16_t *v = &s->val[s->panel][s->row];
        *v = (int16_t)uk_row_step(s, s->panel, s->row, *v, a);
        if (p->row[s->row].src == UK_SRC_NONE) s->msg = UK_MSG_STORED;
        o->act = UK_A_PANEL_SET;
        o->arg = s->row;
        return 1;
    }
    if (k == UK_UD) {
        s->row = (uint8_t)clampi((int)s->row - a, 0, p->nrows - 1);
        s->edit = 0;
        o->act = UK_A_PANEL_ROW;
        o->arg = s->row;
        return 1;
    }
    s->panel = UK_P_NONE;
    s->edit = 0;
    if (k == p->key && !is_long) {
        o->act = UK_A_CLOSE;
        o->closed = 3;
        return 1;
    }
    return 0;
}

/* menus-fix: the key directory (MENU held): the knob and ▲ ▼ move, MENU or the knob closes it. */
static int keydir_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    (void)is_long;
    if (k == UK_TURN || k == UK_UD) {
        s->row = (uint8_t)clampi((int)s->row + (k == UK_UD ? -a : a), 0, (int)uk_keydir_count - 1);
        o->act = UK_A_LIST_ROW;
        o->arg = s->row;
        return 1;
    }
    s->panel = UK_P_NONE;
    if (k == UK_MENU || k == UK_ENC) {
        o->act = UK_A_CLOSE;
        o->closed = 1;
        return 1;
    }
    return 0;
}

/* The mockup's entryKey: 1 when the key was the entry's. */
static int entry_key(uk_state_t *s, unsigned k, int is_long, int a, uk_out_t *o)
{
    size_t len = 0, digits = 0;
    int point = 0;
    for (; s->entry[len]; len++) { if (s->entry[len] == '.') point = 1; else digits++; }
    if (k == UK_NUM && !is_long) {
        if (digits < UK_ENTRY_MAX) { s->entry[len] = (char)('0' + a); s->entry[len + 1] = 0; }
        o->act = UK_A_ENTRY_EDIT;
        return 1;
    }
    if (k == UK_DOT && !is_long) {
        if (!point) { s->entry[len] = '.'; s->entry[len + 1] = 0; }
        o->act = UK_A_ENTRY_EDIT;
        return 1;
    }
    s->entry_on = 0;
    if (k == UK_MENU || k == UK_ENC) {
        o->closed = 2;
        if (is_long) { o->act = UK_A_ENTRY_CANCEL; return 1; }
        uint32_t hz = uk_entry_hz(s->entry);
        if (hz == 0 || hz < s->lo || hz > s->hi) { o->act = UK_A_BAD_FREQ; s->msg = "Out of range for this radio"; return 1; }
        o->act = UK_A_SET_FREQ;
        o->hz = hz;
        return 1;
    }
    return 0;
}

uk_out_t uk_press(uk_state_t *s, unsigned key, int is_long, int arg)
{
    uk_out_t o = {0};
    s->bar_ms = UK_BAR_MS;
    s->msg = NULL;
    if (s->asleep) { s->asleep = 0; s->bw_open = 0; o.act = UK_A_WAKE; return o; }
    if (s->bw_open) {   /* bw-cycle part 2: the knob turns the width, BW closes it, any other key closes it and acts */
        if (key == UK_TURN && !is_long) { s->bw_ms = UK_BW_MS; o.act = UK_A_BW_STEP; o.arg = arg; return o; }
        s->bw_open = 0;
        o.closed = 4;
        if (key == UK_BW && !is_long) { o.act = UK_A_BW_CLOSE; return o; }
    }
    if (s->panel == UK_P_BAND) { if (list_key(s, key, is_long, arg, &o)) return o; o.closed = 1; }
    else if (s->panel == UK_P_MODES) { if (modes_key(s, key, is_long, arg, &o)) return o; o.closed = 1; }
    else if (s->panel == UK_P_KEYDIR) { if (keydir_key(s, key, is_long, arg, &o)) return o; o.closed = 1; }
    else if (s->panel != UK_P_NONE) { if (panel_key(s, key, is_long, arg, &o)) return o; o.closed = 3; o.panel = 0; }
    if (s->entry_on) { if (entry_key(s, key, is_long, arg, &o)) return o; o.closed = 2; }
    const uk_entry_t *e = uk_map(s->screen, key);
    if (e == NULL) { s->msg = UK_MSG_NONE; return o; }
    o.act = is_long ? e->l : e->s;
    o.panel = is_long ? e->lp : e->sp;
    o.arg = arg;
    o.tx = (uint8_t)(is_long && e->ltx);
    if (key == UK_NUM && is_long && (arg < 1 || arg > 4)) { o.act = e->l == UK_A_AUTOCALL && arg == 7 ? UK_A_SNAP : UK_A_NONE; o.tx = 0; }
#ifdef PMR171_RX_ONLY
    if (o.tx) { s->msg = UK_MSG_TX; return o; }   /* the receive-only image: nothing sends */
#endif
    /* the TX image: a hold that sends goes out as its act; the glue sends it through the
     * same TX request as PTT, so the TX policy, TX lock and every protection apply */
    switch (o.act) {
    case UK_A_NONE: s->msg = UK_MSG_NONE; break;
    case UK_A_BW_OPEN: s->bw_open = 1; s->bw_ms = UK_BW_MS; break;   /* part 2: opens the width */
    case UK_A_NEXT_STEP: s->step = (uint8_t)((s->step + 1) % UK_STEPS); o.arg = s->step; break;
    case UK_A_MODE_LIST: uk_modes_open(s); o.panel = UK_P_MODES; break;
    case UK_A_MODE_PAGE: {   /* the page right opens from the mode's row */
        const unsigned mp = uk_mode_panel(s->mode_now);
        if (uk_panel(mp) != NULL) { uk_panel_open(s, mp); o.act = UK_A_PANEL; o.panel = (uint8_t)mp; }
        else { o.act = UK_A_NONE; s->msg = UK_MSG_NONE; }
        break;
    }
    case UK_A_MUTE: s->muted = !s->muted; o.arg = s->muted; break;
    case UK_A_TX_LOCK: o.arg = !s->tx_off; break;   /* keys-ind: the glue sets the TX lock row, then reads it into tx_off */
    case UK_A_RIT: o.arg = (int32_t)uk_rx_next(&s->rx); break;   /* R/X: off, RIT, XIT (dead-keys) */
    case UK_A_ENTRY: s->entry_on = 1; s->entry[0] = (char)('0' + arg); s->entry[1] = 0; break;
    case UK_A_PANEL:
        if (o.panel == UK_P_BAND) open_list(s, &o);
        else if (o.panel == UK_P_KEYDIR) { s->panel = UK_P_KEYDIR; s->row = 0; }
        else if (uk_panel(o.panel)) { s->panel = o.panel; s->row = 0; s->edit = 0; s->back = UK_P_NONE; }
        break;
    default: break;
    }
    return o;
}

uint32_t uk_double_codes(const uk_state_t *s)
{
    if (s->panel != UK_P_NONE || s->entry_on || s->asleep)
        return 0;
    uint32_t codes = 0;
    for (uint8_t c = 0; c < 32u; c++) {
        int a = 0;
        const uk_entry_t *e = uk_map(s->screen, uk_key_of_code(c, &a));
        if (e != NULL && e->d != UK_A_NONE)
            codes |= 1ul << c;
    }
    return codes;
}

uk_out_t uk_double(uk_state_t *s, unsigned key, int arg)
{
    const uk_entry_t *e = uk_map(s->screen, key);
    if (s->panel != UK_P_NONE || s->entry_on || s->asleep || e == NULL || e->d == UK_A_NONE)
        return uk_press(s, key, 0, arg);   /* the view changed under the press: one short */
    uk_out_t o = {0};
    s->bar_ms = UK_BAR_MS;
    s->msg = NULL;
    o.act = e->d;
    if (o.act == UK_A_MODE_LIST) {
        uk_modes_open(s);
        o.panel = UK_P_MODES;
    }
    return o;
}

static const uk_pair_t bar_main[] = {{"MENU", "hold: keys"}, {"knob", "tune"}, {"press", "step"}, {"BAND", "bands"}};
static const uk_pair_t bar_bw[] = {{"knob", "width"}, {"BW", "close"}};
static const uk_pair_t bar_list[] = {{"knob", "row"}, {"press", "edit"}, {"hold", "back"}};   /* menus-fix */
static const uk_pair_t bar_band[] = {{"knob", "row"}, {"press", "go"}, {"hold", "back"}};   /* fix-359-2: a press goes to the band */
static const uk_pair_t bar_band_tip[] = {{"press", "go"}, {"hold", "back"}, {"hold BAND", "channels"}};   /* fix-359: the first Band list; 32 bytes fit */
static const uk_pair_t bar_edit[] = {{"knob", "value"}, {"press", "done"}, {"hold", "back"}};
static const uk_pair_t bar_keydir[] = {{"knob", "move"}, {"MENU", "close"}};
/* menus-fix: MENU held, a row per key, short ; held (docs/manual/03-keys-and-screens.md) */
const uk_pair_t uk_keydir[] = {
    {"Knob", "step; hold: Apps"}, {"MENU", "Apps; hold: this list"}, {"Up Down", "tune; hold: x10"},
    {"Left Right", "1 step; hold: scan"}, {"0-9", "freq; hold 1-4: TX A-CALL"}, {"7", "hold: onto a carrier"}, {"MODE", "Modes; hold: its page"},
    {"BAND", "bands; hold: channels"}, {"BW", "width; hold: Spectrum"}, {"A/B", "swap; hold: A to B"},
    {"SPLIT", "split; hold: CTCSS"}, {"AF", "Audio; hold: mute"}, {"RF", "RF, IF; hold: USB audio"},
    {"R/X", "RIT, XIT; hold: offsets"}, {"NR", "NR; hold: display"}, {"DSP", "DSP; hold: DSP off, on"},
    {"PA", "Power; hold: TX lock"}, {"PTT", "TX while held"}, {"TUNE", "tuner; hold: TX to tune"}, {".", "DMR; hold: nothing"},
    {"Power", "meter; hold: off"}, {"Channels", "A/B: back to the VFO"}, {"Menus", "turn row, press edit"}, {"", "hold: back a page"} };
const unsigned uk_keydir_count = sizeof uk_keydir / sizeof uk_keydir[0];
static const uk_pair_t bar_modes[] = {{"▶", "settings"}, {"MENU", "pick"}, {"hold", "back"}};   /* fix-359-2: the way out */
static const uk_pair_t bar_entry[] = {{"0-9", "digits"}, {".", "point"}, {"MENU", "go"}, {"MENU", "hold: cancel"}};

/* menus: over a mode's own screen (FT8, JS8, WSPR, text) MENU held stays the Apps grid, as its key line
 * says and as the knob held: there a short MENU is the screen's own key, so the hold is its way to the grid. */
unsigned uk_over_mode(unsigned key, int is_long) { return key == UK_MENU && is_long ? (unsigned)UK_ENC : key; }

size_t uk_bar(const uk_state_t *s, const uk_pair_t **out)
{
    if (s->bw_open) { *out = bar_bw; return sizeof bar_bw / sizeof bar_bw[0]; }
    if (s->panel == UK_P_MODES) { *out = bar_modes; return sizeof bar_modes / sizeof bar_modes[0]; }
    if (s->panel == UK_P_KEYDIR) { *out = bar_keydir; return sizeof bar_keydir / sizeof bar_keydir[0]; }
    if (s->panel != UK_P_NONE && s->edit) { *out = bar_edit; return sizeof bar_edit / sizeof bar_edit[0]; }
    if (s->panel == UK_P_BAND && s->band_tip == 1) { *out = bar_band_tip; return sizeof bar_band_tip / sizeof bar_band_tip[0]; }
    if (s->panel == UK_P_BAND) { *out = bar_band; return sizeof bar_band / sizeof bar_band[0]; }
    if (s->panel != UK_P_NONE) { *out = bar_list; return sizeof bar_list / sizeof bar_list[0]; }
    if (s->entry_on) { *out = bar_entry; return sizeof bar_entry / sizeof bar_entry[0]; }
    *out = bar_main;
    return sizeof bar_main / sizeof bar_main[0];
}

int uk_bar_on(const uk_state_t *s) { return s->bar_always || s->bar_ms > 0; }

int uk_note_new(const uk_state_t *s, char *last, size_t n)
{
    const char *t = s->panel != UK_P_NONE && s->msg != NULL ? s->msg : "";
    if (strncmp(t, last, n - 1) == 0)
        return 0;
    snprintf(last, n, "%s", t);
    return 1;
}

void uk_vol_seen(uk_state_t *s, int32_t vol)
{
    s->muted = vol <= 0;
    if (vol > 0)
        s->vol_last = (int16_t)vol;
}

int32_t uk_unmute_vol(const uk_state_t *s) { return s->vol_last > 0 ? s->vol_last : UK_VOL_DEFAULT; }

const char *uk_notice(const uk_state_t *s)
{
    return s->tx_off && s->muted ? UK_NOTE_BOTH : s->tx_off ? UK_NOTE_TX : s->muted ? UK_NOTE_MUTE : NULL;
}

void uk_tick(uk_state_t *s, uint32_t dt_ms)
{
    s->bar_ms = dt_ms >= s->bar_ms ? 0 : s->bar_ms - dt_ms;
    if (s->bar_ms == 0)
        s->msg = NULL;
    if (s->bw_open) {
        s->bw_ms = dt_ms >= s->bw_ms ? 0 : s->bw_ms - dt_ms;
        if (s->bw_ms == 0)
            s->bw_open = 0;
    }
}

int uk_bw_open(const uk_state_t *s) { return s->bw_open; }

uint32_t uk_chan_codes(void)
{
    return 1ul << KEY_BAND | 1ul << KEY_UP | 1ul << KEY_DOWN | 1ul << KEY_LEFT
         | 1ul << KEY_RIGHT | 1ul << KEY_MENU | 1ul << KEY_KNOB | 1ul << KEY_AB;   /* A/B pressed: back to the VFO */
}

unsigned uk_menu_key(unsigned key, int is_long, int arg, int *d)
{
    *d = 0;
    switch (key) {
    case UK_TURN: *d = arg;  return UK_M_ROW;
    case UK_UD:   *d = -arg; return UK_M_ROW;
    case UK_LR:   *d = arg;  return UK_M_VALUE;
    case UK_ENC:  if (is_long) return UK_M_CLOSE; *d = 1; return UK_M_VALUE;
    case UK_MENU: return UK_M_CLOSE;
    default:      return UK_M_NONE;
    }
}

unsigned uk_route(unsigned who, uint8_t code, int is_long)
{
    if (code >= 32u)
        return UK_R_NONE;
    const uint32_t bit = 1ul << code;
    int a = 0;
    switch (who) {
    case UK_S_MAIN:   /* BAND held too (fix-359-2): what is open closes first, then UK_A_CHANNELS */
        return uk_key_of_code(code, &a) < UK_KEYS ? UK_R_OURS : UK_R_NONE;
    case UK_S_CHAN:
        if (bit & uk_chan_codes())
            return UK_R_CHAN;
        {
            const uk_entry_t *e = uk_map(UK_SCR_CHAN, uk_key_of_code(code, &a));
            return e && (is_long ? e->l : e->s) != UK_A_NONE ? UK_R_CHAN_MAP : UK_R_NONE;
        }
    case UK_S_LIST:
        /* its digits too, pressed: to that number (world-list); the rest do nothing under the list */
        return bit & (uk_chan_codes() | (is_long ? 0ul : 0x3FFul << KEY_DIGIT0)) ? UK_R_CHAN : UK_R_NONE;
    case UK_S_UHSDR:
        return uk_key_of_code(code, &a) < UK_KEYS ? UK_R_OURS : UK_R_NONE;
    case UK_S_SCAN:
        return UK_R_CHAN;   /* skips or stops the scan, and only that */
    default:
        return UK_R_NONE;
    }
}

void uk_carrier_start(uk_carrier_t *c, uint32_t ptt_presses)
{
    c->on = 1u;
    c->ms = 0u;
    c->ptt = ptt_presses;
}

int uk_carrier_tick(uk_carrier_t *c, uint32_t dt_ms, uint32_t ptt_presses, int key, int tune)
{
    if (!c->on)
        return UK_CAR_KEEP;
    c->ms = dt_ms >= UK_CARRIER_MAX_MS - c->ms ? UK_CARRIER_MAX_MS : c->ms + dt_ms;
    int why = UK_CAR_KEEP;
    if (!tune)
        why = UK_CAR_GONE;   /* the TX timer, a trip or a refused recheck ended it */
    else if (ptt_presses != c->ptt)
        why = UK_CAR_PTT;
    else if (key)
        why = UK_CAR_KEY;
    else if (c->ms >= UK_CARRIER_MAX_MS)
        why = UK_CAR_TIME;
    if (why != UK_CAR_KEEP)
        c->on = 0u;
    return why;
}

void uk_uncover_start(uk_uncover_t *u, int clear, unsigned covers)
{
    u->row = 0;
    u->rows = 0;
    u->clear = clear != 0;
    u->part = u->clear ? UK_UC_CLEAR : UK_UC_FRAME;
    u->covers = (uint8_t)covers;
}

/* The next band of rows u->row..height-1, at most band (0: all of them); false when none is left */
static int uc_band(uk_uncover_t *u, int band, int height, int *y, int *h)
{
    if (u->row >= height)
        return 0;
    const int b = band > 0 ? band : height;
    *y = u->row;
    *h = height - u->row < b ? height - u->row : b;
    u->row = (int16_t)(u->row + *h);
    return 1;
}

int uk_uncover_step(uk_uncover_t *u, int band, int height, unsigned covers, int menu, int *y, int *h)
{
    if (u->part == UK_UC_NONE)
        return UK_UC_NONE;
    if ((uint8_t)covers != u->covers) {
        u->part = UK_UC_NONE;   /* a screen opened: it covers the main view, and its close puts it back */
        return UK_UC_NONE;
    }
    if (menu) {
        uk_uncover_start(u, u->clear, covers);   /* UHSDR's menu: the whole of it again once the menu is gone */
        return UK_UC_NONE;
    }
    if (u->part == UK_UC_CLEAR) {
        if (uc_band(u, band, height, y, h))
            return UK_UC_CLEAR;
        u->part = UK_UC_FRAME;   /* every band cleared: the frame this pass */
    }
    if (u->part == UK_UC_SPEC_FILL) {
        if (uc_band(u, band, u->rows, y, h))
            return UK_UC_SPEC_FILL;
        u->part = UK_UC_SPECTRUM;   /* the spectrum window's rows done: its grid and labels this pass */
    }
    const int p = u->part;
    if (p == UK_UC_SPEC_START)
        u->row = 0;   /* the window's rows from its first */
    u->part = p == UK_UC_SPECTRUM ? UK_UC_NONE : (uint8_t)(p + 1);
    return p;
}

void uk_uncover_rows(uk_uncover_t *u, int rows) { u->rows = (int16_t)(rows > 0 ? rows : 0); }
