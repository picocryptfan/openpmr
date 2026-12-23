/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the panel's pixel runs by DMA (spidma/spidma.c): chunking, the
 * buffer swap, the bus wait and its timeout, the polled fallback. */
#include <stdio.h>
#include <string.h>
#include "spidma.h"
#include "spibus.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* A fake bus: a run stays busy for `hold` polls; its bytes are taken off the buffer
 * when it ends, so a buffer written while on the wire shows up as wrong bytes. */
typedef struct {
    const uint8_t *run; uint32_t run_n; int left, hold, stuck, refuse, polled_fail;
    uint8_t wire[8192]; uint32_t wire_n;
    int starts, finishes, aborts, polls;
    uint32_t sizes[16]; const uint8_t *bufs[16];
    uint32_t now;
} fake_t;

static void take(fake_t *f) { memcpy(f->wire + f->wire_n, f->run, f->run_n); f->wire_n += f->run_n; f->run = 0; }
static int busy(void *c) { fake_t *f = c; f->now++; if (f->stuck) return 1; return f->left-- > 0; }
static int start(void *c, const uint8_t *b, uint32_t n)
{
    fake_t *f = c;
    if (f->refuse) return -1;
    CHECK(f->run == 0);   /* one run at a time */
    if (f->starts < 16) { f->sizes[f->starts] = n; f->bufs[f->starts] = b; }
    f->starts++; f->run = b; f->run_n = n; f->left = f->hold;
    return 0;
}
static void finish(void *c) { fake_t *f = c; f->finishes++; take(f); }
static void abort_(void *c) { fake_t *f = c; f->aborts++; f->run = 0; }
static int polled(void *c, const uint8_t *b, uint32_t n)
{
    fake_t *f = c; f->polls++;
    memcpy(f->wire + f->wire_n, b, n); f->wire_n += n;
    return f->polled_fail;
}
static uint32_t ms(void *c) { return ((fake_t *)c)->now; }

static fake_t f;
static const spidma_ops_t ops = { busy, start, finish, abort_, polled, ms, &f };
static uint8_t b0[64], b1[64];
static spidma_t s;

static void reset(int hold) { memset(&f, 0, sizeof f); f.hold = hold; memset(b0, 0, sizeof b0); memset(b1, 0, sizeof b1); spidma_init(&s, &ops, b0, b1, 32); }

static int wire_is(const uint16_t *px, uint32_t n)
{
    if (f.wire_n != 2u * n) return 0;
    for (uint32_t i = 0; i < n; i++)
        if (f.wire[2 * i] != (px[i] >> 8) || f.wire[2 * i + 1] != (px[i] & 0xFF)) return 0;
    return 1;
}

int main(void)
{
    uint16_t px[200];
    for (unsigned i = 0; i < 200; i++) px[i] = (uint16_t)(0x1234u + i * 0x0101u);

    /* chunking: 70 pixels in runs of 32, 32, 6; the last left on the wire */
    reset(5);
    CHECK(spidma_pixels(&s, px, 70, 100) == 0);
    CHECK(f.starts == 3 && f.sizes[0] == 64 && f.sizes[1] == 64 && f.sizes[2] == 12);
    CHECK(s.inflight == 1 && f.finishes == 2);
    CHECK(spidma_wait(&s, 100) == 0 && f.finishes == 3 && s.inflight == 0);
    CHECK(wire_is(px, 70));
    CHECK(spidma_wait(&s, 100) == 0 && f.finishes == 3);   /* nothing out: no finish */

    /* the buffer swap: runs alternate, and calls of one line each keep the order */
    reset(40);
    for (unsigned k = 0; k < 6; k++) spidma_pixels(&s, px + 30 * k, 30, 100);
    spidma_wait(&s, 100);
    CHECK(f.starts == 6 && s.runs == 6);
    for (int k = 1; k < 6; k++) CHECK(f.bufs[k] != f.bufs[k - 1]);
    CHECK(wire_is(px, 180));

    /* the bus wait times out: counted, the run aborted, the next run goes out */
    reset(0);
    spidma_pixels(&s, px, 10, 100);
    f.stuck = 1;
    CHECK(spidma_wait(&s, 50) == 1 && s.timeouts == 1 && f.aborts == 1 && s.inflight == 0);
    CHECK(f.now > 50);
    f.stuck = 0; f.wire_n = 0;
    CHECK(spidma_pixels(&s, px, 10, 100) == 0 && spidma_wait(&s, 100) == 0);
    CHECK(wire_is(px, 10));
    f.stuck = 1;
    CHECK(spidma_pixels(&s, px, 40, 20) == 1 && s.timeouts == 2);   /* the second chunk's wait */

    /* the fallback: a run that can't start goes out polled, counted, in order */
    reset(3);
    spidma_pixels(&s, px, 20, 100);
    f.refuse = 1;
    CHECK(spidma_pixels(&s, px + 20, 40, 100) == 0);
    CHECK(s.fallbacks == 2 && f.polls == 2 && s.inflight == 0 && f.finishes == 1);
    CHECK(wire_is(px, 60));
    f.polled_fail = 1;
    CHECK(spidma_pixels(&s, px, 5, 100) == 1 && s.fallbacks == 3);

    /* rx-waterfall-2: each SPI2 user's divider; only MBR (bits 30:28) moves */
    CHECK(spibus_div(SPIBUS_PANEL_WRITE, 0) == 2u && spibus_div(SPIBUS_PANEL_WRITE, 1) == 8u);
    CHECK(spibus_div(SPIBUS_BK4819, 0) == 8u && spibus_div(SPIBUS_BK4819, 1) == 8u);
    for (int slow = 0; slow < 2; slow++) {                         /* a panel read: 150 ns a clock at least, at 64 MHz */
        const uint32_t div = spibus_div(SPIBUS_PANEL_READ, slow);
        CHECK((2u << spibus_mbr(div)) == div && div * 1000u / 64u >= 150u);
    }
    CHECK(spibus_mbr(2) == 0u && spibus_mbr(4) == 1u && spibus_mbr(8) == 2u && spibus_mbr(256) == 7u);
    CHECK(spibus_mbr(3) == 1u && spibus_mbr(1000) == 7u);
    CHECK(spibus_cfg1(0x20000007u, 2u) == 0x00000007u);             /* SPI_BAUDRATEPRESCALER_8 -> _2, DSIZE kept */
    CHECK(spibus_cfg1(0x00008007u, 8u) == 0x20008007u);             /* TXDMAEN and DSIZE kept */
    CHECK(spibus_cfg1(0xFFFFFFFFu, 2u) == 0x8FFFFFFFu);
    CHECK(spibus_cfg1(spibus_cfg1(0x20000007u, 2u), 8u) == 0x20000007u);

    printf("spidma: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
