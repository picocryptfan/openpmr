/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the scan engine.
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * A pure state machine: each call to scan_step() takes the time, the squelch
 * state, PTT and one operator key, and says what to tune. It never transmits
 * and has no TX output: PTT stops it. Portable C11, no allocation, no clock
 * of its own. Times are in ms and wrap safely (u32 differences).
 */
#ifndef PMR171_SCAN_H
#define PMR171_SCAN_H
#include <stdint.h>
#include <stdbool.h>

#define SCAN_NO_MEM 0xFFFFu

struct scan_target { uint32_t hz; uint8_t mode; };   /* mode as the radio's own table */

/* Memory source: true when `idx` is in use and not skipped, with its target. */
typedef bool (*scan_mem_fn)(void *ctx, uint16_t idx, struct scan_target *t);

enum scan_resume { SCAN_RESUME_CARRIER = 0, SCAN_RESUME_TIME = 1, SCAN_RESUME_STOP = 2 };
enum scan_key    { SCAN_KEY_NONE = 0, SCAN_KEY_STOP, SCAN_KEY_UP, SCAN_KEY_DOWN };
enum scan_phase  { SCAN_IDLE = 0, SCAN_SETTLE, SCAN_LISTEN, SCAN_HOLD, SCAN_HANG };
enum scan_stop   { SCAN_STOP_NONE = 0, SCAN_STOP_KEY, SCAN_STOP_PTT, SCAN_STOP_SIGNAL, SCAN_STOP_EMPTY };

struct scan_cfg {
    uint32_t settle_ms;      /* after each retune, squelch not trusted         */
    uint32_t flicker_ms;     /* a squelch change shorter than this is ignored  */
    uint32_t hang_ms;        /* carrier resume: wait this long after the drop  */
    uint32_t time_ms;        /* time resume: leave a signal after this long    */
    uint32_t prio_every_ms;  /* priority channel checked this often (0 = off)  */
    uint32_t prio_dwell_ms;  /* time on the priority channel, settle included  */
    uint8_t  resume;         /* enum scan_resume                               */
};
void scan_defaults(struct scan_cfg *c);

struct scan {
    struct scan_cfg cfg;
    uint8_t  phase, stop, kind, on_prio, prio_set, restore, sq, edge;
    int8_t   dir;
    scan_mem_fn mem; void *ctx; uint16_t first, count, idx;   /* idx: the place, first + idx the channel */
    uint32_t lo, hi, step; uint8_t band_mode;
    struct scan_target cur, prio, ret;
    uint16_t prio_mem;               /* review-251 F2: the priority channel's number, SCAN_NO_MEM none */
    uint16_t ret_idx; uint8_t ret_phase; uint32_t ret_t_phase, ret_t_hold;
    uint32_t t_phase, t_edge, t_hold, t_prio, t_tune;
};

struct scan_in  { uint32_t now_ms; bool carrier; bool ptt; uint8_t key; };
struct scan_out {
    bool     active;   /* scanning (any phase but idle)                        */
    bool     retune;   /* tune to hz/mode now, before anything else this tick  */
    uint32_t hz; uint8_t mode;
    uint16_t mem;      /* memory index of hz, or SCAN_NO_MEM                    */
    uint8_t  phase, stop, on_prio;
};

/* Start a memory scan of `count` channels from number `first` (0, or a built-in list's first address: world-scan), at the
 * first usable one at or after number `from`. `fn` gets, and out.mem gives, the channel's number, first included.
 * Returns 0, or -1 (and stays idle, stop = EMPTY) when no channel is usable. */
int scan_start_memory(struct scan *s, const struct scan_cfg *c, scan_mem_fn fn, void *ctx,
                      uint16_t first, uint16_t count, uint16_t from, uint32_t now_ms);
/* Start a band scan over lo..hi in `step`, at `from_hz` put on the step grid.
 * Returns 0, or -1 for an empty band or a zero step. */
int scan_start_band(struct scan *s, const struct scan_cfg *c, uint32_t lo, uint32_t hi,
                    uint32_t step, uint8_t mode, uint32_t from_hz, uint32_t now_ms);
/* The priority channel, after a start; NULL turns it off. */
void scan_set_priority(struct scan *s, const struct scan_target *p);
/* Its channel number, out.mem while the scan is on it and after a stop there (after scan_set_priority,
 * which sets none). */
void scan_set_priority_mem(struct scan *s, uint16_t mem);
struct scan_out scan_step(struct scan *s, const struct scan_in *in);
/* True while a PTT stop would retune: on the priority channel, the operator not hearing it (recall-keyed-4). */
bool scan_ptt_returns(const struct scan *s);
#endif
