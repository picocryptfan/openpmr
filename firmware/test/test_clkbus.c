/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-start: the clock chip's start through the real softi2c.c on a bus drawn bit by bit, with the clock chip and the FM chip
 * both answering at 0x60 (the review's model, 28 Dec 2026). A good clock chip must never be refused, whatever the FM chip
 * holds low in a read's second byte and however late it lets go, and a register stuck at a 1 where a 0 belongs never called
 * confirmed. The bus time of a start is counted here too. */
#include <stdio.h>
#include <string.h>
#include "softi2c.h"
#include "si5351_regs.h"

#define HALF_US 5
enum { IDLE, ADDR, WR, RD };
typedef struct {
    int on, fm, st, bit, idx, rw, out;
    uint8_t sh, ptr, tx, reg[256];
} dev_t_;
static dev_t_ si, fm;
static long now;                     /* half bits */
static int m_scl, m_sda, started;

/* the FM chip's second byte: the first value byte of the last write, lag later. line: a late one still comes when another
 * write follows; else it is dropped */
static struct { long at; uint8_t v; } q[512];
static int nq, line;
static long lag;
static uint8_t shown, held;
static int stuckreg;                 /* a register that keeps its value; 0: none */
static void latch(uint8_t v)
{
    if (nq && !line && now < q[nq - 1].at) nq--;
    if (nq == 512) { memmove(q, q + 256, 256 * sizeof q[0]); nq = 256; }
    q[nq].at = now + lag;
    q[nq++].v = v;
}
static uint8_t second(void)
{
    for (int i = nq; i-- > 0; ) if (now >= q[i].at) return (uint8_t)(q[i].v & ~held);
    return (uint8_t)(shown & ~held);
}
static uint8_t tx_byte(const dev_t_ *d)
{
    if (!d->fm) return d->reg[(uint8_t)(d->ptr + d->idx)];
    return d->idx == 0 ? (uint8_t)(0x80 | d->ptr) : d->idx == 1 ? second() : d->idx < 6 ? 0 : d->idx % 2 ? 0x04 : 0x58;
}
static int level(void) { return m_sda & (si.on ? si.out : 1) & (fm.on ? fm.out : 1); }
static void begin(dev_t_ *d) { d->st = ADDR; d->bit = d->idx = 0; d->sh = 0; d->out = 1; }
static void rise(dev_t_ *d, int v)
{
    if (d->st != IDLE && d->bit < 8 && d->st != RD) d->sh = (uint8_t)(d->sh << 1 | v);
    else if (d->st == RD && d->bit == 8 && v) d->st = IDLE;
}
static void took(dev_t_ *d)          /* a byte written to it */
{
    if (d->idx == 0) d->ptr = d->fm ? d->sh & 0x3F : d->sh;
    else if (d->fm) { if (d->idx == 1) latch(d->sh); }
    else {
        const uint8_t r = (uint8_t)(d->ptr + d->idx - 1);
        if (r > 1 && r != 177 && r != stuckreg) d->reg[r] = d->sh;
    }
    d->idx++;
}
static void fall(dev_t_ *d)
{
    if (d->st == IDLE) { d->out = 1; return; }
    if (++d->bit == 8) {
        if (d->st == RD) { d->out = 1; return; }
        if (d->st == ADDR) {
            if (d->sh >> 1 != 0x60) { d->st = IDLE; d->out = 1; return; }
            d->rw = d->sh & 1;
        } else took(d);
        d->out = 0;
    } else if (d->bit == 9) {
        d->bit = 0;
        d->sh = 0;
        d->out = 1;
        if (d->st == ADDR) { d->st = d->rw ? RD : WR; d->idx = 0; } else if (d->st == RD) d->idx++;
        if (d->st == RD) { d->tx = tx_byte(d); d->out = d->tx >> 7 & 1; }
    } else if (d->st == RD) d->out = d->tx >> (7 - d->bit) & 1;
}
static void set(int scl, int sda)
{
    const int l0 = level(), c0 = m_scl;
    m_scl = scl;
    m_sda = sda;
    const int l1 = level();
    if (c0 && scl && l0 && !l1) { begin(&si); begin(&fm); started = 1; }
    else if (c0 && scl && !l0 && l1) { si.st = fm.st = IDLE; si.out = fm.out = 1; }
    else if (!c0 && scl) { rise(&si, l1); rise(&fm, l1); }
    else if (c0 && !scl) { if (started) started = 0; else { fall(&si); fall(&fm); } }
}
static void h_scl(void *c, int v) { (void)c; set(v, m_sda); }
static void h_sda(void *c, int v) { (void)c; set(m_scl, v); }
static int h_rd(void *c) { (void)c; return level(); }
static void h_del(void *c) { (void)c; now++; }
static const softi2c_bus_t bus = { h_scl, h_sda, h_rd, h_del, NULL };
static int rd(void *c, uint8_t r, uint8_t *v, size_t n) { (void)c; return softi2c_write_read(&bus, 0x60, &r, 1, v, n) == SOFTI2C_OK ? 0 : -1; }
static int wr(void *c, uint8_t r, const uint8_t *v, size_t n)
{
    uint8_t b[16];
    (void)c;
    b[0] = r;
    memcpy(b + 1, v, n);
    return softi2c_write(&bus, 0x60, b, n + 1) == SOFTI2C_OK ? 0 : -1;
}
static const si5351_io_t io = { rd, wr, NULL };

static void power_on(int with_fm)
{
    memset(&si, 0, sizeof si);
    memset(&fm, 0, sizeof fm);
    si.on = si.out = fm.out = fm.fm = m_scl = m_sda = 1;
    fm.on = with_fm;
    memset(si.reg + 16, 0x80, 8);
    si.reg[2] = 0x02;
    si.reg[183] = 0xD2;
    nq = line = started = 0;
    lag = 0;
    shown = held = 0;
    stuckreg = 0;
}

static si5351_start_t s;
static long step_most, pass_most;    /* half bits: the longest step, the longest 8 in a row */
static long run(void)                /* the start as Pmr171Osc_Init runs it; its length in half bits */
{
    const long t0 = now;
    long last[8] = { 0 };
    int st, n = 0;
    (void)si5351_start_init(26000000u, &s);
    do {
        const long a = now;
        st = si5351_start_step(&io, &s);
        long sum = 0;
        last[n++ % 8] = now - a;
        if (now - a > step_most) step_most = now - a;
        for (int i = 0; i < 8; i++) sum += last[i];
        if (sum > pass_most) pass_most = sum;
        if (st == SI5351_WAIT) now += SI5351_WAIT_MS * 1000 / HALF_US;
    } while (st != SI5351_DONE && n < 5000);
    return now - t0;
}

int main(void)
{
    int fails = 0;
    long good, hid, bad, dead;
    uint8_t good_reg[256];

    power_on(0);
    (void)run();
    if (s.r.result != SI5351_OK || s.r.retries) { fails++; printf("FAIL no FM chip: result %d\n", s.r.result); }
    power_on(1);
    good = run();
    if (s.r.result != SI5351_OK || s.r.retries || si.reg[3] != SI5351_RX_REG3 || si.reg[53] != 0x10) { fails++; printf("FAIL both chips: result %d\n", s.r.result); }

    memcpy(good_reg, si.reg, sizeof good_reg);
    for (int l = 0; l <= 1; l++) {   /* every delay from 50 us to 12 ms, 50 us apart */
        int n[4] = { 0 };
        for (int us = 50; us <= 12000; us += 50) {
            power_on(1);
            lag = us / HALF_US;
            line = l;
            (void)run();
            n[s.r.result]++;
            if (us <= 5000 && (s.r.result != SI5351_OK || s.r.retries)) { fails++; printf("FAIL %d us late: the wait should do\n", us); }
            if (s.r.result >= SI5351_SILENT) printf("FAIL %d us late: reg %d, want %02X, got %02X\n", us, s.r.reg, s.r.want, s.r.got);
        }
        fails += n[SI5351_WRONG] + n[SI5351_SILENT];
        printf("clkbus: a good chip, the FM chip late (%s): confirmed %d, not checked %d, refused %d of 240\n",
               l ? "in turn" : "the last only", n[SI5351_OK], n[SI5351_UNSEEN], n[SI5351_WRONG] + n[SI5351_SILENT]);
    }
    {
        int n[4] = { 0 };
        for (int m = 0; m < 256; m++) {
            power_on(1);
            held = (uint8_t)m;
            (void)run();
            n[s.r.result]++;
        }
        fails += n[SI5351_WRONG] + n[SI5351_SILENT];
        if (n[SI5351_OK] != 1 || n[SI5351_UNSEEN] != 255) { fails++; printf("FAIL the sets of held bits\n"); }
        printf("clkbus: a good chip, the FM chip holding any set of bits: confirmed %d, not checked %d, refused %d of 256\n",
               n[SI5351_OK], n[SI5351_UNSEEN], n[SI5351_WRONG] + n[SI5351_SILENT]);
    }
    {   /* every bit stuck at 1 where a 0 belongs, the FM chip prompt to 12 ms late */
        int total = 0, sure = 0, kept = 0, soon = 0, soon_kept = 0;
        for (int l = 0; l <= 1; l++)
            for (int us = 0; us <= 12000; us += us < 1600 ? 400 : 800)
                for (int r = 3; r < 168; r++)
                    for (int bit = 0; bit < 8; bit++) {
                        const uint8_t m = (uint8_t)(1u << bit);
                        if (!(si5351_readback_mask((uint8_t)r) & m) || (good_reg[r] & m) || !(r == 3 || r == 9 || r == 15 || (r > 15 && r < 25 && (r < 19 || r > 21)) || (r > 33 && r < 58) || r == 149 || r > 164)) continue;
                        power_on(1);
                        memcpy(si.reg, good_reg, sizeof si.reg);
                        si.reg[r] |= m;
                        stuckreg = r;
                        lag = us / HALF_US;
                        line = l;
                        (void)run();
                        total++;
                        sure += s.r.result == SI5351_OK;
                        kept += s.r.result == SI5351_WRONG;
                        if (us <= 5000) { soon++; soon_kept += s.r.result == SI5351_WRONG; }
                    }
        if (sure || soon_kept != soon || total != 219 * 36) { fails++; printf("FAIL stuck at 1, late\n"); }
        printf("clkbus: stuck at 1, the FM chip 0 to 12 ms late: %d of %d refused (up to 5 ms: %d of %d), %d confirmed\n", kept, total, soon_kept, soon, sure);
    }
    power_on(1);
    held = 0xFF;
    hid = run();
    bad = 0;
    for (int m = 0; m < 256; m++) { power_on(1); held = (uint8_t)m; const long t = run(); if (t > bad) bad = t; }
    power_on(0);
    si.on = 0;
    dead = run();
    if (s.r.result != SI5351_SILENT) { fails++; printf("FAIL no chip at all: result %d\n", s.r.result); }
    if (step_most * HALF_US >= 1000 || pass_most * HALF_US >= 8000) { fails++; printf("FAIL a step or a pass too long\n"); }
    printf("clkbus: %s; ms of a start: good %.1f, all bits held %.1f, the longest %.1f, no chip %.1f; a step %.2f, 8 steps %.2f\n", fails ? "FAIL" : "ok",
           (double)good * HALF_US / 1000, (double)hid * HALF_US / 1000, (double)bad * HALF_US / 1000, (double)dead * HALF_US / 1000,
           (double)step_most * HALF_US / 1000, (double)pass_most * HALF_US / 1000);
    return fails != 0;
}
