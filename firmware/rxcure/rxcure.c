/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-cure, a test image's part (rxcure.h). */
#include <string.h>
#include "rxcure.h"
#include "si5351_plan.h"

static const uint8_t regs[RXCURE_WORDS - 1u] = { 4, 7, 8, 9, 10, 11, 12, 13, 15 };

uint32_t rxcure_chip_word(uint32_t n) { return n >= 2u && n <= RXCURE_WORDS ? regs[n - 2u] : 0u; }

int rxcure_chip_word_ok(uint32_t w)
{
    for (unsigned i = 0; i < sizeof regs; i++)
        if (regs[i] == w) return 1;
    return 0;
}

void rxcure_init(rxcure_t *r)
{
    memset(r, 0, sizeof *r);
    r->size = sizeof *r;
    r->magic = RXCURE_MAGIC;
}

static uint32_t may(uint32_t q, const rxcure_radio_t *now)
{
    const uint32_t n = q & 0xFFu;
    if ((q & ~0xFFu) != RXCURE_REQ || n < 1u || n > RXCURE_WORDS) return RXCURE_BAD_WORD;
    return now->keyed ? RXCURE_REF_KEYED : !now->tx_lock ? RXCURE_REF_UNLOCKED : now->tune ? RXCURE_REF_TUNE
           : now->send ? RXCURE_REF_SEND : now->vox ? RXCURE_REF_VOX : now->fm ? RXCURE_REF_FM
           : !now->tuned ? RXCURE_REF_CHIP : RXCURE_DONE;
}

static void clk(const rxcure_io_t *io, rxcure_step_t *s, uint8_t reg, const uint8_t *val, size_t len)
{
    s->writes++;
    for (unsigned t = 0; t < RXCURE_TRIES; t++)
        if (io->clk(io->ctx, reg, val, len) == 0) return;
    s->fails++;
}

void rxcure_loop(const rxcure_io_t *io, rxcure_t *r, const rxcure_radio_t *now)
{
    const uint32_t q = r->req;
    si5351_plan_t p;
    if (q == 0) return;
    r->req = 0;
    rxcure_step_t *s = &r->s[r->n % RXCURE_LOG];
    memset(s, 0, sizeof *s);
    s->t_ms = io->now_ms(io->ctx);
    s->word = q;
    s->done = may(q, now);
    if (s->done == RXCURE_DONE) {
        if ((q & 0xFFu) == 1u) {
            /* the plan first: without it the outputs aren't turned off either */
            if (si5351_start_plan(io->xtal_hz, &p) != 0) s->fails++;
            else {
                static const uint8_t off = 0xFF;
                clk(io, s, 3, &off, 1);
                for (unsigned i = 0; i < p.n; i++) clk(io, s, p.w[i].reg, p.w[i].val, p.w[i].len);
            }
        } else {
            s->chip = rxcure_chip_word(q & 0xFFu);
            s->writes = 1;
            if (io->word(io->ctx, s->chip) != 1) s->fails = 1;
        }
        s->lo_hz = io->retune(io->ctx);
        if (s->fails != 0 || s->lo_hz == 0) s->done = RXCURE_PART;
    }
    r->n++;                          /* last: the probe waits for it */
}
