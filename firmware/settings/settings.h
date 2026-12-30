/* SPDX-License-Identifier: GPL-3.0-or-later
 * settings: the Settings app's one table (docs/settings-app.md §3). Each entry a key (the store id of
 * its value, or 0x1000 + n for one with none), its group, kind, flags, range and step, its text and
 * help, and the models it is on. The pages and, later, the link walk it in this order. Defaults stay in
 * the store's descriptor (ui_configuration.c); the table never repeats them. Portable C11.
 *
 * In the PMR-171 image the table lives in flash sectors 8-9 (.bank2_ro.settings), read only from the
 * main loop (the pages and UHSDR's menu items). Its strings are arrays inside it, so none lands in bank 1.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stddef.h>
#include <stdint.h>

#if defined(PMR171_BOARD) && defined(__arm__)
#define ST_BANK2 __attribute__((section(".bank2_ro.settings")))
#else
#define ST_BANK2
#endif

enum st_kind { ST_LIST = 0, ST_NUM, ST_ONOFF, ST_TEXT, ST_ACTION, ST_INFO };

#define ST_F_TX      1u   /* TX-related: amber, refused while transmitting */
#define ST_F_RESTART 2u   /* takes effect after a restart */
#define ST_F_STORED  4u   /* stored only: nothing in this image acts on it yet, drawn with " *" */
#define ST_F_GLUE   32u   /* settings-g11: the value's text from the glue (st_row_text), e.g. a satellite's next pass */
#define ST_F_HIOFF  16u   /* hi shown as the zero text (RX codec gain: 9 is auto) */
#define ST_F_HAND   64u   /* settings-time: shown on the page only while the clock (552) is set by hand */
#define ST_F_REV     8u   /* a number shown as hi - stored (brightness: 0 stored is brightest) */

#define ST_M_PMR171  1u   /* the model mask, as the receive filters are keyed */
#define ST_M_TBR119  2u
#define ST_M_Q900    4u
#define ST_M_ALL     7u
#define ST_MODE_GONE 9        /* "Mode" (ST_R_MODE): the choice that was FreeDV, named "-", stepped over and refused as one past the end */
#define ST_M_NONE    0u   /* a row kept for its store id, on no model's page (decoders-mode: ids 523, 540) */

#define ST_KEY_NONE  0x1000u   /* + n: a setting with no store id of its own */
#define ST_GROUPS    13u
/* st-pack: the rows' text is stored at its own length (const char *); these are the limits it was sized for,
 * each with its NUL, which test_settings enforces: a choice under ST_OPT_W bytes (the glue's text buffers),
 * a help under ST_HELP_W, a label, unit and zero text under ST_LABEL_W, ST_UNIT_W and ST_ZERO_W. */
#define ST_OPT_W     24u
#define ST_HELP_W    120u
#define ST_LABEL_W   24u
#define ST_UNIT_W    5u
#define ST_ZERO_W    8u
#define ST_LABEL_PX  180       /* a label's room in P171_FONT_16 */
#define ST_HELP_PX   308       /* the help's line in P171_FONT_14, 3 lines */
#define ST_HELP_LINES 3u

typedef const char *st_opt_t;       /* a choice's name; a list ends with "" */
typedef const char *st_help_t;

typedef struct {
    uint16_t key;
    uint8_t group;                  /* 0-12: Display ... System, A-CALL, Broadcast FM */
    uint8_t kind, flags, models;
    uint8_t mul;                    /* a number shown as value x mul */
    int32_t lo, hi, step;           /* stored range; the knob's step (int32: the CW threshold runs to 50000) */
    const char *label, *unit, *zero;   /* never NULL; zero: the text for 0 shown ("off"), or "" */
    const st_opt_t *opt;            /* choices from lo, or NULL for a number */
    const st_help_t *helps;         /* one help per choice, or NULL */
    st_help_t help;
} st_entry_t;

typedef struct { char name[20]; char desc[64]; } st_group_t;

/* The rows, in the table's order: by group, then as the group's page shows them. */
/* menu-out-fix-7: ST_R_TXUI_SW to ST_R_CAT_SANDBOX, one bit each of FLAGS1, FLAGS2 or EXPFLAGS1 */
enum st_row {
    ST_R_BRIGHT = 0, ST_R_SLEEP, ST_R_KEYLABELS, ST_R_LINKED, ST_R_LAYOUT, ST_R_APPS,    /* 1 Display */
    ST_R_KEYLED, ST_R_LEDLVL, ST_R_DBM, ST_R_SPEC_SPEED, ST_R_WF_SPEED, ST_R_WF_COLOURS, ST_R_METER, ST_R_SCOPE_FILT, ST_R_SCOPE_AGC, ST_R_WF_CONTRAST, ST_R_WF_STEP, ST_R_TXLINE_COL, ST_R_SM_ATTACK, ST_R_SM_DECAY, ST_R_TX_METER, ST_R_TXUI_SW,   /* menu-out-fix-5 */
    ST_R_BEEP, ST_R_BEEP_HZ, ST_R_AF_VOL, ST_R_VOL_MAX, ST_R_HVOL, ST_R_LINEOUT, ST_R_BASS, ST_R_TREBLE,    /* 2 Sound */
    ST_R_EQ500, ST_R_EQ1K, ST_R_EQ2K, ST_R_BT_VOL, ST_R_BT_MIC, ST_R_BT_MUSIC,
    ST_R_TXLOCK, ST_R_TXRANGE, ST_R_REGION, ST_R_SWR,                                  /* 3 Transmit */
    ST_R_WATT, ST_R_PA_TEMP, ST_R_PA_THROTTLE, ST_R_METER_SCALE, ST_R_PWR_W, ST_R_PWR_PCT, ST_R_PWR_BY, ST_R_SPUR_TX,
#ifdef PMR171_DEV_BIAS
    ST_R_DEV_BIAS,   /* bias-offset: the firmware-pmr171-devbias test image only */
#endif
    ST_R_PT_SLOT, ST_R_PT_POINT, ST_R_PT_STEP, ST_R_PT_WATTS, ST_R_PT_SAVE, ST_R_TOT, ST_R_TUNE_PWR, ST_R_MIC_SRC, ST_R_MIC_GAIN, ST_R_LINE_GAIN, ST_R_TX_COMP,
    ST_R_TX_BASS, ST_R_TX_TREBLE, ST_R_TX_EQ500, ST_R_TX_EQ1K, ST_R_TX_EQ2K, ST_R_VOX, ST_R_VOX_LEVEL, ST_R_MIC_TYPE, ST_R_TX_FILTER, ST_R_SSB_TXF, ST_R_AM_TXF, ST_R_MUTE_LO_TX,   /* menu-out-fix-5 */
    ST_R_STEP, ST_R_RF_GAIN, ST_R_PREAMP, ST_R_AGC, ST_R_AGC_THRESH, ST_R_NB_ON, ST_R_NB, ST_R_NB_TIME, ST_R_DSP_MODE, ST_R_NR, ST_R_NR_TYPE, ST_R_LMS_GAIN,   /* 4 Receive */
    ST_R_NOTCH_F, ST_R_NOTCH_W, ST_R_EDGE_SSB_LO, ST_R_EDGE_SSB_HI, ST_R_EDGE_CW_LO, ST_R_EDGE_CW_HI, ST_R_BAND_PULL, ST_R_CHAN_LEVELS, ST_R_OOB_KEEP,
    ST_R_RX_MODEL, ST_R_AGC_HANG, ST_R_AGC_SLOPE, ST_R_AGC_DEC0, ST_R_AGC_DEC1, ST_R_AGC_DEC2, ST_R_AGC_DEC3, ST_R_AGC_DEC4, ST_R_AGC_HANG_DEC, ST_R_NOTCH_MU, ST_R_SAM_RANGE, ST_R_SAM_ZETA, ST_R_SAM_BW, ST_R_SAM_FADE, ST_R_DYN_TUNE, ST_R_DYN_SMOOTH,   /* menu-out-fix-2 */
    ST_R_CWKEYER, ST_R_CW_SPEED, ST_R_CW_KEYER_MODE, ST_R_CW_WEIGHT, ST_R_CW_PITCH, ST_R_CW_ST_GAIN,   /* 5 Modes */
    ST_R_CW_PADDLE_REV, ST_R_CW_DELAY, ST_R_CW_DECODER, ST_R_CW_THRESH, ST_R_FM_SQL, ST_R_RX_SQL, ST_R_FM_DEV, ST_R_FM_TONE_TX, ST_R_FM_TONE_RX, ST_R_FM_BURST, ST_R_FM_BURST_T,
    ST_R_CW_PRACTICE, ST_R_CW_BREAKIN,   /* settings-move-8 */
    ST_R_FT8, ST_R_FT8_WD, ST_R_OLIVIA_PAIR, ST_R_OLIVIA_CENTRE, ST_R_DECODER, ST_R_MODE, ST_R_WEFAX_LPM, ST_R_WEFAX_IOC,   /* settings-move-7 */
    ST_R_FT8_STATION,   /* settings-move-8: a text row */
    ST_R_JS8_INFO,      /* js8-keypad: a text row, 997-1011 */
    ST_R_JS8_ALL,       /* js8-all-speeds */
    ST_R_CW_OFFSET, ST_R_BEACON_ON, ST_R_BEACON_MODE, ST_R_BEACON_DOT, ST_R_KOCH_ON, ST_R_KOCH_LESSON, ST_R_KOCH_WPM, ST_R_KOCH_EFF, ST_R_LSB_USB, ST_R_CW_BLOCK, ST_R_AM_ON, ST_R_CW_ON, ST_R_DIGI_ON, ST_R_CWD_NOISE, ST_R_CWD_SPIKE, ST_R_CWD_3G, ST_R_CWD_SNAP, ST_R_CWD_LED, ST_R_FM_MODE_ON, ST_R_SAM_ON,   /* menu-out-fix, menu-out-fix-5 */
    ST_R_SCAN_RANGE, ST_R_SCAN_FROM, ST_R_SCAN_TO, ST_R_SCAN_ON_SIG, ST_R_SCAN_WAIT,   /* 6 Scan */
    ST_R_SCAN_TIME, ST_R_SCAN_LEVEL, ST_R_SCAN_PRIO,
    ST_R_CLOCK, ST_R_SECS, ST_R_DST, ST_R_TZ, ST_R_TIME_H, ST_R_TIME_M, ST_R_TIME_S, ST_R_GPS, ST_R_GPS_CLOCK, ST_R_GPS_GRID, ST_R_GPS_OUT, ST_R_APRS_INT, ST_R_APRS_SSID, ST_R_APRS_PATH, ST_R_APRS_SYM, ST_R_KISS,                                                                      /* 7 Position and time */
    ST_R_USB_SDR, ST_R_RS232, ST_R_PTT_RTS, ST_R_CAT_SANDBOX, ST_R_USB_CONTROL,                                            /* 8 Links (settings-g89) */
    ST_R_FAN_TEMP, ST_R_FAN_AUTO, ST_R_TUNER_ON, ST_R_TUNER_AUTO, ST_R_TUNER_ACCEPT, ST_R_TUNE_HOLD, ST_R_OUT_NEEDS, ST_R_TUNER_SEARCH,    /* 9 Radio (settings-g89) */
    ST_R_TUNER_TIME, ST_R_TUNER_STEPS, ST_R_TUNER_STATE, ST_R_TUNER_CLEAR, ST_R_LOWV_ON, ST_R_LOWV_AT,   /* integ-11: the TCXO rows out (nothing in the image reads the field) */
    ST_R_CRYPT, ST_R_CRYPT_SLOT, ST_R_CRYPT_RX, ST_R_OWN_ID, ST_R_TARGET_ID,                  /* 10 Crypt and hopping (settings-g7-10) */
    ST_R_HOP_ON, ST_R_HOP_SET, ST_R_HOP_START, ST_R_HOP_END, ST_R_HOP_STEP, ST_R_HOP_FIRST, ST_R_HOP_LAST, ST_R_HOP_RATE,
    ST_R_HOP_PATTERN, ST_R_HOP_TIME, ST_R_HOP_HOLD,
    ST_R_FWUPDATE, ST_R_RESETSTORE, ST_R_MODEL_ASK,   /* store-v2-fix-4: Reset store shown only while the store is closed (ua_state_t store_closed); store-v3-fix: second, after Firmware update, as in the table */
    ST_R_CHAN_IMPORT, ST_R_CHAN_SETS, ST_R_INFO_FW, ST_R_INFO_BASED, ST_R_INFO_BUILD, ST_R_INFO_BL, ST_R_INFO_CPU,   /* settings-g11 */
    ST_R_INFO_FLASH, ST_R_INFO_RF, ST_R_INFO_RAM, ST_R_INFO_EEPROM, ST_R_INFO_CODEC, ST_R_INFO_RTC, ST_R_INFO_LICENCE,
    ST_R_CALIB, ST_R_GPS_FIX, ST_R_SAT_TRACK, ST_R_SAT_LIST, ST_R_SAT_GO,
    ST_R_FREQ_CAL, ST_R_DBM_CAL, ST_R_VOLT_CAL, ST_R_USER_RXF, ST_R_USER_TXF, ST_R_USER_VOLT, ST_R_USER_DBM, ST_R_IQ_MODE, ST_R_RX_CODEC, ST_R_TX_MUTE, ST_R_ALC_REL, ST_R_ALC_GAIN, ST_R_XVTR_MULT, ST_R_IQ_AUTO,   /* 11 System: calibration and expert values (menu-out-fix) */
    ST_R_RXIQ0, ST_R_RXIQ1, ST_R_RXIQ2, ST_R_RXIQ3, ST_R_TXIQ0, ST_R_TXIQ1, ST_R_TXIQ2, ST_R_TXIQ3, ST_R_TXIQ4, ST_R_TXIQ5, ST_R_TXIQ6, ST_R_TXIQ7, ST_R_TXIQ8, ST_R_TXIQ9, ST_R_TXIQ10, ST_R_TXIQ11, ST_R_TXIQ12, ST_R_TXIQ13, ST_R_TXIQ14, ST_R_TXIQ15, ST_R_TXIQ16, ST_R_TXIQ17, ST_R_TXIQ18, ST_R_TXIQ19, ST_R_RTC_CAL, ST_R_CAT_XLAT,                                                     /* 11 System: the update row first, people need it; the model answer is rare (owner-asks-3) */
    ST_R_ACL_MODE, ST_R_ACL_COUNT, ST_R_ACL_DELAY,   /* 12 A-CALL (acall); apps-join: each slot's on (678-685) and text (686 + 16 n) */
    ST_R_ACL_ON1, ST_R_ACL_TEXT1, ST_R_ACL_ON2, ST_R_ACL_TEXT2, ST_R_ACL_ON3, ST_R_ACL_TEXT3, ST_R_ACL_ON4, ST_R_ACL_TEXT4, ST_R_ACL_ON5, ST_R_ACL_TEXT5, ST_R_ACL_ON6, ST_R_ACL_TEXT6, ST_R_ACL_ON7, ST_R_ACL_TEXT7, ST_R_ACL_ON8, ST_R_ACL_TEXT8,
    ST_R_FM_ON, ST_R_FM_FREQ, ST_R_FM_VOL,   /* 13 Broadcast FM (fmapp): RADIO's station and volume; its presets are stored (ui_configuration.c) and have no rows yet */
    ST_ROWS
};

extern const st_entry_t st_table[ST_ROWS];

/* settings-finish: UTC hours and minutes to the time zone row's local time (tz_q: 15-minute steps, -48 to 56); the day wraps */
void st_local_hm(int32_t tz_q, uint8_t *h, uint8_t *m);
/* small-fixes: the clock as shown, from the RTC's UTC h:m:s: the zone (quarter hours) and daylight
 * time (on: one hour more), hh:mm:ss or hh:mm (secs 0), cut to n. GPS, FT8 slots, logs and what is
 * sent keep UTC: only shown times come through here. */
int32_t st_zone_q(int32_t tz_q, unsigned dst);
void st_clock_text(char *out, size_t n, unsigned h, unsigned m, unsigned s, int32_t tz_q, unsigned dst, unsigned secs);
extern const st_group_t st_groups[ST_GROUPS];

/* A stored value forced into the row's range. */
int32_t st_clamp(unsigned row, int32_t v);
int32_t st_lo(unsigned row);   /* fix-214-lo: the live range st_clamp keeps, for the link to advertise */
int32_t st_hi(unsigned row);
/* The RX filter model's name for an id, or NULL: the fork's model table (Pmr171_ModelName, keyed by the model id),
 * defined by the glue. This weak default, for a host build without it, names none. */
const char *st_model_name(unsigned id);
/* A text row (ST_TEXT): hi its longest, the characters the page's text entry offers, and its value as text,
 * defined by the glue (this weak default, for a host build without it, is empty). */
#define ST_TEXT_MAX 32u
extern const char st_text_chars[];
void st_text_value(unsigned row, char *buf, size_t n);
/* settings-g11: a ST_F_GLUE row's text for value v, by the glue (this weak default: empty, the number shown) */
void st_row_text(unsigned row, int32_t v, char *buf, size_t n);
/* The text entry's next character from c (dir > 0 forward, wrapping); a lower-case letter counts as its capital. */
char st_text_step(char c, int dir);
/* The value's text as the page shows it (a text row: its text, or the zero text when empty). */
void st_text(unsigned row, int32_t stored, char *buf, size_t n);
/* One step (dir > 0 up as shown): a choice wraps, a number moves by its step and stops at its ends. */
int32_t st_step(unsigned row, int32_t stored, int dir);
/* steps-30-fix-4: the board's top power step for its variant and mode, the glue's RadioManagement_PowerStepTop;
 * 0 (the weak default): Tune power's own 30 */
int32_t st_step_top(void);
/* pwr-watts-top30: the power table point's top step, the board's in every mode (the glue's Pmr171EepromCal_StepTop(0));
 * 0 (the weak default): the row's own 30 */
int32_t st_point_step_top(void);
/* settings-g7-10: the hop rates the hop glue takes (1 2 4 5 8 10 20 25 40 50 a second): dir 0 the rate at or below v, else the next one up or down */
int32_t st_hop_rate(int32_t v, int dir);
/* the hop step in kHz, the knob's step for Hop start and Hop end: the hop glue's; a weak 25 here when no glue links (host tests) */
int32_t st_hop_step_khz(void);
/* A typed value as shown (x mul, reversed) to the stored one, clamped. */
int32_t st_from_shown(unsigned row, int32_t shown);
const char *st_help(unsigned row, int32_t stored);
/* settings-time: the clock source row's value (0 GPS, 1 laptop, 2 by hand), by the glue; a weak 0 here for host builds */
int32_t st_clock_src(void);
/* settings-time: the row's condition holds, so the page shows it (a ST_F_HAND row: the clock set by hand) */
int st_shown(unsigned row);
/* The row with this key, or -1. */
int st_find(unsigned key);
/* b11-fix: rows that, turned on, make the radio transmit by itself, or let something else key it: a USB keyboard's keys turn
 * none of them on (row_set, pmr171_uiapps_glue.c). app/link/src/hub.rs STARTS_TX, a guest's, is among them (test_usbkbd.c). */
int st_arms_tx(unsigned row);
/* The rows of a group (0-10) on a model, in order, into out (up to max): their count. */
unsigned st_rows(unsigned group, unsigned model, uint16_t *out, unsigned max);   /* apps-join: row indices are 16 bits, the table may pass 256 rows */
/* The choices a list row names ("" ends them). */
unsigned st_choices(unsigned row);
/* SET_DESC_R's text (docs/protocol.md 0x88) for a client whose longest payload is room bytes: the choice count
 * and step, from choice 0 also the unit and the help (st_help for the stored value), then the choice names from
 * `from` that fit, each a length byte and its text. From 0 the help is cut so the first choice always fits. */
#define ST_DESC_FIXED 10u      /* u16 id, u16 from, u16 count, s32 step */
#define ST_DESC_NAMES 256u
struct st_desc { uint16_t count, names_len; int32_t step; uint8_t unit_len, help_len; const char *unit, *help;
                 uint8_t names[ST_DESC_NAMES]; };
void st_desc(unsigned row, int32_t stored, unsigned from, size_t room, struct st_desc *d);

#endif
