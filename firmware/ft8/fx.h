/* SPDX-License-Identifier: GPL-3.0-or-later
 * FT8 and FT4 on ft8_lib (third_party/ft8_lib, MIT): the slot engine, the
 * audio feed brought to 12 kHz, the spectrogram, the decode list and the
 * send samples. Portable C11, no allocation: the whole working set is laid
 * out in the mode arena (firmware/arena) by fx_open. The module never keys
 * anything: a send is samples handed to the TX path, and the glue keys the
 * radio through its TX check. */
#ifndef FX_H
#define FX_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "arena.h"

enum fx_mode { FX_FT8 = 0, FX_FT4 = 1, FX_FT2 = 2 };   /* FX_FT2: fx_run and the period only; its engine is firmware/ft2 */

#define FX_RATE        12000u  /* the decoder's rate */
#define FX_MAX_DECODES 50
#define FX_CALL_LEN    14
#define FX_EXTRA_LEN   20
#define FX_TEXT_LEN    36
#define FX_LATE_MS     1500    /* a slot whose audio starts later than this isn't decoded */
#define FX_SEARCH_ROWS 4       /* candidate-search rows a slice: 30 slices of 120 (test_ft8 test_search) */

/* the slot engine's clock: UTC = local + offset. Slots start at
 * slot * period; FT8 15 s (:00 :15 :30 :45), FT4 7.5 s; even parity at :00. */
uint32_t fx_period_ms(enum fx_mode m);
int64_t  fx_slot_of(enum fx_mode m, int64_t utc_ms);
int32_t  fx_ms_into(enum fx_mode m, int64_t utc_ms);
static inline int fx_parity(int64_t slot) { return (int)(slot & 1); }

enum fx_kind { FX_K_OTHER, FX_K_CQ, FX_K_CALL, FX_K_GRID, FX_K_REPORT, FX_K_RREPORT, FX_K_RRR, FX_K_RR73, FX_K_73 };

/* one line of the decode list */
struct fx_decode {
    char    text[FX_TEXT_LEN];     /* the whole message */
    char    call_to[FX_CALL_LEN];  /* "CQ" for a CQ; empty for free text */
    char    call_de[FX_CALL_LEN];
    char    extra[FX_EXTRA_LEN];   /* grid, report, RRR, RR73, 73 as sent */
    char    grid[5];               /* when it carries one */
    int8_t  report;                /* when kind is REPORT or RREPORT */
    int8_t  snr;                   /* estimated, dB in 2500 Hz */
    uint8_t kind;                  /* enum fx_kind */
    uint16_t hz;                   /* audio offset of the lowest tone */
    int16_t dt_cs;                 /* time from the nominal 0.5 s, in 10 ms */
    int64_t slot;                  /* the slot it was heard in */
};

struct fx_cfg {
    enum fx_mode mode;
    uint32_t in_rate;        /* 12000, 24000 or 48000 */
    int64_t  offset_ms;      /* UTC minus the local clock: the setting */
    uint16_t f_min, f_max;   /* audio range searched, Hz */
    uint16_t max_candidates;
    uint8_t  ldpc_iters;
    uint8_t  min_score;
    uint16_t search_rows;    /* candidate-search rows a slice (FX_SEARCH_ROWS; FT8 has 120, FT4 120) */
};
void fx_cfg_default(struct fx_cfg *c, enum fx_mode m, uint32_t in_rate);

/* the send: tones from ft8_lib's encoder, GFSK samples made as pulled */
#define FX_PULSE_PTS 64
struct fx_tx {
    uint8_t  tones[105];
    uint16_t nn;
    uint32_t rate, lead, pos, total;
    float    spb, f0, spacing, phase, ramp;
    float    pulse[3 * FX_PULSE_PTS + 1];
};
/* 0, or -1 when the text doesn't encode; lead_ms of silence comes first */
int fx_tx_prepare(struct fx_tx *t, enum fx_mode m, const char *text, float hz, uint32_t rate, uint32_t lead_ms);
/* sideband-free: on LSB the tones go out turned over (sbflip.h), so the RF is USB's at the dial - 3000 Hz;
 * call once, after fx_tx_prepare */
void fx_tx_sideband(struct fx_tx *t, bool lsb);
/* fills up to n samples (amplitude 1), returns how many; 0 once it's done */
uint32_t fx_tx_fill(struct fx_tx *t, float *out, uint32_t n);

struct fx;   /* lives in the arena */
/* claims the arena for the mode and lays the working set out in it;
 * NULL with *rc set when the arena is held or too small */
struct fx *fx_open(struct arena *a, const struct fx_cfg *c, enum arena_rc *rc);
enum arena_rc fx_close(struct fx *e);
void fx_set_offset(struct fx *e, int64_t offset_ms);
/* n samples at in_rate, the first taken at local time t_ms */
void fx_feed(struct fx *e, const float *x, uint32_t n, int64_t t_ms);

enum { FX_EV_SLOT = 1, FX_EV_DECODE = 2 };
/* from the main loop: FX_EV_SLOT when a new slot has begun (*slot is it; a
 * send goes now), FX_EV_DECODE when a slot's audio is in and waiting */
int fx_poll(struct fx *e, int64_t t_ms, int64_t *slot);
/* TX on or a key-up pending at t_ms (the local clock): the slot being filled and the rest of the
 * slot t_ms falls in are dropped, never decoded late; a slot already waiting for its decode stays */
void fx_cut(struct fx *e, int64_t t_ms);
/* decodes the waiting slot into the list; the spectrogram is free again
 * once it returns. The count, or -1 with nothing waiting */
int fx_decode(struct fx *e);
/* The same in slices, for a main loop that can't wait: the first call finds the
 * candidates, each next one tries up to max_cand of them. FX_DECODE_MORE while work is
 * left, then the list's length as fx_decode gives it; -1 when no slot waits. */
#define FX_DECODE_MORE (-2)
int fx_decode_step(struct fx *e, int max_cand);
/* the slot the list was heard in */
int64_t fx_list_slot(const struct fx *e);
/* a text as the decoder would list it (packed and unpacked by ft8_lib): to
 * check what's typed before it's sent. 0, or -1 when it doesn't encode */
int fx_parse(const char *text, struct fx_decode *d);
const struct fx_decode *fx_list(const struct fx *e, int *n);
/* the send buffer in the arena, for the glue */
struct fx_tx *fx_txbuf(struct fx *e);

struct fx_stats { uint32_t slots, decoded_slots, late_slots, lost_subblocks, resyncs, cut_slots; size_t arena_used; };
void fx_stats(const struct fx *e, struct fx_stats *s);
#endif
