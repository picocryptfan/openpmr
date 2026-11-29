/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: typed CW as key events. Text goes into a send queue, and cwt_step, called
 * with the time in ms, says whether the key is down and on which tone. Each edge's time follows from
 * the time the send began, so the tick rate sets only how late an edge is seen, never a length.
 * Also QRSS and DFCW, preset messages with fields, a Koch lesson generator and grading.
 * Portable C11, no allocation. It keys nothing itself: the glue feeds the events to UHSDR's keyer,
 * which keys through the TX check. */
#ifndef CWTEXT_H
#define CWTEXT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CWT_QUEUE      256u /* bytes the send queue holds */
#define CWT_WPM_MIN    5u
#define CWT_WPM_MAX    60u
#define CWT_DOT_S_MIN  1u   /* QRSS and DFCW dot length, s */
#define CWT_DOT_S_MAX  120u
#define CWT_KOCH_N     40u  /* characters in the Koch order */

enum cwt_mode { CWT_CW = 0, CWT_QRSS, CWT_DFCW };

struct cwt_cfg {
    uint8_t mode;    /* enum cwt_mode */
    uint8_t wpm;     /* CW character speed, 5-60 wpm */
    uint8_t eff_wpm; /* Farnsworth overall speed: 0, or not below wpm, for none */
    uint8_t dot_s;   /* QRSS and DFCW dot length, 1-120 s */
};

/* Lengths in ms. char_gap and word_gap run from the end of the last element. */
struct cwt_times { uint32_t dit, dah, elem_gap, char_gap, word_gap; };

/* tone: 0 the carrier (and DFCW's dot), 1 DFCW's dash tone. edge: down or tone changed this step. */
struct cwt_out { bool down; uint8_t tone; bool sending; bool edge; };

struct cwt_sender {
    struct cwt_times tm;
    uint8_t mode;
    char q[CWT_QUEUE];
    uint16_t head, count;
    uint16_t code;     /* the elements left of this character, next in bit 0 (1 a dah), above them a 1 */
    uint8_t phase;     /* idle, element on, gap */
    bool joined;       /* inside <...>: a prosign, letters run together */
    bool down;
    uint8_t tone;
    uint32_t until;    /* when this phase ends */
    uint32_t skipped;  /* characters with no Morse code, since cwt_init */
};

bool cwt_times(const struct cwt_cfg *cfg, struct cwt_times *out); /* false: out of range */
bool cwt_init(struct cwt_sender *s, const struct cwt_cfg *cfg);
bool cwt_append(struct cwt_sender *s, const char *text);  /* all of it or nothing (false: full) */
void cwt_cancel(struct cwt_sender *s);                    /* key up now, queue emptied */
struct cwt_out cwt_step(struct cwt_sender *s, uint32_t now_ms);
bool cwt_sending(const struct cwt_sender *s);
uint16_t cwt_code(char c); /* the character's elements as above, 0 if it has none */

/* Preset messages. Fields: {CALL}, {GRID}, {UTC} (hhmm), {NR} (the serial, at least 3 digits).
 * Anything else in braces is sent as written. */
struct cwt_fields { const char *call, *grid; uint16_t utc_min; uint16_t serial; };
int cwt_expand(const char *tmpl, const struct cwt_fields *f, char *out, size_t n, bool *used_nr); /* -1: too long */
bool cwt_send_preset(struct cwt_sender *s, const char *tmpl, struct cwt_fields *f); /* steps the serial when sent with {NR} */

/* Koch: lesson n (1-39) uses the first n + 1 characters of the order, in groups of group_len, from
 * a seeded generator (xorshift32, the web app's trainer uses the same). Returns the length, 0 if
 * the lesson or the size is out of range. */
extern const char cwt_koch_order[CWT_KOCH_N + 1];
size_t cwt_koch_lesson(unsigned lesson, uint32_t seed, unsigned group_len, unsigned groups, char *out, size_t n);

/* Grading: groups compared in order, characters by position, case ignored. pct = right * 100 /
 * (sent + extra), extra the copied characters past each sent group's end. Per character for the
 * Koch set, by its place in the order. */
struct cwt_grade { uint16_t sent, right, extra; uint8_t pct; uint16_t n[CWT_KOCH_N], ok[CWT_KOCH_N]; };
void cwt_grade(const char *sent, const char *copied, struct cwt_grade *g);

#endif
