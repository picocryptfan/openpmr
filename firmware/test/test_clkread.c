/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read: the reads of the clock chip and the expanders (firmware/si5351/clkread.h) over the real soft
 * I2C driver, on a bus of chips in RAM: every register read and none written, each read's state, a chip
 * that isn't there, one that answers late, a bus held low; the time each costs; then the main loop's
 * part: copy 1, the probe's word and its refusals. */
#include <stdio.h>
#include "clkread.h"
#include "si5351_chip.h"

static int fails, checks;
static void check(int ok, const char *what, long v)
{
    checks++;
    if (!ok) { fails++; printf("FAIL %s (%ld)\n", what, v); }
}

/* the bus: chips decoded from the lines, as they see them */
static uint8_t reg[128][256];
static uint8_t there[128];
static int absent_for;               /* the next n address bytes to 0x60 aren't acknowledged */
static int held;                     /* SDA held low by something */
static long halves, kicks, wait_total, data_bytes;   /* data_bytes: written after a register number */
static int m_scl = 1, m_sda = 1, s_sda = 1;
static int bit, active, rw, n_byte, addr;
static uint8_t sh, ptr;

static int line(void) { return m_sda && s_sda && !held; }
static void scl(void *c, int v)
{
    (void)c;
    if (v == m_scl) return;
    m_scl = v;
    if (!active) return;
    if (v) {                         /* rising: a bit is taken */
        if (bit < 8) { if (!(rw && n_byte > 0)) sh = (uint8_t)(sh << 1 | line()); }
        else if (rw && n_byte > 0 && line()) active = 0;     /* the master's NACK ends a read */
        bit++;
        return;
    }
    if (bit == 8) {                  /* falling after 8: the ACK */
        if (n_byte == 0) {
            addr = sh >> 1; rw = sh & 1;
            int ok = there[addr];
            if (ok && addr == 0x60 && absent_for > 0) { absent_for--; ok = 0; }
            if (!ok) active = 0;
            s_sda = !ok;
        } else if (!rw) {
            if (n_byte == 1) ptr = sh; else { reg[addr][ptr++] = sh; data_bytes++; }
            s_sda = 0;
        } else s_sda = 1;
    } else if (bit == 9) {
        bit = 0; n_byte++; sh = 0; s_sda = 1;
        if (rw) s_sda = reg[addr][ptr] >> 7 & 1;
    } else if (rw && n_byte > 0 && bit < 8) {
        s_sda = reg[addr][ptr] >> (7 - bit) & 1;
    }
    if (rw && n_byte > 0 && bit == 8) ptr++;
}
static void sda(void *c, int v)
{
    (void)c;
    if (m_scl && m_sda && !v) { active = 1; bit = 0; n_byte = 0; rw = 0; sh = 0; s_sda = 1; }   /* START */
    if (m_scl && !m_sda && v) { active = 0; s_sda = 1; }                                         /* STOP */
    m_sda = v;
}
static int sda_read(void *c) { (void)c; return line(); }
static void delay(void *c) { (void)c; halves++; }
static const softi2c_bus_t bus = { scl, sda, sda_read, delay, NULL };

static softi2c_status_t rd(void *c, uint8_t a, uint8_t r, uint8_t *v, size_t n)
{
    (void)c;
    return softi2c_write_read(&bus, a, &r, 1, v, n);
}
static void wait_ms(void *c, unsigned ms) { (void)c; wait_total += (long)ms; halves += (long)ms * 200; }
static uint32_t now_ms(void *c) { (void)c; return (uint32_t)(halves / 200); }      /* 5 us a half bit */
static void kick(void *c) { (void)c; kicks++; }
static const clkread_io_t io = { rd, wait_ms, now_ms, kick, NULL };

static void chips(void)
{
    memset(there, 0, sizeof there);
    for (int a = 0; a < 128; a++) for (int r = 0; r < 256; r++) reg[a][r] = (uint8_t)(a * 7 + r * 3 + 1);
    there[0x60] = 1;
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) there[expander_startup[n].addr7] = 1;
    reg[0x60][0] = 0x10;
    absent_for = held = 0;
}

static int written, write_rc;
static int put_all(si5351_result_t *w) { written++; w->writes = 18; return write_rc; }

int main(void)
{
    static clkread_t r;
    static uint8_t before[128][256];
    long t;

    chips();
    memcpy(before, reg, sizeof reg);
    memset(&r, 0xEE, sizeof r);
    halves = 0;
    clkread_first(&io, &r);
    t = halves;
    check(r.magic == CLKREAD_MAGIC && r.size == sizeof r && r.req == 0 && r.res == 0 && r.runs == 0, "the header", (long)r.size);
    check(r.c[0].done == 1 && !r.c[1].done && !r.c[2].done && r.c[0].ready_ms == 0, "copy 0 alone", r.c[0].done);
    for (unsigned i = 0; i < CLKREAD_SI_N; i++)
        check(r.c[0].si[i] == reg[0x60][i] && r.c[0].si_st[i] == 1, "a clock chip register", (long)i);
    for (unsigned n = 0; n < EXPANDER_COUNT; n++)
        for (unsigned k = 0; k < 4; k++) {
            const uint8_t *e = reg[expander_startup[n].addr7];
            check(r.c[0].exp[n][k] == (e[2 * k] | e[2 * k + 1] << 8) && r.c[0].exp_st[n][k] == 1, "an expander register", (long)(n * 4 + k));
        }
    check(memcmp(before, reg, sizeof reg) == 0 && data_bytes == 0, "nothing written", data_bytes);
    check(kicks >= (long)(CLKREAD_SI_N / CLKREAD_KICK + EXPANDER_COUNT), "the watchdog fed", kicks);
    printf("a copy, all answering: %ld ms of bus time at 5 us a half bit\n", t / 200);
    check(t / 200 < 110, "its time", t / 200);
    check(r.c[0].took_ms == t / 200 || r.c[0].took_ms + 1 == t / 200, "its time in the record", r.c[0].took_ms);

    /* no clock chip: said for each register, the expanders still read, the time bounded */
    chips(); there[0x60] = 0; halves = 0;
    clkread_take(&io, &r.c[0]);
    check(r.c[0].done == 2 && r.c[0].ready_ms == CLKREAD_READY_MS, "absent: not ready", r.c[0].ready_ms);
    check(r.c[0].si_st[0] == (0x80 | SOFTI2C_NACK) && r.c[0].si_st[187] == (0x80 | SOFTI2C_NACK) && r.c[0].si[5] == 0, "absent: said", r.c[0].si_st[0]);
    check(r.c[0].exp_st[7][3] == 1, "absent: the expanders read", r.c[0].exp_st[7][3]);
    printf("no clock chip: %ld ms\n", halves / 200);
    check(halves / 200 < 150, "absent: bounded", halves / 200);

    /* the bus held low: every read busy, bounded */
    chips(); held = 1; halves = 0;
    clkread_take(&io, &r.c[0]);
    check(r.c[0].si_st[9] == (0x80 | SOFTI2C_BUSY) && r.c[0].exp_st[0][0] == (0x80 | SOFTI2C_BUSY), "held: said", r.c[0].si_st[9]);
    printf("the bus held low: %ld ms\n", halves / 200);
    check(halves / 200 < 150, "held: bounded", halves / 200);

    /* late: not there for the first 7 probes, then a missed ACK in the reads is tried again */
    chips(); absent_for = 7; halves = 0;
    clkread_take(&io, &r.c[0]);
    check(r.c[0].done == 1 && r.c[0].ready_ms == 7 && r.c[0].si_st[0] == 1, "late: waited for", r.c[0].ready_ms);
    chips(); reg[0x60][0] = 0x90;    /* SYS_INIT stuck: the cap, then read all the same */
    absent_for = 0;
    clkread_take(&io, &r.c[0]);
    check(r.c[0].done == 2 && r.c[0].ready_ms == CLKREAD_READY_MS && r.c[0].si[0] == 0x90 && r.c[0].si_st[187] == 1, "never ready: read", r.c[0].done);
    chips(); reg[0x60][0] = 0x80; absent_for = CLKREAD_READY_MS + 1 + 2;
    clkread_take(&io, &r.c[0]);
    check(r.c[0].si_st[0] == 3 && r.c[0].si_st[1] == 1, "a missed ACK: the third try", r.c[0].si_st[0]);
    /* the worst that still reads: each on its third try */
    printf("the bound, every read on its third try: %ld ms\n", (long)(CLKREAD_READY_MS + (188 * (2 * 64 + 82) + 32 * (2 * 64 + 100)) / 200));

    /* the main loop */
    clkread_radio_t rx = { 0, 1, 0 };
    chips();
    memset(&r, 0, sizeof r);
    check(clkread_loop(&io, &r, &rx, 9999, put_all) == 0 && !r.c[1].done, "no first copy, no loop", 0);
    clkread_first(&io, &r);
    r.req = CLKREAD_REQ;
    (void)clkread_loop(&io, &r, &rx, CLKREAD_SETTLE_MS - 1, put_all);
    check(!r.c[1].done && r.req == CLKREAD_REQ, "copy 1 not yet", 0);
    rx.keyed = 1;
    (void)clkread_loop(&io, &r, &rx, CLKREAD_SETTLE_MS, put_all);
    check(!r.c[1].done, "copy 1 not while keyed", 0);
    rx.keyed = 0;
    reg[0x60][40] ^= 0xFF;
    (void)clkread_loop(&io, &r, &rx, CLKREAD_SETTLE_MS, put_all);
    check(r.c[1].done == 1 && r.c[1].si[40] == reg[0x60][40] && r.c[0].si[40] != r.c[1].si[40], "copy 1", r.c[1].done);
    check(written == 0 && r.req == CLKREAD_REQ && !r.c[2].done, "the word waited", written);
    static const struct { clkread_radio_t s; uint32_t want; } no[] = {
        { { 1, 1, 0 }, CLKREAD_REF_KEYED }, { { 1, 0, 1 }, CLKREAD_REF_KEYED }, { { 0, 0, 0 }, CLKREAD_REF_UNLOCKED },
        { { 0, 1, 1 }, CLKREAD_REF_TUNE }, { { 0, 0, 1 }, CLKREAD_REF_TUNE } };
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++) {
        r.req = CLKREAD_REQ;
        check(clkread_loop(&io, &r, &no[i].s, 9999, put_all) == 0 && r.res == no[i].want && r.req == 0, "refused", (long)i);
        check(written == 0 && !r.c[2].done, "refused: nothing written", (long)i);
    }
    r.req = 0x12345678u;
    check(clkread_loop(&io, &r, &rx, 9999, put_all) == 0 && r.res == CLKREAD_BAD_WORD && written == 0, "another word", (long)r.res);
    check(clkread_loop(&io, &r, &rx, 9999, put_all) == 0 && r.runs == 6 && written == 0, "no word: nothing", (long)r.runs);
    r.req = CLKREAD_REQ;
    check(clkread_loop(&io, &r, &rx, 9999, put_all) == 1 && r.res == CLKREAD_OK && written == 1 && r.c[2].done == 1 && r.wr.writes == 18, "written once", written);
    (void)clkread_loop(&io, &r, &rx, 9999, put_all);
    check(written == 1, "once a word", written);
    write_rc = 2; r.req = CLKREAD_REQ;
    (void)clkread_loop(&io, &r, &rx, 9999, put_all);
    check(r.res == CLKREAD_FAILS, "failed writes said", (long)r.res);
    write_rc = -1; r.req = CLKREAD_REQ;
    check(clkread_loop(&io, &r, &rx, 9999, put_all) == 0 && r.res == CLKREAD_NO_PLAN, "no plan said", (long)r.res);

    {   /* clkread_raw: overlapping long reads, nothing written, past 255 back to 0 */
        static uint8_t raw[CLKREAD_RAW_N][CLKREAD_RAW_LEN];
        chips();
        memcpy(before, reg, sizeof reg);
        const long k0 = kicks, d0 = data_bytes;
        check(clkread_raw(&io, raw) == 0, "raw: every read answered", 0);
        for (unsigned i = 0; i < CLKREAD_RAW_N; i++)
            for (unsigned k = 0; k < CLKREAD_RAW_LEN; k++)
                check(raw[i][k] == reg[0x60][(uint8_t)(i * CLKREAD_RAW_STEP + k)], "raw: a byte", (long)(i * 100 + k));
        check(memcmp(before, reg, sizeof reg) == 0 && data_bytes == d0, "raw: nothing written", data_bytes - d0);
        check(kicks - k0 == CLKREAD_RAW_N, "raw: the watchdog fed each read", kicks - k0);
        there[0x60] = 0;
        check(clkread_raw(&io, raw) == CLKREAD_RAW_N, "raw: no chip", 0);
    }
    printf("clkread: %s (%d checks, %d failures)\n", fails ? "FAIL" : "ok", checks, fails);
    return fails != 0;
}
