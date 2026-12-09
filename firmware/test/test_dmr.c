/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/dmr: the SCT3258 packet layer (build, parse, parity, the field table,
 * reply checks, time-outs) and the call state machine (every state change and time-out).
 * Vectors: the datasheet's boot reply and the stock's carrier-ready packet (docs/dmr-design.md);
 * every id, colour code, group and version string here is made up. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "dmr_pkt.h"
#include "dmr_call.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- fake glue ---- */
typedef struct
{
    uint32_t now;
    int reset_level; /* 1 asserted */
    int resets;
    int nw;
    uint8_t w[64][64];
    size_t wn[64];
    size_t boot_n;
    int write_fail;
    uint8_t q[1024];
    size_t qn;
    size_t chunk; /* bytes per read, 0 = all */
} fake_t;

static void f_reset(void *ctx, bool a)
{
    fake_t *f = ctx;
    f->reset_level = a ? 1 : 0;
    f->resets++;
}
static int f_write(void *ctx, const uint8_t *buf, size_t n)
{
    fake_t *f = ctx;
    if (f->write_fail)
    {
        return -1;
    }
    if (n == DMR_BOOT_LEN)
    {
        f->boot_n = n;
        return 0;
    }
    if (f->nw < 64 && n <= 64)
    {
        memcpy(f->w[f->nw], buf, n);
        f->wn[f->nw] = n;
    }
    f->nw++;
    return 0;
}
static size_t f_read(void *ctx, uint8_t *buf, size_t cap)
{
    fake_t *f = ctx;
    size_t k = f->qn;
    if (f->chunk != 0 && k > f->chunk)
    {
        k = f->chunk;
    }
    if (k > cap)
    {
        k = cap;
    }
    memcpy(buf, f->q, k);
    memmove(f->q, &f->q[k], f->qn - k);
    f->qn -= k;
    return k;
}
static uint32_t f_now(void *ctx)
{
    return ((fake_t *)ctx)->now;
}

/* a packet from the chip: header, body, pad */
static void chip(fake_t *f, uint8_t type, const uint8_t *body, size_t n)
{
    uint8_t *p = &f->q[f->qn];
    p[0] = 0x84;
    p[1] = 0xA9;
    p[2] = 0x61;
    p[3] = (uint8_t)(n >> 8);
    p[4] = (uint8_t)n;
    p[5] = type;
    memcpy(&p[6], body, n);
    f->qn += 6 + n;
    if (n & 1u)
    {
        f->q[f->qn++] = 0;
    }
}
static void reply(fake_t *f, uint8_t id, uint8_t code)
{
    uint8_t b[2] = { id, code };
    chip(f, 0x20, b, 2);
}
static int last_is(const fake_t *f, uint8_t id)
{
    return f->nw > 0 && f->wn[f->nw - 1] > 6 && f->w[f->nw - 1][6] == id;
}

static const dmr_times_t T = { 5, 20, 600, 300, 1000, 60000 };

static dmr_chan_t chan(void)
{
    dmr_chan_t ch;
    memset(&ch, 0, sizeof ch);
    ch.own_id = 0x0ABCDE;
    ch.dest_id = 91;
    ch.cc = 7;
    ch.slot = 2;
    ch.call_option[0] = 0x41;
    ch.call_option[1] = 0x02;
    ch.call_option[2] = 0x33;
    ch.rx_groups = 2;
    ch.rx_group[0] = 91;
    ch.rx_group[1] = 12345678;
    return ch;
}

static dmr_io_t io_for(fake_t *f)
{
    dmr_io_t io = { f_reset, f_write, f_read, f_now, f };
    return io;
}

/* run to NEED_BOOT, write the boot block, answer 17 01 */
static void to_config(dmr_call_t *c, fake_t *f)
{
    static uint8_t block[DMR_BOOT_LEN];
    dmr_call_start(c);
    f->now += T.reset_hold_ms;
    dmr_call_poll(c);
    f->now += T.reset_wait_ms;
    dmr_call_poll(c);
    dmr_call_boot(c, block, sizeof block);
    reply(f, DMR_F_ACK, DMR_ACK_READY);
    dmr_call_poll(c);
}

/* answer every configure step; returns the steps that matched what we expected to be written */
static int answer_config(dmr_call_t *c, fake_t *f)
{
    int ok = 0;
    for (unsigned s = c->step; s < c->nsteps && c->st == DMR_S_CONFIG; s++)
    {
        const dmr_step_t *st = &c->steps[s];
        uint8_t want[64];
        int n = dmr_build1(want, sizeof want, st->ptype, false, st->id, st->data, st->n);
        if (n > 0 && f->wn[f->nw - 1] == (size_t)n && memcmp(f->w[f->nw - 1], want, (size_t)n) == 0)
        {
            ok++;
        }
        if (st->id >= DMR_F_Q_PRODUCT && st->id <= DMR_F_Q_CUSTOMER)
        {
            uint8_t b[9] = { st->id, 'V', (uint8_t)('0' + st->id - DMR_F_Q_PRODUCT), 1, 2, 3, 4, 5, 6 };
            chip(f, 0x20, b, st->id == DMR_F_Q_CUSTOMER ? 9u : 3u);
        }
        else
        {
            reply(f, st->id, 0);
        }
        f->now += 3;
        dmr_call_poll(c);
    }
    return ok;
}

static void to_idle(dmr_call_t *c, fake_t *f)
{
    dmr_chan_t ch = chan();
    memset(f, 0, sizeof *f);
    f->now = 1000;
    dmr_io_t io = io_for(f);
    dmr_call_init(c, &io, &T, &ch);
    to_config(c, f);
    answer_config(c, f);
}

/* ---- packet layer ---- */
static void test_build(void)
{
    uint8_t b[64];
    static const uint8_t opt[5] = { 0x11, 0x22, 0x33, 0x44, 0x55 };
    int n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, DMR_F_CALL_OPTION, opt, 5);
    static const uint8_t w1[] = { 0x84, 0xA9, 0x61, 0x00, 0x06, 0x05, 0x79, 0x11, 0x22, 0x33, 0x44, 0x55 };
    CHECK(n == 12 && memcmp(b, w1, 12) == 0, "call option packet, n %d", n);

    uint8_t z = 0;
    n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, DMR_F_CARRIER_READY, &z, 1);
    static const uint8_t w2[] = { 0x84, 0xA9, 0x61, 0x00, 0x02, 0x05, 0x19, 0x00 };
    CHECK(n == 8 && memcmp(b, w2, 8) == 0, "stock carrier ready vector");

    n = dmr_build1(b, sizeof b, DMR_PT_CONTROL, false, DMR_F_CALL_STOP, NULL, 0);
    static const uint8_t w3[] = { 0x84, 0xA9, 0x61, 0x00, 0x01, 0x00, 0x21, 0x00 };
    CHECK(n == 8 && memcmp(b, w3, 8) == 0, "odd length padded, pad not counted: n %d len %u", n, b[4]);

    uint8_t cc = 5;
    n = dmr_build1(b, sizeof b, DMR_PT_DMR, true, DMR_F_CC, &cc, 1);
    static const uint8_t w4[] = { 0x84, 0xA9, 0x61, 0x00, 0x04, 0x05, 0x77, 0x05, 0x2F, 0x5C };
    CHECK(n == 10 && memcmp(b, w4, 10) == 0, "parity field: n %d, byte %02X", n, b[9]);

    n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, DMR_F_CC, (const uint8_t[]){ 1, 2 }, 2);
    CHECK(n == DMR_E_FIELD, "wrong length refused: %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, 0x99, NULL, 0);
    CHECK(n == DMR_E_FIELD, "unknown id refused: %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_CONTROL, false, DMR_F_CC, &cc, 1);
    CHECK(n == DMR_E_FIELD, "DMR field in a control packet refused: %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_CONTROL, false, DMR_F_NEW_EVENT, &cc, 1);
    CHECK(n == DMR_E_FIELD, "chip-only field refused: %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_DMR | DMR_T_READ, false, DMR_F_CC, &cc, 1);
    CHECK(n == DMR_E_ARG, "read refused: %d", n);
    n = dmr_build1(b, 9, DMR_PT_DMR, false, DMR_F_CALL_OPTION, opt, 5);
    CHECK(n == DMR_E_ROOM, "no room refused: %d", n);
    n = dmr_build1(b, 8, DMR_PT_CONTROL, false, DMR_F_CALL_STOP, NULL, 0);
    CHECK(n == 8, "room for the pad exactly: %d", n);
    n = dmr_build1(b, 7, DMR_PT_CONTROL, false, DMR_F_CALL_STOP, NULL, 0);
    CHECK(n == DMR_E_ROOM, "no room for the pad: %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, DMR_F_CALL_START, NULL, 0);
    CHECK(n == 8 && b[4] == 1, "call start, id alone (its section): %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, DMR_F_CALL_START, opt, 3);
    CHECK(n == 10 && b[4] == 4, "call start, 4 bytes (the table): %d", n);
    n = dmr_build1(b, sizeof b, DMR_PT_DMR, false, DMR_F_CALL_START, opt, 2);
    CHECK(n == DMR_E_FIELD, "call start, 3 bytes refused: %d", n);

    dmr_builder_t bl;
    uint8_t one = 1;
    dmr_build_begin(&bl, b, sizeof b, DMR_PT_CONTROL, false);
    dmr_build_field(&bl, DMR_F_PARITY_ENABLE, &one, 1);
    dmr_build_field(&bl, DMR_F_CALL_STOP, NULL, 0);
    CHECK(dmr_build_end(&bl) == DMR_E_FIELD, "parity enable must be alone (after)");
    dmr_build_begin(&bl, b, sizeof b, DMR_PT_CONTROL, false);
    dmr_build_field(&bl, DMR_F_CALL_STOP, NULL, 0);
    dmr_build_field(&bl, DMR_F_PARITY_ENABLE, &one, 1);
    CHECK(dmr_build_end(&bl) == DMR_E_FIELD, "parity enable must be alone (before)");
    dmr_build_begin(&bl, b, sizeof b, DMR_PT_CONTROL, false);
    CHECK(dmr_build_end(&bl) == DMR_E_FIELD, "a packet with no field refused");
    dmr_build_begin(&bl, b, sizeof b, DMR_PT_DMR, false);
    dmr_build_field(&bl, DMR_F_CC, &cc, 1);
    dmr_build_field(&bl, DMR_F_CALL_SLOT, &one, 1);
    n = dmr_build_end(&bl);
    CHECK(n == 10 && b[4] == 4 && b[6] == 0x77 && b[8] == 0x6F, "two fields: %d", n);
}

static void test_parse(void)
{
    dmr_pkt_t p;
    size_t used;
    static const uint8_t boot[] = { 0x84, 0xA9, 0x61, 0x00, 0x02, 0x20, 0x17, 0x01 };
    int r = dmr_parse(boot, sizeof boot, false, 400, &p, &used);
    CHECK(r == DMR_OK && used == 8 && p.type == 0x20 && p.body_len == 2 && p.body[0] == 0x17 && p.body[1] == 1,
          "datasheet boot reply: r %d", r);
    r = dmr_parse(boot, 5, false, 400, &p, &used);
    CHECK(r == DMR_E_SHORT && used == 0, "short header: r %d", r);
    r = dmr_parse(boot, 7, false, 400, &p, &used);
    CHECK(r == DMR_E_SHORT && used == 0, "short body: r %d", r);
    static const uint8_t odd[] = { 0x84, 0xA9, 0x61, 0x00, 0x01, 0x00, 0x21, 0x00 };
    r = dmr_parse(odd, 7, false, 400, &p, &used);
    CHECK(r == DMR_E_SHORT, "pad missing: r %d", r);
    r = dmr_parse(odd, 8, false, 400, &p, &used);
    CHECK(r == DMR_OK && used == 8 && p.body_len == 1, "pad taken: r %d used %zu", r, used);
    static const uint8_t bad[] = { 0x84, 0xA9, 0x60, 0x00, 0x02, 0x20, 0x17, 0x01 };
    r = dmr_parse(bad, sizeof bad, false, 400, &p, &used);
    CHECK(r == DMR_E_START && used == 1, "bad start: r %d", r);
    r = dmr_parse(&bad[1], 1, false, 400, &p, &used);
    CHECK(r == DMR_E_START && used == 1, "bad first byte: r %d", r);
    static const uint8_t zero[] = { 0x84, 0xA9, 0x61, 0x00, 0x00, 0x20 };
    r = dmr_parse(zero, sizeof zero, false, 400, &p, &used);
    CHECK(r == DMR_E_LEN && used == 1, "length 0: r %d", r);
    static const uint8_t big[] = { 0x84, 0xA9, 0x61, 0x01, 0x91, 0x20 };
    r = dmr_parse(big, sizeof big, false, 400, &p, &used);
    CHECK(r == DMR_E_LEN && used == 1, "length 401 over 400: r %d", r);

    static const uint8_t par[] = { 0x84, 0xA9, 0x61, 0x00, 0x04, 0x05, 0x77, 0x05, 0x2F, 0x5C };
    r = dmr_parse(par, sizeof par, true, 400, &p, &used);
    CHECK(r == DMR_OK && p.body_len == 2 && used == 10, "parity good: r %d", r);
    uint8_t pb[10];
    memcpy(pb, par, 10);
    pb[9] ^= 0x01;
    r = dmr_parse(pb, sizeof pb, true, 400, &p, &used);
    CHECK(r == DMR_E_PARITY && used == 10, "parity byte wrong: r %d", r);
    memcpy(pb, par, 10);
    pb[7] = 0x06;
    r = dmr_parse(pb, sizeof pb, true, 400, &p, &used);
    CHECK(r == DMR_E_PARITY, "a data byte changed: r %d", r);
    memcpy(pb, par, 10);
    pb[8] = 0x2E;
    r = dmr_parse(pb, sizeof pb, true, 400, &p, &used);
    CHECK(r == DMR_E_PARITY_ID, "no parity id: r %d", r);
    r = dmr_parse(par, sizeof par, false, 400, &p, &used);
    CHECK(r == DMR_OK && p.body_len == 4, "parity off: the parity field stays in the body");
    r = dmr_parse(boot, sizeof boot, true, 400, &p, &used);
    CHECK(r == DMR_E_LEN, "parity on, too short for a parity field: r %d", r);

    /* a report: new event 5, call match, own id; then a bad id; then a cut field */
    uint8_t rep[] = { 0x84, 0xA9, 0x61, 0x00, 0x08, 0x20, 0x1B, 0x05, 0x27, 0x52, 0x51, 0x01, 0x02, 0x03 };
    r = dmr_parse(rep, sizeof rep, false, 400, &p, &used);
    size_t off = 0;
    dmr_field_t f;
    int a = dmr_field_next(&p, &off, &f);
    CHECK(r == DMR_OK && a == 1 && f.id == 0x1B && f.n == 1 && f.data[0] == 5, "field 1");
    a = dmr_field_next(&p, &off, &f);
    CHECK(a == 1 && f.id == 0x27 && f.data[0] == 0x52, "field 2");
    a = dmr_field_next(&p, &off, &f);
    CHECK(a == 1 && f.id == 0x51 && f.n == 3 && dmr_get_id24(f.data) == 0x010203, "field 3");
    CHECK(dmr_field_next(&p, &off, &f) == 0, "end of fields");
    rep[8] = 0x99;
    r = dmr_parse(rep, sizeof rep, false, 400, &p, &used);
    off = 2;
    CHECK(dmr_field_next(&p, &off, &f) == DMR_E_FIELD, "unknown id in a report");
    rep[8] = 0x27;
    rep[4] = 0x07;
    r = dmr_parse(rep, sizeof rep, false, 400, &p, &used);
    off = 4;
    CHECK(dmr_field_next(&p, &off, &f) == DMR_E_FIELD, "field cut by the length");
}

static void test_reply(void)
{
    dmr_pkt_t p;
    uint8_t code;
    const uint8_t *d;
    uint16_t n;
    uint8_t b[12];
    p.type = 0x20;
    p.body = b;
    b[0] = 0x77;
    b[1] = 0;
    p.body_len = 2;
    CHECK(dmr_reply_check(&p, 0x77, &code, &d, &n) == DMR_R_OK, "echo 00");
    b[1] = 3;
    CHECK(dmr_reply_check(&p, 0x77, &code, &d, &n) == DMR_R_REFUSED && code == 3, "echo with a code");
    CHECK(dmr_reply_check(&p, 0x6F, &code, &d, &n) == DMR_R_OTHER, "another field's echo");
    b[0] = 0x17;
    b[1] = DMR_ACK_PARITY;
    CHECK(dmr_reply_check(&p, 0x77, &code, &d, &n) == DMR_R_ERROR && code == 3, "ACK parity error");
    b[1] = DMR_ACK_FIELD_ERR;
    CHECK(dmr_reply_check(&p, 0x77, &code, &d, &n) == DMR_R_ERROR && code == 6, "ACK field error");
    b[1] = DMR_ACK_SENT;
    CHECK(dmr_reply_check(&p, 0x77, &code, &d, &n) == DMR_R_OTHER, "17 0A is not a reply");
    b[1] = DMR_ACK_READY;
    CHECK(dmr_reply_check(&p, 0x77, &code, &d, &n) == DMR_R_OTHER, "17 01 is not a reply");
    b[0] = 0x32;
    b[1] = 'X';
    b[2] = 'Y';
    p.body_len = 3;
    CHECK(dmr_reply_check(&p, 0x32, &code, &d, &n) == DMR_R_OK && n == 2 && d[0] == 'X', "query answer");
    b[0] = 0x33;
    CHECK(dmr_reply_check(&p, 0x33, &code, &d, &n) == DMR_R_OTHER, "customer id answer must be 9 bytes");
    p.body_len = 9;
    CHECK(dmr_reply_check(&p, 0x33, &code, &d, &n) == DMR_R_OK && n == 8, "customer id answer");

    CHECK(dmr_reply_ms(DMR_F_VOCODER_SEL) == 3000, "vocoder select 3 s");
    CHECK(dmr_reply_ms(DMR_F_CODEC_SELECT) == 1000, "codec select 1 s");
    CHECK(dmr_reply_ms(DMR_F_CHAN_D) == 80, "voice 80 ms");
    CHECK(dmr_reply_ms(DMR_F_CC) == 40, "colour code 40 ms");
    CHECK(dmr_reply_ms(0x99) == 40, "unknown 40 ms");

    uint8_t bcd[4];
    CHECK(dmr_put_bcd8(bcd, 12345678) && bcd[0] == 0x12 && bcd[1] == 0x34 && bcd[2] == 0x56 && bcd[3] == 0x78, "bcd");
    CHECK(dmr_put_bcd8(bcd, 91) && bcd[0] == 0 && bcd[2] == 0 && bcd[3] == 0x91, "bcd short");
    CHECK(!dmr_put_bcd8(bcd, 100000000u), "bcd 9 digits refused");
}

static void test_steps(void)
{
    dmr_chan_t ch = chan();
    ch.set_gains = true;
    ch.mic_gain[0] = 9;
    ch.spk_gain[1] = 8;
    ch.private_call = true;
    dmr_step_t s[32];
    unsigned n = dmr_call_steps(&ch, s, 32);
    static const uint8_t ids[] = { 0x30, 0x31, 0x32, 0x33, 0x79, 0x77, 0x6F, 0x51, 0x50, 0x76, 0x36, 0x36, 0x68, 0x69, 0x19 };
    int same = n == sizeof ids;
    for (unsigned i = 0; same && i < n; i++)
    {
        same = s[i].id == ids[i];
    }
    CHECK(same, "configure order, %u steps", n);
    CHECK(n > 14 && s[5].data[0] == 7 && s[6].data[0] == 2 && s[7].data[0] == 0x0A && s[7].data[2] == 0xDE &&
              s[8].data[2] == 91 && s[9].data[0] == DMR_FLCO_PRIVATE,
          "cc, slot, ids, call type");
    CHECK(n > 14 && s[11].data[0] == 0x12 && s[11].data[3] == 0x78 && s[11].data[4] == 2 && s[10].data[4] == 1,
          "groups in BCD with their numbers");
    CHECK(dmr_call_steps(&ch, s, 14) == 0, "no room");
    dmr_chan_t b = ch;
    b.cc = 16;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "cc 16");
    b = ch;
    b.slot = 3;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "slot 3");
    b.slot = 0;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "slot 0");
    b = ch;
    b.own_id = 0x1000000;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "own id over 24 bits");
    b = ch;
    b.dest_id = 0x1000000;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "called id over 24 bits");
    b = ch;
    b.rx_groups = 16;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "16 groups");
    b = ch;
    b.rx_group[1] = 123456789;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "group of 9 digits");
    b = ch;
    b.call_start_n = 2;
    CHECK(dmr_call_steps(&b, s, 32) == 0, "call start data of 2");
    b = ch;
    b.set_gains = false;
    b.private_call = false;
    n = dmr_call_steps(&b, s, 32);
    CHECK(n == 13 && s[9].data[0] == DMR_FLCO_GROUP, "group call, no gains: %u", n);
}

/* ---- state machine ---- */
static void test_boot(void)
{
    fake_t f;
    dmr_call_t c;
    memset(&f, 0, sizeof f);
    dmr_io_t io = io_for(&f);
    dmr_chan_t ch = chan();
    dmr_times_t t0 = T;
    t0.boot_ms = 0;
    CHECK(!dmr_call_init(&c, &io, &t0, &ch), "a time of 0 refused");
    dmr_io_t io0 = io;
    io0.read = NULL;
    CHECK(!dmr_call_init(&c, &io0, &T, &ch), "a missing hook refused");
    ch.cc = 20;
    CHECK(!dmr_call_init(&c, &io, &T, &ch), "a bad channel refused");
    ch = chan();
    f.now = 0xFFFFFFF0u; /* the clock wraps during the reset */
    CHECK(dmr_call_init(&c, &io, &T, &ch) && c.st == DMR_S_OFF, "init");
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_OFF && f.resets == 0, "off does nothing");
    static uint8_t block[DMR_BOOT_LEN + 1];
    CHECK(!dmr_call_boot(&c, block, DMR_BOOT_LEN), "boot refused before start");
    dmr_call_start(&c);
    CHECK(c.st == DMR_S_RESET && f.reset_level == 1, "start: reset held");
    f.now += T.reset_hold_ms - 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_RESET && f.reset_level == 1, "reset held for its time");
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_WAIT && f.reset_level == 0, "reset released across the wrap");
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_WAIT, "the wait starts across the wrap");
    reply(&f, DMR_F_ACK, DMR_ACK_READY); /* noise before the block: dropped */
    f.now += T.reset_wait_ms - 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_WAIT && f.qn == 8, "waiting, nothing read before the boot block");
    f.qn = 0;
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_NEED_BOOT, "asks for the boot block");
    CHECK(!dmr_call_boot(&c, block, DMR_BOOT_LEN - 1) && !dmr_call_boot(&c, block, DMR_BOOT_LEN + 1) &&
              !dmr_call_boot(&c, NULL, DMR_BOOT_LEN),
          "boot block not 2048 bytes refused");
    CHECK(dmr_call_boot(&c, block, DMR_BOOT_LEN) && c.st == DMR_S_BOOT && f.boot_n == DMR_BOOT_LEN, "boot block written");
    f.now += T.boot_ms - 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_BOOT, "waiting for 17 01");
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_BOOT_TIMEOUT && f.reset_level == 1, "boot time-out: reset held");

    dmr_call_start(&c);
    f.now += T.reset_hold_ms;
    dmr_call_poll(&c);
    f.now += T.reset_wait_ms;
    dmr_call_poll(&c);
    dmr_call_boot(&c, block, DMR_BOOT_LEN);
    reply(&f, DMR_F_ACK, DMR_ACK_OK);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_NO_FIRMWARE, "17 00: no firmware");

    f.write_fail = 1;
    dmr_call_start(&c);
    f.now += T.reset_hold_ms;
    dmr_call_poll(&c);
    f.now += T.reset_wait_ms;
    dmr_call_poll(&c);
    CHECK(!dmr_call_boot(&c, block, DMR_BOOT_LEN) && c.fault == DMR_X_WRITE, "write failure");
    f.write_fail = 0;

    dmr_call_start(&c);
    f.now += T.reset_hold_ms;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_WAIT && f.reset_level == 0, "reset released again");
    dmr_call_off(&c);
    CHECK(c.st == DMR_S_OFF && f.reset_level == 1, "off holds reset");
}

static void test_config(void)
{
    fake_t f;
    dmr_call_t c;
    memset(&f, 0, sizeof f);
    dmr_io_t io = io_for(&f);
    dmr_chan_t ch = chan();
    ch.set_vocoder = true;
    ch.vocoder = 1;
    dmr_call_init(&c, &io, &T, &ch);
    f.chunk = 3; /* replies arrive a few bytes at a time */
    to_config(&c, &f);
    for (int i = 0; i < 4 && c.st == DMR_S_BOOT; i++)
    {
        dmr_call_poll(&c);
    }
    CHECK(c.st == DMR_S_CONFIG && last_is(&f, DMR_F_Q_PRODUCT), "17 01: configure, product query first");
    f.chunk = 0;
    /* a report while a request is out is not its reply */
    uint8_t ev[2] = { DMR_F_NEW_EVENT, DMR_EV_CARRIER };
    chip(&f, 0x20, ev, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_CONFIG && c.step == 0 && c.pend, "a report is not the reply");
    int ok = answer_config(&c, &f);
    CHECK(c.st == DMR_S_IDLE && ok == c.nsteps, "configured: %d of %u steps as expected", ok, c.nsteps);
    CHECK(c.ver_n[2] == 2 && c.ver[2][0] == 'V' && c.ver[2][1] == '2' && c.ver_n[3] == 8, "versions kept");

    /* refused, ACK error, time-out, the vocoder's long time-out */
    dmr_call_init(&c, &io, &T, &ch);
    to_config(&c, &f);
    reply(&f, DMR_F_Q_PRODUCT, 1); /* made up: a query answered with a code can't be told from data */
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_CONFIG && c.step == 1, "a query's answer is data");
    reply(&f, DMR_F_Q_HW_VER, 0);
    dmr_call_poll(&c);
    reply(&f, DMR_F_Q_SW_VER, 0);
    dmr_call_poll(&c);
    reply(&f, DMR_F_Q_CUSTOMER, 0); /* 2 bytes, not 9: not its answer */
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_CONFIG && c.step == 3, "a short customer id is not the answer");
    f.now += 40;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_CFG_TIMEOUT && f.reset_level == 1, "configure time-out");

    dmr_call_init(&c, &io, &T, &ch);
    to_config(&c, &f);
    c.step = 5;
    c.pend_id = DMR_F_CC;
    reply(&f, DMR_F_CC, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_CFG_REFUSED, "configure refused");

    dmr_call_init(&c, &io, &T, &ch);
    to_config(&c, &f);
    reply(&f, DMR_F_ACK, DMR_ACK_UNKNOWN);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_CFG_REFUSED, "configure ACK error");

    dmr_call_init(&c, &io, &T, &ch);
    to_config(&c, &f);
    while (c.st == DMR_S_CONFIG && c.steps[c.step].id != DMR_F_VOCODER_SEL)
    {
        reply(&f, c.steps[c.step].id, 0);
        if (c.steps[c.step].id == DMR_F_Q_CUSTOMER)
        {
            f.qn = 0;
            uint8_t b[9] = { DMR_F_Q_CUSTOMER };
            chip(&f, 0x20, b, 9);
        }
        dmr_call_poll(&c);
    }
    CHECK(c.st == DMR_S_CONFIG && last_is(&f, DMR_F_VOCODER_SEL), "at vocoder select");
    f.now += 2999;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_CONFIG, "vocoder select waits 3 s");
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_CFG_TIMEOUT, "vocoder select time-out");
}

static void test_rx(void)
{
    fake_t f;
    dmr_call_t c;
    to_idle(&c, &f);
    CHECK(c.st == DMR_S_IDLE, "idle");
    /* garbage, then a call match split over two reads */
    f.q[f.qn++] = 0x55;
    uint8_t m[] = { DMR_F_CALL_MATCH, 0x02, DMR_F_OWN_ID, 0x00, 0x30, 0x39, DMR_F_CALLED_ID, 0, 0, 91 };
    chip(&f, 0x20, m, sizeof m);
    f.chunk = 7;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_IDLE && c.bad_pkts == 1, "a bad byte counted, the call not yet whole");
    f.chunk = 0;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_RX && c.rx.group && c.rx.src_id == 12345 && c.rx.dst_id == 91, "call match: receiving");
    f.now += T.rx_idle_ms - 1;
    uint8_t sq[13] = { DMR_F_SQ_LEVEL, 0x40 };
    chip(&f, 0x20, sq, 13);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_RX && c.rx.sq[0] == 0x40, "a report keeps the call");
    f.now += T.rx_idle_ms - 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_RX, "still receiving");
    uint8_t lost[2] = { DMR_F_NEW_EVENT, DMR_EV_CARRIER_LOST };
    chip(&f, 0x20, lost, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_HANG && c.rx.last_event == DMR_EV_CARRIER_LOST, "carrier lost: hang");
    uint8_t vs[2] = { DMR_F_NEW_EVENT, DMR_EV_VOICE_SYNC };
    chip(&f, 0x20, vs, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_RX && c.rx.src_id == 0, "voice sync in hang: a new call");
    f.now += T.rx_idle_ms;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_HANG, "no report: receive time-out to hang");
    f.now += T.hang_ms - 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_HANG, "hanging");
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_IDLE, "hang over: idle");
    uint8_t sl[2] = { DMR_F_NEW_EVENT, DMR_EV_SYNC_LOST };
    chip(&f, 0x20, sl, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_IDLE, "sync lost when idle: stays idle");
    uint8_t bad[2] = { 0x99, 0 };
    chip(&f, 0x20, bad, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_IDLE && c.bad_pkts == 2, "unknown field counted");
    /* a new channel from idle: configure again, no version queries */
    dmr_chan_t ch = chan();
    ch.cc = 3;
    int w = f.nw;
    CHECK(dmr_call_set_chan(&c, &ch) && c.st == DMR_S_CONFIG && f.nw == w + 1 && last_is(&f, DMR_F_CALL_OPTION),
          "set channel: configure from call option");
    CHECK(!dmr_call_set_chan(&c, &ch), "set channel refused while configuring");
    answer_config(&c, &f);
    CHECK(c.st == DMR_S_IDLE && c.steps[5].data[0] == 3, "reconfigured");
    ch.slot = 9;
    CHECK(!dmr_call_set_chan(&c, &ch) && c.st == DMR_S_IDLE, "bad channel refused");
}

static void test_tx(void)
{
    fake_t f;
    dmr_call_t c;
    to_idle(&c, &f);
    int w = f.nw;
    CHECK(dmr_call_ptt(&c, true) && c.st == DMR_S_TX_REQ && f.nw == w + 1, "ptt: call start out");
    static const uint8_t cs[] = { 0x84, 0xA9, 0x61, 0x00, 0x01, 0x05, 0x78, 0x00 };
    CHECK(f.wn[f.nw - 1] == 8 && memcmp(f.w[f.nw - 1], cs, 8) == 0, "call start packet");
    CHECK(!dmr_call_ptt(&c, true) && c.txerr == DMR_TXE_BUSY, "second ptt refused");
    reply(&f, DMR_F_CALL_START, 0);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX, "transmitting");
    uint8_t vs[4] = { DMR_F_NEW_EVENT, DMR_EV_VOICE_SYNC, DMR_F_CALL_MATCH, 0x02 };
    chip(&f, 0x20, vs, 4);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX, "a call heard while sending doesn't take the state");
    CHECK(dmr_call_ptt(&c, false) && c.st == DMR_S_TX_STOP && last_is(&f, DMR_F_CALL_STOP), "unkey: call stop out");
    reply(&f, DMR_F_CALL_STOP, 0);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_HANG, "stopped: hang");

    /* ptt from hang; call start time-out */
    CHECK(dmr_call_ptt(&c, true) && c.st == DMR_S_TX_REQ, "ptt from hang");
    f.now += 39;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX_REQ, "waiting for call start's reply");
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX_STOP && c.txerr == DMR_TXE_TIMEOUT && last_is(&f, DMR_F_CALL_STOP), "call start time-out: stop");
    f.now += 40;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_STOP_TIMEOUT && f.reset_level == 1, "call stop time-out: reset held");

    /* refused call start */
    to_idle(&c, &f);
    dmr_call_ptt(&c, true);
    reply(&f, DMR_F_CALL_START, 4);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX_STOP && c.txerr == DMR_TXE_REFUSED, "call start refused: stop");
    reply(&f, DMR_F_ACK, DMR_ACK_FIELD_ERR);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_FAULT && c.fault == DMR_X_STOP_REFUSED, "call stop refused: fault");

    /* unkeyed while call start was out */
    to_idle(&c, &f);
    dmr_call_ptt(&c, true);
    dmr_call_ptt(&c, false);
    CHECK(c.st == DMR_S_TX_REQ, "unkey waits for call start's reply");
    reply(&f, DMR_F_CALL_START, 0);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX_STOP && last_is(&f, DMR_F_CALL_STOP), "then stops");

    /* time-out timer */
    to_idle(&c, &f);
    dmr_call_ptt(&c, true);
    reply(&f, DMR_F_CALL_START, 0);
    dmr_call_poll(&c);
    f.now += T.tx_max_ms - 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX, "inside the time-out timer");
    f.now += 1;
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX_STOP && c.txerr == DMR_TXE_TOT && last_is(&f, DMR_F_CALL_STOP), "time-out timer: stop");

    /* abort: call stop in the same call, in TX and in TX_REQ */
    to_idle(&c, &f);
    dmr_call_ptt(&c, true);
    reply(&f, DMR_F_CALL_START, 0);
    dmr_call_poll(&c);
    w = f.nw;
    dmr_call_abort(&c);
    CHECK(c.st == DMR_S_TX_STOP && f.nw == w + 1 && last_is(&f, DMR_F_CALL_STOP), "abort in TX: stop at once");
    to_idle(&c, &f);
    dmr_call_ptt(&c, true);
    w = f.nw;
    dmr_call_abort(&c);
    CHECK(c.st == DMR_S_TX_STOP && f.nw == w + 1 && c.pend_id == DMR_F_CALL_STOP, "abort in TX_REQ: stop at once");
    reply(&f, DMR_F_CALL_START, 0); /* call start's late reply is not call stop's */
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_TX_STOP, "late call start reply ignored");
    to_idle(&c, &f);
    w = f.nw;
    dmr_call_abort(&c);
    CHECK(c.st == DMR_S_IDLE && f.nw == w, "abort when idle: nothing sent");

    /* no ptt while receiving or configuring */
    uint8_t m[2] = { DMR_F_CALL_MATCH, 0 };
    chip(&f, 0x20, m, 2);
    dmr_call_poll(&c);
    CHECK(c.st == DMR_S_RX && !c.rx.group, "private call coming in");
    CHECK(!dmr_call_ptt(&c, true) && c.txerr == DMR_TXE_BUSY && c.st == DMR_S_RX, "no ptt while receiving");
    dmr_call_t c2;
    fake_t f2;
    memset(&f2, 0, sizeof f2);
    dmr_io_t io = io_for(&f2);
    dmr_chan_t ch = chan();
    dmr_call_init(&c2, &io, &T, &ch);
    to_config(&c2, &f2);
    CHECK(!dmr_call_ptt(&c2, true) && c2.st == DMR_S_CONFIG, "no ptt while configuring");
}

int main(void)
{
    test_build();
    test_parse();
    test_reply();
    test_steps();
    test_boot();
    test_config();
    test_rx();
    test_tx();
    printf("dmr: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
