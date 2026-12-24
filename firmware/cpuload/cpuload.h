/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the processor's load, from the core's cycle counter (cpu-idle).
 * The audio block handler and PendSV add their cycles to running totals (cpuload_add);
 * the main loop, once a pass, closes a window about 1 s long (cpuload_close) and writes
 * the last window's shares and the peaks since boot to a block read over SWD. Pure: the
 * cycle count, the millisecond tick and the totals come in as arguments, so the window
 * math and the counter's wrap are host-tested (firmware/test/test_cpuload.c).
 *
 * The main loop never waits (no WFI): it takes every cycle the handlers leave. So the
 * figure the loop can grow into is "free", wall time less the audio handler and PendSV;
 * how busy the loop itself is shows as its pass count and its longest pass. */
#ifndef CPULOAD_H
#define CPULOAD_H
#include <stdint.h>

#define CPULOAD_MAGIC  0x43505531u   /* "CPU1" */
#define CPULOAD_FULL   10000u        /* shares in hundredths of a percent */
#define CPULOAD_MAX_MS 8000u         /* a window or pass longer is dropped: the 32-bit counter
                                        wraps every 2^32 cycles, 10.7 s at 400 MHz */
#define CPULOAD_OVER   0xFFFFFFFFu   /* pass_max: a pass longer than CPULOAD_MAX_MS */

/* Running totals, written only by the handlers; they wrap freely, the main loop reads deltas.
 * The blk_ fields time the audio blocks' arrival (cpuload_block): blk_period, blk_late_at and
 * blk_seen are set once by the main loop (cpuload_block_arm), the rest only by the audio handler. */
typedef struct {
    uint32_t audio_cyc, audio_n, audio_max;     /* the audio block handler: cycles, entries, longest */
    uint32_t pendsv_cyc, pendsv_n, pendsv_max;  /* PendSV, less the audio blocks nested in it */
    uint32_t blk_period;   /* an audio block's nominal period, cycles; 0 until armed: no timing */
    uint32_t blk_late_at;  /* a gap over this is late: 1.5 periods */
    uint32_t blk_prev;     /* the cycle count at the last block's entry */
    uint32_t blk_seen;     /* 1 once a block has been stamped since arming */
    uint32_t blk_late, blk_missed, blk_gap_max;  /* since boot, saturating; the longest gap in cycles */
} cpuload_acc_t;

/* The block read over SWD by symbol (tools/swd/run.py diag's "cpu" lines). 23 words: words
 * 19-22 came after the first 19 (audio-late), so a reader tells the layouts apart by size. */
typedef struct {
    uint32_t magic;        /* 0  CPULOAD_MAGIC once the first window has started */
    uint32_t hz;           /* 1  cycles a second (SystemCoreClock): the window's length */
    uint32_t windows;      /* 2  windows closed since boot */
    uint32_t win_cyc;      /* 3  the last window's length, cycles */
    uint32_t audio_cyc;    /* 4  the last window: cycles in the audio block handler */
    uint32_t pendsv_cyc;   /* 5  the last window: cycles in PendSV, less nested audio */
    uint32_t audio_n;      /* 6  the last window: audio blocks */
    uint32_t pendsv_n;     /* 7  the last window: PendSV entries */
    uint32_t passes;       /* 8  the last window: main-loop passes */
    uint32_t audio_share;  /* 9  the last window: audio, hundredths of a percent */
    uint32_t pendsv_share; /* 10 the last window: PendSV */
    uint32_t free_share;   /* 11 the last window: the rest (the main loop and every other interrupt) */
    uint32_t audio_peak;   /* 12 the highest audio share of any window since boot */
    uint32_t pendsv_peak;  /* 13 the highest PendSV share */
    uint32_t both_peak;    /* 14 the highest audio plus PendSV share */
    uint32_t audio_max;    /* 15 the longest audio block since boot, cycles */
    uint32_t pendsv_max;   /* 16 the longest PendSV since boot, cycles, less nested audio */
    uint32_t pass_max;     /* 17 the longest main-loop pass since boot, cycles, interrupts in it
                                 included; CPULOAD_OVER past CPULOAD_MAX_MS */
    uint32_t dropped;      /* 18 windows dropped as longer than CPULOAD_MAX_MS */
    uint32_t blk_period;   /* 19 an audio block's nominal period, cycles (0: not armed) */
    uint32_t blk_late;     /* 20 audio blocks since boot that came over 1.5 periods after the last */
    uint32_t blk_missed;   /* 21 audio blocks since boot implied by those gaps beyond the one expected */
    uint32_t blk_gap_max;  /* 22 the longest gap between two audio blocks since boot, cycles */
} cpuload_t;

/* The main loop's own state between passes. */
typedef struct {
    uint32_t start_cyc, start_ms, last_cyc, last_ms, passes;
    cpuload_acc_t at;      /* the totals when this window started */
    uint8_t  started;
} cpuload_win_t;

/* A handler's exit: d cycles into its totals. Single writer per field set. */
static inline void cpuload_add(volatile uint32_t *cyc, volatile uint32_t *n, volatile uint32_t *max, uint32_t d)
{
    *cyc += d;
    *n += 1u;
    if (d > *max)
        *max = d;
}

/* PendSV's own cycles: its span less the audio cycles added while it ran (audio preempts it). */
static inline uint32_t cpuload_less_nested(uint32_t c0, uint32_t c1, uint32_t a0, uint32_t a1)
{
    const uint32_t span = c1 - c0, nested = a1 - a0;
    return nested < span ? span - nested : 0u;
}

/* Audio block timing (audio-late, issue #153): late and missed blocks from the cycle gap
 * between one block's entry and the next, the rule agreed in #153. A gap over 1.5 periods is
 * late, and implies round(gap / period) - 1 missed blocks.
 *
 * Why the gap and not a repeated half: the SAI2 receive DMA's stream (DMA2 stream 2) raises
 * its half and full transfer flags one period apart, and HAL_DMA_IRQHandler reads the flags
 * once and serves the half flag, then the full one, in the same call. When the interrupt comes
 * so late that both are set, the handler runs twice back to back, "which" 1 then 0, so the
 * halves still alternate and a repeated half never shows. On the cycle counter that case is
 * one long gap (late, counted), then a gap of one handler's run, then a gap of under a period
 * to the next flag; neither of the last two is over 1.5 periods, so the pair counts once. A
 * block whose deadline passed counts as missed even though the handler later ran for it: its
 * input half was partly overwritten or its output half played stale. The count is to the
 * nearest period, so an entry 0.5-1 period late, which loses no data, still counts 1.
 *
 * The first block after arming has no stamp before it and is skipped. Gaps cross the 32-bit
 * counter's wrap by unsigned subtraction, right for any gap under 2^32 cycles (10.7 s at
 * 400 MHz); a longer stop aliases. The counter stops while a debugger halts the core and the
 * DMA does not, so blocks lost in a halt don't show. */

/* The main loop, once, with the counter running: period the block's nominal period, cycles. */
static inline void cpuload_block_arm(volatile cpuload_acc_t *a, uint32_t period)
{
    a->blk_seen = 0u;
    a->blk_late_at = period + period / 2u;
    a->blk_period = period;        /* last: the handler times nothing while it is 0 */
}

static inline uint32_t cpuload_sat_add(uint32_t v, uint32_t d)
{
    return v + d < v ? 0xFFFFFFFFu : v + d;
}

/* The late path, rare, and the only division. gap is over 1.5 periods, so n is at least 2. */
static inline void cpuload_block_late(volatile cpuload_acc_t *a, uint32_t gap, uint32_t period)
{
    uint32_t n = gap / period;
    if (gap - n * period >= period - period / 2u)     /* to the nearest period, a half up */
        n++;
    a->blk_late = cpuload_sat_add(a->blk_late, 1u);
    a->blk_missed = cpuload_sat_add(a->blk_missed, n - 1u);
}

/* Each audio block's entry: c the cycle count there. Until armed, a load and a compare; after,
 * a subtraction, three compares and two stores on the usual path, no division. */
static inline void cpuload_block(volatile cpuload_acc_t *a, uint32_t c)
{
    const uint32_t period = a->blk_period;
    if (period == 0u)
        return;
    const uint32_t gap = c - a->blk_prev;
    a->blk_prev = c;
    if (!a->blk_seen)
    {
        a->blk_seen = 1u;
        return;
    }
    if (gap > a->blk_gap_max)
        a->blk_gap_max = gap;
    if (gap > a->blk_late_at)
        cpuload_block_late(a, gap, period);
}

/* part of whole in hundredths of a percent, at most CPULOAD_FULL. */
static inline uint32_t cpuload_share(uint32_t part, uint32_t whole)
{
    if (whole == 0u)
        return 0u;
    const uint64_t s = (uint64_t)part * CPULOAD_FULL / whole;
    return s > CPULOAD_FULL ? CPULOAD_FULL : (uint32_t)s;
}

static inline void cpuload_restart(cpuload_win_t *w, const cpuload_acc_t *acc, uint32_t cyc, uint32_t ms)
{
    w->start_cyc = cyc;
    w->start_ms = ms;
    w->passes = 0u;
    w->at = *acc;
}

/* Once a main-loop pass, after cpuload_pass: cyc the cycle counter, ms the millisecond tick,
 * hz the cycles a second. 1 when the window is due to close: only then does the caller copy
 * the handlers' totals and call cpuload_close, so the other passes cost a compare. */
static inline int cpuload_due(const cpuload_win_t *w, uint32_t cyc, uint32_t ms, uint32_t hz)
{
    return !w->started || cyc - w->start_cyc >= hz || ms - w->start_ms > CPULOAD_MAX_MS;
}

/* Every main-loop pass: counts it and keeps the longest gap between two passes. */
static inline void cpuload_pass(cpuload_t *s, cpuload_win_t *w, uint32_t cyc, uint32_t ms)
{
    if (w->started)
    {
        const uint32_t d = ms - w->last_ms > CPULOAD_MAX_MS ? CPULOAD_OVER : cyc - w->last_cyc;
        if (d > s->pass_max)
            s->pass_max = d;
        w->passes++;
    }
    w->last_cyc = cyc;
    w->last_ms = ms;
}

/* Close the window at cyc/ms with the handlers' totals acc, publish it, and start the next. */
static inline void cpuload_close(cpuload_t *s, cpuload_win_t *w, const cpuload_acc_t *acc,
                                 uint32_t cyc, uint32_t ms, uint32_t hz)
{
    s->hz = hz;
    s->audio_max = acc->audio_max;
    s->pendsv_max = acc->pendsv_max;
    s->blk_period = acc->blk_period;
    s->blk_late = acc->blk_late;
    s->blk_missed = acc->blk_missed;
    s->blk_gap_max = acc->blk_gap_max;
    if (!w->started)
    {
        w->started = 1u;
        s->magic = CPULOAD_MAGIC;
        cpuload_restart(w, acc, cyc, ms);
        return;
    }
    if (ms - w->start_ms > CPULOAD_MAX_MS)      /* the counter may have wrapped: no figure */
    {
        s->dropped++;
        cpuload_restart(w, acc, cyc, ms);
        return;
    }
    const uint32_t win = cyc - w->start_cyc;
    const uint32_t a = acc->audio_cyc - w->at.audio_cyc, p = acc->pendsv_cyc - w->at.pendsv_cyc;
    s->win_cyc = win;
    s->audio_cyc = a;
    s->pendsv_cyc = p;
    s->audio_n = acc->audio_n - w->at.audio_n;
    s->pendsv_n = acc->pendsv_n - w->at.pendsv_n;
    s->passes = w->passes;
    s->audio_share = cpuload_share(a, win);
    s->pendsv_share = cpuload_share(p, win);
    const uint32_t both = cpuload_share(a + p, win);
    s->free_share = CPULOAD_FULL - both;
    if (s->audio_share > s->audio_peak)
        s->audio_peak = s->audio_share;
    if (s->pendsv_share > s->pendsv_peak)
        s->pendsv_peak = s->pendsv_share;
    if (both > s->both_peak)
        s->both_peak = both;
    s->windows++;
    cpuload_restart(w, acc, cyc, ms);
}

#endif
