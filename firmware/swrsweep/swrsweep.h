/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the SWR sweep (portable C11, no hardware).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Roadmap 26.  A range, a number of points, and for each point: tune, wait a
 * settle time, read forward and reflected power over a dwell, work out SWR by
 * UHSDR's formula (radio_management.c), keep it.  Live mode repeats until
 * stopped.  Driven by sws_tick() from the main loop; the glue does the tuning,
 * keying and reading the engine asks for, through the TX policy and txprotect.
 *
 * Every point is asked of the TX policy (port.check) before it is tuned; a
 * refusal stops the sweep and unkeys.  The whole range must sit on one filter
 * selection (port.select gives the band-pass entry and low-pass setting for a
 * frequency): a range that crosses a relay edge is refused at the start, never
 * split, so no relay switches while keyed.  Power: the lowest step, asked for
 * before the key-up and checked every keyed tick.  At the first point, with forward power
 * under SWS_MIN_CALC_W, it is read again a step higher, up to rise_max steps
 * (the glue: the sweep's own, about 5 W as a tune, whatever power is set); the step
 * stays for the rest of the sweep (sweep-power; Aram, #407; sweep-fix).  sweep-low: those steps are a table's, and on a band
 * read on another kind of radio, or into a bad match, they can give far too little; a sweep of one pass then goes on up by
 * what the meters read (rise_most), and any point that reads too much takes the power down a step (over_w).  sweep-fix-2 (the owner, 29 Dec 2026): a high SWR
 * doesn't end a sweep of one pass, so a bad antenna shows its whole band: the SWR trip is off while it is keyed
 * (out.swr_scan), held by two limits of its own, its power step (power_is_lowest, rise_max) and pass_ms keyed.  A live
 * sweep has no such end, so over the lowest step the trip acts there by the tune's rule (sweep-power-2).  Every other
 * protection ends either.
 */
#ifndef PMR171_SWRSWEEP_H
#define PMR171_SWRSWEEP_H

#include <stddef.h>
#include <stdint.h>
#include "txpolicy.h"
#include "txprotect.h"

#define SWS_POINTS_MAX        256u
#define SWS_POINTS_MIN        2u
#define SWS_POINTS_DEFAULT    25u    /* sweep-fix: the stock's count */
#define SWS_SETTLE_DEFAULT_MS 10u    /* synthesizer; no relay moves inside one selection */
#define SWS_SETTLE_MIN_MS     2u
#define SWS_SETTLE_MAX_MS     200u
#define SWS_DWELL_DEFAULT_MS  20u
#define SWS_DWELL_MIN_MS      5u
#define SWS_DWELL_MAX_MS      500u
#define SWS_CW_TUNE_HZ        750u   /* the CW offset in tune: TXC_CW_TUNE_HZ, PMR171_CW_TUNE_HZ (the policy glue) */
#define SWS_TUNE_TICKS_MAX    32u    /* ticks off the point before the sweep ends (SWS_STOP_RETUNE): the UI retunes in one
                                      * state of eight, a main-loop pass each, so a round is at most about 9 ticks */
/* fresh meter results a point waits for after its restart, each a full average of 5 reads: as many reads as the stock's.
 * sweep-fix-2: one is enough on the radio: in the runs of 29 Dec the first after a power step read as the later ones did */
#define SWS_POINT_RESULTS     1u
#define SWS_READ_TICKS_MAX    40u    /* dwell ticks without them before the sweep ends (SWS_STOP_NO_READ): a result
                                      * comes every 5 reads, a read a pass, so about 5 ticks at any pass length */
#define SWS_MIN_CALC_W        0.25f  /* UHSDR's SWR_MIN_CALC_POWER (ui_driver.h) */
/* sweep-fix: the least forward for an SWR, by the reflected detector's rest: this many times it, where that is under
 * SWS_MIN_CALC_W and never under SWS_LEAST_W.  The rest is then a seventh of forward at most, and the stock's formula shows a
 * good load as 1.7 at most (test_swrsweep), as it can at 0.25 W too.  No rest read: SWS_MIN_CALC_W */
#define SWS_REST_X      7.0f
#define SWS_LEAST_W     0.15f
/* sweep-low: watts as the Watt protection takes them (sws_in_t.most_w), the larger of forward and reflected.  A step past
 * rise_max only under SWS_MORE_W: a step gives at most twice the one before it from 2 W up (tools/watts/readings.txt), so
 * about 7 W, and over SWS_OVER_W the power goes a step down again.  3.5 W is the stock's 0.25 W, where the climb ends anyway */
#define SWS_MORE_W      3.5f
#define SWS_OVER_W      6.0f
#define SWS_FAR_X       1.5f   /* this many times over_w: more than one step's worth too much */
#define SWS_FLAT_SWR    180u   /* sws_flat: the lowest point at least this; a good load never reads it */
#define SWS_FLAT_PCT    6u     /*           the five parts' means this near each other */
#define SWS_FLAT_WIDTH  50u    /*           the range at least 1/50 of its frequency */
#define SWS_FLAT_TEXT   "SWR doesn't change: curve not trusted"
/* in.hold longer than this before the first key-up: stopped unkeyed. sweep-fix-3: was 500; 20 tuner relays at two passes of
 * 17 ms each (29 Dec 2026) and their settle take 0.7 s */
#define SWS_HOLD_MAX_MS       2000u
#define SWS_PASS_MS           6000u  /* sweep-fix-2: a sweep of one pass keyed this long ends: about twice the time it takes (test_time) */
#define SWS_OVER10            1000u  /* x100: from here an SWR is shown as over 10 */
#define SWS_KEY_CAP_S         TXPR_TOT_MAX  /* TOT off: the sweep still unkeys after this long keyed */
#define SWS_UNREAD            0u     /* swr[] value: forward power under SWS_MIN_CALC_W, or no reading */
#define SWS_SWR_INF           0xFFFFu/* swr[] value: reflected at or above forward */

typedef enum {
    SWS_OK = 0,
    SWS_ERR_RANGE,        /* start 0, or end not above start */
    SWS_ERR_POINTS,
    SWS_ERR_SETTLE,
    SWS_ERR_DWELL,
    SWS_ERR_FILTER_EDGE,  /* the range crosses a filter relay edge, or a selection is unknown */
    SWS_ERR_PORT,         /* no check or select function */
    SWS_ERR_BUSY,         /* a sweep is running */
    SWS_ERR_TX,           /* the radio is already in TX (VOX, a beacon, PTT): the sweep never starts keyed */
    SWS_ERR_SPLIT,        /* sweep-split: split is on (txrefuse's TXR_SWEEP_SPLIT, 71) */
    SWS_ERR_COUNT
} sws_err_t;

typedef enum {
    SWS_STOP_NONE = 0,    /* running, or never started */
    SWS_STOP_DONE,        /* one sweep finished */
    SWS_STOP_KEY,         /* the stop key */
    SWS_STOP_PTT,
    SWS_STOP_PROTECT,     /* a txprotect trip or refusal other than SWR (sws_t.tripped) */
    SWS_STOP_POLICY,      /* the TX policy refused a point (sws_t.refused) */
    SWS_STOP_TOT,         /* keyed past TOT-TIMER, or past SWS_KEY_CAP_S with TOT off */
    SWS_STOP_POWER,       /* the power is not the one asked for */
    SWS_STOP_UNKEYED,     /* the radio left TX while the sweep was keyed, or in.hold past SWS_HOLD_MAX_MS */
    SWS_STOP_RETUNE,      /* the radio didn't land on a point within SWS_TUNE_TICKS_MAX ticks */
    SWS_STOP_NO_READ,     /* a point had no fresh meter result within SWS_READ_TICKS_MAX ticks; or a live sweep's
                           * whole pass, at the highest step it may use, had no point with enough power for an SWR */
    SWS_STOP_SWR,         /* over the lowest step: the SWR trip, by the tune's rule (sws_swr_end) */
    SWS_STOP_SPLIT,       /* sweep-split: split turned on: a key-up would send on the TX VFO */
    SWS_STOP_LONG,        /* sweep-fix-2: one pass keyed for pass_ms */
    SWS_STOP_COUNT
} sws_stop_t;

typedef struct {
    uint32_t lo_hz, hi_hz;   /* both ends are points */
    uint16_t points;
    uint16_t settle_ms, dwell_ms;
    _Bool    live;           /* repeat until stopped */
    uint8_t  rise_max;       /* power steps above the lowest the sweep may go to get a reading; 0: the lowest only */
    uint8_t  rise_most;      /* sweep-low: past rise_max, up to here, only on forward power seen and under more_w; 0 or less than rise_max: none */
    float    more_w, over_w; /* sweep-low: SWS_MORE_W and SWS_OVER_W, less under a low Watt protection */
    uint32_t pass_ms;        /* one pass: keyed at most this long; at most SWS_KEY_CAP_S */
    float    rest_w;         /* reflected as read in receive, 0 not known: what an SWR's least forward goes by (sws_least_w) */
} sws_cfg_t;

typedef struct {
    /* The TX policy's key-up answer for a point (the glue: txp_check_tx with
     * the switch's selection, in the mode the sweep keys). */
    txp_result_t (*check)(void *ctx, uint32_t hz);
    /* The filter selection the switch picks for hz; 0: unknown. */
    _Bool (*select)(void *ctx, uint32_t hz, txp_sel_t *sel);
    void *ctx;
    /* sweep-split: 1 while split is on.  The sweep tunes its points on the RX dial and a split key-up
     * sends on the TX VFO, so split on refuses the start (SWS_ERR_SPLIT, txrefuse's 71) and ends a
     * running sweep unkeyed (SWS_STOP_SPLIT).  Required: a port without it is SWS_ERR_PORT. */
    _Bool (*split)(void *ctx);
} sws_port_t;

typedef struct {
    uint32_t      dt_ms;            /* since the last tick */
    _Bool         stop_key, ptt;    /* pressed since the last tick */
    _Bool         tx_other;         /* in TX, not keyed by the sweep (VOX, a beacon, CAT, a dit): ends it as PTT does */
    _Bool         keyed;            /* the radio is in TX now */
    _Bool         hold;             /* a key-up would be refused for now (channel mode's apply): PH_KEY waits */
    _Bool         power_is_lowest;  /* the power level is the one asked for now (the lowest step plus sws_out_t.rise) */
    _Bool         no_rise;          /* a protection holds the power down: no step up */
    txpr_reason_t tripped;          /* txprotect: a trip, its latch, or its key-up refusal */
    uint8_t       tot_s;            /* TOT-TIMER as stored (txpr_tot_short_s) */
    _Bool         reading;          /* a new forward and reflected reading this tick */
    uint32_t      tuned_hz;         /* the frequency the radio is on now (df.tune_old once it equals df.tune_new);
                                     * 0: a retune is pending.  A point is settled and read only on its own. */
    float         fwd_w, rev_w;
    float         most_w;           /* sweep-low: with the reading, the larger of forward and reflected in real watts */
    _Bool         seen;             /*            and the forward detector over its rest */
} sws_in_t;

typedef struct {
    _Bool    key;           /* keyed now */
    _Bool    swr_scan;      /* txprotect's scan flag: set only while keyed */
    _Bool    power_lowest;  /* hold the power: the lowest step plus rise */
    uint8_t  rise;          /* steps above the lowest, from this tick on; only while the sweep runs */
    uint32_t freq_hz;       /* tune here now; 0: no change */
    _Bool    changed;       /* a point, the best match or the state changed: redraw */
    _Bool    restart;       /* meter-reads: a point's dwell starts, the radio on the point (sws_in_t.tuned_hz)
                             * and settled: restart the meters' average now, so each reading in the dwell is a
                             * full result of this point's reads only (a move off the point drops the dwell) */
} sws_out_t;

typedef struct {
    sws_cfg_t     cfg;
    sws_port_t    port;
    uint8_t       phase;
    uint8_t       rise;         /* power steps above the lowest: kept after the sweep's end, for the screen */
    uint16_t      idx;          /* the point being read */
    uint32_t      phase_ms, keyed_ms;
    float         most_w;       /* sweep-low: the most of this dwell's readings */
    _Bool         seen, fell;   /*            fell: a point read over over_w and the power came down: no step up after it */
    float         fwd_sum, rev_sum, fwd_min;   /* fwd_min: the least forward of the points kept */
    uint16_t      n_read;
    uint16_t      off_ticks;    /* ticks this point has waited for the radio to land on it */
    uint16_t      dwell_ticks;  /* ticks of this point's dwell */
    uint16_t      swr[SWS_POINTS_MAX];   /* SWR x100; SWS_UNREAD, SWS_SWR_INF */
    uint32_t      sweeps;       /* sweeps finished since the start */
    uint16_t      best_idx, best_swr;    /* best_swr SWS_UNREAD: none read */
    uint16_t      marker;
    sws_stop_t    stop;
    txp_result_t  refused;
    txpr_reason_t tripped;
} sws_t;

void        sws_cfg_default(sws_cfg_t *c, uint32_t lo_hz, uint32_t hi_hz);
sws_err_t   sws_check_cfg(const sws_cfg_t *c, const sws_port_t *port);
void        sws_init(sws_t *s);
sws_err_t   sws_start(sws_t *s, const sws_cfg_t *c, const sws_port_t *port);
/* How far inside a band's edges a CW sweep's dial must stay, as the policy checks a CW key-up (the dial
 * plus and minus the sidetone and SWS_CW_TUNE_HZ, each with CW's occupied span, txp_mode_span): the larger
 * offset plus the span's wider side. */
uint32_t    sws_cw_margin_hz(uint32_t sidetone_hz);
/* Both ends moved inward by margin_hz, so a sweep over a band's edges keys no carrier past them;
 * SWS_ERR_RANGE (c unchanged) when nothing is left. */
sws_err_t   sws_cfg_inset(sws_cfg_t *c, uint32_t margin_hz);
/* Fits a band's range to what the TX policy allows (port.check, as each point is checked): lo moves up
 * to the lowest allowed frequency, hi down to the highest of the run of allowed frequencies that starts
 * there, found on a grid of SWS_FIT_STEPS steps and to the hertz at each end.  A sweep over a band list's
 * edges then sweeps what the user's TX settings allow instead of stopping at its first point (Aram's
 * review of #74, d23951bc: 60 m, and the narrower regional bands).  Every point is still checked as it
 * is tuned.  SWS_ERR_RANGE, c unchanged: nothing allowed on the grid (the sweep's first point then says
 * why), or under 2 Hz; SWS_ERR_PORT: no check function. */
#define SWS_FIT_STEPS 256u
sws_err_t   sws_cfg_fit(sws_cfg_t *c, const sws_port_t *port);
/* Whether a sweep may start now: SWS_ERR_TX while the radio is in TX, SWS_ERR_BUSY while one runs. */
sws_err_t   sws_may_start(const sws_t *s, _Bool tx);
/* Ends a running sweep at once (power off): stop SWS_STOP_KEY, unkeyed; a later start is allowed. */
void        sws_halt(sws_t *s);
void        sws_tick(sws_t *s, const sws_in_t *in, sws_out_t *out);
_Bool       sws_running(const sws_t *s);
_Bool       sws_none_read(const sws_t *s);   /* a sweep ran to its last point and no point gave an SWR: too little forward power; not SWS_STOP_NO_READ's, which says so itself */
uint32_t    sws_freq(const sws_t *s, uint16_t i);
/* UHSDR's formula, x100; forward under least_w unread, unless reflected isn't: then all of it comes back, SWS_SWR_INF */
uint16_t    sws_swr_x100(float fwd_w, float rev_w, float least_w);
float       sws_least_w(float rest_w);
/* sweep-fix: a whole sweep of a band at least 2 % wide, every point read well over the rest, no point under SWS_FLAT_SWR, and
 * the SWR the same from end to end within the noise: a carrier that didn't move looks so (29 Dec 2026).  A good load never
 * does, whatever its rest: it reads under SWS_FLAT_SWR.  A 100 ohm load or an antenna on a very lossy line can */
_Bool       sws_flat(const sws_t *s);
void        sws_marker_move(sws_t *s, int delta);
/* The carrier's mode, as the stock's key helper (0x08057234 keys the sweep as the tune: CW, the mode
 * put back after; docs/stock-firmware.md, tune-ui), so an HF key-up holds the strobe low as at any CW
 * key-up.  The glue calls it every tick after sws_tick, also once the sweep has ended: cw is its own
 * flag (1 while CW is set for the sweep), key_up 1 when it keys now (out.key, not keyed), tx 1 while
 * the radio is in TX.  SWS_CW_SET: keep the user's mode and set CW, then key, in this tick (a sweep's
 * later key-ups find CW set).  SWS_CW_BACK: the sweep has ended (any end) and the radio is out of TX:
 * put the user's mode back now.  SWS_CW_KEEP: nothing to do. */
typedef enum { SWS_CW_KEEP, SWS_CW_SET, SWS_CW_BACK } sws_cw_t;
sws_cw_t    sws_cw_step(const sws_t *s, uint8_t *cw, _Bool key_up, _Bool tx);
uint16_t    sws_marker_swr(const sws_t *s);
const char *sws_err_text(sws_err_t e);
const char *sws_stop_text(sws_stop_t r);
/* a sweep the SWR trip ended (SWS_STOP_SWR), with the point it was on: "SWR over 10 at 7.180: sweep ended" */
void        sws_swr_end(const sws_t *s, char *t, size_t n);

#endif
