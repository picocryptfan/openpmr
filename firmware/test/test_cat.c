/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-test for the reconstructed CAT core.  `make test` in firmware/.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "cat_proto.h"
#include "cat_dispatch.h"
#include "cat_status.h"
#include "channel_manager.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

/* -- CRC known-answer -- */
static void t_crc(void)
{
    CHECK(cat_crc16((const uint8_t *)"123456789", 9) == 0x29B1);   /* CCITT-FALSE */
}

/* -- frame build / parse round-trip -- */
static void t_roundtrip(void)
{
    uint8_t f[CAT_MAX_FRAME];
    const uint8_t d[8] = {0,0xD6,0xC0,0x90, 0,0xD6,0xC0,0x90};
    size_t n = cat_frame_build(f, CAT_SET_FREQ, d, 8);
    CHECK(n == 16);
    CHECK(f[0]==0xA5 && f[4]==11 && f[5]==0x09);
    CHECK(cat_crc16(&f[4], 10) == ((uint16_t)f[14]<<8 | f[15]));

    cat_parser_t p; cat_parser_init(&p);
    cat_frame_t fr; bool got = false;
    for (size_t i = 0; i < n; i++) got = cat_parser_feed(&p, f[i], &fr);
    CHECK(got && fr.cmd == 0x09 && fr.data_len == 8);
    CHECK(memcmp(fr.data, d, 8) == 0);
}

/* -- parser skips garbage, splits back-to-back frames, flags bad CRC -- */
static void t_parser_stream(void)
{
    uint8_t a[CAT_MAX_FRAME], b[CAT_MAX_FRAME];
    size_t na = cat_frame_build(a, CAT_STATUS, NULL, 0);
    size_t nb = cat_frame_build(b, CAT_PTT, (const uint8_t[]){0}, 1);
    b[nb-1] ^= 0xFF;                                   /* corrupt b's CRC */

    cat_parser_t p; cat_parser_init(&p);
    cat_frame_t fr;
    uint8_t stream[64]; size_t s = 0;
    stream[s++] = 0x11; stream[s++] = 0x22;            /* junk */
    memcpy(stream+s, a, na); s += na;
    memcpy(stream+s, b, nb); s += nb;

    int seen = 0; bool crc0 = true, crc1 = true; uint8_t c0=0,c1=0;
    for (size_t i = 0; i < s; i++)
        if (cat_parser_feed(&p, stream[i], &fr)) {
            if (seen == 0) { c0 = fr.cmd; crc0 = fr.crc_ok; }
            else           { c1 = fr.cmd; crc1 = fr.crc_ok; }
            seen++;
        }
    CHECK(seen == 2);
    CHECK(c0 == CAT_STATUS && crc0);
    CHECK(c1 == CAT_PTT && !crc1);
}

/* -- spectrum frame -- */
static void t_spectrum(void)
{
    cat_parser_t p; cat_parser_init(&p);
    cat_parser_set_spectrum_len(&p, 80);
    cat_frame_t fr; bool got = false;
    uint8_t buf[4 + 80];
    memset(buf, 0x7E, 4);
    for (int i = 0; i < 80; i++) buf[4+i] = (uint8_t)i;
    for (size_t i = 0; i < sizeof(buf); i++) got = cat_parser_feed(&p, buf[i], &fr);
    CHECK(got && fr.cmd == 0x7E && fr.data_len == 80 && fr.data[79] == 79);
}

/* -- dispatch: PTT / set_freq / status -- */
static struct { int ptt_calls; bool last_tx; uint32_t fa, fb; int status_calls; } g;

static void op_ptt(bool tx)                     { g.ptt_calls++; g.last_tx = tx; }
static void op_freq(uint32_t a, uint32_t b)     { g.fa = a; g.fb = b; }
static uint8_t op_status(uint8_t out[27]) {
    g.status_calls++;
    memset(out, 0, 27);
    out[3]=0; out[4]=0xD6; out[5]=0xC0; out[6]=0x90;   /* VFOA 14074000 BE */
    return 24;
}
static uint8_t sent_cmd; static uint8_t sent_data[64]; static uint8_t sent_dl;
static void my_send(enum cat_iface i, const uint8_t *f, size_t n) {
    (void)i; (void)n;
    sent_cmd = f[5]; sent_dl = f[4] - 3;
    memcpy(sent_data, &f[6], sent_dl);
}

static void t_dispatch(void)
{
    struct cat_radio_ops ops = {0};
    ops.set_ptt = op_ptt; ops.set_freq = op_freq; ops.fill_status = op_status;
    struct cat_ctx c;
    cat_ctx_init(&c, &ops, my_send);

    uint8_t f[CAT_MAX_FRAME];
    size_t n = cat_frame_build(f, CAT_PTT, (const uint8_t[]){0}, 1);   /* key down */
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.ptt_calls == 1 && g.last_tx == true);
    CHECK(sent_cmd == CAT_PTT && sent_data[0] == 0);

    const uint8_t fd[8] = {0,0xD6,0xC0,0x90, 0,0x6B,0xF9,0x28};
    n = cat_frame_build(f, CAT_SET_FREQ, fd, 8);
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.fa == 0x00D6C090u && g.fb == 0x006BF928u);   /* 14074000 / 7076136 Hz */

    n = cat_frame_build(f, CAT_STATUS, NULL, 0);
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.status_calls == 1 && sent_cmd == CAT_STATUS && sent_dl == 24);

    /* CMD > 0x67 is ignored */
    n = cat_frame_build(f, 0x77, NULL, 0);
    g.status_calls = 0;
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.status_calls == 0);
}

/* -- channel manager round-trip -- */
static chan_record_t store_cell;
static void be_load(uint16_t i, chan_record_t *r) { (void)i; *r = store_cell; }
static void be_store(uint16_t i, const chan_record_t *r) { (void)i; store_cell = *r; }
static uint8_t be_band(uint32_t hz) { return hz > 30000000u ? 12 : 6; }

static void t_channel(void)
{
    memset(&store_cell, 0, sizeof store_cell);
    struct chan_backend be = { be_load, be_store, be_band };
    chan_init(&be);

    uint8_t w[32] = {0};
    w[0]=0; w[1]=42;                 /* index 42 */
    w[2]=CAT_M_NFM; w[3]=CAT_M_NFM;
    w[4]=0x08;w[5]=0xAF;w[6]=0x2E;w[7]=0xC0;   /* rx 145.500 MHz  = 0x08AF2EC0 */
    w[8]=0x08;w[9]=0xA9;w[10]=0x9E;w[11]=0xC0; /* tx 145.050 MHz  (split)     */
    w[12]=9; w[13]=9;
    memcpy(&w[14], "RPT-1", 5);
    CHECK(chan_write_wire(42, w) == 0);
    CHECK(store_cell.rx_hz == 0x08AF2EC0 && (store_cell.flags & CHAN_FLAG_SPLIT));
    CHECK(store_cell.band == 12);

    uint8_t r[24];
    CHECK(chan_read_wire(42, r) == 0);
    CHECK(r[0]==CAT_M_NFM && r[1]==CAT_M_NFM);
    CHECK(((uint32_t)r[2]<<24|r[3]<<16|r[4]<<8|r[5]) == 0x08AF2EC0);
    CHECK(memcmp(&r[12], "RPT-1", 5) == 0);
}

/* -- 0x0B / 0x2E codec round-trips (biases, inversions) -- */
static void t_status_codec(void)
{
    cat_status_t s = {0};
    s.tx = false; s.mode_a = CAT_M_USB; s.mode_b = CAT_M_LSB;
    s.freq_a = 14074000u; s.freq_b = 7074000u;
    s.rit = -30; s.xit = 15; s.filter_bw = 12; s.span = 3;
    s.voltage_mv = 13800; s.utc_h = 12; s.utc_m = 34; s.utc_s = 56;
    s.bt = true; s.high_power = true;
    s.meter_is_po = false; s.s_or_po = 9;               /* S9 */
    s.saa_type = 0; s.saa = 3;

    uint8_t w[27];
    uint8_t n = cat_status_encode(&s, w);
    CHECK(n == 24);
    CHECK(w[13] == 30 && w[14] == 75);                  /* +60 bias */
    CHECK(w[17] == 138);                                /* 13800 mV -> 138 */
    CHECK(((uint32_t)w[3]<<24|w[4]<<16|w[5]<<8|w[6]) == 14074000u);

    cat_status_t s2;
    CHECK(cat_status_decode(w, n, &s2));
    CHECK(s2.freq_a == s.freq_a && s2.rit == -30 && s2.xit == 15);
    CHECK(s2.voltage_mv == 13800 && s2.bt && s2.high_power && !s2.lora);
    CHECK(s2.mode_a == CAT_M_USB && s2.s_or_po == 9);
}

static void t_params_codec(void)
{
    cat_params_t p = {0};
    p.spk_vol = 20; p.hp_vol = 40; p.bass = 5; p.if_gain = 30;
    p.ref_level = 8; p.spec_speed = 15; p.peak = 2; p.compression = 3; p.agc = 4;
    uint8_t w[30];
    CHECK(cat_params_encode(&p, w) == 30);
    CHECK(w[1] == 40 + 0x32 && w[4] == 5 + 0x14 && w[7] == 30 + 0x14);
    CHECK(w[15] == 0x15 - 8 && w[16] == 0x1F - 15 && w[13] == 20);
    CHECK(w[3] == 3 + 1 && w[9] == 4 + 1);

    cat_params_t p2;
    CHECK(cat_params_decode(w, 30, &p2));
    CHECK(p2.hp_vol == 40 && p2.bass == 5 && p2.if_gain == 30);
    CHECK(p2.ref_level == 8 && p2.spec_speed == 15 && p2.peak == 2);
    CHECK(p2.compression == 3 && p2.agc == 4);
}

int main(void)
{
    t_crc(); t_roundtrip(); t_parser_stream(); t_spectrum();
    t_dispatch(); t_channel(); t_status_codec(); t_params_codec();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    printf("all firmware/cat + channel_manager self-tests passed\n");
    return 0;
}
