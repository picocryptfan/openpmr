/* SPDX-License-Identifier: GPL-3.0-or-later
 * keys: the PMR-171 front panel, portable C11 with no hardware deps.
 *
 * The panel is six lines (PD13, PH6, PB4, PB3, PE5, PE4) scanned any-to-any: one
 * line is driven low, the other five are read with pull-ups, and each ordered
 * pair (drive, sense) is its own key, so each key has a diode. Three more keys
 * sit on their own pins (PC8, PB2, PG9), low when pressed. Key codes are the
 * stock firmware's key bit numbers (docs/hardware-reference.md, "Keys").
 * The tuning encoder is read on the edges of its A line (both edges), with B
 * sampled at each edge.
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
    KEY_AF = 8, KEY_MENU = 10, KEY_MODE = 15, KEY_UP = 17, KEY_DOWN = 18,
    KEY_DIGIT0 = 19 /* digits 0-9 are codes 19-28 */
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

typedef struct { uint16_t debounce_ms, long_ms; } keys_timing_t;
extern const keys_timing_t keys_default_timing;

typedef enum { KEYS_EV_NONE = 0, KEYS_EV_SHORT, KEYS_EV_LONG } keys_ev_kind_t;
typedef struct { keys_ev_kind_t kind; uint8_t code; } keys_event_t;

typedef struct {
    uint32_t stable, last_raw, held_ms;
    uint16_t same_ms;
    uint8_t active, long_sent;
} keys_state_t;

void keys_init(keys_state_t *s);
/* Feed one scan taken dt_ms after the last. One key is followed at a time: the
 * lowest code pressed. Long fires once while held; short on a release before it. */
keys_event_t keys_step(keys_state_t *s, const keys_timing_t *t, uint32_t raw, uint16_t dt_ms);

/* Quadrature from A-line edges. sign sets which way counts up. */
typedef struct { int32_t count; int8_t last_a, sign; uint8_t per_detent; } keys_quad_t;

void keys_quad_init(keys_quad_t *q, int a_now, uint8_t per_detent, int8_t sign);
/* From the A-edge interrupt with both levels read there. An edge that finds A at
 * its last level (a bounce or a missed edge) is not counted. */
void keys_quad_edge(keys_quad_t *q, int a, int b);
/* Whole detents since the last take; the rest is kept. Call with the A interrupt masked. */
int32_t keys_quad_take(keys_quad_t *q);

#endif
