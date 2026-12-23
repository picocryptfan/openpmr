/* SPDX-License-Identifier: GPL-3.0-or-later */
/* rx-cure: nothing before a word, each word's writes and nothing else, the refusals, the record. */
#include <stdio.h>
#include <string.h>
#include "rxcure.h"
#include "si5351_plan.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("  FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

typedef struct { char what; uint32_t v; size_t len; uint8_t val[8]; } ev_t;
static ev_t ev[128];
static unsigned nev, calls, ms;
static int nack_reg, nack_times, word_ok = 1;
static uint32_t lo = 7130000u;

static ev_t *put(char what, uint32_t v) { ev_t *e = &ev[nev < 127u ? nev++ : 127u]; memset(e, 0, sizeof *e); e->what = what; e->v = v; return e; }
static int f_clk(void *c, uint8_t reg, const uint8_t *val, size_t len)
{
    (void)c; calls++;
    if (reg == nack_reg && nack_times > 0) { nack_times--; return -1; }
    ev_t *e = put('c', reg);
    e->len = len;
    memcpy(e->val, val, len > 8 ? 8 : len);
    return 0;
}
static int f_word(void *c, uint32_t w) { (void)c; calls++; put('w', w); return word_ok; }
static uint32_t f_tune(void *c) { (void)c; calls++; put('t', lo); return lo; }
static uint32_t f_now(void *c) { (void)c; return ms; }
static const rxcure_io_t io = { f_clk, f_word, f_tune, f_now, NULL, 26000000u };
static const rxcure_radio_t rx = { .tx_lock = 1, .tuned = 1 };
static rxcure_t r;

static const rxcure_step_t *send(uint32_t q, const rxcure_radio_t *now)
{
    const uint32_t n = r.n;
    nev = calls = 0;
    ms += 1000u;
    r.req = q;
    rxcure_loop(&io, &r, now);
    CHECK(r.req == 0 && r.n == n + 1u);
    const rxcure_step_t *s = &r.s[n % RXCURE_LOG];
    CHECK(s->t_ms == ms && s->word == q);
    return s;
}

static void t_quiet(void)
{
    rxcure_init(&r);
    CHECK(r.magic == RXCURE_MAGIC && r.size == sizeof r && r.n == 0);
    for (int i = 0; i < 1000; i++) rxcure_loop(&io, &r, &rx);
    CHECK(calls == 0 && r.n == 0);
}

static void t_clock(void)
{
    si5351_plan_t p;
    uint8_t reg[256];
    CHECK(si5351_start_plan(26000000u, &p) == 0);
    const rxcure_step_t *s = send(RXCURE_REQ | 1u, &rx);
    CHECK(s->done == RXCURE_DONE && s->fails == 0 && s->writes == p.n + 1u && s->lo_hz == lo && s->chip == 0);
    CHECK(nev == p.n + 2u && ev[0].what == 'c' && ev[0].v == 3u && ev[0].val[0] == 0xFF && ev[nev - 1].what == 't');
    memset(reg, 0xEE, sizeof reg);
    for (unsigned i = 0; i < nev - 1u; i++) {
        CHECK(ev[i].what == 'c');
        if (i > 0) CHECK(ev[i].v == p.w[i - 1].reg && ev[i].len == p.w[i - 1].len && !memcmp(ev[i].val, p.w[i - 1].val, ev[i].len));
        for (size_t k = 0; k < ev[i].len; k++) {
            const unsigned a = ev[i].v + (unsigned)k;
            CHECK(a == 2 || a == 3 || a == 9 || (a >= 15 && a <= 18) || (a >= 34 && a <= 57) || a == 177);   /* not 183, PLL A, MS2 */
            reg[a] = ev[i].val[k];
        }
    }
    CHECK(reg[2] == 0 && reg[9] == 0 && reg[15] == 0 && reg[18] == 0x80 && reg[177] == 0xA0 && reg[3] == 0xFC);
    CHECK(ev[nev - 2].v == 3u && ev[nev - 3].v == 177u);          /* the reset, then the outputs, last */
    /* a write lost once or twice goes again; lost three times it is counted, and the rest still go, the outputs on too */
    nack_reg = 177; nack_times = 2;
    s = send(RXCURE_REQ | 1u, &rx);
    CHECK(s->done == RXCURE_DONE && s->fails == 0 && calls == p.n + 4u);
    nack_reg = 42; nack_times = 3;
    s = send(RXCURE_REQ | 1u, &rx);
    CHECK(s->done == RXCURE_PART && s->fails == 1u && ev[nev - 2].v == 3u && ev[nev - 2].val[0] == 0xFC && s->lo_hz == lo);
    nack_reg = nack_times = 0;
}

static void t_chip(void)
{
    static const uint8_t want[] = { 4, 7, 8, 9, 10, 11, 12, 13, 15 };
    for (unsigned n = 2; n <= RXCURE_WORDS; n++) {
        const rxcure_step_t *s = send(RXCURE_REQ | n, &rx);
        CHECK(s->done == RXCURE_DONE && s->writes == 1 && s->fails == 0 && s->chip == want[n - 2] && s->lo_hz == lo);
        CHECK(nev == 2 && ev[0].what == 'w' && ev[0].v == want[n - 2] && ev[1].what == 't');
    }
    unsigned ok = 0;
    for (uint32_t w = 0; w < 1u << 24; w++) ok += (unsigned)rxcure_chip_word_ok(w);
    CHECK(ok == sizeof want);
    for (unsigned i = 0; i < sizeof want; i++) CHECK(rxcure_chip_word_ok(want[i]));
    CHECK(rxcure_chip_word(0) == 0 && rxcure_chip_word(1) == 0 && rxcure_chip_word(11) == 0);
    word_ok = 0;
    CHECK(send(RXCURE_REQ | 2u, &rx)->done == RXCURE_PART);
    word_ok = 1; lo = 0;
    CHECK(send(RXCURE_REQ | 2u, &rx)->done == RXCURE_PART);
    lo = 7130000u;
}

static void t_refused(void)
{
    static const struct { rxcure_radio_t now; uint32_t why; } t[] = {
        { { .tx_lock = 1, .tuned = 1, .keyed = 1 }, RXCURE_REF_KEYED }, { { .tuned = 1 }, RXCURE_REF_UNLOCKED },
        { { .tx_lock = 1, .tuned = 1, .tune = 1 }, RXCURE_REF_TUNE }, { { .tx_lock = 1, .tuned = 1, .send = 1 }, RXCURE_REF_SEND },
        { { .tx_lock = 1, .tuned = 1, .vox = 1 }, RXCURE_REF_VOX }, { { .tx_lock = 1, .tuned = 1, .fm = 1 }, RXCURE_REF_FM },
        { { .tx_lock = 1 }, RXCURE_REF_CHIP } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        for (unsigned n = 1; n <= RXCURE_WORDS; n++) {
            const rxcure_step_t *s = send(RXCURE_REQ | n, &t[i].now);
            CHECK(s->done == t[i].why && calls == 0 && s->writes == 0 && s->lo_hz == 0);
        }
    static const uint32_t bad[] = { 1, RXCURE_REQ, RXCURE_REQ | 11u, RXCURE_REQ | 0xFFu, 0x52584141u, 0xFFFFFFFFu, RXCURE_MAGIC };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(send(bad[i], &rx)->done == RXCURE_BAD_WORD && calls == 0);
    CHECK(r.n > RXCURE_LOG);                 /* and the record went round */
}

/* the glue reaches the bus through the clock chip's write alone, and the receive chip's driver holds its own list */
static void t_text(void)
{
    static char g[65536], p[65536];
    FILE *a = fopen(GLUE_DIR "/pmr171_rxcure_glue.c", "r"), *b = fopen(GLUE_DIR "/pmr171_pll_glue.c", "r");
    CHECK(a && b);
    if (!a || !b) return;
    g[fread(g, 1, sizeof g - 1, a)] = 0; fclose(a);
    p[fread(p, 1, sizeof p - 1, b)] = 0; fclose(b);
    CHECK(!strstr(g, "Pmr171Expander_") && !strstr(g, "expander_set") && !strstr(g, "GPIO") && !strstr(g, "Pmr171I2c_") && !strstr(g, "DAC"));
    CHECK(strstr(g, "return Pmr171Si5351_Write(reg, val, len);") && strstr(g, "ts.txrx_mode != TRX_MODE_RX"));
    CHECK(strstr(p, "if (!pll_ready || !rxcure_chip_word_ok(w) || ts.txrx_mode != TRX_MODE_RX)"));
}

int main(void)
{
    t_quiet();
    t_clock();
    t_chip();
    t_refused();
    t_text();
    printf("rxcure: %d checks, %s (%d failures)\n", checks, fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
