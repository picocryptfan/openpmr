/* SPDX-License-Identifier: GPL-3.0-or-later
 * uikeys: what each key does on each screen, short and long, and the key state around
 * it: the band list, the typed frequency, the tuning step, the key line and sleep.
 * Portable C11 with no hardware deps; the glue applies the actions.
 *
 * The jobs follow the stock (docs/stock-firmware.md § 1, the manual's pages 5-7); the
 * screen mockup (docs/screen-mockup.html, its MAIN map) gives the words and fills in
 * what the stock leaves open. Each screen has its own map (uk_map), so later screens
 * add theirs. The hand mic's keys repeat panel keys (keys_pmr171_mic), so they reach
 * the same map through their panel code.
 */
#ifndef UIKEYS_H
#define UIKEYS_H

#include <stddef.h>
#include <stdint.h>

/* Keys as the mockup names them; UD is up/down, LR left/right, NUM a digit. */
enum uk_key {
    UK_TURN, UK_ENC, UK_MENU, UK_UD, UK_LR, UK_NUM, UK_MODE, UK_BAND, UK_BW, UK_AB,
    UK_SPLIT, UK_AF, UK_RF, UK_RX, UK_NR, UK_DSP, UK_PA, UK_TUNE, UK_DOT, UK_PWR, UK_KEYS
};
#define UK_CHAR 0x80u   /* usb-kbd: no key: a USB keyboard's character to an open text entry (arg, '\b' deletes) */
enum uk_screen { UK_SCR_MAIN = 0, UK_SCR_CHAN, UK_SCREENS };   /* CHAN: channel mode's keys beside its codes */

enum uk_act {
    UK_A_NONE = 0,      /* nothing on this screen */
    UK_A_TUNE,          /* tune arg steps (the knob: UHSDR's own dial path) */
    UK_A_TUNE10,        /* tune 10 x arg steps */
    UK_A_TUNE100,       /* tune 100 x arg steps (the stock's fast step) */
    UK_A_NEXT_STEP, UK_A_APPS, UK_A_ENTRY, UK_A_AUTOCALL,
    UK_A_PANEL, UK_A_NEXT_FILTER, UK_A_SWAP_AB, UK_A_COPY_AB, UK_A_VFO_MEM, UK_A_RIT,
    UK_A_NR, UK_A_DISPLAY, UK_A_NR_OFF, UK_A_PA_RANGE, UK_A_TUNER, UK_A_TUNE_TX,
    UK_A_DMR, UK_A_CARRIER, UK_A_METER, UK_A_POWER_OFF,
    UK_A_MODE_LIST,     /* opens the mode list (UK_P_MODES) */
    /* outcomes of the key state (uk_press), never in a map */
    UK_A_WAKE, UK_A_ENTRY_EDIT, UK_A_ENTRY_CANCEL, UK_A_SET_FREQ, UK_A_BAD_FREQ,
    UK_A_BW_OPEN, UK_A_BW_STEP, UK_A_BW_CLOSE,   /* bw-cycle part 2: BW opens the width, the knob turns it (arg detents), BW closes */
    UK_A_LIST_ROW, UK_A_SET_BAND, UK_A_CLOSE,
    UK_A_PANEL_ROW,     /* a panel's row moved: arg the row */
    UK_A_PANEL_SET,     /* a panel's value changed: arg the row, the value in uk_state_t.val */
    UK_A_SET_MODE,      /* the mode list's pick: arg the uk_mode, set up as a MODE press's */
    UK_A_SCAN,          /* ◀ ▶ held: start a scan, arg the way (+1 up); channel mode's scan engine */
    UK_A_MUTE,          /* AF held: mute flipped, arg the new state */
    UK_A_CHANNELS,      /* BAND held: channel mode's list; the glue hands the hold on once what was open is closed */
    UK_A_MODE_PAGE,     /* MODE held: the mode heard's settings page; uk_press sends it on as UK_A_PANEL */
    UK_A_NEXT_MODE,     /* channel mode's MODE: the next mode (UHSDR's mode step) */
    UK_A_SIDEBAND,      /* channel mode's MODE held: the other sideband */
    UK_A_TONE_BURST,    /* channel mode's BW held: the FM tone burst (in FM), else the next RX filter */
    UK_A_SPLIT,         /* SPLIT pressed: split on or off (the glue's glue_set_split, the other VFO for TX) */
    UK_A_TX_LOCK,       /* PA held (keys-ind): arg 1 TX off (the TX lock setting on), 0 TX on; the glue sets the row */
    UK_A_SNAP,          /* 7 held, the stock's: tune onto the carrier in the passband (snap_start, pmr171_uikeys_glue.c) */
    UK_A_PANEL_EDIT,    /* menus-fix: a panel's row entered or left (uk_state_t.edit), arg the row */
    UK_ACTS
};
enum uk_panel {
    UK_P_NONE = 0, UK_P_BAND, UK_P_CW, UK_P_SPLIT, UK_P_CTCSS, UK_P_AF, UK_P_RF, UK_P_USBA,
    UK_P_RIT, UK_P_SPAN, UK_P_DSP, UK_P_PA, UK_P_MODES,
    UK_P_M_SSB, UK_P_M_AM, UK_P_M_FM, UK_P_M_RTTY, UK_P_M_PSK, UK_P_M_FT8, UK_P_M_JS8, UK_P_M_WSPR, UK_P_M_DIGI,   /* each mode's settings: right on its Modes row */
    UK_P_KEYDIR,   /* menus-fix: MENU held on the main screen, what every key does (uk_keydir); no rows of its own */
    UK_PANELS
};

typedef struct {
    uint8_t s, l;          /* uk_act, short and long */
    uint8_t sp, lp;        /* the uk_panel UK_A_PANEL opens */
    uint8_t ltx;           /* long transmits: refused in the receive-only image */
    uint8_t stock;         /* 1: the job is the stock's; 0: the mockup's where the stock is silent */
    uint8_t d;             /* uk_act of a double press, UK_A_NONE for none (keys_double) */
} uk_entry_t;
/* NULL for a screen or key out of range. */
const uk_entry_t *uk_map(unsigned screen, unsigned key);

/* Stock key code (firmware/keys) to key, UK_KEYS for none; *arg gets the digit, or the
 * way for the arrows (+1 up and right, -1 down and left). MENU (code 10) is UK_MENU and the
 * knob press (KEY_KNOB, PG9) UK_ENC: in the lists and the typed frequency the two do the
 * same, and on the main screen MENU short opens the Apps grid (menus-fix). */
unsigned uk_key_of_code(uint8_t code, int *arg);

/* Who has the keys: the main screen (our map), channel mode, UHSDR's menu while the key
 * that opened it is still down, and UHSDR's menu after. */
enum { UK_S_MAIN, UK_S_CHAN, UK_S_OPENING, UK_S_UHSDR, UK_S_SCAN,   /* SCAN: a scan runs */
       UK_S_LIST };   /* the channels list is up: its codes only, every other key does nothing */
/* The one handler a key event goes to. */
enum { UK_R_NONE, UK_R_OURS, UK_R_CHAN, UK_R_CHAN_MAP };   /* CHAN_MAP: channel mode's MODE and BW (uk_map UK_SCR_CHAN) */
/* The stock codes channel mode acts on (pmr171_chanui_glue.c). The knob press does what
 * MENU does there. A/B pressed: back to the VFO. */
uint32_t uk_chan_codes(void);
/* Each key event, short (is_long 0) or long, goes to exactly one handler, every one in
 * our maps: UHSDR's own key path is gone from the PMR-171 build. On the main screen our map has every key, BAND held
 * too (UK_A_CHANNELS: a list or panel left open under channel mode kept the keys, fix-359-2). While a scan runs every key goes to channel mode's scan: a ◀ ▶
 * press skips that way, any other key stops it and does only that. */
unsigned uk_route(unsigned who, uint8_t code, int is_long);

/* UHSDR's menu while it has the keys (until ui-apps): the knob and up/down move between
 * rows, left/right change the value (on a group, open or close it), the knob press is
 * right, and MENU or the knob press held closes the menu, and MENU pressed closes it too. */
enum { UK_M_NONE = 0, UK_M_ROW, UK_M_VALUE, UK_M_CLOSE };
/* *d: rows to move (+ down) or value steps (+ up). */
unsigned uk_menu_key(unsigned key, int is_long, int arg, int *d);

typedef struct { const char *name; uint32_t hz, lo, hi; } uk_band_t;
extern const uk_band_t uk_bands[];
#define UK_4M_LO_HZ 70000000u   /* 4 m's row in uk_bands */
extern const unsigned uk_band_count;
/* The bands whose edges lie inside [lo, hi] (the model's tuning limits): their indexes
 * into idx, at most max; returns the count. */
unsigned uk_band_list(uint32_t lo, uint32_t hi, uint8_t *idx, unsigned max);
/* dial-fix-3: a band's edges, as UHSDR's band table gives them (lo..hi, both inside) */
typedef struct { uint32_t lo, hi; } uk_edge_t;
/* The band of n a frequency files under: the band holding it, else the nearest by distance to
 * a band's edge (general coverage: 14.360 MHz goes to 20 m); a tie to the first; -1 when n is 0. */
int uk_band_file(const uk_edge_t *b, unsigned n, uint32_t hz);
/* The band list's pick of band want: its memory mem_hz when the radio tunes it (lo..hi, not 0) and
 * it files under want (inside it, or general coverage nearest to it); else the list's list_hz. */
/* dial-fix-3 (coordinator, 11 Dec 2026): the mode after a band move. A frequency jump (STATE_SET,
 * CAT 0x09, keypad entry: jump not 0; no bool here, uhsdr_types.h must come first) keeps the mode in use, as CAT clients expect of a frequency set;
 * the band list's pick brings the band memory's. */
typedef struct { uint16_t mode, digital; } uk_modes_t;
uk_modes_t uk_move_modes(int jump, uk_modes_t now, uk_modes_t band);
uint32_t uk_band_pick(const uk_edge_t *b, unsigned n, unsigned want, uint32_t mem_hz, uint32_t list_hz,
                      uint32_t lo, uint32_t hi);

/* The mode a band starts in when its band memory holds none (a band the owner has used
 * keeps the mode last set there: UHSDR's band memory). The stock's per-band choice is
 * not traced (docs/stock-firmware.md: LSB after a settings reset), so: SSB on uk_sb_rows' side
 * (sideband-auto: LSB below 10 MHz but 60 m, USB above), FM on 2 m and 70 cm, AM on the air band (118-137 MHz). Rows keyed by model identity (0-7) and board variant
 * A as rxp_row is; the PMR-171's rows stand in for every model until others are traced. */
enum { UK_BM_LSB, UK_BM_USB, UK_BM_FM, UK_BM_AM };
#define UK_BM_ANY 0xFFu
typedef struct { uint8_t model, a; uint32_t lo, hi; uint8_t mode; } uk_bmode_row_t;
extern const uk_bmode_row_t uk_bmode_rows[];
extern const unsigned uk_bmode_row_count;
/* The mode for hz: of the rows whose range holds hz, an exact (model, a) match first,
 * then the model's any-A row, then an every-model row; the first in the table at equal rank. */
uint8_t uk_band_mode(uint8_t model, uint8_t a, uint32_t hz);

#define UK_STEPS 8u
extern const uint32_t uk_steps[UK_STEPS];   /* 1 Hz to 1 MHz, as the mockup's STEPS */
/* The step index for hz, or -1. */
int uk_step_index(uint32_t hz);
/* enc-step: the step's default, 100 Hz (the owner, 15 Dec 2026: "It should be 100hz"), at
 * start and for a stored step this list does not have (UHSDR's 500 Hz default, kept in the
 * config store by images before enc-step). One step for every band and mode, as before. */
#define UK_STEP_DEF 3u
uint32_t uk_step_kept(uint32_t hz);

/* The quick panels, as the mockup's POP: each row a number or a set of choices, with
 * the receive-panel control behind it (firmware/rxpanel, cwpanel), or none: then the
 * value is stored here only and drawn marked. A bound row's range and step are
 * rxpanel's or cwpanel's (test_uikeys holds them equal); the glue loads its value from
 * UHSDR when the panel opens and applies it on each change. */
enum { UK_SRC_NONE = 0, UK_SRC_RX, UK_SRC_CW, UK_SRC_SPEC, UK_SRC_MENU, UK_SRC_NOTE, UK_SRC_PWR, UK_SRC_RXO, UK_SRC_SET };
/* UK_SRC_RXO rows (dead-keys): the RIT and XIT offsets in Hz (uk_rx_t), the stock's value x 20 Hz,
 * -60..60 (docs/stock-firmware.md, R/X long; CAT 0x2A and 0x2C). */
enum uk_rxo_ctl { UK_RXO_RIT = 0, UK_RXO_XIT };
/* UK_SRC_SET rows (dead-keys): a Settings row by its config id (uk_set_key), read and set as the
 * link sets it (Pmr171UiApps_RowGet, Pmr171UiApps_RowSetLink); the row's range is the Settings row's. */
enum uk_set_ctl { UK_SET_LINE_OUT = 0, UK_SET_BURST, UK_SET_BURST_T, UK_SET_USB_FMT, UK_SET_LINE_IN,
    UK_SET_WATT, UK_SET_TX_RANGE, UK_SET_TUNE_PWR,   /* keys-ind: the PA panel's */
    UK_SET_SWR_TRIP, UK_SET_TX_TIMER, UK_SET_PA_TEMP, UK_SET_PA_THROTTLE, UK_SET_ATU, UK_SET_ATU_AUTO, UK_SET_ATU_ACCEPT,   /* menus-fix: the PA panel's too */
    UK_SETS };
unsigned uk_set_key(unsigned ctl);   /* the config id, 0 for none */
/* R/X (dead-keys): RIT, XIT or off, the stock's R/X press; the two offsets kept apart (the stock's
 * 0x2A and 0x2C), in Hz, multiples of 20 within +-1200. RIT moves receive only (UHSDR's ts.rit_value),
 * XIT moves TX only: the key-up adds it before every TX check (RadioManagement_SwitchTxRx). */
enum { UK_RX_OFF = 0, UK_RX_RIT, UK_RX_XIT };
#define UK_RX_STEP_HZ 20
#define UK_RX_MAX_HZ 1200
typedef struct { uint8_t sel; int16_t rit, xit; } uk_rx_t;
unsigned uk_rx_next(uk_rx_t *r);                 /* off, RIT, XIT, off: the new pick */
int16_t  uk_rx_hz(int32_t hz);                   /* to the nearest 20 Hz, held to +-1200 */
int16_t  uk_rx_rit_steps(const uk_rx_t *r);      /* UHSDR's ts.rit_value (20 Hz steps): 0 unless RIT is picked */
int32_t  uk_rx_xit_hz(const uk_rx_t *r);         /* the TX shift in Hz: 0 unless XIT is picked */
void     uk_rx_text(const uk_rx_t *r, char *buf, size_t n);   /* "RIT +120", "XIT -200", "" when off */
/* watts-screen: the power row in watts ("Power set by": Watts, and the band has watts): uk_pwr_watts 1, and a turn's
 * value is uk_pwr_next's figure, 0.1 W, 0 for no stop that way; the glue sets it and loads what the radio took. */
int uk_pwr_watts(void);
int32_t uk_pwr_next(int dir);
/* UK_SRC_PWR rows: the TX power step 1-25 (docs/reports/power-steps.md), read with
 * RadioManagement_PowerStepSet and set with RadioManagement_SetPowerStep, the setter the
 * link's STATE_SET uses: every TX rule and protection applies as to a change from the app. */
enum uk_pwr_ctl { UK_PWR_STEP = 0 };
/* UK_SRC_MENU rows: one of UHSDR's menu items (ctl: a uk_menu_item), stepped through the
 * item's own handler as SET's UHSDR menu and the web app's Settings step it; the radio shows
 * the menu's own text. UK_SRC_NOTE: one line of text, nothing behind it to change. */
enum uk_menu_item { UK_MENU_COMP = 0, UK_MENU_MIC, UK_MENU_FMDEV, UK_MENU_TONE_TX, UK_MENU_TONE_RX, UK_MENU_DIGI_SB,
                   UK_MENU_NR_TYPE, UK_MENU_NB_ON, UK_MENU_NOTCH_F, UK_MENU_NOTCH_W, UK_MENU_DSP_MODE,
                   UK_MENU_ANOTCH, UK_MENU_MNOTCH, UK_MENU_PEAK, UK_MENU_NR, UK_MENU_ITEMS };   /* NR: the DSP key's NR on or off (dspctl) */
/* DIGI_SB: ts.digi_lsb, no menu item. ANOTCH, MNOTCH, PEAK (TONE): one of the DSP key's states on
 * or off, set through the DSP Mode item (DSP_MODE), as the key steps it. */
/* UK_SRC_SPEC rows: the spectrum's settings in UHSDR (sd.magnify, ts.spectrum_db_scale,
 * ts.waterfall.speed), the panel's value to and from UHSDR's, each kept in range. */
enum { UK_SPEC_SPAN = 0, UK_SPEC_RANGE, UK_SPEC_WFSPEED };
int32_t uk_spec_to_uhsdr(unsigned ctl, int32_t v);
int32_t uk_spec_from_uhsdr(unsigned ctl, int32_t u);
#define UK_ROWS_MAX 11u   /* the Power panel's 11 */
typedef struct {
    const char *label, *unit;
    const char *const *opt;            /* the choices' names, NULL for a number */
    int16_t lo, hi, step, def, add;    /* a number is shown as value + add */
    uint8_t wrap, src, ctl;            /* ctl: the rxp_ctl_t or cwp_ctl_t for src */
} uk_row_t;
typedef struct { const char *title; uint8_t key, nrows; const uk_row_t *row; } uk_panel_t;
/* NULL for UK_P_NONE, the band list and the split screen, which have no rows. */
const uk_panel_t *uk_panel(unsigned panel);
/* A row's value as the panel shows it, the unit included. */
void uk_row_text(const uk_row_t *r, int32_t v, char *buf, size_t n);

/* The MODE key (the mockup's MODES): a press opens the Modes list (UK_P_MODES, from SET too,
 * uk_modes_open) on the mode heard: the knob and the arrows move, MENU or the knob press picks
 * the row's mode and closes, right opens the row's settings, MODE again closes with no change.
 * Held, it opens the mode heard's settings page (uk_mode_panel), the one right opens from its
 * row. FT8, JS8 and WSPR are USB with config id 523 on (WSPR is 7); RTTY and PSK31 are UHSDR's
 * DIGI with that submode, DIGI is UHSDR's DIGI with none (the audio to and from the USB sound card).
 * A uk_mode is also its bit in the stored mask (id 553, the old press list), so a mode's number
 * never changes and a new mode takes the next free bit: bit 9 was FreeDV (freedv-out: its number stays taken, is never offered and never set), WSPR bit 10, DIGI bit 11.
 * The list's order (DIGI after FM, WSPR after FT8) is uk_mode_list, apart from the numbers.
 * The sideband picks (store ids 992-994, sb-poweroff) are packed by these numbers too: add new modes at the end only. */
enum uk_mode { UK_MD_LSB, UK_MD_USB, UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_RTTY, UK_MD_PSK,
               UK_MD_FT8, UK_MD_JS8, UK_MD_FDV, UK_MD_WSPR, UK_MD_DIGI,
               UK_MD_FT4, UK_MD_OLIVIA, UK_MD_NAVTEX, UK_MD_DSC, UK_MD_HELL, UK_MD_APRS, UK_MD_SSTV, UK_MD_WEFAX,   /* decoders-mode */
               UK_MODES };
_Static_assert(UK_MD_RTTY == 5 && UK_MD_PSK == 6 && UK_MD_FT8 == 7 && UK_MD_DIGI == 11 && UK_MD_WEFAX == 19 && UK_MODES == 20,
               "uk_mode numbers are stored (id 553, the sideband picks 992-994): add new modes at the end only");
extern const char *const uk_mode_name[UK_MODES];   /* by uk_mode */
#define UK_MODE_ROWS (UK_MODES - 1u)               /* every mode but UK_MD_FDV */
extern const uint8_t uk_mode_list[UK_MODE_ROWS];     /* the list's row -> uk_mode: the press order */
unsigned uk_mode_row(unsigned m);                  /* uk_mode -> its row, 0 for one not in the list */
/* mode-list-hide: the Modes list leaves out each mode whose "on Mode" row is off (CW and Digital on Mode,
 * UHSDR's DEMOD_*_DISABLE bits, as UHSDR's Mode key skips them; am-fm-always: AM always shown, its row hidden). uk_mode_hidden gives their bits (bit m:
 * uk_mode m); Digital is the modes the Mode key sets as UHSDR's DIGI (DIGI, RTTY, PSK31:
 * pmr171_modekey_glue.c). The glue sets mode_hide before a press; uk_modes_open keeps the mode heard in
 * the list even when hidden. CAT, the link and the app still set any mode. FM on Mode doesn't steer
 * this list (its row is hidden: fm-recall); SAM is not in it (its row is hidden: mode-rows). */
uint32_t uk_mode_hidden(int cw_on, int digi_on);
#define UK_ID_MODE_KEYS   553u                       /* EEPROM_PMR171_MODE_KEYS: the press list, a bit per uk_mode */
#define UK_MODE_KEYS_ALL  0xFFFu                     /* the old list's 12 bits: id 553 is read by nothing, kept as it was */
#define UK_MODE_KEYS_DEF  UK_MODE_KEYS_ALL          /* every mode on */
/* Config id 523 for a mode: FT8 the last FT8 or FT4 choice (1, 2; 1 when none), JS8 its
 * last submode (3-6; 3 when none), WSPR 7, every other mode 0 (off). */
uint8_t uk_mode_523(unsigned mode, uint8_t last_ft, uint8_t last_js);
/* The mode heard from UHSDR's: base one of LSB, USB, CW, AM, FM, RTTY, PSK (UK_MODES for
 * another), and id 523's value. */
unsigned uk_mode_of(unsigned base, uint8_t v523);
/* sideband-free: FT8, FT4, JS8, WSPR and Olivia keep their mode on either sideband (base LSB or USB,
 * the codecs' audio turned over on LSB: sbflip.h); USB the first time one is picked, then the user's
 * last pick for it (mem: a byte per uk_mode, 0 none, 1 USB, 2 LSB; RAM). uk_sb_flip: a pick of m
 * (the MODE key's list, the Mode row) while in was on LSB (lsb_now 1) or USB: LSB or USB picked in
 * such a mode on the other sideband flips the sideband and keeps the mode, and returns the new one
 * (1 LSB, 0 USB); picked on the sideband it already has, it leaves for plain SSB: -1, as every other pick. */
int uk_sb_mode(unsigned m);
/* sideband-free part 3: where mode m keeps its sideband. UK_SB_DMOD: the demod, LSB or USB (the codecs
 * and the decoders on SSB audio: NavTex, DSC on HF, Feld Hell, SSTV, WeFax, mirrored on LSB); UK_SB_DIGI:
 * UHSDR's ts.digi_lsb (RTTY, PSK, and since sb-digi plain DIGI, each its own pick); UK_SB_NONE: no sideband (AM, FM, APRS, and CW, its own mode with no
 * sideband choice: sideband-free round 5). */
enum { UK_SB_NONE = 0, UK_SB_DMOD, UK_SB_DIGI };
int uk_sb_kind(unsigned m);
int uk_sb_pick(const uint8_t *mem, unsigned m);
void uk_sb_note(uint8_t *mem, unsigned m, int lsb);
/* sb-poweroff: mem kept over power off in UK_SB_KEEP_IDS settings ids, 2 bits a mode (mem's 0, 1 or 2), 8 modes an
 * id; uk_sb_restore puts them back, a pair of 3 and a mode with no sideband (CW too) as none */
#define UK_SB_KEEP_IDS 3u
void uk_sb_keep(uint16_t *keep, const uint8_t *mem);
void uk_sb_restore(uint8_t *mem, const uint16_t *keep);
/* sb-pick (28 Dec 2026): a side set by hand at hz is kept, on every band, only when it isn't the recommended one there
 * (uk_sb_rec); the recommended side clears the mode's pick. 1 kept, 0 none now.
 * A pick saved by a build before this rule can be the recommended side itself: uk_sb_old, after uk_sb_restore, gives
 * those modes (a bit per uk_mode). uk_sb_mark, after uk_sb_keep, marks the others in LSB's pair of the first id, which
 * no build reads as a side: bit 0 SSTV, bit 1 RTTY, the two modes whose recommended side differs by band. */
int uk_sb_hand(uint8_t *mem, unsigned m, int lsb, uint32_t hz);
uint32_t uk_sb_old(const uint8_t *mem, const uint16_t *keep);
void uk_sb_mark(uint16_t *keep, const uint8_t *mem, uint32_t old);
int uk_sb_flip(unsigned was, int lsb_now, unsigned m);
/* sideband-auto (the owner, 21 Dec 2026: "Set the side band automatically for the default or recommended side
 * band for each band and mode"): the one table of the recommended side, keyed by mode (a bit per uk_mode) and
 * band (lo-hi Hz); the first row that holds both wins. Sources: docs/reports/sideband-auto.md. uk_sb_rec: 1 LSB,
 * 0 USB, -1 for a mode with no side (CW, AM, FM, APRS). uk_sb_side: mode m's side at hz, 1 LSB or 0 USB: the
 * user's last pick (mem, as uk_sb_note keeps it) where there is one, else the table's. */
typedef struct { uint32_t modes, lo, hi; uint8_t lsb; } uk_sb_row_t;
extern const uk_sb_row_t uk_sb_rows[];
extern const unsigned uk_sb_row_count;
int uk_sb_rec(unsigned m, uint32_t hz);
int uk_sb_side(const uint8_t *mem, unsigned m, uint32_t hz);
/* decoders-mode: a decoder comes on with its mode and goes off when the mode is left (the owner,
 * 7 Dec 2026). FT4 is 523's 2, Olivia its 8. uk_mode_dec: id 540's value for a mode (NavTex 1,
 * DSC 2 on HF or 3 from 30 MHz up, Feld Hell 4, APRS 5, SSTV 6, WeFax 7), 0 for every other mode.
 * uk_mode_heard: uk_mode_of, with a decoder on (540's vdec) its mode. */
uint8_t uk_mode_dec(unsigned mode, uint32_t hz);
unsigned uk_mode_heard(unsigned base, uint8_t v523, uint8_t vdec);
/* WSPR's dial (USB, Hz) on the band holding hz, WSJT-X's default; 0 for a band without one
 * (70 cm) or a frequency in no band. uk_wspr_dial_hz is by uk_bands' index. */
extern const uint32_t uk_wspr_dial_hz[];
uint32_t uk_wspr_dial(uint32_t hz);
/* FT8's dial (USB, Hz) on the band holding hz, WSJT-X's; 0 for 70 cm (none here yet) or a frequency in no band.
 * The FT8 tile tunes to it (app-ft8). uk_ft8_dial_hz is by uk_bands' index. */
extern const uint32_t uk_ft8_dial_hz[];
uint32_t uk_ft8_dial(uint32_t hz);
/* The BAND list's frequency for band (uk_bands' index) in mode (a uk_mode): in FT8 (FT4 too) the band's
 * FT8 dial, else, or on a band with none (70 cm), the band's own default (app-text). 0: no such band. */
uint32_t uk_band_hz(unsigned band, unsigned mode);

typedef struct { const char *key, *what; } uk_pair_t;
/* menus-fix (the owner, 21 Dec 2026): MENU held on the main screen lists what every key does,
 * short press and hold (docs/keys-plan.md, the manual's key chapter): a row per key, UK_P_KEYDIR. */
extern const uk_pair_t uk_keydir[];
extern const unsigned uk_keydir_count;
unsigned uk_over_mode(unsigned key, int is_long);   /* menus: the key as a mode's own screen passes it on: MENU held as the knob held (Apps) */

#define UK_BAR_MS     5000u   /* the key line stays this long after a key */
#define UK_BW_MS      UK_BAR_MS   /* the width open with no turn closes after this (the key line's time) */
#define UK_ENTRY_MAX  8u      /* digits typed, the point not counted */
#define UK_LIST_MAX   24u

typedef struct {
    uint8_t screen, step, panel, row, asleep, bar_always, entry_on;
    uint8_t nb, band[UK_LIST_MAX];  /* the band list shown: indexes into uk_bands */
    uint8_t band_4m;                /* 1: the region's plan has 4 m, so the band list shows it (the glue sets it) */
    char entry[UK_ENTRY_MAX + 2];
    uint32_t bar_ms;                /* the key line's time left */
    uint32_t lo, hi;                /* tuning limits */
    uint32_t hz_now;                /* the frequency heard, set by the glue before a press */
    uint16_t modes;                 /* the press list: unread; id 553 is read by nothing since swr-ui */
    uint8_t mode_now;               /* the uk_mode heard, set by the glue before a press */
    uint32_t mode_hide;             /* mode-list-hide: bit m, uk_mode m left out of the Modes list; set by the glue before a press */
    uint8_t nm, md[UK_MODES];       /* the Modes list shown (uk_modes_open): uk_modes in uk_mode_list's order */
    uint8_t muted;                  /* AF hold's mute; volume 0 is mute too (uk_vol_seen) */
    uint8_t tx_off;                 /* keys-ind: the TX lock setting, read back by the glue each poll */
    int16_t vol_last;               /* keys-ind: the last speaker volume above 0, 0 for none yet */
    const char *msg;                /* shown on the key line instead of the keys, or NULL */
    int16_t val[UK_PANELS][UK_ROWS_MAX];  /* each panel row's value */
    uk_rx_t rx;                     /* R/X: RIT, XIT or off, and the offsets (dead-keys) */
    uint8_t bw_open;                /* bw-cycle part 2: BW opened the width, the knob turns it */
    uint32_t bw_ms;                 /* its time left with no turn */
    uint8_t edit;                   /* menus-fix: the panel's row entered: the knob steps its value, a press leaves it */
    uint8_t band_tip;               /* fix-359: the Band list's key line names channel mode: 0 not yet, 1 now, 2 done since power-on */
    uint8_t back, back_row;         /* menus-fix: the page a panel's hold goes back to (UK_P_MODES, else the main screen) and its row */
} uk_state_t;

typedef struct {
    uint8_t act, panel;
    uint8_t tx;      /* the key's job transmits: nothing was done */
    uint8_t closed;  /* 1: the band list closed, 2: the typed frequency closed, 3: a panel closed */
    int32_t arg;
    uint32_t hz;     /* UK_A_SET_FREQ, UK_A_SET_BAND */
} uk_out_t;

void uk_init(uk_state_t *s, uint32_t lo, uint32_t hi);
/* MODE and SET open the Modes list (UK_P_MODES) on the mode heard. */
void uk_modes_open(uk_state_t *s);
/* Mode m's settings panel (UK_P_M_*, UK_P_CW for CW), opened by right on its Modes row; UK_P_NONE out of range. */
unsigned uk_mode_panel(unsigned m);
/* Opens a quick panel (uk_panel) at its first row; no change for a panel with no rows. */
void uk_panel_open(uk_state_t *s, unsigned panel);
/* One key: short (is_long 0) or long. arg as uk_key_of_code, or the knob's detents. */
uk_out_t uk_press(uk_state_t *s, unsigned key, int is_long, int arg);
/* usb-kbd: BACKSPACE in the typed frequency: its last digit goes, with none left the entry closes (0) */
int uk_entry_back(uk_state_t *s);
/* a list, panel or typed frequency is open: its keys, never a mode screen's (the WSPR trap, 4 Dec 2026) */
int uk_covered(const uk_state_t *s);
/* encoder-fix: whether something takes a knob turn's steps off the dial: a list or panel of ours (s),
 * an apps screen other than the linked view (apps_up, linked), or a mode's list (modes). The linked
 * view closes on the turn and the dial tunes by its steps, as with nothing covering. */
int uk_turn_taken(const uk_state_t *s, int apps_up, int linked, int modes);
/* The stock codes whose key has a double action in the view shown (keys_double's codes):
 * none in a list, a panel, the typed frequency or asleep, so those keys stay immediate. */
uint32_t uk_double_codes(const uk_state_t *s);
/* A double press: the key's double action, or its short press where the view has none. */
uk_out_t uk_double(uk_state_t *s, unsigned key, int arg);
/* The key line's pairs for the screen and list or entry shown. */
size_t uk_bar(const uk_state_t *s, const uk_pair_t **out);
/* 1 while the key line shows: UK_BAR_MS after a key, or always when set (SET). */
int uk_bar_on(const uk_state_t *s);
/* fix-364c: 1 when an open panel's note isn't the one in last (n bytes, "" none), which then has it: the key line, where
 * a panel's note shows, is drawn again. */
int uk_note_new(const uk_state_t *s, char *last, size_t n);
void uk_tick(uk_state_t *s, uint32_t dt_ms);
/* 1 while BW has the width open (the knob turns it); a press of another key, BW again or UK_BW_MS with no turn closes it */
int uk_bw_open(const uk_state_t *s);
/* keys-ind (the owner, 15 Dec 2026): volume 0 is mute. The glue hands each speaker volume it reads
 * to uk_vol_seen: 0 sets muted, above 0 clears it and is kept as AF hold's unmute volume. */
#define UK_VOL_DEFAULT 16   /* the unmute volume with none kept: the Audio panel's and rxpanel's RXP_SVOL default */
void uk_vol_seen(uk_state_t *s, int32_t vol);
int32_t uk_unmute_vol(const uk_state_t *s);   /* the last volume above 0, else UK_VOL_DEFAULT */
/* keys-ind: the main screen's lasting notice while TX is off (tx_off) or muted, NULL with neither */
#define UK_NOTE_TX   "TX off: hold PA to turn TX on"
#define UK_NOTE_MUTE "Muted: hold AF to unmute"
#define UK_NOTE_BOTH "TX off: hold PA. Muted: hold AF"
const char *uk_notice(const uk_state_t *s);
/* One step (dir > 0 up, any count) of a panel row from v: a choice wraps, a number
 * stops at its ends (PA's power at 5 W on the L range). */
int32_t uk_row_step(const uk_state_t *s, unsigned panel, unsigned row, int32_t v, int dir);
/* steps-30-fix-4: the board's top power step for its variant and mode, the glue's RadioManagement_PowerStepTop;
 * 0 (the weak default, not in steps): the rows' own 30 */
uint8_t uk_step_top(void);
/* A typed kHz value ("7074", "14074.5") in Hz, 0 if not a number. */
uint32_t uk_entry_hz(const char *e);

#define UK_MSG_ONE  "One mode stays on the MODE key"
#define UK_MSG_SIDE "No other sideband in FT8 or JS8"
#define UK_MSG_TX   "Sends: off in this receive-only image"   /* PMR171_RX_ONLY only */
#define UK_MSG_NO_CAL "No calibration found: TX off"
#define UK_MSG_NONE "Nothing on this key here"
#define UK_MSG_NODIAL "No usual frequency here: not retuned"   /* decoders-mode; owner-asks-3: fits a 320 px line in F11 */
#define UK_MSG_STORED "* Stored only: not used yet"

/* The DOT hold's carrier (tx-review finding 1), unused since dot-carrier (21 Dec 2026: a held DOT
 * no longer sends one; no firmware caller): any key or a PTT press ends it, and it has its
 * own limit whatever the TX timer says. uk_carrier_tick: dt_ms since the last call, the PTT
 * press count, a key taken, the tune flag now; returns why it ended, once, else UK_CAR_KEEP. */
#define UK_CARRIER_MAX_MS 30000u
enum { UK_CAR_KEEP = 0, UK_CAR_KEY, UK_CAR_PTT, UK_CAR_TIME, UK_CAR_GONE };
typedef struct { uint8_t on; uint32_t ms, ptt; } uk_carrier_t;
void uk_carrier_start(uk_carrier_t *c, uint32_t ptt_presses);
int  uk_carrier_tick(uk_carrier_t *c, uint32_t dt_ms, uint32_t ptt_presses, int key, int tune);

/* linked-off-2: the main view put back a part a main-loop pass (Pmr171UiKeys_Uncover), so no pass
 * holds keys, CAT or link frames long: its clear in bands, then the frame, the strip, the frequency
 * and the spectrum, each a pass of its own. A screen opening mid-way (the main view's cover count
 * moved) cancels the rest: that screen covers it, and its close puts it back whole. UHSDR's menu
 * up mid-way starts it over, so it runs whole once the menu is gone. */
/* linked-off-3: the frame in two parts (its rows, then the meter's scale and the key line), the spectrum's
 * init in three (layout and data, its window's rows a band a pass, the grid and labels) */
enum { UK_UC_NONE = 0, UK_UC_CLEAR, UK_UC_FRAME, UK_UC_SCALE, UK_UC_REFRESH, UK_UC_FREQ, UK_UC_SPEC_START, UK_UC_SPEC_FILL, UK_UC_SPECTRUM };
typedef struct { int16_t row, rows; uint8_t part, clear, covers; } uk_uncover_t;   /* part UK_UC_NONE: nothing staged */
void uk_uncover_start(uk_uncover_t *u, int clear, unsigned covers);   /* a start mid-way starts over */
/* This pass's part (UK_UC_CLEAR: rows *y..+*h), or UK_UC_NONE. covers: the cover count now; menu: UHSDR's menu up. */
int uk_uncover_step(uk_uncover_t *u, int band, int height, unsigned covers, int menu, int *y, int *h);
/* The spectrum window's rows, set at UK_UC_SPEC_START: UK_UC_SPEC_FILL then gives rows *y..+*h of it a band a pass. */
void uk_uncover_rows(uk_uncover_t *u, int rows);

#endif
