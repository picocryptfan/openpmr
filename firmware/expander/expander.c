/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: GPIO expander driver (see expander.h).
 */
#include "expander.h"

/* From the stock image's start-up (static reading, docs/reports/expander-bus.md):
 * direction 0 (outputs) and polarity 0 everywhere except the inputs of expanders
 * 0 and 3; outputs 0 except expanders 1, 2 and 7; expander 2 bit 6 high and bit 5
 * low come from the stock's power-on step that follows. The names are the board's
 * part numbers the stock prints when one doesn't answer.
 * Rows follow the stock's eight expander objects in memory order (0x24000b20, 4 bytes
 * each), the numbering every static reading uses. Each object's first half-word is its
 * bus address, read over SWD from the running stock (docs/reports/panel-diag-run.md):
 * rows 0, 1, 5 and 6 are at 0x26, 0x25, 0x20 and 0x21, not at 0x20 + row. */
const expander_init_t expander_startup[EXPANDER_COUNT] = {
    /* addr  output  polarity config  tx_side */
    { 0x26, 0x4000, 0x0000, 0x00C0, 0x0000 }, /* 0 U25: bits 6, 7 in; bit 5 panel reset (the stock
                                                 * pulses it high, low, high); bit 3 speaker amp;
                                                 * bit 14 high in receive on every band (the stock's
                                                 * cache), low while its FM broadcast radio plays:
                                                 * the receiver's audio route, a guess */
    /* Rows 1-7: the stock's receive levels (docs/reports/expander-audit.md, the proposed table). */
    { 0x25, 0x408E, 0x0000, 0x0000, 0x008C }, /* 1 U11: bits 2, 3, 7 high in receive (what key does
                                                 * to them is not traced); bit 14 follows the stock's
                                                 * setting +0x24c; bit 1 the start-up level */
    { 0x22, 0x1840, 0x0000, 0x0000, 0x001E }, /* 2 U8: bits 1-4 low in receive, 3 and 4 set on key
                                                 * and cleared on unkey (VHF/UHF TX select); bit 11
                                                 * high from start-up; 12 high, 13 low: not traced */
    { 0x23, 0x0C00, 0x0000, 0x0003, 0x0000 }, /* 3 U19: bits 0, 1 in; low-pass coils: bit 11 the
                                                 * strobe, bit 10 the driver enable, both high at
                                                 * rest, written in one word so 11 never falls while
                                                 * 10 is high */
    { 0x24, 0x1080, 0x0000, 0x0000, 0x8100 }, /* 4 U38: bits 8, 15 low in receive, high in TX;
                                                 * bits 7, 12 high from the band-code writer */
    { 0x20, 0x4400, 0x0000, 0x0000, 0x6600 }, /* 5 AT_U8: bits 10, 14 the tuner relay strobes, high
                                                 * at rest, pulsed at start-up (expander_relay_startup);
                                                 * bits 9, 13 the source code, 0 0 for the receiver */
    { 0x21, 0x5AB4, 0x0000, 0x0000, 0x7000 }, /* 6 AT_U3: the tuner relay codes, 4 in bits 0-3,
                                                 * 0xB in 4-7, 0xA in 8-11; bits 12-14 the group
                                                 * selects, 12 and 14 high at rest, 13 low. The low
                                                 * nibble takes code 5 on key: not ported */
    { 0x27, 0x0803, 0x0000, 0x0000, 0x0000 }, /* 7 U29: band-pass/path bank; bit 11 high in receive
                                                 * on every band read, role not traced */
};

/* See expander.h: expander 2 bits 3 and 4 follow the band in receive. */
const uint16_t expander_rx_band[EXPANDER_COUNT] = { [2] = 0x0018 };

/* See expander.h: expander 5 bits 9 and 13 select broadcast FM audio, under a hold. */
const uint16_t expander_fm_audio_bits[EXPANDER_COUNT] = { [5] = 0x2200 };

expander_status_t expander_fm_audio(expander_t *ex, int on)
{
    if (!ex)
        return EXP_BADARG;
    if (!on)
        for (unsigned n = 0; n < EXPANDER_COUNT; n++)
            if ((ex->output[n] ^ expander_startup[n].output) & expander_fm_audio_bits[n])
                return EXP_REFUSED_TX;
    ex->fm_audio = on ? 1u : 0u;
    return EXP_OK;
}

static softi2c_status_t write_reg(const softi2c_bus_t *bus, uint8_t addr7,
                                  uint8_t reg, uint16_t v)
{
    const uint8_t b[3] = { reg, (uint8_t)(v & 0xFFu), (uint8_t)(v >> 8) };
    return softi2c_write(bus, addr7, b, sizeof b);
}

/* The stock's tuner relay start-up (docs/hardware-unknowns.md row 45, static reading of
 * 0x0805d260 and 0x0805ccc4(2)): its writer waits 5 ms, then pulses relays 0-3 (wanted
 * 1 1 0 1), waits 5 ms and pulses relays 4-19 (wanted 0), 10 ms after each; then group 0
 * codes 6 and 4 with no wait after, then row 5 bits 9 and 13 low (the row's rest_low). One entry
 * per step: group 0-2 and its code, or EXP_SEQ_WAIT and milliseconds. Written here directly:
 * expander_set keeps refusing the strobes and selects (tx_side), so the sequence opens
 * no run-time path. */
static const uint8_t pmr171_startup_seq[][2] = {
    { EXP_SEQ_WAIT, 5 },
    { 0, 1 }, { EXP_SEQ_WAIT, 10 }, { 0, 11 }, { EXP_SEQ_WAIT, 10 },
    { 0, 8 }, { EXP_SEQ_WAIT, 10 }, { 0, 15 }, { EXP_SEQ_WAIT, 10 },
    { EXP_SEQ_WAIT, 5 },
    { 1, 1 }, { EXP_SEQ_WAIT, 10 }, { 1, 3 }, { EXP_SEQ_WAIT, 10 },
    { 1, 5 }, { EXP_SEQ_WAIT, 10 }, { 1, 7 }, { EXP_SEQ_WAIT, 10 },
    { 1, 13 }, { EXP_SEQ_WAIT, 10 }, { 1, 15 }, { EXP_SEQ_WAIT, 10 },
    { 1, 9 }, { EXP_SEQ_WAIT, 10 }, { 1, 11 }, { EXP_SEQ_WAIT, 10 },
    { 2, 0 }, { EXP_SEQ_WAIT, 10 }, { 2, 2 }, { EXP_SEQ_WAIT, 10 },
    { 2, 4 }, { EXP_SEQ_WAIT, 10 }, { 2, 6 }, { EXP_SEQ_WAIT, 10 },
    { 2, 12 }, { EXP_SEQ_WAIT, 10 }, { 2, 14 }, { EXP_SEQ_WAIT, 10 },
    { 2, 8 }, { EXP_SEQ_WAIT, 10 }, { 2, 10 }, { EXP_SEQ_WAIT, 10 },
    { 0, 6 }, { 0, 4 },
};

/* fix-26-5: the PMR-171's groups, as the pulse had them as constants (row 45): relays 0-3 strobed by exp 5 bit 14,
 * 4-11 and 12-19 by bit 10; group 1's select dropped with its strobe left low; group 0's select back high. */
static const exp_relay_wiring_t relay_wirings[] = {
    { EXP_PMR171, 0u, 3u, { { 0u, EXP_STROBE_LOW_NIBBLE,  EXP_LATCH_SEL(0), 0u, 1u },
                            { 4u, EXP_STROBE_HIGH_NIBBLE, EXP_LATCH_SEL(1), 1u, 0u },
                            { 8u, EXP_STROBE_HIGH_NIBBLE, EXP_LATCH_SEL(2), 0u, 0u } },
      pmr171_startup_seq, (uint8_t)(sizeof pmr171_startup_seq / sizeof pmr171_startup_seq[0]),
      (uint16_t)(1u << 9 | 1u << 13),     /* fix-26-6: its start-up, then row 5 bits 9, 13 low (0x0805ccc4(2)) */
      EXP_STROBE_LOW_NIBBLE },            /* relay-follow: the key-up's strobe, group 0's (txswitch strobe_bit 14) */
};

const exp_relay_wiring_t *expander_relay_wiring(uint8_t model, uint8_t variant)
{
    for (unsigned i = 0; i < sizeof relay_wirings / sizeof relay_wirings[0]; i++)
        if (relay_wirings[i].model == model && (relay_wirings[i].variant == 0u || relay_wirings[i].variant == variant))
            return &relay_wirings[i];
    return NULL;
}

typedef struct {
    const softi2c_bus_t *bus;
    void (*wait_ms)(unsigned ms);
    uint16_t r5, r6;
    int ok;
    uint8_t bad; /* bit n: the last write to row n was NACKed */
} relay_seq_t;

static void seq_wait(const relay_seq_t *q, unsigned ms)
{
    if (q->wait_ms)
        q->wait_ms(ms);
    else
        for (unsigned w = 0; w < ms * EXP_STROBE_WAIT; w++)
            q->bus->delay(q->bus->ctx);
}

static void seq_put(relay_seq_t *q, unsigned row, uint16_t v)
{
    if (row == EXP_ROW_STROBE)
        q->r5 = v;
    else
        q->r6 = v;
    const int w = write_reg(q->bus, expander_startup[row].addr7, EXP_REG_OUTPUT, v) == SOFTI2C_OK;
    q->ok &= w;
    q->bad = (uint8_t)(w ? q->bad & ~(1u << row) : q->bad | 1u << row);
}

/* relay-gate-2 (review-255, 4.2): the row's shadow leaves no coil driven: row 5's strobes high (relay-master-2:
 * those of the wiring row in use) */
static int at_rest(const expander_t *ex, unsigned n)
{
    return n != EXP_ROW_STROBE || (ex->output[n] & ex->strobes) == ex->strobes;
}

/* relay-master-2: the row 5 bits that strobe w's groups */
static uint16_t wiring_strobes(const exp_relay_wiring_t *w)
{
    uint16_t s = 0;
    for (unsigned g = 0; w && g < w->n_groups && g < EXP_RELAY_GROUPS; g++)
        s |= w->g[g].strobe;
    return s;
}

/* See expander.h. */
void expander_relay_use(expander_t *ex, const exp_relay_wiring_t *w)
{
    if (!ex)
        return;
    ex->strobes = wiring_strobes(w);          /* relay-master-2: the rest check's strobes */
    ex->key_strobe = w ? w->key_strobe : 0u;  /* relay-follow: the key-up's strobe */
}

/* relay-rest (#227 review, follow-up 1): a row whose last write was NACKed may hold a strobe low, a coil
 * driven, while the shadow says rest: its whole value is written again, EXP_REST_RETRIES times at most,
 * row 5 (the strobes) first.  Returns the rows still not acknowledged. */
static uint8_t seq_rest(relay_seq_t *q)
{
    for (unsigned t = 0; q->bad && t < EXP_REST_RETRIES; t++)
        for (unsigned row = EXP_ROW_STROBE; row <= EXP_ROW_LATCH; row++)
            if ((q->bad & (1u << row)) && write_reg(q->bus, expander_startup[row].addr7, EXP_REG_OUTPUT,
                                                    row == EXP_ROW_STROBE ? q->r5 : q->r6) == SOFTI2C_OK)
                q->bad &= (uint8_t)~(1u << row);
    return q->bad;
}

expander_status_t expander_relay_rest(expander_t *ex)
{
    if (!ex || !ex->bus)
        return EXP_BADARG;
    for (unsigned row = EXP_ROW_STROBE; row <= EXP_ROW_LATCH; row++)
        if ((ex->rest_due & (1u << row)) &&
            write_reg(ex->bus, expander_startup[row].addr7, EXP_REG_OUTPUT, ex->output[row]) == SOFTI2C_OK &&
            at_rest(ex, row))
            ex->rest_due &= (uint8_t)~(1u << row);
    return ex->rest_due ? EXP_IO : EXP_OK;
}

expander_status_t expander_relay_restart(expander_t *ex)
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    if (!ex || !ex->bus)
        return EXP_BADARG;
    for (unsigned n = EXP_ROW_STROBE; n <= EXP_ROW_LATCH; n++) {
        const expander_init_t *e = &expander_startup[n];
        if (n == EXP_ROW_LATCH && !(ex->started & (1u << EXP_ROW_STROBE)))
            break;   /* relay-follow-2: row 6 only once row 5 is up */
        if (!(ex->started & (1u << n)) &&
            write_reg(ex->bus, e->addr7, EXP_REG_OUTPUT, ex->output[n]) == SOFTI2C_OK &&
            write_reg(ex->bus, e->addr7, EXP_REG_POLARITY, e->polarity) == SOFTI2C_OK &&
            write_reg(ex->bus, e->addr7, EXP_REG_CONFIG, e->config) == SOFTI2C_OK) {
            ex->started |= (uint8_t)(1u << n);
            if (at_rest(ex, n))
                ex->rest_due &= (uint8_t)~(1u << n);
        }
    }
    return (ex->started & both) == both ? EXP_OK : EXP_IO;
}

/* The end of a pulse: the strobe back high, and group 0's select high again (0x0805cc5c). */
static void seq_end(relay_seq_t *q, const exp_relay_group_t *gw)
{
    seq_put(q, EXP_ROW_STROBE, (uint16_t)(q->r5 | gw->strobe));
    if (gw->sel_end)
        seq_put(q, EXP_ROW_LATCH, (uint16_t)(q->r6 | gw->sel));
}

/* One pulse as row 45 lists it, one bus write per step. Group 1 leaves row 5 bit 10 low
 * with no wait; group 2's pulse raises it. */
static void seq_pulse(relay_seq_t *q, const exp_relay_group_t *gw, unsigned code)
{
    const unsigned sh = gw->shift;
    seq_put(q, EXP_ROW_LATCH, (uint16_t)(q->r6 | gw->sel));
    seq_put(q, EXP_ROW_LATCH, (uint16_t)((q->r6 & ~(0xFu << sh)) | (code & 0xFu) << sh));
    seq_put(q, EXP_ROW_STROBE, (uint16_t)(q->r5 & ~gw->strobe));
    if (gw->sel_drop) {
        seq_put(q, EXP_ROW_LATCH, (uint16_t)(q->r6 & ~gw->sel));
        return;
    }
    seq_wait(q, 10);
    seq_end(q, gw);
}

/* See expander.h.  Every step runs even after a failed write, so the strobe still ends at rest. */
expander_status_t expander_relay_pulse(expander_t *ex, const exp_relay_wiring_t *w, unsigned g, uint8_t code,
                                      void (*wait_ms)(unsigned ms))
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    if (!ex || !ex->bus || !w || g >= w->n_groups || code > 15u)
        return EXP_BADARG;
    if ((ex->started & both) != both)
        return EXP_NOT_STARTED;
    expander_relay_use(ex, w);
    if (expander_relay_rest(ex) != EXP_OK)
        return EXP_IO;   /* relay-rest: a coil may still be driven: no other pulse until rest is acknowledged */
    relay_seq_t q = { ex->bus, wait_ms, ex->output[EXP_ROW_STROBE], ex->output[EXP_ROW_LATCH], 1, 0 };
    seq_pulse(&q, &w->g[g], code);
    if (w->g[g].sel_drop) {
        seq_wait(&q, 10);
        seq_end(&q, &w->g[g]);
    }
    ex->rest_due |= seq_rest(&q);
    ex->output[EXP_ROW_STROBE] = q.r5;
    ex->output[EXP_ROW_LATCH] = q.r6;
    return q.ok ? EXP_OK : EXP_IO;
}

/* See expander.h.  Every step runs even after a failed write, so the last write leaves row 5 at rest; a NACKed
 * last write is retried, then marked in rest_due (relay-rest), which expander_relay_rest writes again. */
expander_status_t expander_relay_startup(expander_t *ex, const exp_relay_wiring_t *w, void (*wait_ms)(unsigned ms))
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    if (!ex || !ex->bus)
        return EXP_BADARG;
    ex->relays_set = 0;                                   /* fix-26-7: set again only by a whole sequence */
    expander_relay_use(ex, w);
    if (!w || !w->startup || !w->n_startup)
        return EXP_OK;                                    /* no row, or a row with no sequence: nothing pulsed */
    if ((ex->started & both) != both)
        return EXP_NOT_STARTED;
    for (unsigned i = 0; i < w->n_startup; i++)
        if (w->startup[i][0] != EXP_SEQ_WAIT && (w->startup[i][0] >= w->n_groups || w->startup[i][1] > 15u))
            return EXP_BADARG;
    relay_seq_t q = { ex->bus, wait_ms, ex->output[EXP_ROW_STROBE], ex->output[EXP_ROW_LATCH], 1, 0 };
    for (unsigned i = 0; i < w->n_startup; i++) {
        if (w->startup[i][0] == EXP_SEQ_WAIT)
            seq_wait(&q, w->startup[i][1]);
        else
            seq_pulse(&q, &w->g[w->startup[i][0]], w->startup[i][1]);
    }
    seq_put(&q, EXP_ROW_STROBE, (uint16_t)(q.r5 & ~w->rest_low));
    ex->rest_due |= seq_rest(&q);
    ex->output[EXP_ROW_STROBE] = q.r5;
    ex->output[EXP_ROW_LATCH] = q.r6;
    if (q.ok) {
        ex->relays_set = 1;
        return EXP_OK;
    }
    ex->started &= (uint8_t)~(1u << EXP_ROW_STROBE);
    return EXP_IO;
}

/* See expander.h. */
int expander_relays_set(const expander_t *ex)
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    return ex && ex->relays_set && (ex->started & both) == both;
}

/* See expander.h. */
int expander_relay_rows(const expander_t *ex)
{
    const uint8_t both = (uint8_t)(1u << EXP_ROW_STROBE | 1u << EXP_ROW_LATCH);
    return ex && (ex->started & both) == both;
}

/* See expander.h. */
static expander_status_t read_reg(const expander_t *ex, unsigned n, uint8_t reg, uint16_t *v)
{
    uint8_t b[2];
    if (softi2c_write_read(ex->bus, expander_startup[n].addr7, &reg, 1, b, 2) != SOFTI2C_OK)
        return EXP_IO;
    *v = (uint16_t)(b[0] | (b[1] << 8));
    return EXP_OK;
}

expander_status_t expander_relay_check(expander_t *ex)
{
    expander_status_t s = EXP_OK;
    uint8_t bad = 0;
    if (!ex || !ex->bus)
        return EXP_BADARG;
    for (unsigned n = EXP_ROW_STROBE; n <= EXP_ROW_LATCH; n++) {
        const expander_init_t *e = &expander_startup[n];
        uint16_t cfg, pol, pins;
        if (!(ex->started & (1u << n)) || read_reg(ex, n, EXP_REG_CONFIG, &cfg) != EXP_OK ||
            read_reg(ex, n, EXP_REG_POLARITY, &pol) != EXP_OK || expander_read_inputs(ex, n, &pins) != EXP_OK)
            s = EXP_IO;   /* not known: nothing marked */
        else if (cfg != e->config || pol != e->polarity || ((pins ^ ex->output[n]) & ~e->config))
            bad |= (uint8_t)(1u << n);
    }
    if (!bad) {
        if (s == EXP_OK)
            ex->check_bad = 0;
        return s;
    }
    if (ex->check_bad < 0xFFu)
        ex->check_bad++;
    if (ex->check_bad <= EXP_CHECK_REWRITES)
        ex->started &= (uint8_t)~bad;   /* written again by expander_relay_restart */
    return EXP_IO;
}

#ifdef PMR171_RELAY_CHECK_DEBUG
/* See expander.h: the same reads and comparison as expander_relay_check, nothing changed. */
void expander_relay_peek(const expander_t *ex, volatile expander_relay_peek_t *out)
{
    uint8_t bad = 0, io = 0;
    if (!ex || !ex->bus || !out)
        return;
    for (unsigned n = EXP_ROW_STROBE; n <= EXP_ROW_LATCH; n++) {
        const unsigned i = n - EXP_ROW_STROBE;
        const expander_init_t *e = &expander_startup[n];
        uint16_t cfg = 0, pol = 0, pins = 0;
        uint8_t b[2];
        const uint8_t reg = EXP_REG_INPUT;
        out->want_cfg[i] = e->config;
        out->want_pol[i] = e->polarity;
        out->out[i] = ex->output[n];
        if (!(ex->started & (1u << n)) || read_reg(ex, n, EXP_REG_CONFIG, &cfg) != EXP_OK ||
            read_reg(ex, n, EXP_REG_POLARITY, &pol) != EXP_OK ||
            softi2c_write_read(ex->bus, e->addr7, &reg, 1, b, 2) != SOFTI2C_OK)
            io |= (uint8_t)(1u << n);
        else {
            pins = (uint16_t)(b[0] | (b[1] << 8));
            if (cfg != e->config || pol != e->polarity || ((pins ^ ex->output[n]) & ~e->config))
                bad |= (uint8_t)(1u << n);
        }
        out->cfg[i] = cfg;
        out->pol[i] = pol;
        out->pins[i] = pins;
    }
    out->bad = bad;
    out->io = io;
    out->started = ex->started;
    out->status = (uint8_t)(bad || io ? EXP_IO : EXP_OK);
    out->magic = EXP_RELAY_PEEK_MAGIC;
}
#endif

int expander_relay_mismatch(const expander_t *ex)
{
    return ex && ex->check_bad > EXP_CHECK_REWRITES;
}

uint8_t expander_start(expander_t *ex, const softi2c_bus_t *bus)
{
    return expander_start_ms(ex, bus, 0);
}

uint8_t expander_start_ms(expander_t *ex, const softi2c_bus_t *bus, void (*wait_ms)(unsigned ms))
{
    uint8_t failed = 0;
    if (!ex || !bus)
        return 0xFFu;
    ex->bus = bus;
    ex->started = 0;
    ex->fm_audio = 0;
    ex->rest_due = 0;
    ex->relays_set = 0;
    ex->strobes = 0;   /* relay-master-2: no relay wiring row given yet */
    ex->key_strobe = 0;
    ex->check_bad = 0;
    for (unsigned n = 0; n < EXPANDER_COUNT; n++) {
        const expander_init_t *e = &expander_startup[n];
        ex->output[n] = e->output;
        if (write_reg(bus, e->addr7, EXP_REG_OUTPUT, e->output) == SOFTI2C_OK &&
            write_reg(bus, e->addr7, EXP_REG_POLARITY, e->polarity) == SOFTI2C_OK &&
            write_reg(bus, e->addr7, EXP_REG_CONFIG, e->config) == SOFTI2C_OK)
            ex->started |= (uint8_t)(1u << n);
        else
            failed |= (uint8_t)(1u << n);
    }
    (void)wait_ms;   /* fix-26-6: the relay start-up is the model's own, expander_relay_startup */
    return failed;
}

static expander_status_t put(expander_t *ex, unsigned n, uint16_t mask, uint16_t value, int owner, uint16_t key)
{
    if (!ex || !ex->bus || n >= EXPANDER_COUNT)
        return EXP_BADARG;
    if (!(ex->started & (1u << n)))
        return EXP_NOT_STARTED;
    const expander_init_t *e = &expander_startup[n];
    uint16_t next = (uint16_t)((ex->output[n] & ~mask) | (value & mask));
    const uint16_t band = (uint16_t)(next & expander_rx_band[n]);
    const uint16_t fm = ex->fm_audio ? expander_fm_audio_bits[n] : 0u;
    const uint16_t fm_off = (uint16_t)((next ^ e->output) & fm);
    if (!owner && ((next ^ ex->output[n]) & fm)) {
        ex->fm_refused++;
        return EXP_REFUSED_TX; /* the held bits are FM's alone */
    }
    if ((next ^ e->output) & e->tx_side & ~expander_rx_band[n] & ~fm & ~key)
        return EXP_REFUSED_TX;
    if (fm_off & (fm_off - 1u))
        return EXP_REFUSED_TX; /* two FM source bits at once: never seen */
    if (band & (band - 1u))
        return EXP_REFUSED_TX; /* two band selects high at once: never seen */
    if (write_reg(ex->bus, e->addr7, EXP_REG_OUTPUT, next) != SOFTI2C_OK) {
        if (n == EXP_ROW_STROBE || n == EXP_ROW_LATCH) {   /* relay-gate-2 (review-255, 2.1): the chip may hold */
            if (n == EXP_ROW_STROBE)                       /* a strobe low: the rest written again (rest_due) */
                ex->output[n] |= ex->strobes;
            ex->rest_due |= (uint8_t)(1u << n);
        }
        return EXP_IO;
    }
    ex->output[n] = next;
    if (at_rest(ex, n))   /* the whole row written, no strobe low (review-255, 4.2): the chip holds the rest again */
        ex->rest_due &= (uint8_t)~(1u << n);
    return EXP_OK;
}

expander_status_t expander_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    return put(ex, n, mask, value, 0, 0u);
}

expander_status_t expander_key_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    return n < EXPANDER_COUNT ? put(ex, n, mask, value, 0, n == EXP_ROW_STROBE ? ex->key_strobe : 0u) : EXP_BADARG;
}

expander_status_t expander_fm_set(expander_t *ex, unsigned n, uint16_t mask, uint16_t value)
{
    return put(ex, n, mask, value, 1, 0u);
}

expander_status_t expander_set_bit(expander_t *ex, unsigned n, unsigned bit, int on)
{
    if (bit > 15u)
        return EXP_BADARG;
    uint16_t m = (uint16_t)(1u << bit);
    return expander_set(ex, n, m, on ? m : 0u);
}

expander_status_t expander_read_inputs(expander_t *ex, unsigned n, uint16_t *pins)
{
    if (!ex || !ex->bus || n >= EXPANDER_COUNT || !pins)
        return EXP_BADARG;
    const uint8_t reg = EXP_REG_INPUT;
    uint8_t b[2];
    if (softi2c_write_read(ex->bus, expander_startup[n].addr7, &reg, 1, b, 2) != SOFTI2C_OK)
        return EXP_IO;
    *pins = (uint16_t)(b[0] | (b[1] << 8));
    return EXP_OK;
}

uint16_t expander_output(const expander_t *ex, unsigned n)
{
    return (ex && n < EXPANDER_COUNT) ? ex->output[n] : 0u;
}
