/* SPDX-License-Identifier: GPL-3.0-or-later
 * FT2 on ft8_lib: FT4's frame (105 symbols of 4-GFSK, four Costas groups,
 * the same 77-bit message, scrambling, CRC14 and LDPC (174,91)) sent at twice
 * the rate: 288 samples a symbol at 12 kHz, 41.67 baud, tones 41.67 Hz apart.
 * Sources: POTACAT lib/ft2/ft2_constants.h and ft2_encode.c, Decodium 3.0
 * lib/ft2/ft2_params.f90 and genft2.f90 (docs/reports/ft2-core.md).
 * The shape of firmware/ft8 (fx.h): a slot engine fed audio, a decode list of
 * struct fx_decode, send samples from struct fx_tx. No allocation: the
 * working set is laid out in the mode arena by ft2_open. Never keys anything. */
#ifndef FT2_H
#define FT2_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "arena.h"
#include "fx.h"

#define FT2_RATE        12000u
#define FT2_NSPS        288                       /* samples a symbol at 12 kHz */
#define FT2_SYMBOL_T    (288.0f / 12000.0f)       /* 0.024 s */
#define FT2_PERIOD_MS   3800u                     /* POTACAT's cycle, slots counted from the epoch */
#define FT2_LATE_MS     500                       /* a slot whose audio starts later isn't decoded */

struct ft2_cfg {
    uint32_t in_rate;        /* 12000, 24000 or 48000 */
    int64_t  offset_ms;      /* UTC minus the local clock */
    uint32_t period_ms;      /* FT2_PERIOD_MS */
    uint16_t f_min, f_max;   /* audio range searched, Hz */
    uint16_t max_candidates;
    uint8_t  ldpc_iters;
    uint8_t  min_score;
};
void ft2_cfg_default(struct ft2_cfg *c, uint32_t in_rate);
int64_t ft2_slot_of(uint32_t period_ms, int64_t utc_ms);
int32_t ft2_ms_into(uint32_t period_ms, int64_t utc_ms);

/* the send: 0, or -1 when the text doesn't encode; fill with fx_tx_fill */
int ft2_tx_prepare(struct fx_tx *t, const char *text, float hz, uint32_t rate, uint32_t lead_ms);

struct ft2;
struct ft2 *ft2_open(struct arena *a, const struct ft2_cfg *c, enum arena_rc *rc);
enum arena_rc ft2_close(struct ft2 *e);
/* n samples at in_rate, the first taken at local time t_ms */
void ft2_feed(struct ft2 *e, const float *x, uint32_t n, int64_t t_ms);
/* FX_EV_SLOT when a new slot began, FX_EV_DECODE when a slot waits for its decode */
int ft2_poll(struct ft2 *e, int64_t t_ms, int64_t *slot);
/* TX on at t_ms: that slot isn't decoded */
void ft2_cut(struct ft2 *e, int64_t t_ms);
/* decodes the waiting slot: the count, or -1 with nothing waiting.
 * dt_cs in the list is from the slot's start (FT2 has no 0.5 s nominal) */
int ft2_decode(struct ft2 *e);
/* one slice of it, as fx_decode_step: the search FT2_SEARCH_ROWS rows a call (a row: one time offset across
 * the band), then max_cand candidates a call; FX_DECODE_MORE until done, then as ft2_decode */
#define FT2_SEARCH_ROWS 4
int ft2_decode_step(struct ft2 *e, int max_cand);
void ft2_set_offset(struct ft2 *e, int64_t offset_ms);

/* POTACAT counts 3.8 s cycles from 1970-01-01 00:00 UTC; a UTC day isn't a whole number of them (22736.8),
 * so a clock of the time of day needs the date: add ft2_day_phase_ms(days) to it before ft2_slot_of */
int64_t ft2_days_from_civil(int y, unsigned m, unsigned d);
uint32_t ft2_day_phase_ms(int64_t days, uint32_t period_ms);
/* the date's phase modulo two cycles (7,600 ms): a day isn't a whole number of pairs of cycles, so modulo one
 * cycle even and odd would flip at most midnights; modulo two they are the epoch's on either side */
uint32_t ft2_date_phase_ms(int64_t days);
/* the date that goes with a time of day tod_ms (ms from a midnight, may run past a day or below 0): ref_days and
 * ref_tod_ms are a date and a time of day taken together (the RTC's); the day for tod_ms is the one that puts it
 * nearest that instant, so a clock that has crossed UTC midnight before or after the reference gets its own date */
int64_t ft2_days_near(int64_t ref_days, int64_t ref_tod_ms, int64_t tod_ms);

/* the decode-time counter (the fork's pmr171_ft2_time, read by tools/swd/run.py diag): the first 8 words */
#define FT2_TIME_MAGIC 0x54325446u                /* "FT2T" */
#define FT2_TIME_WORDS 8u
struct ft2_time {
    uint32_t magic, decodes;
    uint32_t last_cyc, worst_cyc;                 /* CPU cycles a slot's decode took, all its slices */
    uint32_t last_ms, worst_ms;                   /* ms from its first slice to its end */
    uint32_t slice_worst, last_n;                 /* the longest slice, cycles; the last decode's count */
    uint32_t run_cyc, run_t0, running;            /* the decode under way */
};
void ft2_time_reset(struct ft2_time *t);
/* a slice took cycles, ended at now_ms and ft2_decode_step gave r */
void ft2_time_slice(struct ft2_time *t, uint32_t cycles, uint32_t now_ms, int r);
const struct fx_decode *ft2_list(const struct ft2 *e, int *n);
int64_t ft2_list_slot(const struct ft2 *e);
/* the slot's waterfall is filled and its decode done (or it had none to do: its audio started too late) */
bool ft2_slot_decoded(const struct ft2 *e, int64_t slot);
struct fx_tx *ft2_txbuf(struct ft2 *e);
size_t ft2_arena_used(const struct ft2 *e);
#endif
