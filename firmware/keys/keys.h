/* SPDX-License-Identifier: GPL-3.0-or-later
 * keys: the PMR-171 front panel, portable C11 with no hardware deps.
 *
 * The panel is six lines (PD13, PH6, PB4, PB3, PE5, PE4) scanned any-to-any: one
 * line is driven low, the other five are read with pull-ups, and each ordered
 * pair (drive, sense) is its own key, so each key has a diode. Three more keys
 * sit on their own pins (PC8, PB2, PG9), low when pressed. Key codes are the
 * stock firmware's key bit numbers (docs/hardware-reference.md, "Keys").
 * The tuning encoder is decoded from both its lines' levels, read at a fixed rate
 * or at each edge: one step per detent, on reaching rest after a full cycle.
 */
#ifndef KEYS_H
#define KEYS_H

#include <stdint.h>

#define KEYS_LINES   6u
#define KEYS_DIRECT  3u
#define KEYS_NONE    0xffu

/* Stock key codes; the names are the most likely manual key (see keys_map.c). */
enum {
    KEY_RF = 0, KEY_PA = 1, KEY_BAND = 3, KEY_BW = 4, KEY_RIGHT = 6, KEY_LEFT = 7,
    KEY_AF = 8, KEY_MENU = 10, KEY_AB = 12, KEY_MODE = 15, KEY_UP = 17, KEY_DOWN = 18,
    KEY_DIGIT0 = 19, /* digits 0-9 are codes 19-28 */
    KEY_PTT = 30,     /* the front panel's PTT, PD13-PH6: keys TX as the mic PTT (pttpin), no key map action */
    KEY_KNOB = 31     /* the knob press, PG9: the stock gives it MENU's 10, ours its own code */
};

typedef enum { KEYS_CONF_UNKNOWN = 0, KEYS_CONF_GUESS, KEYS_CONF_LIKELY, KEYS_CONF_SURE } keys_conf_t;

typedef struct {
    uint8_t drive, sense;  /* line indexes: drive low, sense reads low when pressed */
    uint8_t code;
    uint8_t conf;          /* keys_conf_t, of the name */
    const char *name;
} keys_matrix_key_t;

typedef struct {
    uint8_t input;         /* index of the direct input (0 PC8, 1 PB2, 2 PG9) */
    uint8_t code, conf;
    const char *name;
} keys_direct_key_t;

extern const keys_matrix_key_t keys_pmr171_matrix[];
extern const unsigned keys_pmr171_matrix_count;
extern const keys_direct_key_t keys_pmr171_direct[KEYS_DIRECT];

/* Hand mic (stock, high): two resistor ladders on ADC3, input 10 (PC0) the column and
 * input 7 (PF8) the row, 12-bit. Mic codes 1-20 are row x 4 + column, 21 and 22 the side
 * pair (input 10 under 500), KEYS_MIC_NONE no key. Each gives a panel code (high) and
 * joins the panel's key bits, so keys_step handles both. Names are likely. */
#define KEYS_MIC_KEYS 22u
#define KEYS_MIC_NONE 23u
typedef struct { uint8_t code, conf; const char *name; } keys_mic_key_t;
extern const keys_mic_key_t keys_pmr171_mic[KEYS_MIC_KEYS]; /* index: mic code - 1 */
unsigned keys_mic_decode(uint16_t in7, uint16_t in10);       /* 1-22, or KEYS_MIC_NONE */
uint32_t keys_mic_raw(uint16_t in7, uint16_t in10);          /* the panel code's bit, 0 if none */

/* Pin hooks. Only drive_low and release may change a line's direction. */
typedef struct {
    void (*drive_low)(void *ctx, unsigned line); /* output, low */
    void (*release)(void *ctx, unsigned line);   /* input, pull-up */
    int  (*read)(void *ctx, unsigned line);      /* level, 1 = high */
    int  (*direct)(void *ctx, unsigned input);   /* 1 = pressed */
    void *ctx;
} keys_hooks_t;

/* One scan: a bit per pressed code. A pair that a chain of two other pressed keys
 * could pull low (a ghost) is dropped, and so is a pair with no key. */
uint32_t keys_scan_raw(const keys_hooks_t *h, const keys_matrix_key_t *map, unsigned n,
                       const keys_direct_key_t *dmap, unsigned nd);

/* repeat_ms: after the long, a key in keys_state_t.repeat gives KEYS_EV_REPEAT this often
 * while it stays down (0: never). */
typedef struct { uint16_t debounce_ms, long_ms, repeat_ms; } keys_timing_t;
extern const keys_timing_t keys_default_timing;

typedef enum { KEYS_EV_NONE = 0, KEYS_EV_SHORT, KEYS_EV_LONG, KEYS_EV_DOUBLE, KEYS_EV_REPEAT } keys_ev_kind_t;
typedef struct { keys_ev_kind_t kind; uint8_t code; } keys_event_t;

typedef struct {
    uint32_t stable, last_raw, held_ms;
    uint16_t same_ms;
    uint8_t active, long_sent;
    uint32_t panel;        /* keys_step_src: keys whose latest press had the panel's own key down */
    uint8_t link_out;      /* keys_step_src: the link's keys left out since the take-back key */
    uint32_t link;         /* keys_step_src: the last scan's keys that were the link's alone */
    uint32_t repeat;       /* the codes that repeat while held, set by the caller (keys_init: none) */
    uint16_t rep_ms;       /* time since the long or the last repeat */
} keys_state_t;

void keys_init(keys_state_t *s);
/* Feed one scan taken dt_ms after the last. One key is followed at a time: the
 * lowest code pressed. Long fires once while held; short on a release before it. A code in
 * s->repeat goes on after its long: one KEYS_EV_REPEAT each repeat_ms until it is let go, and
 * no short on that release. */
keys_event_t keys_step(keys_state_t *s, const keys_timing_t *t, uint32_t raw, uint16_t dt_ms);
/* keys_step with the panel's keys and the link's apart. While the panel holds a key in
 * take_back, and after it until the link has let go of all its keys, the link's keys are left
 * out, so a held or re-sent link key can't hide the operator's take-back. Each key's latest
 * press is marked the panel's when the panel's key was down at any time in it; the mark lasts
 * past the release until that key's next press begins, so a press reported on its release
 * still knows where it came from. */
keys_event_t keys_step_src(keys_state_t *s, const keys_timing_t *t, uint32_t panel, uint32_t link,
                           uint32_t take_back, uint16_t dt_ms);
int keys_from_panel(const keys_state_t *s, uint8_t code);
/* ev when it is none or its press was the panel's (keys_from_panel), else none: while the
 * firmware update's question is up, a link's key reaches nothing, even one pressed before. */
keys_event_t keys_panel_only(const keys_state_t *s, keys_event_t ev);

/* Released first (held-at-boot), as the panel PTT's (pttpin_panel_step) and the power key's: a key
 * counts only once it has been seen released for t->debounce_ms since keys_held_init. The scan's
 * keys go through keys_held_first before keys_step: a key held or stuck at power-on reads released
 * until it is let go and pressed again, so it gives no short, long or repeat (a long 1-4 starts an
 * A-CALL send, a long TUNE a tune), and holds back only itself. Scan gaps are not gated: a key
 * held across one was seen pressed while scans ran, and keys_step gives no new press for it. */
typedef struct { uint32_t up, last; uint16_t same_ms; } keys_held_t;
void keys_held_init(keys_held_t *h);
uint32_t keys_held_first(keys_held_t *h, const keys_timing_t *t, uint32_t raw, uint16_t dt_ms);

/* The SWD key, for scripted device runs (tools/swd/run.py row key): one RAM word, KEYS_SWD_MAGIC
 * in the top half, the key code in bits 0-7 and the kind in bits 8-15 (KEYS_SWD_PRESS or
 * KEYS_SWD_LONG). keys_swd_step is given the word once a scan: a good word, with no SWD key
 * down, starts the key down for a press's or a long press's time, as the panel's own key would
 * be; *clear is set for any nonzero word taken, a bad one included. A word that comes while a
 * key is still down waits (no *clear). Returns the keys to add to the panel's for this scan. */
#define KEYS_SWD_MAGIC 0x4B59u   /* "KY" */
enum { KEYS_SWD_PRESS = 1, KEYS_SWD_LONG = 2 };
typedef struct { uint8_t code; uint16_t left_ms; } keys_swd_t;
uint32_t keys_swd_step(keys_swd_t *k, uint32_t word, int *clear, const keys_timing_t *t, uint16_t dt_ms);
/* The double press, after keys_step or keys_step_src, only for the codes the caller's
 * view has a double action for (codes, a bit per code); every other key's events pass at
 * once. A short press of such a key waits: a second press that begins within window_ms of
 * its release and lets go within window_ms gives one KEYS_EV_DOUBLE and no short. With no
 * second press in the window, another key pressed, or the second press held past the
 * window, the first gives its short then; a held second press goes on to its long, as any
 * hold. The panel's keys and the hand mic's share the key bits, so both behave the same. */
#define KEYS_DOUBLE_MS 300u
typedef struct { uint8_t code; uint16_t wait_ms; } keys_dbl_t;
void keys_dbl_init(keys_dbl_t *d);
/* The link's keys on their way are taken back: down, let go with their event still to come, or in the double press's
 * wait. No event comes of them; one the link still holds begins as a new press. The panel's aren't touched. */
void keys_link_forget(keys_state_t *s, keys_dbl_t *d);
keys_event_t keys_double(keys_dbl_t *d, const keys_state_t *s, keys_event_t ev, uint32_t codes,
                         uint16_t window_ms, uint16_t dt_ms);

/* enc-step: a press the scan can miss. keys_step wants the same level in two scans
 * debounce_ms apart, and the scan runs once a main-loop pass (95 ms seen, dial-own), so a tap
 * shorter than a pass can fall between scans and give nothing. keys_tap_poll runs from the
 * 1 kHz poll and debounces the pin there (debounce_ms of the same level, then the level
 * moves; each press counts in seen). keys_tap_level is the level the scan gives keys_step:
 * the debounced level, held down until the scan has the press as stable (keys_tap_took,
 * rose: the scan's stable bit came up from the panel), and let go first when a further
 * press waits behind one the scan still holds. At most KEYS_TAP_PEND presses wait; more are
 * given up and counted (drop_fast). */
typedef struct { uint8_t raw, level; uint16_t same_ms; uint32_t seen; } keys_tap_t;
typedef struct { uint32_t taken, held, drop_fast; } keys_tapscan_t;
#define KEYS_TAP_PEND 2u
void keys_tap_init(keys_tap_t *t, int down);
void keys_tap_poll(keys_tap_t *t, int down, uint16_t debounce_ms);
int keys_tap_level(keys_tapscan_t *k, uint32_t seen, int level, int stable_down);
/* fix-359-2: the knob held at power-on, as keys_held_first's keys: *wait starts as the level at start-up; 1 while
 * it is still held (the scan gives it up), and its press is dropped. */
int keys_tap_held0(uint8_t *wait, keys_tapscan_t *k, uint32_t seen, int level);
void keys_tap_took(keys_tapscan_t *k, int rose, int level);

/* The tuning encoder, full-state. A detent is one whole cycle of four states from
 * rest, A=1 B=1: clockwise A falls first (11, 01, 00, 10, 11, as AB), counter-clockwise
 * B does. Only single-bit steps between neighbouring states move the position; a
 * two-bit jump (a missed state) is ignored. A step is given only on reaching rest
 * four states away, the whole cycle one way, so bounces between neighbours cancel and
 * a turn that goes back before rest gives nothing. sign: which way counts up
 * (+1: clockwise up). */
typedef struct { int32_t count; uint8_t ab, synced; int8_t pos, sign; } keys_quad_t;

void keys_quad_init(keys_quad_t *q, int a_now, int b_now, int8_t sign);
/* Both levels as read now: from a fixed-rate poll, or from an edge interrupt on both
 * lines that reads both pins. A read equal to the last does nothing. */
void keys_quad_feed(keys_quad_t *q, int a, int b);
/* Detents since the last take, signed. Call with the feed's interrupt masked. */
int32_t keys_quad_take(keys_quad_t *q);

/* dial-own: the dial's read, ours in place of UHSDR's UiDriverEncoderRead. A running
 * count that wraps at mask + 1 (mask one less than a power of two) and moves `per` counts
 * a detent comes in; whole detents since the last read go out, signed, every one of them
 * (a fast spin's several in one read too). What is left of a detent waits for the next
 * read with its sign, so a bounce back cancels instead of counting a step back, as
 * UHSDR's sum of absolute changes did. A change of half the range or more reads as the
 * wrap the other way, as UHSDR's did. */
typedef struct { uint32_t last; int32_t part; } keys_dial_t;

void keys_dial_init(keys_dial_t *d, uint32_t count_now);
int32_t keys_dial_take(keys_dial_t *d, uint32_t count, uint32_t mask, int32_t per);

#endif
