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

enum ua_view { UA_V_NONE = 0, UA_V_APPS, UA_V_SET, UA_V_LINKS, UA_V_SWR, UA_V_APP, UA_V_LINKED, UA_V_KEYS };

/* What an app opens: one of our screens, or the vApp page that says it isn't built. */
enum ua_kind { UA_K_NOT_BUILT = 0, UA_K_SET, UA_K_LINKS, UA_K_SWR, UA_K_KEYS };
typedef struct { const char *name, *code, *what; uint8_t kind; } ua_app_t;
#define UA_APPS      13u
#define UA_PER_PAGE  12u
extern const ua_app_t ua_apps[UA_APPS];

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

/* The SET rows, in the mockup's order (SETR). */
enum ua_row_id {
    UA_R_BRIGHT = 0, UA_R_SLEEP, UA_R_KEYLABELS, UA_R_LAYOUT, UA_R_BEEP, UA_R_STEP, UA_R_LINKED,
    UA_R_APPS, UA_R_TXLOCK, UA_R_TXRANGE, UA_R_REGION, UA_R_CLOCK,
    UA_R_CWKEYER, UA_R_SCAN_RANGE, UA_R_SCAN_FROM, UA_R_SCAN_TO, UA_R_SCAN_ON_SIG, UA_R_SCAN_WAIT,
    UA_R_SCAN_TIME, UA_R_SCAN_LEVEL, UA_R_SCAN_PRIO, UA_R_FWUPDATE, UA_SET_ROWS
};
typedef struct {
    const char *label;
    const char *const *opt;   /* the choices' names, NULL for a number */
    int16_t lo, hi;           /* stored range */
    uint8_t rev;              /* 1: shown as hi - stored (brightness: 0 is brightest) */
    uint8_t mul;              /* a number shown as value x mul */
    const char *unit, *zero;  /* the number's unit; zero's text ("off"), or NULL */
    uint8_t stored_only;      /* nothing in this image acts on it yet: drawn with " *" */
    const char *help;
    const char *const *helps; /* one help per choice, or NULL */
} ua_row_t;
extern const ua_row_t ua_rows[UA_SET_ROWS];
/* The SET rows UHSDR's menu shows as items, in the order of the fork's CONFIG_PMR171_KEY_LABELS to
 * _TUNE_STEP (ui_menu_internal.h), so the web app reaches them; each the SET row's range and text. */
#define UA_MENU_ROWS 5u
extern const uint8_t ua_menu_rows[UA_MENU_ROWS];
int32_t ua_menu_row_default(unsigned row);   /* the stored default (ui_configuration.c): 100 Hz for the step, else lo */

/* Each row's value by row (the glue maps a row to its id and variable). */
typedef struct {
    int32_t (*get)(void *ctx, unsigned row);
    int     (*set)(void *ctx, unsigned row, int32_t v);   /* 0 done, else refused (message in ua_state_t.msg) */
    void *ctx;
} ua_io_t;

/* The value's text as SET shows it. */
void ua_row_text(unsigned row, int32_t stored, char *buf, size_t n);
/* One change (dir > 0 up as shown): a choice wraps, a number stops at its ends. */
int32_t ua_row_step(unsigned row, int32_t stored, int dir);
/* A stored value forced into the row's range. */
int32_t ua_row_clamp(unsigned row, int32_t v);
const char *ua_row_help(unsigned row, int32_t stored);

/* The links, as the glue reads them from the link code (port 0 USB, 1 Bluetooth). */
#define UA_L_UP      1u   /* a session (HELLO) */
#define UA_L_CONTROL 2u   /* holds control */
#define UA_L_ASKING  4u   /* the accept prompt is up for it */
typedef struct { uint8_t bits[2]; uint8_t mic_asking; } ua_links_t;
/* -1 no port in control, else the port. */
int ua_links_holder(const ua_links_t *l);

typedef struct {
    uint8_t view, app, row;
    uint8_t linked_seen;     /* the linked view was dismissed for this hold of control */
    uint8_t keys_page;       /* Keys: keyscreen's page as the glue last set it, 0 the slot list */
    uint32_t band_lo, band_hi, mk;   /* VSWR: the band's edges and the marker's offset */
    const char *msg;         /* the bottom line's message, or NULL */
} ua_state_t;

enum ua_act {
    UA_A_NONE = 0,
    UA_A_DRAW,       /* the view changed: draw it whole */
    UA_A_SEL,        /* apps: the selection moved, arg the old app */
    UA_A_ROW,        /* SET: the row moved, arg the old row */
    UA_A_VALUE,      /* SET: the row's value changed, arg the row */
    UA_A_HOME,       /* back to the home screen */
    UA_A_PASS,       /* the linked view closed: the key does its main-screen job too */
    UA_A_MARKER,     /* VSWR: the marker moved */
    UA_A_ALLOW,      /* links: the link code's accept key (it checks the press) */
    UA_A_REFUSE,     /* links: the link code's refuse or take-back key */
    UA_A_UHSDR_MENU, /* apps: key 0 opens UHSDR's own menu (every setting not on SET yet) */
    UA_A_MSG,        /* only the bottom line's message changed */
    UA_A_CW_PANEL,   /* SET's CW keyer row: the CW keyer panel over the home screen */
    UA_A_KEYS,       /* Keys: the glue hands the key to firmware/keyscreen */
    UA_A_FWUPDATE    /* SET's firmware update row: the glue asks for the confirm (firmware/fwupdate) */
};
typedef struct { uint8_t act, tx; int32_t arg; } ua_out_t;

void ua_init(ua_state_t *s);
void ua_open_apps(ua_state_t *s);
/* The linked view: shown when a port holds control, the Linked view setting is "when
 * linked" (linked_view 0) and the home screen is up; one key dismisses it until the
 * control ends. Returns 1 when the view changed. */
int ua_linked_poll(ua_state_t *s, const ua_links_t *l, int32_t linked_view);
/* One key (uikeys.h's uk_key), short or long. io for SET; keys and args as uk_press. */
ua_out_t ua_press(ua_state_t *s, unsigned key, int is_long, int arg, const ua_io_t *io);

typedef struct { const char *key, *what; } ua_pair_t;
size_t ua_bar(const ua_state_t *s, const ua_pair_t **out);

#define UA_MSG_SWEEP "The sweep transmits: off in this receive-only image"
#define UA_MSG_NONE  "Nothing on this key here"
#define UA_MK_STEP   5000u

#endif
