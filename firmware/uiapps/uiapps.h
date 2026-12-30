/* SPDX-License-Identifier: GPL-3.0-or-later
 * uiapps: the screens behind the apps grid, as the screen mockup has them
 * (docs/screen-mockup.html: vApps, vSet, vLinks, vSwr, vLinked, vApp and their key maps
 * APK, SETK, LNK, SWK, APPK). Portable C11 with no hardware deps: the glue draws and
 * applies the actions, and reads and sets each SET row through ua_io_t by its config id.
 *
 * Nothing here transmits. The VSWR sweep and the apps that send are not reached in a
 * receive-only image; TX lock and TX range only change the values firmware/txpolicy reads.
 */
#ifndef UIAPPS_H
#define UIAPPS_H

#include <stddef.h>
#include <stdint.h>
#include "settings.h"

enum ua_view { UA_V_NONE = 0, UA_V_APPS, UA_V_SET, UA_V_LINKS, UA_V_SWR, UA_V_APP, UA_V_LINKED, UA_V_KEYS, UA_V_SETPAGE, UA_V_ABOUT, UA_V_GPS, UA_V_HOP, UA_V_APRS, UA_V_ACALL, UA_V_FM, UA_V_MUSIC, UA_V_KEYER };

/* What an app opens: one of our screens, or the vApp page that says it isn't built. */
enum ua_kind { UA_K_NOT_BUILT = 0, UA_K_SET, UA_K_LINKS, UA_K_SWR, UA_K_KEYS, UA_K_ABOUT, UA_K_GPS, UA_K_FT8, UA_K_TEXT, UA_K_HOP, UA_K_APRS, UA_K_ACALL, UA_K_FM, UA_K_MUSIC, UA_K_KEYER };
typedef struct { const char *name, *code, *what; uint8_t kind; } ua_app_t;
#define UA_APPS      15u
#define UA_PER_PAGE  12u
extern const ua_app_t ua_apps[UA_APPS];
/* dead-settings-3: Apps shown (551). 0 shows the apps in their own order; 1 puts the used ones first, by a use count
 * kept in the store (ids 819-825 and 991, two 8-bit counts a word), so the order survives a restart. A slot is a place on
 * the apps screen; ua_state_t.app stays the app's own index. */
#define UA_USE_WORDS 8u
extern uint8_t ua_apps_order;
extern uint16_t ua_app_use[UA_USE_WORDS];
unsigned ua_use_count(unsigned app);
void ua_use_note(unsigned app);      /* one more use; a full count halves every count first */
unsigned ua_slot_of(unsigned app);   /* where the app shows */
unsigned ua_app_at(unsigned slot);   /* the app a slot shows */

/* Config ids (UHSDR's EEPROM_* numbers; the glue asserts they match). 0: held in RAM only. */
#define UA_ID_BACKLIGHT    497u   /* EEPROM_PMR171_BACKLIGHT, 0-5 stored, 0 brightest */
#define UA_ID_SLEEP        177u   /* EEPROM_LCD_BLANKING_CONFIG: AUTO-SLEEP, 0-15, 10 s a unit */
#define UA_ID_KEY_LABELS   549u   /* new: 0 hide after 5 s, 1 always on */
#define UA_ID_LINKED_VIEW  550u   /* new: 0 when linked, 1 never */
#define UA_ID_APPS_ORDER   551u   /* new: 0 all, 1 used ones first (stored only) */
#define UA_ID_CLOCK        552u   /* new: 0 from GPS, 1 from the laptop, 2 set by hand */
#define UA_ID_FIRST_NEW    549u
#define UA_ID_END          553u   /* the MODE key's press list (UK_ID_MODE_KEYS) is 553 */
/* The scan settings (keys-1b); the stop level is the older EEPROM_PMR171_SCAN_SLEVEL. */
#define UA_ID_SCAN_RANGE   554u   /* new: 0 the band, 1 between two channels, 2 the channels list */
#define UA_ID_SCAN_FROM    555u   /* new: the range's first channel, 1-1000 */
#define UA_ID_SCAN_TO      556u   /* new: the range's last channel, 1-1000 */
#define UA_ID_SCAN_ON_SIG  557u   /* new: scan_resume: 0 wait until it drops, 1 stay a while, 2 stop */
#define UA_ID_SCAN_WAIT    558u   /* new: seconds after a signal drops, 1-10 */
#define UA_ID_SCAN_TIME    559u   /* new: seconds on a signal, 1-30 */
#define UA_ID_SCAN_PRIO    560u   /* new: the priority channel, 0 off */
#define UA_ID_SCAN_LEVEL   491u   /* EEPROM_PMR171_SCAN_SLEVEL: S1-S15 */
#define UA_ID_SCAN_FIRST   554u
#define UA_ID_SCAN_END     561u   /* EEPROM_FIRST_UNUSED after keys-1b */
#define UA_ID_LAYOUT       561u   /* new: the main view's layout, 0-4 (mainview.h mv_disp), also NR hold; 562 is the first unused */

/* The SET rows UHSDR's menu shows as items, in the order of the fork's CONFIG_PMR171_KEY_LABELS to
 * _TUNE_STEP (ui_menu_internal.h), so the web app reaches them; each the SET row's range and text (settings.h ST_R_*). */
#define UA_MENU_ROWS 5u
extern const uint16_t ua_menu_rows[UA_MENU_ROWS];
int32_t ua_menu_row_default(unsigned row);   /* the stored default (ui_configuration.c): 100 Hz for the step, else lo */

/* Each setting's value by its row in st_table (the glue maps a row to its variable). */
typedef struct {
    int32_t (*get)(void *ctx, unsigned row);
    int     (*set)(void *ctx, unsigned row, int32_t v);   /* 0 done, else refused (message in ua_state_t.msg) */
    void *ctx;
    int     (*text_set)(void *ctx, unsigned row, const char *t);   /* a text row: as set; NULL, none edits */
} ua_io_t;

/* The value's text as the Settings page shows it (UHSDR's menu items use it). */
void ua_row_text(unsigned row, int32_t stored, char *buf, size_t n);

/* The links, as the glue reads them from the link code (port 0 USB, 1 Bluetooth). */
#define UA_L_UP      1u   /* a session (HELLO) */
#define UA_L_CONTROL 2u   /* holds control */
#define UA_L_ASKING  4u   /* the accept prompt is up for it */
typedef struct { uint8_t bits[2]; uint8_t mic_asking; } ua_links_t;
/* -1 no port in control, else the port. */
int ua_links_holder(const ua_links_t *l);

typedef struct {
    uint8_t view, app;
    uint16_t row;             /* row: Settings, the picked row on the group's page (apps-join: 16 bits, as the table's indices) */
    uint8_t group, model;     /* Settings: the picked group (0-11); the model (settings.h ST_M_*) */
    uint8_t store_closed;     /* Settings: Reset store offered (the glue sets it): 1 closed, 2 another build's store (store-asks 3), 3 not moved (fix-123-1), 4 damaged with a good copy kept (store-next-4), 5 damaged with none of ours (store-next-7) */
    uint8_t edit, typing;     /* Settings: editing the row; digits typed into a number */
    int32_t undo, typed;      /* the value from before the edit; the number typed so far */
    uint8_t linked_seen;     /* the linked view was dismissed for this hold of control */
    uint8_t keys_page;       /* Keys: keyscreen's page as the glue last set it, 0 the slot list */
    uint32_t band_lo, band_hi, mk;   /* VSWR: the band's edges and the marker's offset */
    const char *msg;         /* the bottom line's message, or NULL */
    char text[ST_TEXT_MAX + 1];   /* Settings: a text row's edit, set only when kept */
    uint8_t tpos;            /* the text entry's place in it */
    uint8_t about_top;       /* About: the first list row shown */
    uint8_t about_sel;       /* About: the picked row (the highlight); the list scrolls so it is shown */
    uint8_t acl_row;         /* A-CALL: the field the knob changes, UA_ACL_R_* */
    uint8_t acl_edit;        /* A-CALL: a slot's text entry is open (acall-2; the glue runs t9 and clears it) */
    uint8_t aprs_view;       /* APRS: UA_APRS_LIST, _DETAIL or _MSGS */
    uint8_t aprs_sel, aprs_top;   /* APRS: the station picked (newest first), the first message shown */
    uint8_t aprs_n, aprs_m;  /* APRS: the stations and messages held, set by the glue before each key */
} ua_state_t;

/* A text row's edit as shown: the character at the entry's place in brackets, "[_]" past the end. */
void ua_text_shown(const ua_state_t *s, char *buf, size_t n);
int ua_text_open(const ua_state_t *s);   /* a text row's edit or an A-CALL slot's is open: it takes UK_CHAR */

enum ua_act {
    UA_A_NONE = 0,
    UA_A_DRAW,       /* the view changed: draw it whole */
    UA_A_SEL,        /* apps: the selection moved, arg the old app */
    UA_A_ROW,        /* Settings: the group or the row moved, arg the old one */
    UA_A_VALUE,      /* Settings: the row's value or its edit changed, arg the row on the page */
    UA_A_HOME,       /* back to the home screen */
    UA_A_PASS,       /* the linked view closed: the key does its main-screen job too */
    UA_A_MARKER,     /* VSWR: the marker moved */
    UA_A_ALLOW,      /* links: the link code's accept key (it checks the press) */
    UA_A_REFUSE,     /* links: the link code's refuse or take-back key */
    UA_A_MSG,        /* only the bottom line's message changed */
    UA_A_CW_PANEL,   /* SET's CW keyer row: the CW keyer panel over the home screen */
    UA_A_KEYS,       /* Keys: the glue hands the key to firmware/keyscreen */
    UA_A_FWUPDATE,   /* SET's firmware update row: the glue asks for the confirm (firmware/fwupdate) */
    UA_A_FT8,        /* the FT8 tile: the glue sets FT8 and the band's FT8 dial; the mode's own screen opens */
    UA_A_TEXT,       /* the TEXT tile: the glue sets the last text mode (ua_text_mode); its own text screen opens */
    UA_A_HOP         /* HFSS: arg UA_HOP_ON turns hopping on or off, UA_HOP_SET picks the other hop set (the glue
                      * changes the Hop rows as UHSDR's menu and SET_VALUE do, then restarts the hop: Pmr171Hop_Ui) */
    , UA_A_ACALL     /* A-CALL: arg UA_ACL_SEND + slot, UA_ACL_UP or _DOWN (the field acl_row), UA_ACL_ROW (acl_row
                      * moved), UA_ACL_KEY (another key): the glue ends a run on any of them first (firmware/acall) */
    , UA_A_FM        /* RADIO: arg fa_pack(fa_key(...)); the glue applies it (fmapp.h) */
    , UA_A_MUSIC     /* MUSIC: arg mu_pack(mu_key(...)); the glue applies it (musicapp.h) */
    , UA_A_KEYER     /* KEYER: arg ka_pack(ka_key(...)), every key: the glue applies it with ka_step (keyerapp.h) */
    , UA_A_ACT       /* settings-g11: SET's other action rows, arg the table row: the glue does it (a replacing one asks once more) */
    , UA_A_RESETSTORE  /* store-v2-fix-4: SET's Reset store row (only while the store is closed): the glue asks for the confirm */
};
/* A-CALL: the fields the knob changes: the mode, COUNT, DELAY, then each slot's enable */
enum { UA_ACL_R_MODE = 0, UA_ACL_R_COUNT, UA_ACL_R_DELAY, UA_ACL_R_ON1, UA_ACL_ROWS = UA_ACL_R_ON1 + 8 };
enum { UA_ACL_SEND = 0x10, UA_ACL_UP = 0x20, UA_ACL_DOWN, UA_ACL_ROW, UA_ACL_KEY,
       UA_ACL_EDIT, UA_ACL_SAVE, UA_ACL_CANCEL,   /* acall-2: the picked slot's text entry: open, set, leave as it was */
       UA_ACL_CHAR = 0x100,                       /* + a USB keyboard's character */
       UA_ACL_T9 = 0x30 };                        /* + a t9 key (t9.h): 0-9, then NEXT, ACCEPT, DEL, MODE, PHRASE */
enum { UA_T9_NEXT = 10, UA_T9_ACCEPT, UA_T9_DEL, UA_T9_MODE, UA_T9_PHRASE };
typedef struct { uint8_t act, tx; int32_t arg; } ua_out_t;

void ua_init(ua_state_t *s);
void ua_open_apps(ua_state_t *s);
/* dead-keys: opens the app of this kind (ua_kind) as its grid tile does: 0, or -1 when none is built */
int ua_open_kind(ua_state_t *s, unsigned kind);
/* The linked view: shown when a port holds control, the Linked view setting is "when
 * linked" (linked_view 0) and the home screen is up; one key dismisses it until the
 * control ends. Returns 1 when the view changed. */
int ua_linked_poll(ua_state_t *s, const ua_links_t *l, int32_t linked_view);   /* linked_view: the setting, 0 never, 1 when linked */
/* linked-off: a page drawn, or the screen cleared, one band of rows a main-loop pass, so no pass blocks the knob */
typedef struct { int16_t row; uint8_t clear; } ua_stage_t;   /* row -1: nothing staged */
void ua_stage_start(ua_stage_t *t, int clear);
int ua_stage_step(ua_stage_t *t, int band, int height, int *y, int *h);   /* 1: draw rows *y..+*h; 2: all drawn, finish; 0: none */
/* One key (uikeys.h's uk_key), short or long. io for SET; keys and args as uk_press. */
/* Settings: the rows of the picked group, in order (table rows): their count. */
unsigned ua_set_rows(const ua_state_t *s, uint16_t *out);
/* store-v2-fix-4: Reset store's question, drawn by the glue like the firmware update's */
#define UA_RS_LINES 3u
extern const char ua_rs_title[], ua_rs_yes[], ua_rs_refused[], ua_rs_going[];
extern const char *const ua_rs_lines[UA_RS_LINES];
extern const char *const ua_rs_other[UA_RS_LINES];   /* store-asks 3: store_closed 2, another build's store */
extern const char *const ua_rs_moved[UA_RS_LINES];   /* fix-123-1 1: store_closed 3, not moved */
const char *const *ua_rs_text(unsigned offer, int over);      /* store-next-4: the question's lines for store_closed */
/* Settings: the picked row's table row, or -1 (the group list, or an empty group). */
int ua_set_entry(const ua_state_t *s);
ua_out_t ua_press(ua_state_t *s, unsigned key, int is_long, int arg, const ua_io_t *io);

/* The FT8 tile (app-ft8): the radio as it was before it, so coming back from FT8 puts it back.
 * mode is a uk_mode (UK_MODES: one not in the list), hz the dial before, set the dial the tile left. */
typedef struct { uint8_t on, mode, to; uint32_t hz, set; } ua_ft8_t;   /* to: the mode the tile set (FT8, or TEXT's) */
void ua_ft8_begin(ua_ft8_t *t, unsigned mode, uint32_t hz, uint32_t set);
/* Leaving FT8 (or TEXT's mode), mode_now the uk_mode heard (still t->to when MENU opened the apps) and hz_now the dial.
 * Tuned in FT8 (hz_now not the dial the tile set), or a mode picked: nothing put back, the frequency stays.
 * Else (MENU) the mode and the dial go back. *mode UK_MODES and *hz 0 leave each; 0: nothing to do. */
int ua_ft8_end(ua_ft8_t *t, unsigned mode_now, uint32_t hz_now, unsigned *mode, uint32_t *hz);
/* fix-359-2: asked before ua_ft8_end: 1 when a mode was picked on the dial the tile moved to, which stays: the screen says so. */
int ua_ft8_stays(const ua_ft8_t *t, unsigned mode_now, uint32_t hz_now);
/* The TEXT tile (app-text): the text mode it sets, last (a uk_mode) if CW, RTTY or PSK31, else CW. */
unsigned ua_text_mode(unsigned last);
/* The TEXT tile set mode to, from mode at dial hz (the dial stays): ua_ft8_end puts it back as FT8's. */
void ua_text_begin(ua_ft8_t *t, unsigned to, unsigned mode, uint32_t hz);

typedef struct { const char *key, *what; } ua_pair_t;
size_t ua_bar(const ua_state_t *s, const ua_pair_t **out);

/* About: what the glue reads (the build, the board found, the MCU's id, the calibration), and the rows it shows.
 * The calibration's state, as the glue's Pmr171About_Cal reads it from the import (firmware/eepromcal). */
enum ua_cal { UA_CAL_NOT_RUN = 0, UA_CAL_IMPORTED, UA_CAL_KEPT, UA_CAL_NO_STORE, UA_CAL_STORE_FAILED, UA_CAL_CHECK_FAILED };
typedef struct {
    const char *release, *main_commit, *fork_commit, *built;   /* "" or NULL: not known */
    const char *board;      /* rfp_board_label: NULL when no board was found ("not known") */
    uint32_t uid[3];        /* the MCU's 96-bit unique id, word 0 first */
    uint8_t cal;            /* ua_cal */
    uint16_t first_tx;      /* ua_first_tx_stamp's, 0: none recorded */
} ua_about_t;
#define UA_ABOUT_ROWS   11u
#define UA_ABOUT_SHOWN  8u   /* the rows the body holds below its title */
#define UA_ABOUT_VALUE  40u
/* A picked value too long for its place scrolls sideways: a pause at its start, then one character each
 * UA_ABOUT_STEP_MS (3.3 characters a second), a pause at its end, then it starts again. */
#define UA_ABOUT_STEP_MS  300u
#define UA_ABOUT_PAUSE_MS 1500u
/* How many characters the picked value is shifted left, ms after it was picked; hidden is how many
 * characters are cut off at its start position (0: nothing to scroll, always 0). */
unsigned ua_about_offset(unsigned hidden, uint32_t ms);
typedef struct { const char *label; char value[UA_ABOUT_VALUE]; } ua_about_row_t;
#define UA_ABOUT_URL     "github.com/picocryptfan/openpmr"
#define UA_ABOUT_LICENCE "GPL-3.0-or-later; based on UHSDR"
/* The rows, in order (UA_ABOUT_ROWS of them): their count. Runs of spaces become one. */
unsigned ua_about_rows(const ua_about_t *in, ua_about_row_t *out);
/* stock-small M21: the day of the first transmission, kept in 16 bits. The stock stamps the day TX-EN is first turned on
 * and takes the clock as it stands; ours transmits from the start, so it is the first key-up, and a clock never set (before
 * 2026, or no date at all) is kept as "not known", never as a made-up day. Never 0. */
#define UA_FIRST_TX_NO_DATE 1u
uint16_t ua_first_tx_stamp(unsigned year, unsigned month, unsigned day);
void ua_first_tx_text(uint16_t kept, char out[UA_ABOUT_VALUE]);
/* The calibration's source and its state, as the rows say them. */
void ua_about_cal(unsigned cal, const char **source, const char **state);

#define UA_MSG_SWEEP "The sweep transmits: off in this receive-only image"
#define UA_MSG_NONE  "Nothing on this key here"
#define UA_MK_STEP   5000u
/* VSWR: the marker's frequency on a chart of lo to hi, a range inside band_lo to band_hi: its place in the band, held to
 * the chart. s->mk stays a whole step and at most one past the chart's end, so every press moves it. */
uint32_t ua_swr_marker(ua_state_t *s, uint32_t lo, uint32_t hi);

/* GPS (DIR in the stock): what the screen shows, read once a second by the glue (Pmr171Gps_Screen) */
#define UA_GPS_NODATA_MS   5000u   /* no NMEA line for this long: "No GPS data" */
#define UA_GPS_MOVING_DKMH 30u     /* 3 km/h: at or above it the rose shows the GPS course */
#define UA_GPS_F_POS       0x01u   /* the flags as GPS_F_* in gps/gps.h (the glue checks they match) */
#define UA_GPS_F_ALT       0x02u
#define UA_GPS_F_SPEED     0x04u
#define UA_GPS_F_COURSE    0x08u
#define UA_GPS_F_DATE      0x10u
typedef struct ua_gps {
    uint32_t line_age_ms;          /* since the last NMEA line, good or bad; UINT32_MAX when none yet */
    uint8_t fix, sats, flags;      /* as gps_now leaves them: fix 0 when stale */
    int32_t lat_e7, lon_e7, alt_dm;
    uint16_t speed_dkmh, course_dd;
    uint16_t year;
    uint8_t month, day;
    uint8_t utc_ok;                /* utc_ms holds the clock kept from GPS time */
    uint32_t utc_ms;
    char grid[9];                  /* the locator when a position is held, else empty */
    int8_t sun;                    /* gps_sun's answer for today here (GPS_SUN_*), -1 when not worked out */
    int16_t rise_min, set_min;     /* minutes of the UTC day */
    uint8_t clock_src;             /* UA_ID_CLOCK: 0 from GPS, 1 from the laptop, 2 set by hand */
    uint8_t compass;               /* 1 when the compass module gave a heading (firmware/compass) */
    uint16_t compass_dd;           /* its heading, magnetic, degrees x 10 */
    uint8_t attitude;              /* 1 when pitch_dd and roll_dd hold the module's tilt */
    int16_t pitch_dd, roll_dd;     /* degrees x 10 */
} ua_gps_t;
#define UA_GPS_ROWS 10u
enum { UA_HD_NONE = 0, UA_HD_COURSE, UA_HD_COMPASS };
/* data at all: a line under UA_GPS_NODATA_MS ago */
int ua_gps_data(const ua_gps_t *g);
/* the rose's heading in degrees x 10 into *dd, and where it came from (UA_HD_*):
 * the compass module first, the GPS course (moving) when there is none */
int ua_gps_heading(const ua_gps_t *g, int *dd);
/* the caption under the rose for heading source hd: "Compass", "GPS course" or
 * "No compass", then " P+2 R-1" (pitch and roll, whole degrees) when attitude is set */
void ua_gps_caption(const ua_gps_t *g, int hd, char *out, size_t n);
/* the rows, in order (UA_GPS_ROWS of them): status, latitude, longitude, height, speed, heading, UTC, time from, sunrise, sunset */
unsigned ua_gps_rows(const ua_gps_t *g, ua_about_row_t *out);

/* HFSS (frequency hopping, kept from the stock): what the screen shows, read by the glue (Pmr171Hop_Screen)
 * twice a second. Sync and source numbered as hopsync's hs_state and hs_src (the glue checks they match). */
enum { UA_HOP_ON = 0, UA_HOP_SET = 1 };
enum { UA_HS_NONE = 0, UA_HS_SYNCED, UA_HS_HOLD, UA_HS_PARKED };
enum { UA_HSRC_NONE = 0, UA_HSRC_GPS, UA_HSRC_APP, UA_HSRC_BURST, UA_HSRC_OWN };
typedef struct ua_hop {
    uint8_t on;                    /* the Hop row */
    uint8_t running;               /* hopping now: the set built, the key read */
    uint8_t set;                   /* the Hop set row: 0 range, 1 memories */
    uint16_t n;                    /* the running set's channels; 0 when not running (worked out from the rows) */
    uint32_t start_hz, end_hz;     /* the range as used: the dial and start + 19 steps put in for 0 */
    uint16_t step_khz, mem_first, mem_last;
    uint8_t rate, pattern, time;   /* hops a second; hop_pattern (0 keyed, 1 stock); hop_time (0 auto, 1 GPS, 2 bursts) */
    uint8_t key_slot, key_ok;      /* the Crypt key's slot (1-4), and a key in it */
    uint16_t key_id;               /* the key's id (never the key) */
    uint8_t sync, src;             /* UA_HS_*, UA_HSRC_* of the hop clock now */
    uint8_t parked;                /* on the rendezvous channel: no trusted time */
    uint16_t ch;                   /* the current hop: its index in the set (0 first) */
    uint32_t hz;                   /* and its channel's frequency; 0 none yet */
    uint32_t refused;              /* TX hops refused since the start */
    const char *note;              /* why the last start was refused (Pmr171Hop_Note), or NULL */
} ua_hop_t;
#define UA_HOP_ROWS 9u
/* The set's channel count: the running set's, else the rows' (range: (end - start) / step + 1, 0 when end is
 * below start or the step 0; memories: last - first + 1, 0 when last is below first). */
unsigned ua_hop_channels(const ua_hop_t *h);
/* The rows, in order (UA_HOP_ROWS of them): hopping, hop set, channels, rate, pattern, key, sync, time from, now */
unsigned ua_hop_rows(const ua_hop_t *h, ua_about_row_t *out);

/* APRS (receive only): the station list (the knob picks, the press opens its detail, 1 the messages), a station's
 * detail (the knob steps through the stations, the press or MENU back to the list), the messages (the knob scrolls).
 * MENU or the press held goes back to the apps. */
enum { UA_APRS_LIST = 0, UA_APRS_DETAIL, UA_APRS_MSGS };
#define UA_APRS_SHOWN 5u    /* stations on the list's page, and messages on theirs */
/* the first row shown so that sel is on the page */
unsigned ua_aprs_first(unsigned sel, unsigned n);

#endif
