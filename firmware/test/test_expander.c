/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for softi2c and expander over a simulated open-drain bus: eight
 * PCA9555 models at 0x20-0x27 and a 24xx EEPROM model answering 0x50-0x57.
 * The models decode the wire (START, STOP and bits from the SCL and SDA levels),
 * so the tests see what a logic analyser would. The EEPROM model counts a write
 * cycle on any STOP that follows a data byte, as a real 24xx starts one; every
 * test fails on a count above zero. A TX-side bit driven off its receive level at
 * any STOP counts as a glitch, and fails too.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "softi2c.h"
#include "expander.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

enum { S_IDLE, S_RX, S_ACK_OUT, S_TX, S_ACK_IN };
typedef struct {
    int eeprom, absent, st, bits, rw, nbytes, sda, master_ack, alen;
    uint8_t addr, amask, sh, tx, ptr, reg[8], mem[256];
    uint16_t ext, wptr;
} dev_t_;

#define NDEV 9
static dev_t_ devs[NDEV];
static int m_scl, m_sda, l_scl, l_sda, eeprom_bytes_max;
static long hooks, write_cycles, glitches;
static uint16_t wlog[4096];
static int nlog;

static uint16_t r16(const dev_t_ *d, int r) { return (uint16_t)(d->reg[r] | d->reg[r + 1] << 8); }

static void check_tx(void)
{
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        const dev_t_ *d = &devs[n];
        const expander_init_t *e = &expander_startup[n];
        uint16_t driven = (uint16_t)~r16(d, 6);
        if ((r16(d, 2) ^ e->output) & driven & e->tx_side)
            glitches++;
    }
}

static void got_byte(dev_t_ *d, uint8_t b)
{
    if (d->eeprom) {
        if (d->nbytes < d->alen)
            d->wptr = (uint16_t)(d->wptr << 8 | b);
        if (d->nbytes + 1 > eeprom_bytes_max)
            eeprom_bytes_max = d->nbytes + 1;
    } else {
        if (nlog < 4096)
            wlog[nlog++] = (uint16_t)(d->addr << 8 | b);
        if (d->nbytes == 0)
            d->ptr = b & 7u;
        else {
            if (d->ptr >= 2)
                d->reg[d->ptr] = b;
            d->ptr ^= 1u;
        }
    }
    d->nbytes++;
}

static uint8_t next_byte(dev_t_ *d)
{
    if (d->eeprom)
        return d->mem[d->wptr++ & 0xFFu];
    uint8_t v;
    if (d->ptr < 2) {
        uint16_t cfg = r16(d, 6), pins = (uint16_t)((r16(d, 2) & ~cfg) | (d->ext & cfg));
        pins ^= r16(d, 4);
        v = (uint8_t)(d->ptr ? pins >> 8 : pins);
    } else
        v = d->reg[d->ptr];
    d->ptr ^= 1u;
    return v;
}

static void on_start(void)
{
    for (int i = 0; i < NDEV; i++) {
        dev_t_ *d = &devs[i];
        d->st = d->absent ? S_IDLE : S_RX;
        d->bits = 0, d->sh = 0, d->nbytes = -1, d->sda = 1, d->rw = 0;
    }
}

static void on_stop(void)
{
    for (int i = 0; i < NDEV; i++) {
        dev_t_ *d = &devs[i];
        if (d->eeprom && d->nbytes > d->alen && !d->rw)
            write_cycles++;
        d->st = S_IDLE, d->sda = 1, d->nbytes = -1;
    }
    check_tx();
}

static void rise(void)
{
    for (int i = 0; i < NDEV; i++) {
        dev_t_ *d = &devs[i];
        if (d->st == S_RX)
            d->sh = (uint8_t)(d->sh << 1 | l_sda), d->bits++;
        else if (d->st == S_TX)
            d->bits++;
        else if (d->st == S_ACK_IN)
            d->master_ack = !l_sda;
    }
}

static void load(dev_t_ *d)
{
    d->tx = next_byte(d), d->bits = 0, d->sda = d->tx >> 7 & 1, d->st = S_TX;
}

static void fall(void)
{
    for (int i = 0; i < NDEV; i++) {
        dev_t_ *d = &devs[i];
        switch (d->st) {
        case S_RX:
            if (d->bits < 8)
                break;
            if (d->nbytes < 0) {
                if (((d->sh >> 1) & d->amask) != d->addr) {
                    d->st = S_IDLE;
                    break;
                }
                d->rw = d->sh & 1, d->nbytes = 0;
            } else
                got_byte(d, d->sh);
            d->sda = 0, d->st = S_ACK_OUT;
            break;
        case S_ACK_OUT:
            d->sda = 1;
            if (d->rw)
                load(d);
            else
                d->st = S_RX, d->bits = 0, d->sh = 0;
            break;
        case S_TX:
            if (d->bits == 8)
                d->sda = 1, d->st = S_ACK_IN;
            else
                d->sda = d->tx >> (7 - d->bits) & 1;
            break;
        case S_ACK_IN:
            if (d->master_ack)
                load(d);
            else
                d->st = S_IDLE, d->sda = 1;
            break;
        }
    }
}

static int line_sda(void)
{
    int s = m_sda;
    for (int i = 0; i < NDEV; i++)
        s &= devs[i].sda;
    return s;
}

static void settle(void)
{
    int os = l_scl, od = l_sda;
    l_scl = m_scl, l_sda = line_sda();
    if (os && l_scl) {
        if (od && !l_sda)
            on_start();
        else if (!od && l_sda)
            on_stop();
    } else if (!os && l_scl)
        rise();
    else if (os && !l_scl) {
        fall();
        l_sda = line_sda();
    }
}

static void h_scl(void *c, int v) { (void)c; hooks++; m_scl = !!v; settle(); }
static void h_sda(void *c, int v) { (void)c; hooks++; m_sda = !!v; settle(); }
static int h_read(void *c) { (void)c; hooks++; return l_sda; }
static void h_delay(void *c) { (void)c; hooks++; }
static const softi2c_bus_t bus = { h_scl, h_sda, h_read, h_delay, NULL };

static void sim_reset(int alen)
{
    memset(devs, 0, sizeof devs);
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        dev_t_ *d = &devs[n];
        d->addr = (uint8_t)(0x20 + n), d->amask = 0x7F, d->sda = 1, d->ext = 0xFFFF;
        memset(d->reg + 2, 0xFF, 2); /* power-on: outputs high, all pins inputs */
        memset(d->reg + 6, 0xFF, 2);
    }
    dev_t_ *e = &devs[8];
    e->eeprom = 1, e->addr = 0x50, e->amask = 0x78, e->alen = alen, e->sda = 1;
    for (int i = 0; i < 256; i++)
        e->mem[i] = (uint8_t)(i * 7 + 3);
    m_scl = m_sda = l_scl = l_sda = 1;
    hooks = write_cycles = glitches = 0, nlog = 0, eeprom_bytes_max = 0;
}

/* A raw write straight through the hooks, for proving the EEPROM model counts. */
static void raw_bit(int v) { h_sda(0, v); h_scl(0, 1); h_scl(0, 0); }
static void raw_byte(uint8_t v) { for (int i = 7; i >= 0; i--) raw_bit(v >> i & 1); raw_bit(1); }

static void test_models_catch(void)
{
    sim_reset(1);
    h_sda(0, 0), h_scl(0, 0);              /* START */
    raw_byte(0x54 << 1), raw_byte(0x10), raw_byte(0xAB);
    h_sda(0, 0), h_scl(0, 1), h_sda(0, 1); /* STOP */
    CHECK(write_cycles == 1);
    sim_reset(1);                          /* the stock's order: direction first */
    const uint8_t dir[3] = { 6, 0, 0 };
    CHECK(softi2c_write(&bus, 0x21, dir, 3) == SOFTI2C_OK);
    CHECK(glitches > 0);
}

static void test_refusal(void)
{
    const uint8_t d[4] = { 0, 0x10, 0x55, 0xAA };
    uint8_t r[4];
    for (int a = 0; a < 256; a++)
        for (size_t len = 0; len <= 4; len++) {
            int ee = a >= 0x50 && a <= 0x57, res = a < 8 || a > 0x77;
            sim_reset(1);
            softi2c_status_t w = softi2c_write(&bus, (uint8_t)a, d, len);
            if (ee || res)
                CHECK(w == SOFTI2C_REFUSED && hooks == 0);
            sim_reset(1);
            softi2c_status_t wr = softi2c_write_read(&bus, (uint8_t)a, d, len, r, 1);
            if (res || (ee && len > 2))
                CHECK(wr == SOFTI2C_REFUSED && hooks == 0);
            CHECK(write_cycles == 0 && eeprom_bytes_max <= 2);
        }
}

static void test_eeprom_read(void)
{
    uint8_t r[4];
    sim_reset(2);
    const uint8_t a2[2] = { 0x00, 0x10 };
    CHECK(softi2c_write_read(&bus, 0x54, a2, 2, r, 4) == SOFTI2C_OK);
    CHECK(r[0] == devs[8].mem[0x10] && r[3] == devs[8].mem[0x13]);
    sim_reset(1); /* two address bytes to a one-byte-address chip: the 2nd is data */
    CHECK(softi2c_write_read(&bus, 0x50, a2, 2, r, 1) == SOFTI2C_OK);
    sim_reset(1);
    CHECK(softi2c_write_read(&bus, 0x57, a2 + 1, 1, r, 2) == SOFTI2C_OK && r[0] == devs[8].mem[0x10]);
    CHECK(write_cycles == 0);
}

static void test_startup(void)
{
    expander_t ex;
    sim_reset(1);
    CHECK(expander_start(&ex, &bus) == 0 && ex.started == 0xFF);
    int k = 0, ok = nlog == 8 * 9;
    for (unsigned n = 0; n < EXPANDER_COUNT && ok; n++) {
        const expander_init_t *e = &expander_startup[n];
        const uint16_t v[3] = { e->output, e->polarity, e->config };
        CHECK(e->addr7 < 0x50 && !(e->tx_side & e->config));
        for (int r = 0; r < 3; r++) {
            ok &= wlog[k++] == (e->addr7 << 8 | (2 + 2 * r));
            ok &= wlog[k++] == (e->addr7 << 8 | (v[r] & 0xFF));
            ok &= wlog[k++] == (e->addr7 << 8 | v[r] >> 8);
        }
        CHECK(r16(&devs[n], 2) == e->output && r16(&devs[n], 4) == e->polarity);
        CHECK(r16(&devs[n], 6) == e->config && expander_output(&ex, n) == e->output);
    }
    CHECK(ok);
    CHECK(glitches == 0 && write_cycles == 0);
    devs[0].ext = 0x0040; /* bit 6 high, bit 7 low */
    uint16_t pins = 0;
    CHECK(expander_read_inputs(&ex, 0, &pins) == EXP_OK && (pins & 0xC0) == 0x40);
}

static void test_tx_refused(void)
{
    expander_t ex;
    sim_reset(1);
    expander_start(&ex, &bus);
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        const expander_init_t *e = &expander_startup[n];
        for (unsigned b = 0; b < 16; b++) {
            int rx = e->output >> b & 1;
            long h = hooks;
            if (e->tx_side >> b & 1) {
                CHECK(expander_set_bit(&ex, n, b, !rx) == EXP_REFUSED_TX && hooks == h);
                CHECK(expander_set(&ex, n, 0xFFFF, (uint16_t)(e->output ^ (1u << b))) == EXP_REFUSED_TX);
                CHECK(expander_set_bit(&ex, n, b, rx) == EXP_OK);
            } else if (!(e->config >> b & 1)) {
                CHECK(expander_set_bit(&ex, n, b, !rx) == EXP_OK && (r16(&devs[n], 2) >> b & 1) == !rx);
                CHECK(expander_set_bit(&ex, n, b, rx) == EXP_OK);
            }
        }
        CHECK(r16(&devs[n], 2) == e->output);
    }
    CHECK(glitches == 0);
    sim_reset(1); /* an expander that doesn't answer */
    devs[3].absent = 1;
    CHECK(expander_start(&ex, &bus) == 0x08);
    CHECK(expander_set_bit(&ex, 3, 10, 1) == EXP_NOT_STARTED && expander_set_bit(&ex, 0, 5, 1) == EXP_OK);
    devs[0].absent = 1;
    CHECK(expander_set_bit(&ex, 0, 5, 0) == EXP_IO && expander_output(&ex, 0) == 0x0020);
}

static unsigned long rng = 12345;
static unsigned rnd(unsigned m) { rng = rng * 6364136223846793005ul + 1442695040888963407ul; return (unsigned)(rng >> 33) % m; }

static void test_fuzz(void)
{
    expander_t ex;
    uint8_t d[8], r[8];
    long ops = 0;
    for (int round = 0; round < 40; round++) {
        sim_reset(1 + round % 2);
        expander_start(&ex, &bus);
        for (int i = 0; i < 5000; i++, ops++) {
            for (int j = 0; j < 8; j++)
                d[j] = (uint8_t)rnd(256);
            uint8_t a = (uint8_t)rnd(256);
            if (a >= 0x20 && a <= 0x27)
                a = (uint8_t)(0x50 + (a & 7)); /* raw bus writes to an expander bypass its
                                                * driver; in the fork only the driver has the bus */
            switch (rnd(9)) {
            case 0: softi2c_write(&bus, a, d, rnd(6)); break;
            case 1: softi2c_write_read(&bus, a, d, rnd(6), r, 1 + rnd(4)); break;
            case 2: expander_set(&ex, rnd(10), (uint16_t)rnd(65536), (uint16_t)rnd(65536)); break;
            case 3: expander_set_bit(&ex, rnd(10), rnd(18), (int)rnd(2)); break;
            case 4: { uint16_t p; expander_read_inputs(&ex, rnd(10), &p); break; }
            case 5: devs[rnd(NDEV)].absent ^= 1; break;
            case 6: if (rnd(50) == 0) expander_start(&ex, &bus); break;
            case 7: softi2c_write_read(&bus, (uint8_t)(0x50 + rnd(8)), d, rnd(4), r, 1 + rnd(8)); break;
            default: devs[rnd(EXPANDER_COUNT)].ext = (uint16_t)rnd(65536); break;
            }
        }
    }
    CHECK(write_cycles == 0 && glitches == 0 && eeprom_bytes_max <= 2);
    printf("fuzz: %ld calls, %ld write cycles, %ld TX glitches\n", ops, write_cycles, glitches);
}

int main(void)
{
    test_models_catch();
    test_refusal();
    test_eeprom_read();
    test_startup();
    test_tx_refused();
    test_fuzz();
    if (failures) {
        printf("test_expander: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_expander: all pass\n");
    return 0;
}
