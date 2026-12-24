/* The mode's home screen (docs/screen-mockup.html HOMEOF, vDec, DECK, vFt8, FTK): CW, RTTY
 * and PSK31 open the text screen, FT8 its own, the rest keep the main view. Pure C, no HAL:
 * the fork's drivers/pmr171/pmr171_uimodes_glue.c feeds it the decoders' output and draws.
 * Nothing here transmits: the keys that send, call or answer do nothing in this image. */
#ifndef UIMODES_H
#define UIMODES_H
#include <stdint.h>
#include <stddef.h>

/* On the radio um_dial_rows is read only from the main loop (the modes screen and its dial): flash
 * sectors 8-9 (the PMR-171 linker script's .bank2_ro, layout check 5), not bank 1 with the code.
 * Elsewhere it is plain const data. */
#if defined(PMR171_BOARD) && defined(__arm__)
#define UM_BANK2 __attribute__((section(".bank2_ro.uimodes")))
#else
#define UM_BANK2
#endif

enum um_mode { UM_M_OTHER = 0, UM_M_CW, UM_M_RTTY, UM_M_PSK, UM_M_FT8, UM_M_FDV };
enum um_home { UM_H_MAIN = 0, UM_H_TEXT, UM_H_FT8, UM_H_FDV };
unsigned um_home_of(unsigned mode);

/* The text screen's lines: the decoders' characters, wrapped at a word where one fits. */
#define UM_LINES     32u
#define UM_COLS_MAX  64u
typedef struct {
    char line[UM_LINES][UM_COLS_MAX + 1];
    uint8_t first, count, col, cols;   /* the oldest line, how many, the last line's length, the width */
} um_text_t;
void um_text_init(um_text_t *t, unsigned cols);
/* 0 nothing changed, 1 the last line changed, 2 a new line began (every row moves) */
int um_text_put(um_text_t *t, char c);
/* row 0..shown-1 of the view scrolled back by scroll lines; "" past the text */
const char *um_text_row(const um_text_t *t, unsigned shown, unsigned scroll, unsigned row);
unsigned um_text_max_scroll(const um_text_t *t, unsigned shown);

/* The stats line: only what the decoders report (no figure made up). */
typedef struct {
    uint8_t off;            /* the decoder is off */
    uint8_t wpm;            /* CW: the decoder's speed, 0 no signal */
    uint16_t baud_x100;     /* RTTY: 4545 for 45.45 Bd */
    uint16_t shift_hz;      /* RTTY */
    uint16_t psk_baud;      /* PSK: 31, 63, 125 */
} um_stats_in_t;
void um_stats(char *buf, size_t n, unsigned mode, const um_stats_in_t *in);

/* FT8: the slot from UTC's time of day. */
typedef struct { uint8_t left_s, odd; uint16_t permille; } um_slot_t;
um_slot_t um_ft8_slot(int64_t utc_ms, uint32_t period_ms);
typedef struct { int8_t snr; uint16_t hz; const char *text; } um_ft8_line_t;
enum { UM_SORT_TIME = 0, UM_SORT_SNR, UM_SORT_CQ, UM_SORTS };
extern const char *const um_sort_name[UM_SORTS];
/* idx gets the order of the n lines (n up to 255): time keeps the decoder's order, SNR
 * strongest first, CQ first the CQs then the rest, each kept in the decoder's order */
void um_ft8_order(const um_ft8_line_t *l, unsigned n, unsigned sort, uint8_t *idx);
/* ft8-stall-5: a staged list redraw's row at step (0 to rows - 1): the selected row (sel_row, its place on
 * screen) first, then the rest top down; a sel_row off the rows, top down */
unsigned um_stage_row(unsigned step, unsigned sel_row, unsigned rows);
void um_ft8_row(char *buf, size_t n, const um_ft8_line_t *l);   /* " -8  512 CQ Q1ABC IO91" */
/* Free text onto rows no wider than maxw: breaks at spaces (dropped), a word wider than a row
 * breaks at the row's edge, never inside a UTF-8 character. w gives the width of n bytes.
 * Fills up to max rows; returns the rows the whole text needs (0 for empty or spaces only). */
typedef struct { uint16_t at, n; } um_span_t;
unsigned um_wrap(const char *t, int maxw, int (*w)(const char *s, size_t n, void *ctx), void *ctx, um_span_t *rows, unsigned max);

/* FreeDV: the text channel's messages (each ends at CR or LF) and who was heard: the first
 * word that reads as a callsign (a digit, a letter in its first two characters, a letter
 * last). The same callsign again on top updates its line, so the text FreeDV repeats does
 * not fill the list. Newest on top. */
#define UM_FDV_HEARD 8u
#define UM_FDV_MSG   80u
typedef struct { char at[6], call[11]; int8_t snr; } um_fdv_heard_t;
typedef struct { um_fdv_heard_t h[UM_FDV_HEARD]; uint8_t n, len; char cur[UM_FDV_MSG], last[UM_FDV_MSG]; } um_fdv_t;
void um_fdv_init(um_fdv_t *f);
/* one character from the text channel, at: the clock "hh:mm", snr: the modem's now.
 * 0 nothing shown changed, 1 the latest message changed, 2 the heard list as well */
int um_fdv_put(um_fdv_t *f, char c, const char *at, int8_t snr);
int um_fdv_call(const char *msg, char *call, size_t n);

/* The keys (uikeys.h's uk_key) on the two screens; the rest do their main-screen job. */
typedef struct {
    uint8_t home;            /* um_home of the mode */
    uint8_t scroll;          /* text: lines back */
    uint8_t sel, sort, odd;  /* FT8: the picked line, the order, the slot sends would use */
    uint8_t lines;           /* FT8: how many decodes are listed (the glue sets it) */
    uint8_t knob_tunes;      /* FT8 home: the knob tunes, not picks (WSPR: nothing to answer; the glue sets it) */
    uint8_t max_scroll;      /* text: the glue sets it */
    const char *msg;         /* the key line's message, or NULL */
} um_state_t;
enum um_act {
    UM_A_NONE = 0,
    UM_A_PASS,      /* the key's main-screen job (uikeys); covers: it opens something over the screen */
    UM_A_TEXT,      /* the text rows moved */
    UM_A_SEL,       /* FT8: the picked line moved */
    UM_A_LIST,      /* FT8: the list's order changed */
    UM_A_MSG,       /* only the key line's message */
    UM_A_SEND       /* the TX image: FT8 sends o.send (UM_SEND_*); the glue says how it went */
};
enum { UM_SEND_NONE = 0, UM_SEND_CQ, UM_SEND_ANSWER };
typedef struct { uint8_t act, tx, covers, send; } um_out_t;   /* send: UM_SEND_* with UM_A_SEND */
void um_init(um_state_t *s);
/* a mode change: the home and the screen's place reset; returns the new home */
unsigned um_set_mode(um_state_t *s, unsigned mode);
um_out_t um_press(um_state_t *s, unsigned key, int is_long, int arg);
typedef struct { const char *key, *what; } um_pair_t;
size_t um_bar(const um_state_t *s, const um_pair_t **out);

/* sb-mark: the head line's items (w: their widths, 0 for none) in room px: the gap between them, 7 px down to 3, that
 * holds them all; when 3 doesn't, the items in drop's order leave whole, one at a time. keep: the items left, a bit each */
int um_strip_fit(const int *w, unsigned n, const uint8_t *drop, unsigned nd, int room, uint32_t *keep);
/* sb-mark: the sideband in use, after a digital mode's name: "-L" or "-U" */
const char *um_side(int lsb);

#define UM_MSG_TX    "Sends: off in this receive-only image"   /* PMR171_RX_ONLY only */
#define UM_MSG_SENDLINE "The send line comes in a later image"
#define UM_MSG_AUTOCALL "Auto-call: no texts stored yet"
#define UM_MSG_AFC   "The AFC nudge comes in a later image"
#define UM_MSG_MARK  "Marking calls comes in a later image"
#define UM_MSG_IDLE  "Nothing is sending"
/* decoders-mode: where a digital mode starts (the owner, 7 Dec 2026). um_dial_rows is one table
 * for every digital mode, by uikeys.h's uk_mode, ITU region and the span the radio is tuned in:
 * the usual dial (the frequency shown: USB or LSB's carrier, FM's channel), its sideband, and a
 * filter of about 3 kHz. Not forced: the operator's last frequency in the mode on that span
 * (um_dial_leave) wins next time. A mode with no row for the span stays put. Nothing here tunes
 * or keys; the glue tunes to what um_dial_start gives, in receive only. */
enum { UM_SB_USB = 0, UM_SB_LSB, UM_SB_FM };
enum { UM_RG_NONE = 0, UM_RG_ITU1, UM_RG_ITU2, UM_RG_ITU3, UM_RG_CANADA, UM_RG_US };   /* txpolicy.h txp_region_t */
typedef struct { uint8_t mode, itu, sb; uint32_t lo, hi, dial; } um_dial_row_t;   /* itu 0: every region */
extern const um_dial_row_t um_dial_rows[];
extern const unsigned um_dial_count;
#define UM_DIAL_ROWS 96u    /* um_dial_mem's size: one remembered frequency per row */
#define UM_DIAL_BW   3000u  /* the filter width for USB and LSB; FM keeps its own */
typedef struct { uint32_t hz; uint16_t width; uint8_t sb, remembered; } um_dial_t;   /* hz 0: none here */
int um_dial_digital(unsigned mode);                             /* 1: a mode that starts on a dial (FT8 to WeFax) */
unsigned um_dial_itu(unsigned region);                          /* txp_region_t -> ITU region, 0 for none */
int um_dial_row(unsigned mode, unsigned region, uint32_t hz);   /* the row for hz, -1 for none */
um_dial_t um_dial_start(unsigned mode, unsigned region, uint32_t hz, const uint32_t *mem);
void um_dial_leave(unsigned mode, unsigned region, uint32_t hz, uint32_t *mem);   /* the mode left at hz */
/* small-fixes: the last frequencies kept over power off (the owner, 7 Dec 2026: "starts there next
 * time"). The UM_DIAL_KEEP most recent mode-and-row frequencies, most recent first, three store ids
 * a slot: the mode + 1 (0 an empty slot), then hz's low and high halves. um_dial_keep records a
 * leave beside um_dial_leave (the same row again takes its old slot; a new one drops the oldest);
 * um_dial_restore puts the slots back in mem at start, the oldest first, through um_dial_leave, so
 * a slot whose frequency no row of the mode holds any more is skipped. */
#define UM_DIAL_KEEP     16u
#define UM_DIAL_KEEP_IDS (3u * UM_DIAL_KEEP)
void um_dial_keep(uint16_t *keep, unsigned mode, unsigned region, uint32_t hz);
void um_dial_restore(const uint16_t *keep, unsigned region, uint32_t *mem);

#endif
