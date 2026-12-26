/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8: the modem (8-FSK, 79 symbols, LDPC (174,87), CRC-12) for each
 * submode, its slot clock, the slot's baseband and decode list, and the send
 * samples. Portable C11, no allocation: the working set is laid out in the
 * mode arena (firmware/arena) by js8_open. The air format is JS8Call's
 * (third_party/js8call); its tables are generated at build time. The module
 * never keys anything: a send is samples for the TX path, and the glue keys
 * the radio through its TX check. */
#ifndef JS8_H
#define JS8_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "arena.h"

enum js8_sub { JS8_NORMAL = 0, JS8_FAST, JS8_TURBO, JS8_SLOW, JS8_ULTRA, JS8_NSUB };
#define JS8_RATE  12000u
#define JS8_NN    79      /* symbols: Costas 7, parity 29, Costas 7, data 29, Costas 7 */
#define JS8_CHARS 12      /* a frame's text: 12 characters of 6 bits, then 3 flag bits */
#define JS8_MAX_DECODES 30
#define JS8_CANDS 250     /* the candidate list: with 60 a full band's strong frames kept the weak ones out */
#define JS8_ARENA_BYTES (256u * 1024u)   /* the radio's mode arena (pmr171_ft8_glue.c), its guards included */

struct js8_sub_info {
    const char *name;
    uint16_t nsps;        /* samples a symbol at 12 kHz */
    uint16_t period_ms;   /* the slot */
    uint16_t start_ms;    /* the send starts this far into the slot */
    uint8_t  costas;      /* 0 original (all three alike), 1 modified */
    uint8_t  chan;        /* samples a symbol a candidate is mixed down to: even, and a divisor of nsps / 4 */
};
const struct js8_sub_info *js8_sub(enum js8_sub s);
#define JS8_PERIODS_MS { 15000u, 10000u, 6000u, 30000u, 4000u }   /* js8_sub's period_ms, for code built without the modem */
int64_t js8_slot_of(enum js8_sub s, int64_t utc_ms);

/* a frame: 12 characters of the air alphabet and the 3 flag bits */
int  js8_encode(enum js8_sub s, const char text[JS8_CHARS], uint8_t i3, uint8_t tones[JS8_NN]);
/* the 174-bit codeword of a frame, parity first: for the tests */
int  js8_codeword(const char text[JS8_CHARS], uint8_t i3, uint8_t cw[174]);
int  js8_ldpc_check(const uint8_t cw[174]);   /* the number of failed checks */

struct js8_rx {
    char     text[JS8_CHARS + 1];
    uint8_t  i3;
    uint8_t  sub;        /* enum js8_sub: the speed it was heard on */
    int8_t   snr;        /* estimated, dB in 2500 Hz */
    uint16_t hz;         /* audio offset of tone 0 */
    int16_t  dt_cs;      /* from the nominal start, 10 ms */
    int64_t  slot;
};
struct js8_cfg {
    enum js8_sub sub;
    int64_t  offset_ms;       /* UTC minus the local clock: the setting */
    uint16_t f_min, f_max;    /* audio range searched, Hz */
    uint16_t max_candidates;
    uint8_t  ldpc_iters;
    int16_t  min_score;       /* of a place's Costas tones: noise gives 21, a clean frame 168 */
    uint8_t  ldpc_slice;      /* LDPC passes a js8_decode_step slice at most (0: a candidate's all at once) */
    bool     all;             /* hear Normal, Fast, Turbo and Slow at once: sub's slots go first and are decoded as alone */
};
void js8_cfg_default(struct js8_cfg *c, enum js8_sub s);

/* the send: phase-continuous 8-FSK (JS8Call shapes nothing), a 2 ms ramp at
 * each end, made as pulled at the TX path's rate after lead_ms of silence */
struct js8_tx {
    uint8_t  tones[JS8_NN];
    uint32_t rate, lead, pos, total, ramp;
    float    spb, f0, spacing, phase;
};
int      js8_tx_prepare(struct js8_tx *t, enum js8_sub s, const char text[JS8_CHARS], uint8_t i3, float hz, uint32_t rate, uint32_t lead_ms);
/* sideband-free: after js8_tx_prepare, on LSB the tones turned over (sbflip.h), so the RF is USB's order */
void     js8_tx_sideband(struct js8_tx *t, bool lsb);
uint32_t js8_tx_fill(struct js8_tx *t, float *out, uint32_t n);

struct js8;  /* lives in the arena */
struct js8 *js8_open(struct arena *a, const struct js8_cfg *c, enum arena_rc *rc);
enum arena_rc js8_close(struct js8 *e);
size_t js8_arena_want(enum js8_sub s);   /* the arena bytes a submode takes with JS8_CANDS candidates */
void js8_set_offset(struct js8 *e, int64_t offset_ms);
/* n samples at 12 kHz, the first taken at local time t_ms */
void js8_feed(struct js8 *e, const float *x, uint32_t n, int64_t t_ms);
enum { JS8_EV_SLOT = 1, JS8_EV_DECODE = 2 };
int  js8_poll(struct js8 *e, int64_t t_ms, int64_t *slot);
int  js8_decode(struct js8 *e);   /* the count, or -1 with nothing waiting */
/* the same in slices for a main loop that can't wait: each call searches up to
 * rows rows' worth of start times and symbols, then, the search done, tries up to max_cand candidates.
 * JS8_DECODE_MORE while work is left, then what js8_decode gives */
#define JS8_DECODE_MORE (-2)
int  js8_decode_step(struct js8 *e, uint32_t rows, int max_cand);
const struct js8_rx *js8_list(const struct js8 *e, int *n);
/* whose slot js8_list's frames are of, and which: with cfg.all every decode step's end gives one speed's. JS8_EV_DECODE
 * comes again while another speed's slot waits */
enum js8_sub js8_list_sub(const struct js8 *e);
int64_t js8_list_slot(const struct js8 *e);
/* hurried_slots: decodes ended early, no more room for the next slot's rows; near_skipped: candidates next to a decoded frame.
 * lost_slots: every slot of the clock's that gave no list, whatever the cause: late, dropped (the last decode ran on), cut (TX),
 * short (samples missing, or the clock moved), missed (no sample at all) */
struct js8_stats { uint32_t slots, decoded_slots, late_slots, dropped_slots, candidates, cut_slots; size_t arena_used; uint32_t hurried_slots, near_skipped, short_slots, missed_slots, lost_slots;
    /* cfg.all, by speed, the chosen one's not counted: slots that gave a list, that were cut short, and that gave none */
    uint32_t other_slots[4], other_cut[4], other_lost[4]; uint32_t ring_ms; };
/* TX at t_ms (local): the slot then filling, and any up to t_ms's slot not yet begun, is dropped, not decoded short */
void js8_cut(struct js8 *e, int64_t t_ms);
/* cfg.all only: the dial moved. Every slot held or filling is given up, and the decode under way with the frames it has */
void js8_drop(struct js8 *e);
void js8_stats(const struct js8 *e, struct js8_stats *s);
#endif
