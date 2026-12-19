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

/* Running totals, written only by the handlers; they wrap freely, the main loop reads deltas. */
typedef struct {
    uint32_t audio_cyc, audio_n, audio_max;     /* the audio block handler: cycles, entries, longest */
    uint32_t pendsv_cyc, pendsv_n, pendsv_max;  /* PendSV, less the audio blocks nested in it */
} cpuload_acc_t;

/* The block read over SWD by symbol (tools/swd/run.py diag's "cpu" lines). 19 words. */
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
