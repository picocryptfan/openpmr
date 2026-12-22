/* SPDX-License-Identifier: GPL-3.0-or-later
 * The simulated open-drain bus shared by the host tests: eight PCA9555 models at
 * 0x20-0x27 and a 24xx EEPROM model (SIM_EEPROM_SIZE bytes) answering 0x50-0x57,
 * decoded from the SCL and SDA levels. The EEPROM model counts a write cycle on any
 * STOP after a data byte; every test fails on a count above zero. Include it once,
 * after stdio.h, string.h, softi2c.h and expander.h.
 */
#ifndef SIMBUS_H
#define SIMBUS_H
#define SIM_EEPROM_SIZE 4096
enum { S_IDLE, S_RX, S_ACK_OUT, S_TX, S_ACK_IN };
typedef struct {
    int eeprom, absent, st, bits, rw, nbytes, sda, master_ack, alen;
    int nack; /* the next nack transactions addressed here go unanswered; below 0: all of them */
    uint8_t addr, amask, sh, tx, ptr, reg[8], mem[SIM_EEPROM_SIZE];
    uint16_t ext, wptr;
} dev_t_;

#define NDEV 9
static dev_t_ devs[NDEV];
static int m_scl, m_sda, l_scl, l_sda, eeprom_bytes_max;
static long hooks, write_cycles, glitches, strobe_lows, sim_eeprom_gone_after; /* hooks; 0: never */
static uint16_t wlog[4096];
static int nlog;

static uint16_t r16(const dev_t_ *d, int r) { return (uint16_t)(d->reg[r] | d->reg[r + 1] << 8); }

static void check_tx(void)
{
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        const dev_t_ *d = &devs[n];
        const expander_init_t *e = &expander_startup[n];
        uint16_t driven = (uint16_t)~r16(d, 6);
        const uint16_t band = (uint16_t)(r16(d, 2) & driven & expander_rx_band[n]);
        /* the tuner relay strobes, and group 1's select once the strobes are driven, moved
         * only inside expander_start's relay sequence: counted apart. Group 1's select high
         * before row 5 drives its strobe (the wrong start-up order) stays a glitch. */
        const int strobes_driven = (uint16_t)~r16(&devs[EXP_ROW_STROBE], 6) & EXP_STROBE_HIGH_NIBBLE;
        const uint16_t strobes = n == EXP_ROW_STROBE ? (EXP_STROBE_LOW_NIBBLE | EXP_STROBE_HIGH_NIBBLE)
                               : n == EXP_ROW_LATCH && strobes_driven ? (uint16_t)EXP_LATCH_SEL(1) : 0u;
        const uint16_t off = (uint16_t)((r16(d, 2) ^ e->output) & driven & e->tx_side & ~expander_rx_band[n]);
        if (off & ~strobes)
            glitches++;
        if (off & strobes)
            strobe_lows++;
        if (band & (band - 1u))  /* two receive-band selects high at once */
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
        return d->mem[d->wptr++ & (SIM_EEPROM_SIZE - 1u)];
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
                if (d->nack) { /* addressed, and NACKed: one transaction's write fails */
                    d->nack -= d->nack > 0;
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

static void h_scl(void *c, int v)
{
    (void)c;
    if (++hooks > sim_eeprom_gone_after && sim_eeprom_gone_after)
        devs[8].absent = 1; /* the EEPROM stops answering at its next START */
    m_scl = !!v;
    settle();
}
static void h_sda(void *c, int v) { (void)c; hooks++; m_sda = !!v; settle(); }
static int h_read(void *c) { (void)c; hooks++; return l_sda; }
static void h_delay(void *c) { (void)c; hooks++; }
static const softi2c_bus_t bus = { h_scl, h_sda, h_read, h_delay, NULL };

static void sim_reset(int alen)
{
    memset(devs, 0, sizeof devs);
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        dev_t_ *d = &devs[n];
        d->addr = expander_startup[n].addr7, /* model n is the chip row n names */ d->amask = 0x7F, d->sda = 1, d->ext = 0xFFFF;
        memset(d->reg + 2, 0xFF, 2); /* power-on: outputs high, all pins inputs */
        memset(d->reg + 6, 0xFF, 2);
    }
    dev_t_ *e = &devs[8];
    e->eeprom = 1, e->addr = 0x50, e->amask = 0x78, e->alen = alen, e->sda = 1;
    for (int i = 0; i < SIM_EEPROM_SIZE; i++)
        e->mem[i] = (uint8_t)(i * 7 + 3);
    m_scl = m_sda = l_scl = l_sda = 1;
    hooks = write_cycles = glitches = strobe_lows = sim_eeprom_gone_after = 0, nlog = 0, eeprom_bytes_max = 0;
}

/* A raw write straight through the hooks, for proving the EEPROM model counts. */
#endif
