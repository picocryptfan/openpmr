/* SPDX-License-Identifier: GPL-3.0-or-later
 * SSTV send: the rows the app sends ahead (SSTV_PUT), held in a ring of
 * SSTV_RING_ROWS rows for the encoder (sstv_tx's row callback). The main loop
 * puts parts of rows in order from x0 0; the audio interrupt takes a row when
 * its turn comes. A row not complete then is late: the encoder's row buffer
 * keeps the row before, so that row goes out twice, and it is counted. A put
 * is kept only for rows from the next one on air to SSTV_RING_ROWS past it, so
 * the slot the interrupt reads is never written while it reads it.
 * Header only: the firmware's glue and the host test include it.
 */
#ifndef SSTV_RING_H
#define SSTV_RING_H
#include <stdint.h>
#include <string.h>
#include "sstv.h"

#define SSTV_RING_ROWS 8u
#ifndef SSTV_RING_FENCE
#define SSTV_RING_FENCE() __asm__ volatile("" ::: "memory")   /* the glue gives __DSB() */
#endif

struct sstv_ring {
    uint16_t px[SSTV_RING_ROWS][SSTV_MAXW];     /* RGB565 */
    volatile uint16_t tag[SSTV_RING_ROWS];      /* the row a slot holds or is filling */
    volatile uint16_t got[SSTV_RING_ROWS];      /* its pixels in, from x0 0 */
    volatile uint16_t next;                     /* the next row the encoder takes */
    volatile uint16_t late;                     /* rows sent twice: not complete when their turn came */
    uint16_t w, rows;
};

static inline void sstv_ring_reset(struct sstv_ring *g, uint16_t w, uint16_t rows)
{
    for (unsigned i = 0; i < SSTV_RING_ROWS; i++) { g->tag[i] = 0xFFFFu; g->got[i] = 0; }
    g->next = 0; g->late = 0;
    g->w = w; g->rows = rows;
}

/* the main loop: n pixels (2n bytes, little-endian) of row at x0. 0 kept; 1 dropped: outside the window,
 * past the width, or a part before it missing */
static inline int sstv_ring_put(struct sstv_ring *g, uint16_t row, uint16_t x0, const uint8_t *px, uint16_t n)
{
    const uint16_t next = g->next;
    if (row < next || row >= (uint32_t)next + SSTV_RING_ROWS || row >= g->rows || n == 0u
        || (uint32_t)x0 + n > g->w) return 1;
    const unsigned i = row % SSTV_RING_ROWS;
    if (g->tag[i] != row) { g->got[i] = 0; SSTV_RING_FENCE(); g->tag[i] = row; }
    if (x0 > g->got[i]) return 1;
    memcpy(&g->px[i][x0], px, (size_t)n * 2u);
    SSTV_RING_FENCE();
    if ((uint16_t)(x0 + n) > g->got[i]) g->got[i] = (uint16_t)(x0 + n);
    return 0;
}

static inline int sstv_ring_ready(const struct sstv_ring *g, uint16_t row)
{
    const unsigned i = row % SSTV_RING_ROWS;
    return g->tag[i] == row && g->got[i] >= g->w;
}

/* the first row from the next on air the ring lacks (the app's next to send); rows when all are in */
static inline uint16_t sstv_ring_want(const struct sstv_ring *g)
{
    uint16_t r = g->next;
    while (r < g->rows && r < (uint32_t)g->next + SSTV_RING_ROWS && sstv_ring_ready(g, r)) r++;
    return r;
}

/* the audio interrupt, sstv_tx's row callback: out keeps the row before when this one is late */
static inline void sstv_ring_take(struct sstv_ring *g, uint16_t row, uint16_t *out, uint16_t w)
{
    if (w == g->w && sstv_ring_ready(g, row)) memcpy(out, g->px[row % SSTV_RING_ROWS], (size_t)w * 2u);
    else g->late++;
    if (row >= g->next) g->next = (uint16_t)(row + 1u);
}

static inline void sstv_ring_src(void *user, uint16_t row, uint16_t *rgb565, uint16_t width)
{
    sstv_ring_take((struct sstv_ring *)user, row, rgb565, width);
}
#endif
