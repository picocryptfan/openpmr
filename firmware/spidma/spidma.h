/* SPDX-License-Identifier: GPL-3.0-or-later
 * Panel pixels on a shared SPI bus by DMA, from two buffers: one is filled (high
 * byte first) while the other goes out, so the next line is built while the last
 * is on the wire. One bus owner at a time: every other user of the bus calls
 * spidma_wait first. No hardware here: the ops start and stop the run and read the
 * clock, so the logic runs on the host too. */
#ifndef SPIDMA_H
#define SPIDMA_H
#include <stdint.h>

typedef struct {
    int (*busy)(void *ctx);                                   /* 1 while the run started last is on the wire */
    int (*start)(void *ctx, const uint8_t *buf, uint32_t n);  /* 0: the run is out; else it couldn't start */
    void (*finish)(void *ctx);                                /* the run is done: give the bus back */
    void (*abort)(void *ctx);                                 /* the run ran out of time: stop it, give the bus back */
    int (*polled)(void *ctx, const uint8_t *buf, uint32_t n); /* the fallback, without DMA: 0 sent */
    uint32_t (*ms)(void *ctx);                                /* a millisecond clock */
    void *ctx;
} spidma_ops_t;

typedef struct {
    const spidma_ops_t *ops;
    uint8_t *buf[2];     /* each 2 * cap bytes, where the DMA can reach them */
    uint32_t cap;        /* pixels a buffer holds */
    uint8_t fill;        /* the buffer filled next; the other may be on the wire */
    uint8_t inflight;    /* a run is out */
    uint32_t runs;       /* runs started */
    uint32_t fallbacks;  /* chunks sent polled because a run couldn't start */
    uint32_t timeouts;   /* waits that ran out of time, each aborting its run */
} spidma_t;

void spidma_init(spidma_t *s, const spidma_ops_t *ops, uint8_t *b0, uint8_t *b1, uint32_t cap_pixels);

/* Until the run in flight is done. 0: the bus is free; 1: it ran past timeout_ms,
 * was aborted and counted. */
int spidma_wait(spidma_t *s, uint32_t timeout_ms);

/* Sends len pixels high byte first in runs of at most cap; returns at once with the
 * last run on the wire. Returns the failures: waits that ran out, polled sends that
 * failed. */
uint32_t spidma_pixels(spidma_t *s, const uint16_t *px, uint32_t len, uint32_t timeout_ms);

#endif
