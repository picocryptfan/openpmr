/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/fmchip against a fake RDA5807-class chip, the FM hold in
 * firmware/expander, and the stock import table (ids 32 and 33 are not ours to take).
 */
#include <stdio.h>
#include <string.h>
#include "fmchip.h"
#include "expander.h"
#include "eepromcal.h"
#include "btmod.h"
#include "simbus.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* ---- the fake chip ---- */
static uint16_t r[16], chip_id;
static int bad_addr, bad_len, nack, op, polls, stc_after, seek_fail, nreads, nwrites;
static uint16_t seek_chan, fwlog[256][2];
static int nw;

static void fake_reset(void)
{
    memset(r, 0, sizeof r);
    chip_id = 0x5804; bad_addr = bad_len = nack = op = polls = seek_fail = nreads = nwrites = nw = 0;
    stc_after = 3; seek_chan = 0;
}
static int f_write(void *c, uint8_t a, const uint8_t *d, size_t n)
{
    (void)c;
    nwrites++;
    if (a != FMCHIP_ADDR7) bad_addr++;
    if (n != 3) { bad_len++; return -1; }
    if (nack) return -1;
    const uint16_t v = (uint16_t)(d[1] << 8 | d[2]);
    if (nw < 256) { fwlog[nw][0] = d[0]; fwlog[nw][1] = v; nw++; }
    r[d[0] & 15] = v;
    if (d[0] == FMCHIP_R_CHAN && (v & FMCHIP_TUNE)) { op = 1; polls = 0; r[10] &= (uint16_t)~(FMCHIP_STC | FMCHIP_SF); }
    if (d[0] == FMCHIP_R_CTRL && (v & FMCHIP_SEEK)) { op = 2; polls = 0; r[10] &= (uint16_t)~(FMCHIP_STC | FMCHIP_SF); }
    return 0;
}
static int f_read(void *c, uint8_t a, const uint8_t *w, size_t wl, uint8_t *d, size_t n)
{
    (void)c;
    nreads++;
    if (a != FMCHIP_ADDR7) bad_addr++;
    if (wl != 1 || n != 2) { bad_len++; return -1; }
    if (nack) return -1;
    uint16_t v = r[w[0] & 15];
    if (w[0] == FMCHIP_R_ID) v = chip_id;
    if (w[0] == FMCHIP_R_STATUS && op && ++polls >= stc_after) {
        uint16_t ch = op == 1 ? (uint16_t)(r[3] >> 6) : seek_chan;
        r[10] = (uint16_t)((r[10] & FMCHIP_ST) | FMCHIP_STC | (op == 2 && seek_fail ? FMCHIP_SF : 0) | ch);
        op = 0;
        v = r[10];
    }
    d[0] = (uint8_t)(v >> 8); d[1] = (uint8_t)v;
    return 0;
}
static const fmchip_bus_t fbus = { f_write, f_read, NULL };

static void run(fmchip_t *fm, uint32_t *t, uint32_t ms)
{
    for (uint32_t i = 0; i < ms; i++) fmchip_tick(fm, ++*t);
}
static int writes_are(int from, const uint16_t (*w)[2], int n)
{
    if (nw - from != n) { printf("  %d writes, expected %d\n", nw - from, n); return 0; }
    for (int i = 0; i < n; i++)
        if (fwlog[from + i][0] != w[i][0] || fwlog[from + i][1] != w[i][1]) {
            printf("  write %d: %02X=%04X, expected %02X=%04X\n", i, fwlog[from + i][0], fwlog[from + i][1], w[i][0], w[i][1]);
            return 0;
        }
    return 1;
}
static void up(fmchip_t *fm, uint32_t *t, uint16_t f, uint8_t vol)
{
    fmchip_init(fm, &fbus);
    CHECK(fmchip_start(fm, *t, f, vol) == FMCHIP_OK);
    run(fm, t, 400);
    CHECK(fm->state == FMCHIP_READY);
    fmchip_take_event(fm);
}

static void test_power_up(void)
{
    fmchip_t fm; uint32_t t = 1000;
    fake_reset();
    fmchip_init(&fm, &fbus);
    CHECK(fmchip_start(&fm, t, 9380, 6) == FMCHIP_OK);
    static const uint16_t w0[][2] = { { 0x02, 0x0002 } };
    CHECK(writes_are(0, w0, 1));
    run(&fm, &t, FMCHIP_RESET_MS - 1);
    CHECK(nw == 1); /* nothing before the reset time */
    run(&fm, &t, 1);
    static const uint16_t w1[][2] = { { 0x02, 0xC001 }, { 0x04, 0x0200 }, { 0x05, 0x8886 } };
    CHECK(writes_are(1, w1, 3));
    run(&fm, &t, FMCHIP_WARMUP_MS);
    static const uint16_t w2[][2] = { { 0x03, 68 << 6 | 0x10 } }; /* 93.8 MHz: channel 68 */
    CHECK(writes_are(4, w2, 1));
    CHECK(fm.state == FMCHIP_TUNING);
    run(&fm, &t, 100);
    CHECK(fm.state == FMCHIP_READY && fmchip_take_event(&fm) == FMCHIP_EV_TUNED && fm.freq == 9380);
    CHECK(nw == 5 && bad_addr == 0 && bad_len == 0);
}

static void test_tune_volume_down(void)
{
    fmchip_t fm; uint32_t t = 0;
    fake_reset();
    up(&fm, &t, 9380, 6);
    int m = nw;
    CHECK(fmchip_tune(&fm, t, 10150) == FMCHIP_OK);
    static const uint16_t w0[][2] = { { 0x03, 145 << 6 | 0x10 } };
    CHECK(writes_are(m, w0, 1));
    const int r0 = nreads;
    run(&fm, &t, 1); CHECK(nreads == r0); /* polled every FMCHIP_POLL_MS, not every tick */
    run(&fm, &t, 100);
    CHECK(fmchip_take_event(&fm) == FMCHIP_EV_TUNED && fm.freq == 10150);
    m = nw;
    CHECK(fmchip_volume(&fm, 15) == FMCHIP_OK && fmchip_volume(&fm, 40) == FMCHIP_OK && fm.volume == 15);
    static const uint16_t w1[][2] = { { 0x05, 0x888F }, { 0x05, 0x888F } };
    CHECK(writes_are(m, w1, 2));
    m = nw;
    CHECK(fmchip_stop(&fm) == FMCHIP_OK && fm.state == FMCHIP_OFF);
    static const uint16_t w2[][2] = { { 0x02, 0x0000 } };
    CHECK(writes_are(m, w2, 1));
    CHECK(fmchip_tune(&fm, t, 9000) == FMCHIP_NOT_READY && nw == m + 1);
}

static void test_seek(void)
{
    fmchip_t fm; uint32_t t = 0;
    fake_reset();
    up(&fm, &t, 9380, 6);
    int m = nw;
    seek_chan = 121; stc_after = 20;            /* found at 99.1 MHz */
    CHECK(fmchip_seek(&fm, t, 1) == FMCHIP_OK);
    run(&fm, &t, 400);
    static const uint16_t w0[][2] = { { 0x02, 0xC301 }, { 0x02, 0xC001 } };
    CHECK(writes_are(m, w0, 2));
    CHECK(fm.state == FMCHIP_READY && fmchip_take_event(&fm) == FMCHIP_EV_SEEK_FOUND && fm.freq == 9910);
    m = nw;
    seek_fail = 1; seek_chan = 210;             /* down, nothing found: back on 99.1 */
    CHECK(fmchip_seek(&fm, t, 0) == FMCHIP_OK);
    run(&fm, &t, 600);
    static const uint16_t w1[][2] = { { 0x02, 0xC101 }, { 0x02, 0xC001 }, { 0x03, 121 << 6 | 0x10 } };
    CHECK(writes_are(m, w1, 3));
    CHECK(fm.state == FMCHIP_READY && fmchip_take_event(&fm) == FMCHIP_EV_SEEK_FAILED && fm.freq == 9910);
    m = nw;
    seek_fail = 0; seek_chan = 2;               /* stopped at 87.2 MHz, outside our band: failed */
    CHECK(fmchip_seek(&fm, t, 0) == FMCHIP_OK);
    run(&fm, &t, 600);
    CHECK(fmchip_take_event(&fm) == FMCHIP_EV_SEEK_FAILED && fm.freq == 9910 && nw == m + 3);
    m = nw;
    stc_after = 100000;                         /* no STC at all: fails at the seek time */
    CHECK(fmchip_seek(&fm, t, 1) == FMCHIP_OK);
    run(&fm, &t, FMCHIP_SEEK_MS - 20);
    CHECK(fm.state == FMCHIP_SEEKING);
    stc_after = 3;
    run(&fm, &t, 200);
    CHECK(fmchip_take_event(&fm) == FMCHIP_EV_SEEK_FAILED && fm.freq == 9910 && fm.state == FMCHIP_READY);
    CHECK(fmchip_seek(&fm, t, 1) == FMCHIP_OK && fmchip_seek(&fm, t, 1) == FMCHIP_NOT_READY);
    m = nw;
    CHECK(fmchip_tune(&fm, t, 8800) == FMCHIP_OK);   /* a tune ends a seek */
    static const uint16_t w2[][2] = { { 0x02, 0xC001 }, { 0x03, 10 << 6 | 0x10 } };
    CHECK(writes_are(m, w2, 2));
    CHECK(bad_addr == 0 && bad_len == 0);
}

static void test_id_and_io(void)
{
    static const uint16_t bad[] = { 0x0000, 0xFFFF, 0x1234, 0x5900, 0x0058 };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        fmchip_t fm; uint32_t t = 0;
        fake_reset(); chip_id = bad[i];
        fmchip_init(&fm, &fbus);
        CHECK(fmchip_start(&fm, t, 9380, 6) == FMCHIP_UNKNOWN_ID);
        run(&fm, &t, 500);
        CHECK(nwrites == 0 && fm.state == FMCHIP_OFF && !fmchip_on(&fm));
    }
    fmchip_t fm; uint32_t t = 0;
    fake_reset(); nack = 1;
    fmchip_init(&fm, &fbus);
    CHECK(fmchip_start(&fm, t, 9380, 6) == FMCHIP_IO && nwrites == 0);
    fake_reset();
    fmchip_init(&fm, &fbus);
    CHECK(fmchip_start(&fm, t, 9380, 6) == FMCHIP_OK);
    nack = 1;                                    /* the chip stops answering: given up, then silent */
    run(&fm, &t, 5000);
    CHECK(fm.state == FMCHIP_FAULT);
    const int calls = nwrites + nreads;
    run(&fm, &t, 5000);
    CHECK(nwrites + nreads == calls && fmchip_stop(&fm) == FMCHIP_IO && nwrites + nreads == calls);
    CHECK(bad_addr == 0);
}

static void test_clamp_step_status(void)
{
    CHECK(fmchip_clamp(0) == 8750 && fmchip_clamp(8000) == 8750 && fmchip_clamp(12000) == 10800);
    CHECK(fmchip_clamp(9384) == 9380 && fmchip_clamp(9385) == 9390);
    CHECK(fmchip_step(10800, 1) == 8750 && fmchip_step(8750, 0) == 10800 && fmchip_step(9380, 1) == 9390);
    fmchip_t fm; uint32_t t = 0;
    fake_reset();
    up(&fm, &t, 50000, 99);
    CHECK(fm.freq == 10800 && fm.volume == 15 && r[3] >> 6 == 210);
    int m = nw;
    CHECK(fmchip_tune(&fm, t, 7000) == FMCHIP_OK && fwlog[m][1] == (5 << 6 | 0x10));
    run(&fm, &t, 100);
    r[10] |= FMCHIP_ST; r[11] = 42 << 9 | 0x0100;
    run(&fm, &t, FMCHIP_STATUS_MS + 1);
    CHECK(fm.stereo == 1 && fm.rssi == 42);
    CHECK(bad_addr == 0);
}

static void test_audio_table(void)
{
    const fmchip_audio_t *a = fmchip_audio_for(6, 1);
    CHECK(a && a->source.exp == 5 && a->source.bit == 13);
    CHECK(fmchip_audio_for(6, 2)->source.bit == 9 && fmchip_audio_for(6, 3)->source.bit == 9);
    CHECK(!fmchip_audio_for(6, 0) && !fmchip_audio_for(6, 4) && !fmchip_audio_for(0xFF, 1) && !fmchip_audio_for(5, 1));
    for (unsigned i = 0; i < FMCHIP_AUDIO_ROWS; i++) {
        const fmchip_audio_t *x = &fmchip_audio[i];
        CHECK(x->rx_audio.exp == 0 && x->rx_audio.bit == 14 && x->rx_audio.open_level == 0);
        CHECK(x->fm_audio.exp == 0 && x->fm_audio.bit == 10 && x->fm_audio.open_level == 1);
        CHECK(expander_fm_audio_bits[x->source.exp] & (1u << x->source.bit));
    }
}

/* The expander hold, on test_expander's simulated bus (its TX glitch count is not
 * used here: the hold moves a TX-side bit by design). */
static void test_expander_hold(void)
{
    const softi2c_bus_t ack = bus;
    expander_t ex;
    memset(&ex, 0, sizeof ex);
    sim_reset(1);
    CHECK(expander_start(&ex, &ack) == 0);
    CHECK(expander_set_bit(&ex, 5, 13, 1) == EXP_REFUSED_TX && expander_set_bit(&ex, 5, 9, 1) == EXP_REFUSED_TX);
    CHECK(expander_fm_audio(&ex, 1) == EXP_OK);
    CHECK(expander_set_bit(&ex, 5, 13, 1) == EXP_REFUSED_TX && ex.fm_refused == 1); /* the hold's owner only (N1) */
    CHECK(expander_fm_set(&ex, 5, 0x2000, 0x2000) == EXP_OK);
    CHECK(expander_fm_set(&ex, 5, 0x0200, 0x0200) == EXP_REFUSED_TX);  /* never both */
    CHECK(expander_set_bit(&ex, 5, 10, 0) == EXP_REFUSED_TX); /* the other TX-side bits stay locked */
    CHECK(expander_set_bit(&ex, 6, 12, 0) == EXP_REFUSED_TX);
    CHECK(expander_fm_audio(&ex, 0) == EXP_REFUSED_TX && ex.fm_audio == 1); /* not with bit 13 still set */
    CHECK(expander_set_bit(&ex, 5, 13, 0) == EXP_REFUSED_TX && ex.fm_refused == 2); /* another writer can't */
    CHECK(expander_fm_set(&ex, 5, 0x2000, 0) == EXP_OK && expander_fm_audio(&ex, 0) == EXP_OK);
    CHECK(expander_set_bit(&ex, 5, 13, 1) == EXP_REFUSED_TX && expander_output(&ex, 5) == expander_startup[5].output);
    CHECK(expander_fm_audio(&ex, 1) == EXP_OK && expander_start(&ex, &ack) == 0 && ex.fm_audio == 0);
}

/* The stock keeps FM frequency and volume in ids 32 and 33, which mean other things in
 * UHSDR: the import table must take neither, nor land on our FM ids 513-522. */
static void test_import_table(void)
{
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++) {
        const uint16_t s = eepromcal_table[i].stock_id, u = eepromcal_uhsdr_id(s);
        CHECK(s != 32 && s != 33 && u != 32 && u != 33);
        CHECK(u < 513 || u > 522);
    }
}

/* N2: a failed 02h = 0 is retried by the tick, off only once written; 20 failures give up. */
static void test_stop_retried(void)
{
    fmchip_t fm; uint32_t t = 1000;
    fake_reset();
    up(&fm, &t, 9380, 6);
    nack = 1;
    CHECK(fmchip_stop(&fm) == FMCHIP_IO && fm.state == FMCHIP_STOPPING && !fmchip_on(&fm));
    run(&fm, &t, 3);
    CHECK(fm.state == FMCHIP_STOPPING && fm.io_fails == 4);
    nack = 0; r[2] = 0xC001;
    run(&fm, &t, 1);
    CHECK(fm.state == FMCHIP_OFF && r[2] == 0 && fm.io_fails == 0);
    up(&fm, &t, 9380, 6);
    nack = 1;
    CHECK(fmchip_stop(&fm) == FMCHIP_IO);
    run(&fm, &t, FMCHIP_MAX_IO - 2);
    CHECK(fm.state == FMCHIP_STOPPING);
    run(&fm, &t, 1);
    CHECK(fm.state == FMCHIP_FAULT); /* the 20th failure in a row: given up */
    const int calls = nwrites;
    run(&fm, &t, 5);
    CHECK(nwrites == calls && fmchip_stop(&fm) == FMCHIP_IO && fm.state == FMCHIP_OFF);
}

/* F1: FM and MUSIC share exp 0 bit 14. The FM side is fmchip_route on a real expander;
 * MUSIC writes the PMR-171's route from btmod's table, as bt_music does. */
static expander_t rex;
static fmchip_route_t froute;
static int fm_is, mu_is;
static unsigned closes; /* close calls, for the retry cap */
static uint16_t rx0;
static int mu_route(int in)
{
    const bt_model_t *b = bt_model_for(6, BT_MODEL_ANY);
    int ok = 1;
    for (unsigned i = 0; i < 2; i++)
        ok &= expander_set(&rex, b->route[i].exp, b->route[i].mask, in ? b->route[i].in : b->route[i].out) == EXP_OK;
    return ok;
}
static int s_is_open(void *u, unsigned s) { (void)u; return s == FMCHIP_SRC_FM ? fm_is : mu_is; }
static int s_close(void *u, unsigned s)
{
    (void)u;
    closes++;
    if (s == FMCHIP_SRC_MUSIC) { mu_is = 0; return mu_route(0); }
    if (fmchip_route_close(&froute, &rex)) fm_is = 0;
    return !fm_is;
}
static int s_open(void *u, unsigned s)
{
    (void)u;
    if (s == FMCHIP_SRC_MUSIC) { mu_is = 1; return mu_route(1) ? 0 : -1; }
    fm_is = 1;
    return fmchip_route_open(&froute, &rex, fmchip_audio_for(6, 1));
}
static const fmchip_share_ops_t sops = { s_is_open, s_close, s_open, NULL };
static fmchip_share_t sh;
static void share_reset(void)
{
    sim_reset(1);
    memset(&rex, 0, sizeof rex);
    memset(&froute, 0, sizeof froute);
    CHECK(expander_start(&rex, &bus) == 0 && mu_route(0)); /* btmod's boot: MUSIC out */
    rx0 = expander_output(&rex, 0);
    fm_is = mu_is = 0;
    sh = (fmchip_share_t){ .ops = &sops };
}
static int at_rx(void)
{
    return expander_output(&rex, 0) == rx0 && (rx0 & 0x4500) == 0x4000 && devs[0].reg[2] == (rx0 & 0xFF)
        && expander_output(&rex, 5) == expander_startup[5].output && !rex.fm_audio && !fm_is && !mu_is
        && !sh.want && !sh.owed;
}
static int fm_lines(void) { return fm_is && !mu_is && (expander_output(&rex, 0) & 0x4500) == 0x0400 && rex.fm_audio; }
static int mu_lines(void) { return mu_is && !fm_is && (expander_output(&rex, 0) & 0x4500) == 0x0100 && !rex.fm_audio; }

static void test_share(void)
{
    for (int order = 0; order < 2; order++) {
        share_reset(); /* FM over MUSIC */
        CHECK(fmchip_share_open(&sh, FMCHIP_SRC_MUSIC) == FMCHIP_SHARE_OPEN && mu_lines());
        CHECK(fmchip_share_open(&sh, FMCHIP_SRC_FM) == FMCHIP_SHARE_OPEN && fm_lines());
        CHECK(froute.before[0] == 1); /* the receiver's bit 14, not MUSIC's */
        CHECK(expander_set_bit(&rex, 5, 13, 0) == EXP_REFUSED_TX && rex.fm_refused == 1); /* N1: another writer */
        CHECK(expander_set_bit(&rex, 5, 9, 1) == EXP_REFUSED_TX && rex.fm_refused == 2 && fm_lines());
        fmchip_share_close(&sh, order ? FMCHIP_SRC_MUSIC : FMCHIP_SRC_FM);
        fmchip_share_close(&sh, order ? FMCHIP_SRC_FM : FMCHIP_SRC_MUSIC);
        CHECK(at_rx());
        share_reset(); /* MUSIC over FM */
        CHECK(fmchip_share_open(&sh, FMCHIP_SRC_FM) == FMCHIP_SHARE_OPEN && fm_lines());
        CHECK(fmchip_share_open(&sh, FMCHIP_SRC_MUSIC) == FMCHIP_SHARE_OPEN && mu_lines());
        fmchip_share_close(&sh, order ? FMCHIP_SRC_FM : FMCHIP_SRC_MUSIC);
        fmchip_share_close(&sh, order ? FMCHIP_SRC_MUSIC : FMCHIP_SRC_FM);
        CHECK(at_rx());
    }
    /* MUSIC waits for FM's close, which takes passes while exp 0 doesn't answer */
    share_reset();
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_FM) == FMCHIP_SHARE_OPEN);
    devs[0].absent = 1;
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_MUSIC) == FMCHIP_SHARE_PENDING && fm_is && !mu_is);
    fmchip_share_poll(&sh);
    CHECK(fm_is && !mu_is && sh.want == FMCHIP_SRC_MUSIC);
    devs[0].absent = 0;
    fmchip_share_poll(&sh);
    CHECK(mu_lines() && !sh.want && !sh.owed);
    fmchip_share_close(&sh, FMCHIP_SRC_MUSIC);
    CHECK(at_rx());
    /* FM waits for MUSIC's close the same way */
    share_reset();
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_MUSIC) == FMCHIP_SHARE_OPEN);
    devs[0].absent = 1;
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_FM) == FMCHIP_SHARE_PENDING && !fm_is);
    devs[0].absent = 0;
    fmchip_share_poll(&sh);
    CHECK(fm_lines() && froute.before[0] == 1);
    fmchip_share_close(&sh, FMCHIP_SRC_FM);
    CHECK(at_rx());
    /* a close during the other's pending close: nothing opens, the close still ends */
    for (int which = 0; which < 2; which++) {
        const unsigned first = which ? FMCHIP_SRC_MUSIC : FMCHIP_SRC_FM;
        const unsigned second = which ? FMCHIP_SRC_FM : FMCHIP_SRC_MUSIC;
        share_reset();
        CHECK(fmchip_share_open(&sh, first) == FMCHIP_SHARE_OPEN);
        devs[0].absent = 1;
        CHECK(fmchip_share_open(&sh, second) == FMCHIP_SHARE_PENDING);
        fmchip_share_close(&sh, second);
        CHECK(!sh.want && sh.owed);
        fmchip_share_poll(&sh);
        devs[0].absent = 0;
        fmchip_share_poll(&sh);
        CHECK(at_rx());
    }

    /* a dead bus: the poll's retries of FM's close stop at the cap, FM stays owed (TX refused)
     * and stuck, MUSIC can't open over it; the user's close tries again and ends it */
    share_reset();
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_FM) == FMCHIP_SHARE_OPEN);
    devs[0].absent = 1;
    closes = 0;
    fmchip_share_close(&sh, FMCHIP_SRC_FM);
    for (unsigned i = 0; i + 2u < FMCHIP_CLOSE_TRIES; i++) fmchip_share_poll(&sh);
    CHECK(closes == FMCHIP_CLOSE_TRIES - 1u && !fmchip_share_stuck(&sh, FMCHIP_SRC_FM));
    fmchip_share_poll(&sh);
    CHECK(closes == FMCHIP_CLOSE_TRIES && fmchip_share_stuck(&sh, FMCHIP_SRC_FM) && fm_is
          && (sh.owed & (1u << FMCHIP_SRC_FM)) && !fmchip_share_stuck(&sh, FMCHIP_SRC_MUSIC));
    for (int i = 0; i < 100; i++) fmchip_share_poll(&sh);
    CHECK(closes == FMCHIP_CLOSE_TRIES && fm_is); /* capped: no more writes */
    sh.want = FMCHIP_SRC_MUSIC; /* a MUSIC open left from before: dropped, never opened over it */
    fmchip_share_poll(&sh);
    CHECK(!sh.want && !mu_is && fm_is && closes == FMCHIP_CLOSE_TRIES);
    devs[0].absent = 0;
    fmchip_share_poll(&sh);
    CHECK(fm_is && fmchip_share_stuck(&sh, FMCHIP_SRC_FM)); /* the poll no longer tries */
    fmchip_share_close(&sh, FMCHIP_SRC_FM); /* the user's close: a fresh try */
    CHECK(at_rx() && !fmchip_share_stuck(&sh, FMCHIP_SRC_FM) && !sh.tries[FMCHIP_SRC_FM]);
    /* the user's open over a stuck close also tries again, with a fresh count */
    share_reset();
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_FM) == FMCHIP_SHARE_OPEN);
    devs[0].absent = 1;
    fmchip_share_close(&sh, FMCHIP_SRC_FM);
    for (unsigned i = 0; i < FMCHIP_CLOSE_TRIES; i++) fmchip_share_poll(&sh);
    CHECK(fmchip_share_stuck(&sh, FMCHIP_SRC_FM));
    closes = 0;
    CHECK(fmchip_share_open(&sh, FMCHIP_SRC_MUSIC) == FMCHIP_SHARE_PENDING && closes == 1u && sh.tries[FMCHIP_SRC_FM] == 1u);
    devs[0].absent = 0;
    fmchip_share_poll(&sh);
    CHECK(mu_lines() && !sh.owed && !sh.stuck);
}

int main(void)
{
    test_power_up();
    test_tune_volume_down();
    test_seek();
    test_id_and_io();
    test_clamp_step_status();
    test_audio_table();
    test_expander_hold();
    test_import_table();
    test_stop_retried();
    test_share();
    printf("fmchip: %s, %d failures\n", failures ? "FAILED" : "passed", failures);
    return failures != 0;
}
