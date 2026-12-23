/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read: the clock chip's and the expanders' real registers (clkread.h). */
#include <string.h>
#include "clkread.h"

static uint8_t read_one(const clkread_io_t *io, uint8_t addr7, uint8_t reg, uint8_t *val, size_t len)
{
    softi2c_status_t st = SOFTI2C_NACK;
    for (uint8_t t = 1; t <= CLKREAD_TRIES; t++) {
        st = io->rd(io->ctx, addr7, reg, val, len);
        if (st == SOFTI2C_OK) return t;
    }
    memset(val, 0, len);
    return (uint8_t)(0x80u | (unsigned)st);
}

void clkread_take(const clkread_io_t *io, clkread_copy_t *c)
{
    const uint32_t t0 = io->now_ms(io->ctx);
    uint8_t v = 0, ready = 0;
    memset(c, 0, sizeof *c);
    for (;;) {   /* AN619, register 0: SYS_INIT is set until the chip has loaded its registers */
        ready = io->rd(io->ctx, CLKREAD_SI_ADDR7, 0, &v, 1) == SOFTI2C_OK && !(v & 0x80u);
        if (ready || c->ready_ms >= CLKREAD_READY_MS) break;
        io->wait_ms(io->ctx, 1);
        c->ready_ms++;
    }
    for (unsigned i = 0; i < CLKREAD_SI_N; i++) {
        if (i % CLKREAD_KICK == 0) io->kick(io->ctx);
        c->si_st[i] = read_one(io, CLKREAD_SI_ADDR7, (uint8_t)i, &c->si[i], 1);
    }
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        io->kick(io->ctx);
        for (unsigned k = 0; k < 4; k++) {
            uint8_t b[2];
            c->exp_st[n][k] = read_one(io, expander_startup[n].addr7, (uint8_t)(2 * k), b, 2);
            c->exp[n][k] = (uint16_t)(b[0] | b[1] << 8);
        }
    }
    io->kick(io->ctx);
    c->t_ms = io->now_ms(io->ctx);
    c->took_ms = (uint16_t)(c->t_ms - t0);
    c->done = ready ? 1 : 2;
}

unsigned clkread_raw(const clkread_io_t *io, uint8_t raw[CLKREAD_RAW_N][CLKREAD_RAW_LEN])
{
    unsigned bad = 0;
    for (unsigned i = 0; i < CLKREAD_RAW_N; i++) {
        io->kick(io->ctx);
        if (read_one(io, CLKREAD_SI_ADDR7, (uint8_t)(i * CLKREAD_RAW_STEP), raw[i], CLKREAD_RAW_LEN) & 0x80u) bad++;
    }
    return bad;
}

void clkread_first(const clkread_io_t *io, clkread_t *r)
{
    memset(r, 0, sizeof *r);
    clkread_take(io, &r->c[0]);
    r->size = sizeof *r;
    r->magic = CLKREAD_MAGIC;
}

uint32_t clkread_may_write(const clkread_radio_t *now)
{
    return now->keyed ? CLKREAD_REF_KEYED : now->tune ? CLKREAD_REF_TUNE : !now->tx_lock ? CLKREAD_REF_UNLOCKED : CLKREAD_OK;
}

int clkread_loop(const clkread_io_t *io, clkread_t *r, const clkread_radio_t *now, uint32_t loop_ms,
                 int (*write)(si5351_result_t *wr))
{
    if (r->magic != CLKREAD_MAGIC) return 0;
    if (!r->c[1].done) {
        if (loop_ms >= CLKREAD_SETTLE_MS && !now->keyed) clkread_take(io, &r->c[1]);
        return 0;                      /* the word waits for copy 1 */
    }
    const uint32_t q = r->req;
    if (q == 0) return 0;
    r->req = 0;
    r->runs++;
    r->res = q == CLKREAD_REQ ? clkread_may_write(now) : CLKREAD_BAD_WORD;
    if (r->res != CLKREAD_OK) return 0;
    const int fails = write(&r->wr);
    if (fails != 0) r->res = fails < 0 ? CLKREAD_NO_PLAN : CLKREAD_FAILS;
    clkread_take(io, &r->c[2]);
    return fails >= 0;
}
