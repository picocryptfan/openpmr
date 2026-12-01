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
enum uk_screen { UK_SCR_MAIN = 0, UK_SCREENS };

enum uk_act {
    UK_A_NONE = 0,      /* nothing on this screen */
    UK_A_TUNE,          /* tune arg steps (the knob: UHSDR's own dial path) */
    UK_A_TUNE10,        /* tune 10 x arg steps */
    UK_A_TUNE100,       /* tune 100 x arg steps (the stock's fast step) */
    UK_A_NEXT_STEP, UK_A_APPS, UK_A_ENTRY, UK_A_AUTOCALL, UK_A_NEXT_MODE, UK_A_SIDEBAND,
    UK_A_PANEL, UK_A_NEXT_FILTER, UK_A_SWAP_AB, UK_A_COPY_AB, UK_A_VFO_MEM, UK_A_RIT,
    UK_A_NR, UK_A_DISPLAY, UK_A_NR_OFF, UK_A_PA_RANGE, UK_A_TUNER, UK_A_TUNE_TX,
    UK_A_DMR, UK_A_CARRIER, UK_A_METER, UK_A_POWER_OFF,
    /* outcomes of the key state (uk_press), never in a map */
    UK_A_WAKE, UK_A_ENTRY_EDIT, UK_A_ENTRY_CANCEL, UK_A_SET_FREQ, UK_A_BAD_FREQ,
    UK_A_LIST_ROW, UK_A_SET_BAND, UK_A_CLOSE,
    UK_A_PANEL_ROW,     /* a panel's row moved: arg the row */
    UK_A_PANEL_SET,     /* a panel's value changed: arg the row, the value in uk_state_t.val */
    UK_ACTS
};
enum uk_panel {
    UK_P_NONE = 0, UK_P_BAND, UK_P_CW, UK_P_SPLIT, UK_P_CTCSS, UK_P_AF, UK_P_RF, UK_P_USBA,
    UK_P_RIT, UK_P_SPAN, UK_P_DSP, UK_P_PA, UK_PANELS
};

typedef struct {
    uint8_t s, l;          /* uk_act, short and long */
    uint8_t sp, lp;        /* the uk_panel UK_A_PANEL opens */
    uint8_t ltx;           /* long transmits: never acted on in this image */
    uint8_t stock;         /* 1: the job is the stock's; 0: the mockup's where the stock is silent */
} uk_entry_t;
/* NULL for a screen or key out of range. */
const uk_entry_t *uk_map(unsigned screen, unsigned key);

/* Stock key code (firmware/keys) to key, UK_KEYS for none; *arg gets the digit, or the
 * way for the arrows (+1 up and right, -1 down and left). The encoder push shares code
 * 10 with MENU (keys_map.c), so code 10 is the knob press: in the band list and the typed
 * frequency the two do the same, and on the main screen MENU short has no job. */
unsigned uk_key_of_code(uint8_t code, int *arg);

/* Who has the keys: the main screen (our map), channel mode, UHSDR's menu while the key
 * that opened it is still down, and UHSDR's menu after. */
enum { UK_S_MAIN, UK_S_CHAN, UK_S_OPENING, UK_S_UHSDR };
/* The one handler a key event goes to. */
enum { UK_R_NONE, UK_R_OURS, UK_R_CHAN, UK_R_UHSDR };
/* The stock codes channel mode acts on (pmr171_chanui_glue.c). */
uint32_t uk_chan_codes(void);
/* Each key event, short (is_long 0) or long, goes to exactly one handler. uhsdr_codes is
 * the codes UHSDR has a button for. On the main screen our map has every key but AF held,
 * which opens channel mode, as the stock's does. */
unsigned uk_route(unsigned who, uint8_t code, int is_long, uint32_t uhsdr_codes);
/* The held codes UHSDR may see as its buttons, for both its button and its raw key reads:
 * none on the main screen or in UHSDR's menu, which gets our keys (uk_menu_key). */
uint32_t uk_uhsdr_mask(unsigned who, uint32_t uhsdr_codes);

/* UHSDR's menu while it has the keys (until ui-apps): the knob and up/down move between
 * rows, left/right change the value (on a group, open or close it), the knob press is
 * right, and MENU or the knob press held (code 10, shared) closes the menu. */
enum { UK_M_NONE = 0, UK_M_ROW, UK_M_VALUE, UK_M_CLOSE };
/* *d: rows to move (+ down) or value steps (+ up). */
unsigned uk_menu_key(unsigned key, int is_long, int arg, int *d);

typedef struct { const char *name; uint32_t hz, lo, hi; } uk_band_t;
extern const uk_band_t uk_bands[];
extern const unsigned uk_band_count;
/* The bands whose edges lie inside [lo, hi] (the model's tuning limits): their indexes
 * into idx, at most max; returns the count. */
unsigned uk_band_list(uint32_t lo, uint32_t hi, uint8_t *idx, unsigned max);

/* The mode a band starts in when its band memory holds none (a band the owner has used
 * keeps the mode last set there: UHSDR's band memory). The stock's per-band choice is
 * not traced (docs/stock-firmware.md: LSB after a settings reset), so: LSB below 10 MHz,
 * USB above, FM on 2 m and 70 cm. Rows keyed by model identity (0-7) and board variant
 * A as rxp_row is; the PMR-171's rows stand in for every model until others are traced. */
enum { UK_BM_LSB, UK_BM_USB, UK_BM_FM };
#define UK_BM_ANY 0xFFu
typedef struct { uint8_t model, a; uint32_t lo, hi; uint8_t mode; } uk_bmode_row_t;
extern const uk_bmode_row_t uk_bmode_rows[];
extern const unsigned uk_bmode_row_count;
/* The mode for hz: of the rows whose range holds hz, an exact (model, a) match first,
 * then the model's any-A row, then an every-model row; the first in the table at equal rank. */
uint8_t uk_band_mode(uint8_t model, uint8_t a, uint32_t hz);

#define UK_STEPS 7u
extern const uint32_t uk_steps[UK_STEPS];   /* 1 Hz to 1 MHz, as the mockup's STEPS */
/* The step index for hz, or -1. */
int uk_step_index(uint32_t hz);

/* The quick panels, as the mockup's POP: each row a number or a set of choices, with
 * the receive-panel control behind it (firmware/rxpanel, cwpanel), or none: then the
 * value is stored here only and drawn marked. A bound row's range and step are
 * rxpanel's or cwpanel's (test_uikeys holds them equal); the glue loads its value from
 * UHSDR when the panel opens and applies it on each change. */
enum { UK_SRC_NONE = 0, UK_SRC_RX, UK_SRC_CW };
#define UK_ROWS_MAX 6u
typedef struct {
    const char *label, *unit;
    const char *const *opt;            /* the choices' names, NULL for a number */
    int16_t lo, hi, step, def, add;    /* a number is shown as value + add */
    uint8_t wrap, src, ctl;            /* ctl: the rxp_ctl_t or cwp_ctl_t for src */
} uk_row_t;
typedef struct { const char *title; uint8_t key, nrows; uk_row_t row[UK_ROWS_MAX]; } uk_panel_t;
/* NULL for UK_P_NONE, the band list and the split screen, which have no rows. */
const uk_panel_t *uk_panel(unsigned panel);
/* A row's value as the panel shows it, the unit included. */
void uk_row_text(const uk_row_t *r, int32_t v, char *buf, size_t n);

typedef struct { const char *key, *what; } uk_pair_t;

#define UK_BAR_MS     5000u   /* the key line stays this long after a key */
#define UK_ENTRY_MAX  8u      /* digits typed, the point not counted */
#define UK_LIST_MAX   24u

typedef struct {
    uint8_t screen, step, panel, row, asleep, bar_always, entry_on;
    uint8_t nb, band[UK_LIST_MAX];  /* the band list shown: indexes into uk_bands */
    char entry[UK_ENTRY_MAX + 2];
    uint32_t bar_ms;                /* the key line's time left */
    uint32_t lo, hi;                /* tuning limits */
    uint32_t hz_now;                /* the frequency heard, set by the glue before a press */
    const char *msg;                /* shown on the key line instead of the keys, or NULL */
    int16_t val[UK_PANELS][UK_ROWS_MAX];  /* each panel row's value */
} uk_state_t;

typedef struct {
    uint8_t act, panel;
    uint8_t tx;      /* the key's job transmits: nothing was done */
    uint8_t closed;  /* 1: the band list closed, 2: the typed frequency closed, 3: a panel closed */
    int32_t arg;
    uint32_t hz;     /* UK_A_SET_FREQ, UK_A_SET_BAND */
} uk_out_t;

void uk_init(uk_state_t *s, uint32_t lo, uint32_t hi);
/* One key: short (is_long 0) or long. arg as uk_key_of_code, or the knob's detents. */
uk_out_t uk_press(uk_state_t *s, unsigned key, int is_long, int arg);
/* The key line's pairs for the screen and list or entry shown. */
size_t uk_bar(const uk_state_t *s, const uk_pair_t **out);
/* 1 while the key line shows: UK_BAR_MS after a key, or always when set (SET). */
int uk_bar_on(const uk_state_t *s);
void uk_tick(uk_state_t *s, uint32_t dt_ms);
/* One step (dir > 0 up, any count) of a panel row from v: a choice wraps, a number
 * stops at its ends (PA's power at 5 W on the L range). */
int32_t uk_row_step(const uk_state_t *s, unsigned panel, unsigned row, int32_t v, int dir);
/* A typed kHz value ("7074", "14074.5") in Hz, 0 if not a number. */
uint32_t uk_entry_hz(const char *e);

#define UK_MSG_TX   "Sends: off in this receive-only image"
#define UK_MSG_NONE "Nothing on this key here"
#define UK_MSG_STORED "* Stored only: nothing uses it in this image yet"

#endif
