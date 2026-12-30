/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host self-test for the reconstructed CAT core.  `make test` in firmware/.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "cat_proto.h"
#include "cat_dispatch.h"
#include "cat_ports.h"
#include "cat_status.h"
#include "channel_manager.h"
#include "txpolicy.h"
#include "txp_pmr171.h"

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
static enum cat_iface sent_if; static int sent_count;
static uint8_t sent_raw[CAT_SPEC_USB_FRAME + 8]; static size_t sent_len;
static void my_send(enum cat_iface i, const uint8_t *f, size_t n) {
    sent_if = i; sent_count++; sent_len = n;
    memcpy(sent_raw, f, n < sizeof sent_raw ? n : sizeof sent_raw);
    sent_cmd = f[5];                /* a spectrum frame (LEN 0, 7E) has no data */
    sent_dl = (f[0] == 0xA5 && f[4] >= 3 && f[4] - 3u <= sizeof sent_data) ? f[4] - 3 : 0;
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
    CHECK(g.fa == 0 && g.fb == 0);                       /* review-fixes: keyed, ignored */
    cat_rx(&c, CAT_IF_USB, f, cat_frame_build(f, CAT_PTT, (const uint8_t[]){1}, 1));   /* key up */
    CHECK(g.ptt_calls == 2 && g.last_tx == false);
    n = cat_frame_build(f, CAT_SET_FREQ, fd, 8);
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.fa == 0x00D6C090u && g.fb == 0x006BF928u);   /* 14074000 / 7076136 Hz */

    n = cat_frame_build(f, CAT_STATUS, NULL, 0);
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.status_calls == 1 && sent_cmd == CAT_STATUS && sent_dl == 24);

    /* CMD > 0x67 has no stock handler: echoed, nothing run */
    n = cat_frame_build(f, 0x77, NULL, 0);
    g.status_calls = 0;
    cat_rx(&c, CAT_IF_USB, f, n);
    CHECK(g.status_calls == 0 && sent_cmd == 0x77 && sent_dl == 0);
}

/* -- stock behaviour (docs/reports/cat-trace.md, cat-fix.md): frames built here
 *    from the traced layouts, no stock bytes -- */
static struct { int band_calls; uint8_t band; int lvl_calls; uint8_t lvl_cmd;
                int32_t lvl; bool tx; bool keyed; int key_calls;
                txp_settings_t txp; uint32_t tx_hz; } k;
static void k_band(uint8_t b)            { k.band_calls++; k.band = b; }
static void k_level(uint8_t cmd, int32_t v) { k.lvl_calls++; k.lvl_cmd = cmd; k.lvl = v; }
static bool k_in_tx(void)                { return k.keyed; }
static uint32_t k_tick(void)             { return 0x01020304u; }
static uint8_t k_status(uint8_t out[27]) { memset(out, 0, 27); out[22] = 0x85; out[23] = 0x47; return 24; }
/* the radio side's PTT hook: every key goes through the TX policy check */
static txp_mode_t k_txm = TXP_MODE_USB;   /* the mode the key-up is checked in */
static void k_ptt(bool tx)
{
    k.key_calls++;
    k.keyed = tx ? txp_check(&k.txp, k.tx_hz, k_txm) == TXP_OK : false;
}

static struct cat_ctx kc;
static uint8_t kf[CAT_MAX_FRAME];
/* send one frame; returns the number of replies */
static int send1(enum cat_iface i, uint8_t cmd, const uint8_t *d, size_t dl)
{
    size_t n = cat_frame_build(kf, cmd, d, dl);
    int before = sent_count;
    cat_rx(&kc, i, kf, n);
    return sent_count - before;
}
static bool is_echo(void) { return sent_len == (size_t)kf[4] + 5 && memcmp(sent_raw, kf, sent_len) == 0; }
#define D(...) (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__})

static void k_reset(void)
{
    static struct cat_radio_ops ops;
    memset(&k, 0, sizeof(k));
    memset(&ops, 0, sizeof(ops));
    ops.set_ptt = k_ptt; ops.set_band = k_band; ops.set_level = k_level;
    ops.in_tx = k_in_tx; ops.tick = k_tick; ops.fill_status = k_status;
    cat_ctx_init(&kc, &ops, my_send);
    txp_pmr171_default(&k.txp);
    k.txp.tx_lock = false; k.txp.tx_range = TXP_RANGE_FILTERS;
    k.tx_hz = 14074000u;
}

static int bc_n, bc_what;
static void k_bcast(uint8_t w) { bc_what = w; bc_n++; }
/* stock-small M19: the broadcast radio's commands, by the stock's handlers */
static void t_broadcast(void)
{
    k_reset();
    struct cat_radio_ops ops = *kc.ops;
    ops.broadcast = k_bcast; kc.ops = &ops; bc_n = 0;
    CHECK(send1(CAT_IF_USB, 0x02, D(0)) == 1 && is_echo() && bc_n == 1 && bc_what == CAT_BC_OPEN);
    CHECK(send1(CAT_IF_USB, 0x03, NULL, 0) == 1 && is_echo() && bc_n == 2 && bc_what == CAT_BC_OPEN);
    CHECK(send1(CAT_IF_USB, 0x02, D(1)) == 0 && bc_n == 3 && bc_what == CAT_BC_UP);
    CHECK(send1(CAT_IF_USB, 0x04, NULL, 0) == 0 && bc_n == 4 && bc_what == CAT_BC_UP);
    CHECK(send1(CAT_IF_USB, 0x02, D(2)) == 0 && bc_n == 5 && bc_what == CAT_BC_DOWN);
    CHECK(send1(CAT_IF_USB, 0x02, D(3)) == 0 && send1(CAT_IF_USB, 0x05, D(1)) == 1 && send1(CAT_IF_USB, 0x05, D(2)) == 0 && bc_n == 5);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(1)) == 1 && !k.keyed && k.key_calls == 1 && bc_n == 6 && bc_what == CAT_BC_CLOSE);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.keyed && bc_n == 6);
    k_reset();
}

static uint8_t txt[256];
static int txt_n, txt_calls;
static void k_text(const uint8_t *t, uint8_t n) { memcpy(txt, t, n); txt_n = n; txt_calls++; }
static int bt_yes(void) { return 1; }          /* bt-cat-ask: the owner allowed the Bluetooth connection */

static void t_echo(void)
{
    k_reset();
    /* set commands echo the request whole: same length, fresh (equal) CRC */
    CHECK(send1(CAT_IF_USB, CAT_SET_FREQ, D(0,0xD6,0xC0,0x90, 0,0x6B,0xF9,0x28)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, CAT_SET_MODE, D(0, 1)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, CAT_SPK_VOL, D(40)) == 1 && is_echo());
    /* the wire byte as sent: firmware/rxpanel clamps the panel levels */
    CHECK(k.lvl_calls == 1 && k.lvl_cmd == CAT_SPK_VOL && k.lvl == 40);
    /* no-handler commands echo too, inside and above the table */
    CHECK(send1(CAT_IF_USB, CAT_PRE, D(1)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, 0x3A, D(1, 2, 3)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, 0x68, NULL, 0) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, CAT_PING, D(0)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, CAT_QUERY_STATUSW, NULL, 0) == 1 && is_echo());
    /* 0x69 is the stock's "nothing queued", and LEN above 0x69 queues none */
    CHECK(send1(CAT_IF_USB, 0x69, NULL, 0) == 0);
    uint8_t big[0x67] = {0};
    CHECK(send1(CAT_IF_USB, 0x3A, big, sizeof big) == 0);
    CHECK(send1(CAT_IF_USB, 0x3A, big, sizeof big - 1) == 1 && is_echo());
    CHECK(k.key_calls == 0);
}

/* cat-cwtext: what follows 0x08's speed is handed over once, whole; never by a cut frame, a wrong CRC, noise, or
 * Bluetooth before the owner allowed it */
static void cw_text_frames(void)
{
    k_reset();
    struct cat_radio_ops ops = *kc.ops;
    ops.cw_text = k_text;
    kc.ops = &ops;
    uint8_t d[1 + CAT_CW_TEXT_MAX + 1];
    memset(d, 'E', sizeof d);
    d[0] = 20;
    for (size_t n = 1; n <= 1 + CAT_CW_TEXT_MAX; n++) {
        txt_calls = txt_n = 0;
        d[n - 1] = n > 1 ? 'K' : 20;
        CHECK(send1(CAT_IF_USB, CAT_KEY_SPEED, d, n) == 1 && is_echo() && k.lvl == 20);
        CHECK(txt_calls == (n > 1) && (n == 1 || (txt_n == (int)n - 1 && memcmp(txt, d + 1, n - 1) == 0)));
    }
    CHECK(send1(CAT_IF_USB, CAT_KEY_SPEED, d, sizeof d) == 0 && txt_calls == 1);   /* 102: no frame */
    k_reset();
    ops = *kc.ops;
    ops.cw_text = k_text;
    kc.ops = &ops;
    txt_calls = 0;
    CHECK(send1(CAT_IF_BT, CAT_KEY_SPEED, D(20, 'C', 'Q')) == 0 && txt_calls == 0);
    ops.bt_allowed = bt_yes;
    CHECK(send1(CAT_IF_BT, CAT_KEY_SPEED, D(20, 'C', 'Q')) == 1 && txt_calls == 1 && txt_n == 2);
    uint8_t f[CAT_MAX_FRAME];
    const uint8_t t[] = { 20, 'C', 'Q', ' ', 'D', 'E' };
    const size_t len = cat_frame_build(f, CAT_KEY_SPEED, t, sizeof t);
    txt_calls = 0;
    for (size_t cut = 1; cut < len; cut++) {                /* its end lost, then an FT-817 command, then one byte wrong */
        cat_parser_init(&kc.parser[CAT_IF_USB]);
        cat_rx(&kc, CAT_IF_USB, f, cut);
        cat_rx(&kc, CAT_IF_USB, (const uint8_t[]){ 0, 0, 0, 0, 0x03 }, 5);
        CHECK(txt_calls == 0);
        cat_parser_init(&kc.parser[CAT_IF_USB]);
        f[cut] ^= 0x10;
        cat_rx(&kc, CAT_IF_USB, f, len);
        f[cut] ^= 0x10;
        CHECK(txt_calls == 0);
    }
    cat_parser_init(&kc.parser[CAT_IF_USB]);
    uint32_t x = 1;
    for (int i = 0; i < 2000000; i++) {                      /* noise: past the sync, 16 bits of CRC hold, as for a PTT on */
        x = x * 1664525u + 1013904223u;
        const uint8_t b = (uint8_t)(x >> 24);
        cat_rx(&kc, CAT_IF_USB, &b, 1);
    }
    CHECK(txt_calls == 0);
    k_reset();
}

static void t_remap(void)
{
    k_reset();
    /* 0x00 keys like 0x07 d0 0 and replies 07 00 */
    CHECK(send1(CAT_IF_USB, CAT_CONNECT, NULL, 0) == 1);
    CHECK(k.key_calls == 1 && k.keyed && sent_cmd == CAT_PTT && sent_dl == 1 && sent_data[0] == 0);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(1)) == 1);
    CHECK(k.key_calls == 2 && !k.keyed && sent_cmd == CAT_PTT && sent_data[0] == 1);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.keyed && sent_data[0] == 0);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(1)) == 1 && !k.keyed);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(2)) == 0 && k.key_calls == 4);
    CHECK(send1(CAT_IF_USB, CAT_PTT, NULL, 0) == 0 && k.key_calls == 4);
    /* 0x01: d0 1 echoes, other values nothing; never touches TX */
    CHECK(send1(CAT_IF_USB, CAT_CONNECT_ALT, D(1)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, CAT_CONNECT_ALT, D(0)) == 0);
    CHECK(k.key_calls == 4);
    /* 0x02: 0 as 0x03 (echo), 1 and 2 as 0x04 (no reply), others nothing */
    CHECK(send1(CAT_IF_USB, 0x02, D(0)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, 0x02, D(1)) == 0);
    CHECK(send1(CAT_IF_USB, 0x02, D(2)) == 0);
    CHECK(send1(CAT_IF_USB, 0x02, D(3)) == 0);
    CHECK(send1(CAT_IF_USB, CAT_ENABLE, NULL, 0) == 0);
    /* 0x05: d0 1 as 0x06 (echo), others nothing */
    CHECK(send1(CAT_IF_USB, CAT_DISABLE, D(1)) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, CAT_DISABLE, D(0)) == 0);
    /* 0x08: level clamped to 5..48, echo */
    CHECK(send1(CAT_IF_USB, CAT_KEY_SPEED, D(3)) == 1 && is_echo() && k.lvl_cmd == CAT_KEY_SPEED && k.lvl == 5);
    CHECK(send1(CAT_IF_USB, CAT_KEY_SPEED, D(60)) == 1 && k.lvl == 48);
    CHECK(send1(CAT_IF_USB, CAT_KEY_SPEED, D(20)) == 1 && k.lvl == 20);
    cw_text_frames();
}

static void t_band(void)
{
    for (int m = 0; m < CAT_MODEL_COUNT; m++) {
        for (uint8_t r = 0; r <= 4; r++) {
            CHECK(cat_band_from_wire(m, 0, r) == CAT_BAND_NONE);
            CHECK(cat_band_from_wire(m, 1, r) == 0);
            CHECK(cat_band_from_wire(m, 11, r) == 10);
            CHECK(cat_band_from_wire(m, 12, r) == 12);
            CHECK(cat_band_from_wire(m, 13, r) == 13);
            /* stock-gaps: 4 m in region 2 alone, 2200 m and 630 m in regions 1 to 3 */
            CHECK(cat_band_from_wire(m, 14, r) == (r == 2 ? 14 : CAT_BAND_NONE));
            CHECK(cat_band_from_wire(m, 15, r) == (r >= 1 && r <= 3 ? 15 : CAT_BAND_NONE));
            CHECK(cat_band_from_wire(m, 16, r) == (r >= 1 && r <= 3 ? 16 : CAT_BAND_NONE));
            CHECK(cat_band_from_wire(m, 17, r) == CAT_BAND_NONE);
        }
    }
    CHECK(cat_band_from_wire(CAT_MODEL_COUNT, 1, 1) == CAT_BAND_NONE && cat_band_from_wire(CAT_MODEL_PMR171, 1, 5) == CAT_BAND_NONE);
    k_reset();
    CHECK(send1(CAT_IF_USB, CAT_BAND, D(1)) == 1 && is_echo() && k.band_calls == 1 && k.band == 0);
    CHECK(send1(CAT_IF_USB, CAT_BAND, D(14)) == 1 && is_echo() && k.band_calls == 1);
    /* ignored in TX, still echoed */
    send1(CAT_IF_USB, CAT_PTT, D(0));
    CHECK(k.keyed);
    CHECK(send1(CAT_IF_USB, CAT_BAND, D(5)) == 1 && is_echo() && k.band_calls == 1);
    send1(CAT_IF_USB, CAT_PTT, D(1));
    CHECK(send1(CAT_IF_USB, CAT_BAND, D(5)) == 1 && k.band_calls == 2 && k.band == 4);
}

static void t_replies(void)
{
    k_reset();
    /* 0x2D: 0x0B's d22, d23 */
    CHECK(send1(CAT_IF_USB, CAT_METER, NULL, 0) == 1 && sent_cmd == CAT_METER && sent_dl == 2);
    CHECK(sent_data[0] == 0x85 && sent_data[1] == 0x47);
    /* 0x53, 0x66: the identity byte; 0x66 adds a 32-bit value, big-endian */
    CHECK(send1(CAT_IF_USB, CAT_MODEL_INFO, NULL, 0) == 1 && sent_dl == 1 && sent_data[0] == CAT_MODEL_ID_DEFAULT);
    CHECK(send1(CAT_IF_USB, CAT_MODEL_TICK, NULL, 0) == 1 && sent_dl == 5);
    CHECK(sent_data[0] == CAT_MODEL_ID_DEFAULT && sent_data[1] == 1 && sent_data[4] == 4);
    /* 0x54: d0 0 reports, else sets (clamped 0-4) */
    CHECK(send1(CAT_IF_USB, CAT_REGION, D(0, 0)) == 1 && sent_dl == 2 && sent_data[0] == 0 && sent_data[1] == 3);
    CHECK(send1(CAT_IF_USB, CAT_REGION, D(1, 9)) == 1 && sent_data[0] == 1 && sent_data[1] == 4);
    CHECK(send1(CAT_IF_USB, CAT_REGION, D(0, 0)) == 1 && sent_data[1] == 4);
    /* 0x67: sets the reported byte only (clamped 0-7), echo; the board's model
     * keeps keying the tables */
    cat_ctx_set_model(&kc, CAT_MODEL_Q900, 2);
    CHECK(send1(CAT_IF_USB, CAT_SET_MODEL, D(9)) == 1 && is_echo());
    CHECK(kc.model_id == 7 && kc.board_model == CAT_MODEL_Q900);
    CHECK(send1(CAT_IF_USB, CAT_MODEL_INFO, NULL, 0) == 1 && sent_data[0] == 7);
    CHECK(send1(CAT_IF_USB, CAT_SET_MODEL, D(0)) == 1 && kc.model_id == 0 && kc.board_model == CAT_MODEL_Q900);
    CHECK(k.key_calls == 0);
}

static void t_txpolicy(void)
{
    k_reset();
    k.txp.tx_lock = true;                       /* the owner's TX lock on   */
    CHECK(send1(CAT_IF_USB, CAT_CONNECT, NULL, 0) == 1 && k.key_calls == 1 && !k.keyed);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.key_calls == 2 && !k.keyed);
    k.txp.tx_lock = false;
    k.tx_hz = 1000000000u;                      /* outside the hardware bound */
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.key_calls == 3 && !k.keyed);
    k.tx_hz = 14074000u;
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.key_calls == 4 && k.keyed);
}

static void t_badcrc_port(void)
{
    k_reset();
    size_t n = cat_frame_build(kf, CAT_PTT, D(0));
    kf[n - 1] ^= 0x01;
    int before = sent_count;
    cat_rx(&kc, CAT_IF_USB, kf, n);
    CHECK(sent_count == before && k.key_calls == 0);
    n = cat_frame_build(kf, CAT_SET_FREQ, (const uint8_t[8]){0}, 8);
    kf[n - 2] ^= 0x80;
    cat_rx(&kc, CAT_IF_USB, kf, n);
    CHECK(sent_count == before);
    /* each reply goes out on its own frame's interface */
    CHECK(send1(CAT_IF_USB, CAT_MODEL_INFO, NULL, 0) == 1 && sent_if == CAT_IF_USB);
    CHECK(send1(CAT_IF_RS232, CAT_MODEL_INFO, NULL, 0) == 1 && sent_if == CAT_IF_RS232);
    CHECK(send1(CAT_IF_BT, CAT_SPK_VOL, D(3)) == 0);   /* bt-cat-ask: a set from Bluetooth needs the owner's allow (test_btcat) */
    CHECK(send1(CAT_IF_BLE, CAT_SPK_VOL, D(3)) == 0);
    const struct cat_radio_ops *const was = kc.ops;
    struct cat_radio_ops allowed = *was;
    allowed.bt_allowed = bt_yes;
    kc.ops = &allowed;
    CHECK(send1(CAT_IF_BT, CAT_SPK_VOL, D(3)) == 1 && sent_if == CAT_IF_BT && is_echo());
    kc.ops = was;
    CHECK(send1(CAT_IF_USB, CAT_STATUS, NULL, 0) == 1 && sent_if == CAT_IF_USB);
}

/* -- channel manager round-trip -- */
static chan_record_t store_cell;
static void be_load(uint16_t i, chan_record_t *r) { (void)i; *r = store_cell; }
static int be_refuse;
static int be_store(uint16_t i, const chan_record_t *r) { (void)i; if (be_refuse) return -1; store_cell = *r; return 0; }
static uint8_t be_band(uint32_t hz) { return hz > 30000000u ? 12 : 6; }

static int op_chan_write(uint16_t i, const uint8_t r[32]) { return chan_write_wire(i, r); }

/* 0x40 into a store that refuses: the stored record stays and 0x41 reads it back;
 * the refused 0x40 gets no reply, as the stock answers a bad frame (cat-trace). */
static void t_channel_refused(void)
{
    memset(&store_cell, 0, sizeof store_cell);
    struct chan_backend be = { be_load, be_store, be_band, NULL, NULL, NULL };
    chan_init(&be);
    uint8_t w[32] = {0}, before[24], after[24];
    w[1] = 42; w[2] = w[3] = CAT_M_NFM;
    w[4] = 0x08; w[5] = 0xAA; w[6] = 0xD4; w[7] = 0x60;      /* 145.4 MHz */
    memcpy(&w[8], &w[4], 4);
    CHECK(chan_write_wire(42, w) == 0 && chan_read_wire(42, before) == 0);
    const chan_record_t was = store_cell;
    w[7] = 0x70;
    be_refuse = 1;
    CHECK(chan_write_wire(42, w) == CHAN_NOT_STORED && !memcmp(&store_cell, &was, sizeof was));
    CHECK(chan_read_wire(42, after) == 0 && !memcmp(before, after, sizeof after));
    k_reset();
    static struct cat_radio_ops cops;
    cops = *kc.ops; cops.chan_write = op_chan_write;
    kc.ops = &cops;
    const int refused_replies = send1(CAT_IF_USB, CAT_CHAN_WRITE, w, 32);
    be_refuse = 0;
    CHECK(refused_replies == 0);
    /* a number past 999 is refused with no reply, never written over channel 999 (bt-cat-ask) */
    CHECK(chan_write_wire(CHAN_COUNT, w) == -1 && chan_write_wire(0xFFFF, w) == -1 && !memcmp(&store_cell, &was, sizeof was));
    w[0] = CHAN_COUNT >> 8; w[1] = CHAN_COUNT & 0xFF;
    CHECK(send1(CAT_IF_USB, CAT_CHAN_WRITE, w, 32) == 0 && !memcmp(&store_cell, &was, sizeof was));
    w[0] = 0; w[1] = 42;
    CHECK(send1(CAT_IF_USB, CAT_CHAN_WRITE, w, 32) == 1 && is_echo());
}

static void t_channel(void)
{
    memset(&store_cell, 0, sizeof store_cell);
    struct chan_backend be = { be_load, be_store, be_band, NULL, NULL, NULL };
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
/* Each interface has its own parser: frames interleaved byte by byte on two
 * ports, and a frame split across bursts on one port while the other talks,
 * each get their reply on their own port. */
static void t_two_ports(void)
{
    uint8_t fa[CAT_MAX_FRAME], fb[CAT_MAX_FRAME];
    k_reset();
    size_t na = cat_frame_build(fa, CAT_MODEL_INFO, NULL, 0);
    size_t nb = cat_frame_build(fb, CAT_SPK_VOL, D(7));
    int replies_a = 0, replies_b = 0, wrong = 0;
    for (size_t i = 0; i < na || i < nb; i++) {
        int before = sent_count;
        if (i < na) cat_rx(&kc, CAT_IF_USB, &fa[i], 1);
        if (sent_count != before) { replies_a++; wrong += sent_if != CAT_IF_USB; }
        before = sent_count;
        if (i < nb) cat_rx(&kc, CAT_IF_RS232, &fb[i], 1);
        if (sent_count != before) { replies_b++; wrong += sent_if != CAT_IF_RS232; }
    }
    CHECK(replies_a == 1 && replies_b == 1 && wrong == 0);
    CHECK(sent_len == nb && memcmp(sent_raw, fb, nb) == 0);      /* B's echo */

    /* split: half of A on USB, all of B on RS-232, then the rest of A */
    int before = sent_count;
    cat_rx(&kc, CAT_IF_USB, fa, 5);
    CHECK(sent_count == before);
    cat_rx(&kc, CAT_IF_RS232, fb, nb);
    CHECK(sent_count == before + 1 && sent_if == CAT_IF_RS232);
    cat_rx(&kc, CAT_IF_USB, fa + 5, na - 5);
    CHECK(sent_count == before + 2 && sent_if == CAT_IF_USB && sent_cmd == CAT_MODEL_INFO);
    /* junk on one port leaves the other's partial frame alone */
    cat_rx(&kc, CAT_IF_USB, fa, 3);
    cat_rx(&kc, CAT_IF_RS232, (const uint8_t *)"\xA5\x00\x13\xFF", 4);
    cat_rx(&kc, CAT_IF_USB, fa + 3, na - 3);
    CHECK(sent_count == before + 3 && sent_if == CAT_IF_USB);
    /* an interface out of range is dropped */
    cat_rx(&kc, (enum cat_iface)CAT_IF_COUNT, fa, na);
    CHECK(sent_count == before + 3);
}

/* The serial port table: RS-232 is UART7 on PF6/PF7 at 9600 for every model and
 * variant; USB has no serial row. */
static void t_ports(void)
{
    cat_port_t p;
    for (uint8_t m = 0; m < 8; m++) {
        CHECK(cat_port_for(m, 1, CAT_IF_RS232, &p) == 1);
        CHECK(p.uart == 7 && p.rx_port == 'F' && p.rx_pin == 6 && p.tx_port == 'F' && p.tx_pin == 7);
        CHECK(p.baud == 9600u && p.iface == CAT_IF_RS232);
    }
    CHECK(cat_port_for(0xFF, CAT_PORTS_ANY, CAT_IF_RS232, &p) == 1 && p.uart == 7);
    CHECK(cat_port_for(6, 2, CAT_IF_USB, &p) == 0);
    CHECK(cat_port_for(6, 2, CAT_IF_NET, &p) == 0);
}

static void t_status_codec(void)
{
    cat_status_t s = {0};
    s.tx = false; s.mode_a = CAT_M_USB; s.mode_b = CAT_M_LSB;
    s.freq_a = 14074000u; s.freq_b = 7074000u;
    s.rit = -30; s.xit = 15; s.filter_bw = 12; s.span = 3;
    s.voltage_mv = 13800; s.utc_h = 12; s.utc_m = 34; s.utc_s = 56;
    s.bt = true; s.high_power = true; s.vfo_b = true;
    s.meter_is_po = false; s.s_or_po = 9;               /* S9 */
    s.saa_type = 0; s.saa = 3;

    uint8_t w[27];
    uint8_t n = cat_status_encode(&s, w);
    CHECK(n == 24);
    CHECK(w[13] == 30 && w[14] == 75);                  /* +60 bias */
    CHECK(w[17] == 138);                                /* 13800 mV -> 138 */
    CHECK(w[11] == 1);                                  /* d11: VFO B */
    CHECK(((uint32_t)w[3]<<24|w[4]<<16|w[5]<<8|w[6]) == 14074000u);

    cat_status_t s2;
    CHECK(cat_status_decode(w, n, &s2));
    CHECK(s2.freq_a == s.freq_a && s2.rit == -30 && s2.xit == 15);
    CHECK(s2.voltage_mv == 13800 && s2.bt && s2.high_power && !s2.lora);
    CHECK(s2.mode_a == CAT_M_USB && s2.s_or_po == 9 && s2.vfo_b);
    s.vfo_b = false; cat_status_encode(&s, w);
    CHECK(w[11] == 0 && cat_status_decode(w, n, &s2) && !s2.vfo_b);
}

/* tuner-bit: d21 bit 6 is ours, the tuner setting on; the stock's builder leaves bits 6-7 zero */
static void t_status_tuner_bit(void)
{
    cat_status_t s = {0}, s2;
    uint8_t w[27];
    s.bt = true; s.high_power = true; s.tuner_on = true;
    CHECK(cat_status_encode(&s, w) == 24);
    CHECK(w[21] == (0x01 | 0x20 | 0x40));
    CHECK(cat_status_decode(w, 24, &s2) && s2.tuner_on && s2.bt && s2.high_power && !s2.sidetone);
    s.tuner_on = false; cat_status_encode(&s, w);
    CHECK(w[21] == (0x01 | 0x20));
    CHECK(cat_status_decode(w, 24, &s2) && !s2.tuner_on);
    w[21] = 0x80;                                       /* bit 7 is not the tuner */
    CHECK(cat_status_decode(w, 24, &s2) && !s2.tuner_on);
}

/* hamlib-drv-4: 0xF0 identifies our firmware, read only; its neighbours echo as the stock */
static void t_identify(void)
{
    k_reset();
    CHECK(send1(CAT_IF_USB, CAT_IDENTIFY, NULL, 0) == 1 && !is_echo());
    CHECK(sent_cmd == CAT_IDENTIFY && sent_dl == CAT_IDENT_LEN && memcmp(sent_data, "OPMR", 4) == 0);
    CHECK(sent_data[4] == CAT_IDENT_VERSION);
    CHECK(k.lvl_calls == 0);
    CHECK(send1(CAT_IF_USB, CAT_IDENTIFY, D(1, 2)) == 1 && sent_cmd == CAT_IDENTIFY && sent_dl == CAT_IDENT_LEN);
    CHECK(send1(CAT_IF_USB, 0xEF, NULL, 0) == 1 && is_echo());
    CHECK(send1(CAT_IF_USB, 0xF1, NULL, 0) == 1 && is_echo());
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

/* PanCAT 1.15/1.16 (DJ0MZ): _tryCatAt0 takes a frame when LEN is 3-255 and the
 * CRC over [LEN .. end-2) matches; its 0x0B parser needs 24 data bytes and reads
 * d0 TX, d1/d2 modes, d3-10 VFO A/B BE, d11 A/B, d16 span, d18-20 UTC,
 * d21 bit 1 GPS / bit 2 LoRa / bit 3 compass, d22 S, d23 & 0x3F. */
static bool pancat_takes(const uint8_t *f, size_t n)
{
    if (n < 8 || f[0] != 0xA5 || f[1] != 0xA5 || f[2] != 0xA5 || f[3] != 0xA5) return false;
    if (f[4] < 3 || (size_t)f[4] + 5 != n) return false;
    return cat_crc16(f + 4, n - 6) == (uint16_t)((f[n - 2] << 8) | f[n - 1]);
}
static uint32_t pbe32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static uint8_t p_status(uint8_t out[27])
{
    cat_status_t s;
    memset(&s, 0, sizeof s);
    s.tx = true; s.mode_a = CAT_M_LSB; s.mode_b = CAT_M_CWR;
    s.freq_a = 7074000u; s.freq_b = 145500000u; s.span = 3;
    s.utc_h = 12; s.utc_m = 34; s.utc_s = 56; s.gps = true; s.ecompass = true;
    s.s_or_po = 9; s.saa = 0x22; s.saa_type = 1;
    return cat_status_encode(&s, out);
}
static void t_pancat(void)
{
    k_reset();
    static struct cat_radio_ops ops;
    ops = *kc.ops;
    ops.fill_status = p_status;
    kc.ops = &ops;
    CHECK(send1(CAT_IF_USB, CAT_STATUS, NULL, 0) == 1 && pancat_takes(sent_raw, sent_len));
    const uint8_t *d = sent_raw + 6;
    CHECK(sent_raw[5] == CAT_STATUS && sent_len - 8 >= 24);
    CHECK(d[0] == 1 && d[1] == CAT_M_LSB && d[2] == CAT_M_CWR);
    CHECK(pbe32(d + 3) == 7074000u && pbe32(d + 7) == 145500000u);
    CHECK(d[16] == 3 && d[18] == 12 && d[19] == 34 && d[20] == 56);
    CHECK((d[21] & 0x0E) == 0x0A);              /* GPS bit 1, compass bit 3  */
    CHECK((d[22] & 0x7F) == 9 && (d[23] & 0x3F) == 0x22);
    /* every frame PanCAT sends gets a reply it takes, or none; none keys TX */
    static const struct { uint8_t cmd, n, d[8]; } tx[] = {
        { 0x07, 1, {1} },                       /* PTT release, at disconnect */
        { 0x09, 8, {0x00,0x6B,0xF0,0xD0, 0x00,0x6B,0xF0,0xD0} },
        { 0x0A, 2, {0, 1} }, { 0x1B, 1, {1} }, { 0x1C, 1, {1} },
        { 0x21, 1, {2} }, { 0x22, 1, {3} }, { 0x0D, 1, {30} }, { 0x13, 1, {50} },
        { 0x14, 1, {40} }, { 0x15, 1, {5} }, { 0x16, 1, {2} }, { 0x17, 1, {1} },
        { 0x18, 1, {20} }, { 0x19, 1, {1} }, { 0x1A, 1, {1} }, { 0x2F, 1, {1} },
        { 0x30, 1, {5} }, { 0x31, 1, {60} }, { 0x34, 1, {0} }, { 0x35, 1, {20} },
        { 0x2C, 1, {1} }, { 0x52, 6, {26, 11, 29, 12, 0, 0} },
    };
    for (size_t i = 0; i < sizeof tx / sizeof tx[0]; i++) {
        int r = send1(CAT_IF_USB, tx[i].cmd, tx[i].d, tx[i].n);
        CHECK(r <= 1);
        if (r == 1) CHECK(pancat_takes(sent_raw, sent_len) && sent_raw[5] == tx[i].cmd);
        CHECK(!k.keyed);
    }
    CHECK(k.key_calls == 1);                    /* only the 0x07 release      */
    /* 0x21 2 (tuner scan) and 0x2C 1 (high power) reach the level hook only */
    CHECK(send1(CAT_IF_USB, 0x21, D(2)) == 1 && k.lvl_cmd == CAT_ATU && k.lvl == 2);
    CHECK(send1(CAT_IF_USB, 0x2C, D(1)) == 1 && k.lvl_cmd == CAT_HPOWER && k.lvl == 1);
    CHECK(send1(CAT_IF_USB, 0x0D, D(30)) == 1 && k.lvl_cmd == CAT_SPK_VOL && k.lvl == 30);
    /* panel levels pass the wire byte through (rxpanel clamps); RIT is d0 - 60 */
    CHECK(send1(CAT_IF_USB, 0x0E, D(200)) == 1 && k.lvl_cmd == CAT_HP_VOL && k.lvl == 200);
    CHECK(send1(CAT_IF_USB, 0x13, D(150)) == 1 && k.lvl_cmd == CAT_RF_GAIN && k.lvl == 150);
    CHECK(send1(CAT_IF_USB, 0x16, D(0)) == 1 && k.lvl_cmd == CAT_AGC && k.lvl == 0);
    CHECK(send1(CAT_IF_USB, 0x17, D(7)) == 1 && k.lvl_cmd == CAT_PREAMP && k.lvl == 7);
    CHECK(send1(CAT_IF_USB, 0x29, D(70)) == 1 && k.lvl_cmd == CAT_RIT && k.lvl == 10);
    CHECK(send1(CAT_IF_USB, 0x29, D(200)) == 1 && k.lvl == 60);
    CHECK(send1(CAT_IF_USB, 0x2A, D(0)) == 1 && k.lvl_cmd == CAT_XIT && k.lvl == -60);
    CHECK(k.key_calls == 1 && !k.keyed);
    /* Hamlib's set_split_vfo sends 0x07 0x1C: no reply, no key (stock remap) */
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(0x1C)) == 0 && k.key_calls == 1 && !k.keyed);
}

/* Hamlib master's guohetec_decode_status (after 7b71d0d27): reads 5 bytes,
 * then LEN more; LEN >= 15, cmd 0x0B, CRC over [LEN .. LEN-1 bytes]; d0 PTT,
 * d1/d2 modes, d3-10 VFO A/B BE, d11 == 1 for VFO B.  Its replies read by
 * length: 0x09 16 bytes, 0x07 9, 0x0A by LEN (>= 3). */
static void t_hamlib(void)
{
    k_reset();
    static struct cat_radio_ops ops;
    ops = *kc.ops;
    ops.fill_status = p_status;
    kc.ops = &ops;
    CHECK(send1(CAT_IF_USB, CAT_STATUS, NULL, 0) == 1);
    const uint8_t *r = sent_raw;
    CHECK(r[4] >= 15 && sent_len == (size_t)5 + r[4] && r[5] == 0x0B);
    CHECK(cat_crc16(r + 4, (size_t)r[4] - 1) == (uint16_t)(r[sent_len - 2] << 8 | r[sent_len - 1]));
    CHECK(r[6] == 1 && r[7] == CAT_M_LSB && r[8] == CAT_M_CWR);
    CHECK(pbe32(r + 9) == 7074000u && pbe32(r + 13) == 145500000u && r[17] == 0);
    CHECK(send1(CAT_IF_USB, CAT_SET_FREQ, D(0, 0x6B, 0xF0, 0xD0, 0, 0xD6, 0xC0, 0x90)) == 1 && sent_len == 16);
    CHECK(send1(CAT_IF_USB, CAT_SET_MODE, D(0, 0xFF)) == 1 && sent_raw[4] >= 3 && sent_raw[6] == 0);
    CHECK(send1(CAT_IF_USB, CAT_PTT, D(1)) == 1 && sent_len == 9 && !k.keyed);
}

/* -- cw-cat: the CW_SET levels, 0x2C, the 0x2E order, 0x55-0x64, d17 -- */
static int32_t cal_vals[11]; static int cal_sets; static uint8_t cal_last_id;
static int32_t k_cal_get(uint8_t id) { return id < 11 ? cal_vals[id] : 0; }
static void k_cal_set(uint8_t id, int32_t v) { cal_sets++; cal_last_id = id; if (id < 11) cal_vals[id] = v; }
static void k_cal_set_clamp(uint8_t id, int32_t v) { (void)v; k_cal_set(id, 0); }   /* a hook that clamps */
static uint8_t k_params(uint8_t out[30])
{
    static const uint8_t pos[] = { CAT_P_SVOL, CAT_P_HVOL, CAT_P_MIC, CAT_P_CMP, CAT_P_BASS,
        CAT_P_TREBLE, CAT_P_RFG, CAT_P_IFG, CAT_P_SQL, CAT_P_AGC, CAT_P_AB, CAT_P_NR, CAT_P_NB,
        CAT_P_PEAK, CAT_P_14, CAT_P_REF, CAT_P_SPEC_SPEED, CAT_P_17, CAT_P_18, CAT_P_19, CAT_P_20,
        CAT_P_KEY_MODE, CAT_P_DELAY, CAT_P_TRAINING, CAT_P_STF, CAT_P_STG, CAT_P_SPEED,
        CAT_P_DECODE, CAT_P_THRESH, CAT_P_33 };
    memset(out, 0, 30);
    for (unsigned i = 0; i < sizeof pos; i++) out[pos[i]] = (uint8_t)(0x40 + i);
    return CAT_P_COUNT;
}
static void t_cw_cat(void)
{
    k_reset();
    /* 0x2F-0x37: the wire byte to the level hook (cwpanel clamps), echoed */
    for (uint8_t cmd = 0x2F; cmd <= 0x37; cmd++) {
        k.lvl_calls = 0;
        if (cmd == 0x33) {      /* stock-gaps: 0 USB audio, 1 I/Q; the stock's other sources: the echo alone */
            CHECK(send1(CAT_IF_USB, cmd, D(1)) == 1 && is_echo() && k.lvl_calls == 1 && k.lvl_cmd == cmd && k.lvl == 1);
            CHECK(send1(CAT_IF_USB, cmd, D(0)) == 1 && is_echo() && k.lvl_calls == 2 && k.lvl == 0);
            CHECK(send1(CAT_IF_USB, cmd, D(2)) == 1 && is_echo() && send1(CAT_IF_USB, cmd, D(255)) == 1 && k.lvl_calls == 2);
            continue;
        }
        CHECK(send1(CAT_IF_USB, cmd, D(200)) == 1 && is_echo() && k.lvl_calls == 1
              && k.lvl_cmd == cmd && k.lvl == 200);
        CHECK(send1(CAT_IF_USB, cmd, D(0)) == 1 && is_echo() && k.lvl == 0);
    }
    /* 0x2C: the wire byte (the glue compares it with the range), echoed */
    CHECK(send1(CAT_IF_USB, 0x2C, D(7)) == 1 && is_echo() && k.lvl_cmd == CAT_HPOWER && k.lvl == 7);
    /* 0x28: clamped 0-100 here, then the stock's scale */
    CHECK(send1(CAT_IF_USB, 0x28, D(255)) == 1 && is_echo() && k.lvl_cmd == CAT_POWER_LEVEL && k.lvl == 100);
    CHECK(cat_power_scale(1, 100) == 10 && cat_power_scale(0, 100) == 20);
    CHECK(cat_power_scale(1, 255) == 10 && cat_power_scale(0, 255) == 20);
    CHECK(cat_power_scale(1, 9) == 0 && cat_power_scale(0, 4) == 0 && cat_power_scale(0, 57) == 11);
    CHECK(cat_power_percent(1, 10) == 100 && cat_power_percent(0, 20) == 100
          && cat_power_percent(0, 11) == 55 && cat_power_percent(1, 3) == 30);
    CHECK(cat_power_range_step(0, 0, 2) == 1 && cat_power_range_step(1, 1, 2) == 0);
    CHECK(cat_power_range_step(0, 1, 2) == 0 && cat_power_range_step(1, 0, 2) == 1
          && cat_power_range_step(1, 9, 2) == 1);
    /* power-steps: 0x28 as our step, range 0 d0 / 5, range 1 2 x (d0 / 10) held at 10; the stock's 0 is step 1 */
    /* power-steps-3: steps 1-25, the same drive rounded down; range 1 to 25 too (range-1-hold) */
    CHECK(cat_power_step(0, 100) == 25 && cat_power_step(0, 75) == 18 && cat_power_step(0, 5) == 1 && cat_power_step(0, 0) == 1);
    CHECK(cat_power_step(0, 255) == 25 && cat_power_step(0, 49) == 11);
    /* range-1-hold (issue #15): the stock's 0x28 takes S1 to 10 of /10 on range 1, its full drive, so step 25
     * at d0 100 (was held at 12, half the stock's top) */
    CHECK(cat_power_step(1, 50) == 12 && cat_power_step(1, 30) == 7 && cat_power_step(1, 100) == 25 && cat_power_step(1, 9) == 1);
    CHECK(cat_power_step(1, 60) == 15 && cat_power_step(1, 80) == 20 && cat_power_step(1, 255) == 25);
    /* 0x2E: 30 bytes, each position where the fill put it */
    static struct cat_radio_ops ops;
    ops = *kc.ops; ops.fill_params = k_params; ops.cal_get = k_cal_get; ops.cal_set = k_cal_set;
    kc.ops = &ops;
    CHECK(send1(CAT_IF_USB, 0x2E, D(0)) == 1 && sent_cmd == 0x2E && sent_dl == 30);
    for (unsigned i = 0; i < 30; i++)
        CHECK(sent_data[i] == 0x40 + i);
    cat_params_t p; uint8_t w[30];
    memset(&p, 0, sizeof p);
    p.key_mode = 2; p.tx_rx = 9; p.training = 1; p.stf = 75; p.stg = 7; p.key_speed = 22;
    p.decode = 1; p.threshold = 32; p.data_format = 1;
    CHECK(cat_params_encode(&p, w) == CAT_P_COUNT);
    CHECK(w[CAT_P_KEY_MODE] == 2 && w[CAT_P_DELAY] == 9 && w[CAT_P_TRAINING] == 1
          && w[CAT_P_STF] == 75 && w[CAT_P_STG] == 7 && w[CAT_P_SPEED] == 22
          && w[CAT_P_DECODE] == 1 && w[CAT_P_THRESH] == 32 && w[CAT_P_33] == 1);
    /* 0x55-0x64: get (d0 0) and set (d0 != 0) per id; 0x60-0x62 carry + 100 */
    static const struct { uint8_t cmd, id; int off; } cal[] = {
        { 0x55, 8, 0 }, { 0x56, 1, 0 }, { 0x57, 9, 0 }, { 0x58, 2, 0 }, { 0x59, 4, 0 },
        { 0x60, 3, 100 }, { 0x61, 7, 100 }, { 0x62, 5, 100 }, { 0x63, 6, 0 }, { 0x64, 10, 0 },
    };
    for (unsigned i = 0; i < sizeof cal / sizeof cal[0]; i++) {
        CHECK(cat_cal_id(cal[i].cmd) == cal[i].id && cat_cal_offset(cal[i].cmd) == cal[i].off);
        cal_vals[cal[i].id] = 20; cal_sets = 0;
        CHECK(send1(CAT_IF_USB, cal[i].cmd, D(0, 99)) == 1 && sent_cmd == cal[i].cmd && sent_dl == 2
              && sent_data[0] == 0 && sent_data[1] == 20 + cal[i].off && cal_sets == 0);
        CHECK(send1(CAT_IF_USB, cal[i].cmd, D(3, 150)) == 1 && sent_cmd == cal[i].cmd && sent_dl == 2
              && sent_data[0] == 1 && sent_data[1] == 150 && cal_sets == 1 && cal_last_id == cal[i].id
              && cal_vals[cal[i].id] == 150 - cal[i].off);
    }
    /* a set replies with the byte sent, not the value the hook kept (as the stock) */
    ops.cal_set = k_cal_set_clamp;
    CHECK(send1(CAT_IF_USB, 0x63, D(1, 250)) == 1 && sent_data[0] == 1 && sent_data[1] == 250
          && cal_vals[6] == 0);
    ops.cal_set = k_cal_set;
    CHECK(cat_cal_id(0x5A) == -1 && cat_cal_id(0x54) == -1 && cat_cal_id(0x65) == -1);
    CHECK(send1(CAT_IF_USB, 0x5A, D(1, 2)) == 1 && is_echo());   /* not one: echo */
    ops.cal_get = NULL;
    CHECK(send1(CAT_IF_USB, 0x56, D(0)) == 0);                    /* no hook: no reply */
    /* d17: mV / 100, truncated as the stock */
    cat_status_t s; uint8_t o[27];
    memset(&s, 0, sizeof s);
    s.voltage_mv = 1299; cat_status_encode(&s, o); CHECK(o[17] == 12);
    s.voltage_mv = 1350; cat_status_encode(&s, o); CHECK(o[17] == 13);
    s.voltage_mv = 13899; cat_status_encode(&s, o); CHECK(o[17] == 138);
}

/* -- 0x39 spectrum reply, 0x22 span, 0x44 channel summary -- */
static uint8_t ramp[CAT_SPEC_POINTS]; static bool spec_have;
static bool k_spec(uint8_t out[512]) { if (spec_have) memcpy(out, ramp, 512); return spec_have; }
static uint16_t ref_crc(const uint8_t *b, size_t n)   /* CCITT-FALSE, bit by bit */
{
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        c ^= (uint16_t)(b[i] << 8);
        for (int k = 0; k < 8; k++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}
static void t_spectrum_reply(void)
{
    for (int i = 0; i < 512; i++) ramp[i] = (uint8_t)(i / 2);
    uint8_t f[CAT_SPEC_USB_FRAME];
    CHECK(cat_spectrum_frame(CAT_IF_USB, ramp, f) == 520);
    CHECK(f[0] == 0xA5 && f[1] == 0xA5 && f[2] == 0xA5 && f[3] == 0xA5 && f[4] == 0 && f[5] == 0x39);
    bool same = true;
    for (int i = 0; i < 512; i++) same = same && f[6 + i] == (uint8_t)(i / 2);
    CHECK(same);
    uint16_t crc = ref_crc(&f[4], 514);
    CHECK(f[518] == (crc >> 8) && f[519] == (crc & 0xFF));
    CHECK(cat_spectrum_frame(CAT_IF_RS232, ramp, f) == 520 && f[0] == 0xA5);
    CHECK(cat_spectrum_frame(CAT_IF_BT, ramp, f) == 84);
    CHECK(f[0] == 0x7E && f[1] == 0x7E && f[2] == 0x7E && f[3] == 0x7E);
    CHECK(f[4] == 0 && f[5] == 3);                 /* points 0, 1: v[0], v[6]   */
    CHECK(f[4 + 40] == 128);                       /* point 40: v[256]          */
    CHECK(f[4 + 78] == 249 && f[4 + 79] == 252);   /* 78: v[499]; 79: v[505]    */

    k_reset();
    static struct cat_radio_ops so;
    so = *kc.ops;
    cat_ctx_init(&kc, &so, my_send);
    CHECK(send1(CAT_IF_USB, CAT_SPECTRUM_REQ, NULL, 0) == 0);   /* no callback  */
    so.spectrum_read = k_spec; spec_have = false;
    CHECK(send1(CAT_IF_USB, CAT_SPECTRUM_REQ, NULL, 0) == 0);   /* none yet     */
    spec_have = true;
    CHECK(send1(CAT_IF_USB, CAT_SPECTRUM_REQ, NULL, 0) == 1);
    CHECK(sent_if == CAT_IF_USB && sent_len == 520 && sent_raw[5] == 0x39 && sent_raw[6 + 511] == 255);
    CHECK(send1(CAT_IF_BT, CAT_SPECTRUM_REQ, D(0x01)) == 1); /* data ignored */
    CHECK(sent_if == CAT_IF_BT && sent_len == 84 && sent_raw[0] == 0x7E);
    k.keyed = true;                                /* the stock checks no TX    */
    CHECK(send1(CAT_IF_RS232, CAT_SPECTRUM_REQ, NULL, 0) == 1 && sent_len == 520);
    k.keyed = false;

    uint8_t v[512]; memcpy(v, ramp, 512);          /* full span: carrier at 128 */
    cat_spectrum_centre(v, 128, 256);
    CHECK(v[256] == 64 && v[0] == 192 && v[511] == 191);
    CHECK(v[383] == 128 && v[384] == 128 && v[385] == 128 && v[386] == 129 && v[382] == 127);
    memcpy(v, ramp, 512); cat_spectrum_centre(v, 256, 256);   /* centred: DC only */
    CHECK(v[0] == 0 && v[100] == 50 && v[255] == 128 && v[256] == 128 && v[257] == 128 && v[258] == 129);

    static const uint32_t span[6] = { 48000, 24000, 12000, 6000, 3000, 1500 };
    for (uint8_t c = 0; c < 6; c++) {
        CHECK(cat_span_hz(c) == span[c]);
        k.lvl_calls = 0;
        send1(CAT_IF_USB, CAT_SPAN, &c, 1);
        CHECK(k.lvl_calls == 1 && k.lvl_cmd == CAT_SPAN && k.lvl == c && is_echo());
    }
    CHECK(cat_span_hz(6) == 0);
    send1(CAT_IF_USB, CAT_SPAN, D(9)); CHECK(k.lvl == 5);

    memset(&store_cell, 0, sizeof store_cell);
    struct chan_backend be = { be_load, be_store, be_band, NULL, NULL, NULL };
    chan_init(&be);
    uint8_t w[32] = {0, 42, CAT_M_NFM, CAT_M_USB, 0x08, 0xAF, 0x2E, 0xC0, 0x08, 0xA9, 0x9E, 0xC0, 9, 9};
    memcpy(&w[14], "RPT-1", 5);
    CHECK(chan_write_wire(42, w) == 0);
    CHECK(send1(CAT_IF_USB, 0x44, D(0x00, 0x2A)) == 0);        /* no hook       */
    so.chan_summary = chan_summary_wire;
    CHECK(send1(CAT_IF_USB, 0x44, D(0x00, 0x2A)) == 1);
    /* cat-hop: the stock sends the DMR fields (+0x4C-0x65), never the frequencies or mode */
    static const uint8_t want[26] = { 0, 42 };
    CHECK(sent_cmd == 0x44 && sent_raw[4] == 0x1D && sent_dl == 26 && memcmp(sent_data, want, 26) == 0);
    CHECK(send1(CAT_IF_USB, 0x44, D(0x03, 0xE8)) == 1 && sent_data[0] == 0x03 && sent_data[1] == 0xE7);
    CHECK(send1(CAT_IF_USB, 0x44, D(0xFF, 0xFF)) == 1 && sent_data[0] == 0x03 && sent_data[1] == 0xE7);
    CHECK(send1(CAT_IF_USB, 0x44, D(0x03, 0xE7)) == 1 && sent_data[1] == 0xE7 && sent_data[6] == 0);
    CHECK(send1(CAT_IF_USB, 0x44, D(0x00)) == 0);              /* short          */
}

/* tx-vu: a CAT mode set applies LSB and USB on any frequency; the others as the radio's enable says */
static void t_cat_mode(void)
{
    CHECK(cat_mode_applies(CAT_M_USB, 0) == 1 && cat_mode_applies(CAT_M_LSB, 0) == 1);
    CHECK(cat_mode_applies(CAT_M_USB, 1) == 1);
    /* cat-modes (tx-review-7 item 4): AM applies with UHSDR's AM enable off, its default */
    CHECK(cat_mode_applies(CAT_M_AM, 1) == 1 && cat_mode_applies(CAT_M_CWR, 1) == 1);
    /* mode-hidden-cat (the owner, 22 Dec 2026): CW and DIGI hidden from the Mode key still apply */
    CHECK(cat_mode_applies(CAT_M_CWR, 0) == 1 && cat_mode_applies(CAT_M_DIGI, 0) == 1);
    CHECK(cat_mode_applies(CAT_M_AM, 0) == 1 && cat_mode_applies(CAT_M_DIGI, 0) == 1);
    /* tx-vu-2: NFM at 7.165 MHz with "FM on Mode" off (its default): applies; without the FM path, not */
    CHECK(cat_mode_applies(CAT_M_NFM, 1) == 1 && cat_mode_applies(CAT_M_NFM, 1) == 1);
    CHECK(cat_mode_applies(CAT_M_NFM, 0) == 0 && cat_mode_applies(CAT_M_NFM, 0) == 0);
}

/* tx-vu-2 (tx-review-6 finding 1): a 0x0A while keyed changes nothing; the echo still goes */
static int km_calls; static uint8_t km_a;
static void k_mode(uint8_t a, uint8_t b) { (void)b; km_calls++; km_a = a; }
static void t_cat_mode_keyed(void)
{
    static const struct { uint32_t hz; uint8_t before, keyed; txp_mode_t m; } row[] = {
        { 14200000u, CAT_M_USB, CAT_M_CWR, TXP_MODE_USB },   /* CW on the key-up's carrier     */
        { 28500000u, CAT_M_AM,  CAT_M_NFM, TXP_MODE_AM },    /* FM above 17 MHz on the IF path */
        {  7299000u, CAT_M_LSB, CAT_M_USB, TXP_MODE_LSB },   /* USB past 7.3 MHz, the row's edge */
    };
    for (unsigned i = 0; i < sizeof row / sizeof row[0]; i++) {
        k_reset();
        static struct cat_radio_ops mops;
        mops = *kc.ops; mops.set_mode = k_mode; kc.ops = &mops;
        km_calls = 0;
        k.tx_hz = row[i].hz; k_txm = row[i].m;
        CHECK(send1(CAT_IF_USB, CAT_SET_MODE, D(row[i].before, row[i].before)) == 1 && km_calls == 1);
        CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.keyed);
        CHECK(send1(CAT_IF_USB, CAT_SET_MODE, D(row[i].keyed, row[i].keyed)) == 1 && is_echo());
        CHECK(km_calls == 1 && km_a == row[i].before);
        CHECK(send1(CAT_IF_USB, CAT_PTT, D(1)) == 1 && !k.keyed);
        CHECK(send1(CAT_IF_USB, CAT_SET_MODE, D(row[i].keyed, row[i].keyed)) == 1 && km_calls == 2);
    }
    k_txm = TXP_MODE_USB;
}

/* tx-review-7 finding 1: a VFO swap (0x1B) or a split change (0x1C) while keyed would change
 * the mode or the TX frequency with no TX check; both are ignored in TX, echo kept */
static int kv_calls, ks_calls; static bool kv_b;
static void k_vfo(bool b)    { kv_calls++; kv_b = b; }
static void k_split(bool on) { (void)on; ks_calls++; }
static int kf_calls;
static void k_freq(uint32_t a, uint32_t b) { (void)a; (void)b; kf_calls++; }
static void t_cat_vfo_keyed(void)
{
    static const struct { uint32_t hz; uint8_t a, b; txp_mode_t m; } row[] = {
        { 28500000u, CAT_M_AM,  CAT_M_NFM, TXP_MODE_AM },    /* FM on the IF path, 58 skipped */
        { 14200000u, CAT_M_USB, CAT_M_CWR, TXP_MODE_USB },   /* CW on the USB key-up's carrier */
    };
    for (unsigned i = 0; i < sizeof row / sizeof row[0]; i++) {
        k_reset();
        static struct cat_radio_ops mops;
        mops = *kc.ops; mops.set_mode = k_mode; mops.select_vfo = k_vfo; mops.set_split = k_split;
        mops.set_freq = k_freq;
        kc.ops = &mops;
        km_calls = kv_calls = ks_calls = 0;
        k.tx_hz = row[i].hz; k_txm = row[i].m;
        const uint8_t f[8] = { row[i].hz >> 24, row[i].hz >> 16, row[i].hz >> 8, row[i].hz,
                               row[i].hz >> 24, row[i].hz >> 16, row[i].hz >> 8, row[i].hz };
        CHECK(send1(CAT_IF_USB, CAT_SET_FREQ, f, 8) == 1);          /* A = B */
        CHECK(send1(CAT_IF_USB, CAT_SET_MODE, D(row[i].a, row[i].b)) == 1 && km_calls == 1);
        CHECK(send1(CAT_IF_USB, CAT_PTT, D(0)) == 1 && k.keyed);
        CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(1)) == 1 && is_echo() && kv_calls == 0);
        kf_calls = 0;                                               /* review-fixes: 0x09 too */
        CHECK(send1(CAT_IF_USB, CAT_SET_FREQ, f, 8) == 1 && is_echo() && kf_calls == 0);
        CHECK(send1(CAT_IF_USB, CAT_SPLIT, D(1)) == 1 && is_echo() && ks_calls == 0);
        CHECK(send1(CAT_IF_USB, CAT_PTT, D(1)) == 1 && !k.keyed);
        CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(1)) == 1 && kv_calls == 1 && kv_b);
        CHECK(send1(CAT_IF_USB, CAT_SPLIT, D(1)) == 1 && ks_calls == 1);
        CHECK(send1(CAT_IF_USB, CAT_SET_FREQ, f, 8) == 1 && kf_calls == 1);
    }
    k_txm = TXP_MODE_USB;
}

/* cat-fill: 0x0B's d14-d23 from live values (stock builder 0x08052fb8), the controls'
 * mapping, 0x1B's A=B and 0x52's clock with the stock's clamps */
static int cf_copy, cf_sel = -1, cf_clock_n, cf_lcmd = -1;
static int32_t cf_lv;
static uint8_t cf_clock[6];
static bool cf_tx;
static int cf_off, cf_copy_echoed, cf_off_echoed;
static void cf_vfo_copy(void) { cf_copy++; cf_copy_echoed = is_echo(); }   /* cat-fill-2: echo first */
static int cf_asleep = -1;
static void cf_sleep(int on) { cf_off++; cf_asleep = on; cf_off_echoed = is_echo(); }
static void cf_select(bool b) { cf_sel = b; }
static int cf_busy;
static int cf_ab_busy(uint8_t d0) { (void)d0; return cf_busy; }   /* recall-keyed-17 */
static void cf_set_clock(const uint8_t t[6]) { memcpy(cf_clock, t, 6); cf_clock_n++; }
static bool cf_in_tx(void) { return cf_tx; }
static void cf_level(uint8_t cmd, int32_t v) { cf_lcmd = cmd; cf_lv = v; }
static int cf_cmode = -1, cf_cmode_n;
static void cf_chan_mode(uint8_t m) { cf_cmode = m; cf_cmode_n++; }
static int cf_spec = -1, cf_spec_n;
static void cf_spec_type(uint8_t t) { cf_spec = t; cf_spec_n++; }
static int cf_hop = -1, cf_hop_n;
static void cf_hop_set(uint8_t on) { cf_hop = on; cf_hop_n++; }
static void t_cat_fill(void)
{
    cat_status_t s;
    memset(&s, 0, sizeof s);
    cat_live_t l = { .tx = false, .xit = -3, .filter_path = 300, .span_code = 1, .volt_10mv = 1386,
                     .h = 13, .m = 5, .s = 59, .top = 21, .btm = 9, .meter_kind = 2 };
    uint8_t o[27];
    cat_status_live(&s, &l);
    CHECK(cat_status_encode(&s, o) >= 24);
    CHECK(o[12] == 0 && o[14] == 57);       /* NR, NB off; XIT - 3 steps + 60 */
    CHECK(o[15] == (300 & 0xFF));           /* the filter path's low byte */
    CHECK(o[16] == 4);                      /* 5 - span code 1 */
    CHECK(o[17] == 138);                    /* 13.86 V: 1386 x 10 mV / 10, truncated */
    CHECK(o[18] == 13 && o[19] == 5 && o[20] == 59);
    CHECK(o[22] == 21);                     /* RX: the S-meter count, bit 7 clear */
    CHECK(o[23] == ((2 << 6) | 9));         /* ALC, the lower meter's value */
    l.nb = true; cat_status_live(&s, &l); cat_status_encode(&s, o); CHECK(o[12] == 2);
    l.nr = true; cat_status_live(&s, &l); cat_status_encode(&s, o); CHECK(o[12] == 1);   /* NR first */
    l.tx = true; l.top = 0x95; l.btm = 0x7F; l.xit = 99; l.span_code = 9;
    cat_status_live(&s, &l);
    cat_status_encode(&s, o);
    CHECK(o[22] == (0x80 | 0x15) && o[23] == ((2 << 6) | 0x3F) && o[14] == 120 && o[16] == 0);

    struct cat_ctl_set m[3];
    CHECK(cat_ctl_map(CAT_COMPRESSION, 0, m) == 1 && m[0].ctl == CAT_CTL_COMP && m[0].v == -1);
    CHECK(cat_ctl_map(CAT_COMPRESSION, 14, m) == 1 && m[0].v == 13);
    CHECK(cat_ctl_map(CAT_FILTER, 40, m) == 1 && m[0].ctl == CAT_CTL_FILTER && m[0].v == 40);
    CHECK(cat_ctl_map(CAT_NR, 1, m) == 1 && m[0].ctl == CAT_CTL_NR && m[0].v == 1);
    CHECK(cat_ctl_map(CAT_NB, 0, m) == 1 && m[0].ctl == CAT_CTL_NB && m[0].v == 0);
    CHECK(cat_ctl_map(CAT_SPEC_RATE, 1, m) == 1 && m[0].ctl == CAT_CTL_SPEC_SPEED && m[0].v == 30);
    CHECK(cat_ctl_map(CAT_SPEC_RATE, 31, m) == 1 && m[0].v == 0);   /* cat-fill-2: off */
    /* rx-fixes: 0x23 and 0x24 read back in 0x2E as the stock does. The stock's 0x23 (0x08058258) stores
     * 21 - clamp(d0, 1, 20) and its 0x24 (0x0805829c) 31 - clamp(d0, 1, 30); 0x2E reports 21 - and 31 -
     * the stored byte (bw-cat-trace.md:32), so both read back the clamped d0. Ours: 0x24 d0 31 is off. */
    for (int d = 0; d <= 22; d++) {
        uint8_t want = (uint8_t)(d < 1 ? 1 : d > 20 ? 20 : d);
        CHECK(cat_ref_level(d) == want && cat_p_ref(cat_ref_level(d)) == want);
    }
    for (int d = 0; d <= 33; d++) {
        uint8_t want = (uint8_t)(d == 31 ? 31 : d < 1 ? 1 : d > 30 ? 30 : d);
        CHECK(cat_ctl_map(CAT_SPEC_RATE, d, m) == 1 && m[0].v >= 0 && m[0].v <= 30
              && cat_p_spec_speed((uint8_t)m[0].v) == want);
    }
    CHECK(cat_spec_speed(31) == 0 && cat_p_spec_speed(0) == 31);    /* off reads 31, as set */
    CHECK(cat_spec_speed(32) == 1 && cat_p_spec_speed(1) == 30);    /* the stock's clamp to 30 */
    /* r6-speed-2 (through rx-fixes' cat_p_spec_speed): 0x2E byte 16 reads off as 31, so a read written back by 0x24 keeps it off */
    CHECK(cat_p_spec_speed(0) == 31 && cat_p_spec_speed(1) == 30 && cat_p_spec_speed(30) == 1);
    for (int32_t s = 0; s <= 30; s++)
        CHECK(cat_ctl_map(CAT_SPEC_RATE, cat_p_spec_speed(s), m) == 1 && m[0].v == s);
    /* cat-fill-2: the stock's power bar, W x 16 (range 0) or x 70 (range 1), truncated, at most 127 */
    CHECK(cat_po_bar(0, 1.0f) == 16 && cat_po_bar(0, 2.5f) == 40 && cat_po_bar(0, 7.9f) == 126);
    CHECK(cat_po_bar(0, 0.06f) == 0 && cat_po_bar(0, 8.0f) == 127 && cat_po_bar(0, 20.0f) == 127);
    CHECK(cat_po_bar(1, 1.0f) == 70 && cat_po_bar(1, 0.5f) == 35 && cat_po_bar(1, 2.0f) == 127);
    CHECK(cat_po_bar(0, -1.0f) == 0 && cat_po_bar(1, 0.0f) == 0);
    /* meter-fit-2: from the shown watts (curve watts): 8 W and 20 W far from full, full only from about 112 W */
    CHECK(cat_po_bar_w(0, 8.0f) == 9 && cat_po_bar_w(0, 20.0f) == 22 && cat_po_bar_w(0, 0.01f) == 0);
    CHECK(cat_po_bar_w(0, 111.0f) == 125 && cat_po_bar_w(0, 113.0f) == 127 && cat_po_bar_w(1, 5.0f) == 34);
    CHECK(cat_ctl_map(CAT_XIT, -7, m) == 1 && m[0].ctl == CAT_CTL_XIT && m[0].v == -7);
    CHECK(cat_ctl_map(CAT_ATU, 1, m) == 1 && m[0].ctl == CAT_CTL_TUNE && m[0].v == 0);
    CHECK(cat_ctl_map(CAT_ATU, 2, m) == 1 && m[0].ctl == CAT_CTL_TUNE && m[0].v == 1);
    CHECK(cat_ctl_map(CAT_CTCSS, 5 | (7 << 8) | (1 << 16), m) == 3 && m[0].ctl == CAT_CTL_TONE_TX
          && m[0].v == 5 && m[1].ctl == CAT_CTL_TONE_RX && m[1].v == 7
          && m[2].ctl == CAT_CTL_TONE_BURST && m[2].v == 1);
    CHECK(cat_ctl_map(CAT_REF_LEVEL, 5, m) == 0);

    static struct cat_radio_ops fo;
    memset(&fo, 0, sizeof fo);
    fo.vfo_copy = cf_vfo_copy; fo.select_vfo = cf_select; fo.vfo_ab_busy = cf_ab_busy; fo.set_clock = cf_set_clock;
    fo.in_tx = cf_in_tx; fo.set_level = cf_level; fo.sleep = cf_sleep;
    fo.chan_mode = cf_chan_mode;
    fo.spec_type = cf_spec_type;
    fo.hop_set = cf_hop_set;
    cat_ctx_init(&kc, &fo, my_send);
    CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(2)) == 1 && is_echo() && cf_copy == 1 && cf_sel == -1);
    CHECK(cf_copy_echoed);                  /* cat-fill-2: the echo is out before the copy */
    CHECK(send1(CAT_IF_USB, CAT_POWER, D(0)) == 1 && is_echo() && cf_off == 1 && cf_asleep == 1 && cf_off_echoed);
    CHECK(send1(CAT_IF_USB, CAT_POWER, D(0)) == 1 && cf_asleep == 1);   /* stock-gaps: off twice is off, not a turn-over */
    CHECK(send1(CAT_IF_USB, CAT_POWER, D(1)) == 1 && is_echo() && cf_off == 3 && cf_asleep == 0);
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(31)) == 1 && cf_lcmd == CAT_SPEC_RATE && cf_lv == 31);
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(32)) == 1 && cf_lv == 30);   /* r6-speed: the stock's clamp, */
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(40)) == 1 && cf_lv == 30);   /* not off                      */
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(0)) == 1 && cf_lv == 1);
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(1)) == 1 && cf_lv == 1);   /* r6-speed-2: the edges */
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(30)) == 1 && cf_lv == 30);
    CHECK(send1(CAT_IF_USB, CAT_SPEC_RATE, D(255)) == 1 && cf_lv == 30);
    CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(1)) == 1 && cf_sel == 1 && cf_copy == 1);
    cf_busy = 1;                            /* recall-keyed-17: a swap or A=B refused: no reply, nothing done */
    CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(0)) == 0 && cf_sel == 1);
    CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(2)) == 0 && cf_copy == 1);
    cf_busy = 0;
    cf_tx = true;
    CHECK(send1(CAT_IF_USB, CAT_VFO_AB, D(2)) == 1 && cf_copy == 1);   /* never in TX */
    cf_tx = false;
    CHECK(send1(CAT_IF_USB, 0x52, D(26, 13, 40, 24, 60, 7)) == 1 && is_echo() && cf_clock_n == 1);
    CHECK(cf_clock[0] == 26 && cf_clock[1] == 12 && cf_clock[2] == 31 && cf_clock[3] == 23
          && cf_clock[4] == 59 && cf_clock[5] == 7);
    CHECK(send1(CAT_IF_USB, 0x52, D(0, 0, 0, 0, 0, 0)) == 1 && cf_clock[1] == 1 && cf_clock[2] == 1);
    CHECK(send1(CAT_IF_USB, 0x52, D(1, 2, 3)) == 1 && cf_clock_n == 2);   /* short: echo only */
    CHECK(send1(CAT_IF_USB, CAT_FILTER, D(88)) == 1 && cf_lcmd == CAT_FILTER && cf_lv == 87);
    CHECK(send1(CAT_IF_USB, CAT_FILTER, D(0)) == 1 && cf_lv == 1);
    CHECK(send1(CAT_IF_USB, CAT_XIT, D(53)) == 1 && cf_lcmd == CAT_XIT && cf_lv == -7);
    /* cat-unknown: 0x42, VFO (0) or channel (1) mode; 2 and up, and TX: nothing; always an echo */
    CHECK(send1(CAT_IF_USB, 0x42, D(1)) == 1 && is_echo() && cf_cmode == 1 && cf_cmode_n == 1);
    CHECK(send1(CAT_IF_USB, 0x42, D(0)) == 1 && is_echo() && cf_cmode == 0 && cf_cmode_n == 2);
    CHECK(send1(CAT_IF_USB, 0x42, D(2)) == 1 && is_echo() && cf_cmode_n == 2);
    cf_tx = true;
    CHECK(send1(CAT_IF_USB, 0x42, D(1)) == 1 && is_echo() && cf_cmode_n == 2);
    cf_tx = false;
    /* cat25-regionx: 0x25, the stock's Spectrum Type: 0 both, 1 scope, 2 waterfall; 3 (off) and up nothing;
     * TX too; always an echo, and nothing else (0x42's mode switch untouched) */
    const int cm25 = cf_cmode_n;
    CHECK(send1(CAT_IF_USB, 0x25, D(1)) == 1 && is_echo() && cf_spec == 1 && cf_spec_n == 1);
    CHECK(send1(CAT_IF_USB, 0x25, D(2)) == 1 && is_echo() && cf_spec == 2 && cf_spec_n == 2);
    CHECK(send1(CAT_IF_USB, 0x25, D(0)) == 1 && is_echo() && cf_spec == 0 && cf_spec_n == 3);
    CHECK(send1(CAT_IF_USB, 0x25, D(3)) == 1 && is_echo() && cf_spec_n == 3);
    CHECK(send1(CAT_IF_USB, 0x25, D(0xff)) == 1 && is_echo() && cf_spec_n == 3);
    cf_tx = true;
    CHECK(send1(CAT_IF_USB, 0x25, D(1)) == 1 && is_echo() && cf_spec == 1 && cf_spec_n == 4);
    cf_tx = false;
    CHECK(cf_cmode_n == cm25);
    /* cat-hop: 0x49, d0 nonzero hopping on, zero off; d1-d4 ignored; on refused in TX, off not */
    CHECK(send1(CAT_IF_USB, 0x49, D(0x80, 0x03, 0xE8, 1, 2)) == 1 && is_echo() && cf_hop == 1 && cf_hop_n == 1);
    CHECK(send1(CAT_IF_USB, 0x49, D(0, 0, 0)) == 1 && is_echo() && cf_hop == 0 && cf_hop_n == 2);
    CHECK(send1(CAT_IF_USB, 0x49, D(1)) == 1 && is_echo() && cf_hop == 1 && cf_hop_n == 3);
    cf_tx = true;
    CHECK(send1(CAT_IF_USB, 0x49, D(1, 0x00, 0x05)) == 1 && is_echo() && cf_hop == 1 && cf_hop_n == 3);
    CHECK(send1(CAT_IF_USB, 0x49, D(0)) == 1 && is_echo() && cf_hop == 0 && cf_hop_n == 4);
    cf_tx = false;
    fo.hop_set = NULL;
    CHECK(send1(CAT_IF_USB, 0x49, D(1)) == 1 && is_echo() && cf_hop_n == 4);   /* no hook: echo only */
}

/* -- cat-idle: the parser's idle drop and LEN cap (cat_parser_feed_at) -- */
/* feeds b at *t, *t + step, ...; counts good status polls, and other frames in *bad */
static int idle_feed(cat_parser_t *p, const uint8_t *b, size_t n, uint32_t *t, uint32_t step, int *bad)
{
    int good = 0;
    cat_frame_t fr;
    for (size_t i = 0; i < n; i++, *t += step)
        if (cat_parser_feed_at(p, b[i], *t, &fr)) {
            if (fr.crc_ok && fr.cmd == CAT_STATUS && fr.data_len == 0) good++;
            else (*bad)++;
        }
    return good;
}
static uint32_t idle_clock;
static uint32_t idle_now(void) { return idle_clock; }

static void t_idle(void)
{
    uint8_t poll[CAT_MAX_FRAME];
    const size_t np = cat_frame_build(poll, CAT_STATUS, NULL, 0);
    static const uint8_t h255[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0xFF, 0x0B };   /* usbctl L6 */
    static const uint8_t h60[]  = { 0xA5, 0xA5, 0xA5, 0xA5, 0x60, 0x0B };   /* a LEN in range */
    cat_parser_t p;
    uint32_t t = 1000;
    int bad = 0;

    /* LEN 255: no real command's, dropped at once; the next poll is answered with no gap */
    cat_parser_init(&p);
    CHECK(idle_feed(&p, h255, sizeof h255, &t, 1, &bad) == 0);
    CHECK(idle_feed(&p, poll, np, &t, 1, &bad) == 1 && bad == 0 && p.len == 0);

    /* LEN 0x60 with nothing behind it: a poll inside the gap is held, then answered
     * late at the gap with the first after it (the idle hunt, Aram's review of #225) */
    cat_parser_init(&p);
    CHECK(idle_feed(&p, h60, sizeof h60, &t, 1, &bad) == 0);
    t += 100;
    CHECK(idle_feed(&p, poll, np, &t, 1, &bad) == 0);
    t += CAT_IDLE_MS;
    CHECK(idle_feed(&p, poll, np, &t, 1, &bad) == 2 && bad == 0 && p.len == 0);

    /* a poll split across a pause just under the gap, bytes 1 ms apart (RS-232 at 9600 8N1),
     * across the clock's wrap: still parsed */
    cat_parser_init(&p);
    t = 0xFFFFFF00u;
    CHECK(idle_feed(&p, poll, 5, &t, 1, &bad) == 0);
    t += CAT_IDLE_MS - 2;                        /* the next byte comes 499 ms after the last */
    CHECK(idle_feed(&p, poll + 5, np - 5, &t, 1, &bad) == 1 && bad == 0 && p.len == 0);
    /* the same split at the gap: the first part dropped, nothing parsed */
    cat_parser_init(&p);
    CHECK(idle_feed(&p, poll, 5, &t, 1, &bad) == 0);
    t += CAT_IDLE_MS - 1;                        /* 500 ms */
    CHECK(idle_feed(&p, poll + 5, np - 5, &t, 1, &bad) == 0 && bad == 0);
    CHECK(idle_feed(&p, poll, np, &t, 1, &bad) == 1 && bad == 0);

    /* a bad CRC still drops: handed on as crc_ok false, and the next poll parses */
    uint8_t bc[CAT_MAX_FRAME];
    memcpy(bc, poll, np);
    bc[np - 1] ^= 0xFF;
    cat_parser_init(&p);
    CHECK(idle_feed(&p, bc, np, &t, 1, &bad) == 0 && bad == 1);
    CHECK(idle_feed(&p, poll, np, &t, 1, &bad) == 1 && bad == 1 && p.len == 0);

    /* a run of six A5: the frame syncs on the last four */
    static const uint8_t a5[] = { 0xA5, 0xA5 };
    cat_parser_init(&p);
    bad = 0;
    CHECK(idle_feed(&p, a5, sizeof a5, &t, 1, &bad) == 0);
    CHECK(idle_feed(&p, poll, np, &t, 1, &bad) == 1 && bad == 0);

    /* LEN CAT_MAX_LEN still waits and parses; one more is dropped */
    static uint8_t big[CAT_MAX_FRAME], d[CAT_MAX_LEN - 2];
    for (size_t i = 0; i < sizeof d; i++) d[i] = (uint8_t)i;
    size_t nb = cat_frame_build(big, 0x40, d, CAT_MAX_LEN - 3);
    cat_frame_t fr;
    bool got = false;
    cat_parser_init(&p);
    for (size_t i = 0; i < nb; i++, t++) got = cat_parser_feed_at(&p, big[i], t, &fr);
    CHECK(got && fr.crc_ok && fr.cmd == 0x40 && fr.data_len == CAT_MAX_LEN - 3 && p.len == 0);
    nb = cat_frame_build(big, 0x40, d, CAT_MAX_LEN - 2);
    int frames = 0;
    for (size_t i = 0; i < nb; i++, t++) frames += cat_parser_feed_at(&p, big[i], t, &fr);
    CHECK(frames == 0);

    /* cat_rx stamps the bytes with ops->now_ms; without one, no idle drop (as before) */
    struct cat_radio_ops ops = {0};
    ops.fill_status = op_status; ops.now_ms = idle_now;
    struct cat_ctx c;
    cat_ctx_init(&c, &ops, my_send);
    int before = sent_count;
    idle_clock = 100; cat_rx(&c, CAT_IF_BT, h60, sizeof h60);
    idle_clock = 300; cat_rx(&c, CAT_IF_BT, poll, np);
    CHECK(sent_count == before);
    idle_clock = 800; cat_rx(&c, CAT_IF_BT, poll, np);
    CHECK(sent_count == before + 2 && sent_cmd == CAT_STATUS && sent_if == CAT_IF_BT);   /* held poll too */
    ops.now_ms = NULL;
    cat_ctx_init(&c, &ops, my_send);
    before = sent_count;
    cat_rx(&c, CAT_IF_USB, h60, sizeof h60);
    cat_rx(&c, CAT_IF_USB, poll, np);
    cat_rx(&c, CAT_IF_USB, poll, np);
    CHECK(sent_count == before);
}

/* -- cat-resync: after a bad CRC the hunt goes on from the byte after its first
 * sync byte, so real frames among a false frame's bytes are still answered -- */
static void t_resync(void)
{
    uint8_t poll[CAT_MAX_FRAME];
    const size_t np = cat_frame_build(poll, CAT_STATUS, NULL, 0);
    static const uint8_t h60[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x60, 0x0B };   /* LEN 0x60: 101 bytes */

    /* a false header, then polls 10 ms apart (under CAT_IDLE_MS): the 11 polls
     * inside its 95 bytes are held, the 12th completes it, its CRC fails, and
     * all 12 are answered then; every poll after it at once */
    struct cat_radio_ops ops = {0};
    ops.fill_status = op_status; ops.now_ms = idle_now;
    struct cat_ctx c;
    cat_ctx_init(&c, &ops, my_send);
    const int before = sent_count;
    idle_clock = 5000; cat_rx(&c, CAT_IF_USB, h60, sizeof h60);
    for (int i = 1; i <= 11; i++) { idle_clock += 10; cat_rx(&c, CAT_IF_USB, poll, np); }
    CHECK(sent_count == before);
    idle_clock += 10; cat_rx(&c, CAT_IF_USB, poll, np);
    CHECK(sent_count == before + 12 && sent_cmd == CAT_STATUS && sent_if == CAT_IF_USB);
    int ok = 1;
    for (int i = 13; i <= 30; i++) {
        idle_clock += 10; cat_rx(&c, CAT_IF_USB, poll, np);
        ok &= sent_count == before + i && sent_cmd == CAT_STATUS;
    }
    CHECK(ok && c.parser[CAT_IF_USB].len == 0);

    /* the same with the polls split across the header and one byte at a time */
    cat_ctx_init(&c, &ops, my_send);
    int b2 = sent_count;
    for (size_t i = 0; i < sizeof h60; i++) { idle_clock++; cat_rx(&c, CAT_IF_BT, &h60[i], 1); }
    for (int k = 0; k < 20; k++)
        for (size_t i = 0; i < np; i++) { idle_clock++; cat_rx(&c, CAT_IF_BT, &poll[i], 1); }
    CHECK(sent_count == b2 + 20 && c.parser[CAT_IF_BT].len == 0);

    /* a bad CRC with real frames inside: a SET_FREQ and a poll in an 0x3A
     * frame's data.  The 0x3A is handed on as crc_ok false, then each inner
     * frame with its data intact while bytes still follow it */
    static const uint8_t fq[8] = { 0, 0xD6, 0xC0, 0x90, 0, 0x6B, 0xF9, 0x28 };
    uint8_t inner[2 * CAT_MAX_FRAME], outer[3 * CAT_MAX_FRAME];
    size_t ni = cat_frame_build(inner, CAT_SET_FREQ, fq, sizeof fq);
    ni += cat_frame_build(inner + ni, CAT_STATUS, NULL, 0);
    size_t no = cat_frame_build(outer, 0x3A, inner, ni);
    outer[no - 1] ^= 0x5A;
    cat_parser_t p;
    cat_parser_init(&p);
    cat_frame_t fr;
    int seen = 0, order_ok = 1;
    for (size_t i = 0; i < no; i++) {
        bool got = cat_parser_feed(&p, outer[i], &fr);
        while (got) {
            if (seen == 0)      order_ok &= fr.cmd == 0x3A && !fr.crc_ok && fr.data_len == ni;
            else if (seen == 1) order_ok &= fr.cmd == CAT_SET_FREQ && fr.crc_ok && fr.data_len == 8
                                            && memcmp(fr.data, fq, 8) == 0;
            else if (seen == 2) order_ok &= fr.cmd == CAT_STATUS && fr.crc_ok && fr.data_len == 0;
            seen++;
            got = cat_parser_next(&p, &fr);
        }
    }
    CHECK(seen == 3 && order_ok && p.len == 0);
    /* through cat_rx: the bad 0x3A unanswered, the poll answered */
    cat_ctx_init(&c, &ops, my_send);
    b2 = sent_count;
    cat_rx(&c, CAT_IF_USB, outer, no);
    CHECK(sent_count == b2 + 2 && sent_cmd == CAT_STATUS);
    /* with a good CRC the 0x3A is taken whole and its data is only data: one echo */
    no = cat_frame_build(outer, 0x3A, inner, ni);
    b2 = sent_count;
    cat_rx(&c, CAT_IF_USB, outer, no);
    CHECK(sent_count == b2 + 1 && sent_cmd == 0x3A && c.parser[CAT_IF_USB].len == 0);

    /* junk too short for a header goes at once; a lone sync byte is kept */
    cat_parser_init(&p);
    CHECK(!cat_parser_feed(&p, 0x00, &fr) && p.len == 0);
    CHECK(!cat_parser_feed(&p, 0xA5, &fr) && p.len == 1);
    CHECK(!cat_parser_feed(&p, 0x7E, &fr) && p.len == 1);   /* A5 7E: no sync run */
    CHECK(!cat_parser_next(&p, &fr) && p.len == 1);
}

/* -- cat-idle-hunt: at the idle point a false header's frames are hunted, not
 * cleared (Aram's review of #225) -- */
/* feeds b from *t, 1 ms apart, as cat_rx does (cat_parser_next to false); puts
 * each frame's cmd in cmds (0xFF a bad CRC, 0xFE a PTT that is not "off") */
static int hunt_feed(cat_parser_t *p, const uint8_t *b, size_t n, uint32_t *t, uint8_t *cmds)
{
    int k = 0;
    cat_frame_t fr;
    for (size_t i = 0; i < n; i++, (*t)++) {
        bool got = cat_parser_feed_at(p, b[i], *t, &fr);
        while (got) {
            uint8_t c = fr.crc_ok ? fr.cmd : 0xFF;
            if (c == CAT_PTT && !(fr.data_len == 1 && fr.data[0] == 1)) c = 0xFE;
            if (k < 8) cmds[k] = c;
            k++;
            got = cat_parser_next(p, &fr);
        }
    }
    return k;
}

static void t_idle_hunt(void)
{
    static const uint8_t h60[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0x60, 0x0B };   /* a LEN in range */
    static const uint8_t off[] = { 1 };                                    /* 0x07 d0 1: unkey */
    static const uint8_t junk[] = { 0x00 };
    uint8_t ptt[CAT_MAX_FRAME], poll[CAT_MAX_FRAME], s[64], cmds[8];
    const size_t nt = cat_frame_build(ptt, CAT_PTT, off, sizeof off);
    const size_t np = cat_frame_build(poll, CAT_STATUS, NULL, 0);
    cat_parser_t p;
    cat_frame_t fr;
    uint32_t t = 5000;
    size_t ns;

    /* Aram's case: LEN 0x60, a real PTT off, 500 ms quiet, one byte: the PTT off
     * is handed out at that byte, the stale rest dropped, the byte kept */
    memcpy(s, h60, sizeof h60);
    memcpy(s + sizeof h60, ptt, nt);
    ns = sizeof h60 + nt;
    cat_parser_init(&p);
    CHECK(hunt_feed(&p, s, ns, &t, cmds) == 0);
    t += CAT_IDLE_MS - 1;                        /* 500 ms after the last byte */
    CHECK(hunt_feed(&p, poll, 1, &t, cmds) == 1 && cmds[0] == CAT_PTT);
    CHECK(p.len == 1 && !p.pend);
    /* that byte began a poll: the rest of it is answered */
    CHECK(hunt_feed(&p, poll + 1, np - 1, &t, cmds) == 1 && cmds[0] == CAT_STATUS && p.len == 0);

    /* two frames behind the header and a partial third: both handed out in
     * order, the partial dropped; a junk byte after the quiet goes too */
    memcpy(s, h60, sizeof h60);
    ns = sizeof h60;
    memcpy(s + ns, ptt, nt);  ns += nt;
    memcpy(s + ns, poll, np); ns += np;
    memcpy(s + ns, poll, 5);  ns += 5;
    cat_parser_init(&p);
    CHECK(hunt_feed(&p, s, ns, &t, cmds) == 0);
    t += CAT_IDLE_MS - 1;
    CHECK(hunt_feed(&p, junk, 1, &t, cmds) == 2 && cmds[0] == CAT_PTT && cmds[1] == CAT_STATUS);
    CHECK(p.len == 0 && !p.pend);
    CHECK(hunt_feed(&p, poll, np, &t, cmds) == 1 && cmds[0] == CAT_STATUS && p.len == 0);

    /* 499 ms quiet: no idle point, the header still waits for its LEN */
    memcpy(s, h60, sizeof h60);
    memcpy(s + sizeof h60, ptt, nt);
    ns = sizeof h60 + nt;
    cat_parser_init(&p);
    CHECK(hunt_feed(&p, s, ns, &t, cmds) == 0);
    t += CAT_IDLE_MS - 2;
    CHECK(hunt_feed(&p, junk, 1, &t, cmds) == 0 && p.len == ns + 1);

    /* a caller that stops before cat_parser_next returns false: the next byte
     * ends the hunt first, so the byte after the quiet still comes before it */
    cat_parser_init(&p);
    CHECK(hunt_feed(&p, s, ns, &t, cmds) == 0);
    t += CAT_IDLE_MS - 1;
    CHECK(cat_parser_feed_at(&p, poll[0], t, &fr) && fr.cmd == CAT_PTT && fr.crc_ok && p.pend);
    t++;
    CHECK(hunt_feed(&p, poll + 1, np - 1, &t, cmds) == 1 && cmds[0] == CAT_STATUS && p.len == 0);
}

/* cat-unkey-3: the stock's PTT off found wherever it stands, against a look at the last nine bytes, over runs made of its own bytes */
static void test_off_feed(void)
{
    static const uint8_t set[] = { 0xA5, 0xA5, 0xA5, 0xA5, 0xA5, 0x04, 0x07, 0x01, 0x99, 0xEA, 0x00 };
    static const uint8_t one[1] = { 1 };
    uint8_t off[CAT_MAX_FRAME], last[9] = { 0 }, n = 0;
    CHECK(cat_frame_build(off, 0x07, one, 1) == sizeof last);
    uint32_t r = 1;
    int found = 0, wrong = 0;
    size_t in = 0;
    for (long i = 0; i < 3000000; i++) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        /* its next byte three times in four, so that whole ones and near ones come often */
        const uint8_t b = r & 0x300u ? off[in % 9u] : set[(r >> 12) % sizeof set];
        in = r & 0x300u ? in + 1u : b == 0xA5 ? 1u + (r >> 20) % 4u : 0u;
        memmove(last, last + 1, sizeof last - 1u);
        last[sizeof last - 1u] = b;
        const bool want = memcmp(last, off, sizeof last) == 0;
        found += want;
        wrong += cat_off_feed(&n, b) != want;
    }
    CHECK(wrong == 0 && found > 10000);
}

int main(void)
{
    t_crc(); t_roundtrip(); t_parser_stream(); t_spectrum();
    t_dispatch(); t_channel(); t_channel_refused(); t_status_codec(); t_status_tuner_bit(); t_identify(); t_params_codec();
    t_echo(); t_remap(); t_broadcast(); t_band(); t_replies(); t_txpolicy(); t_badcrc_port();
    t_two_ports(); t_ports();
    t_pancat(); t_hamlib(); t_cw_cat(); t_spectrum_reply(); t_cat_mode(); t_cat_mode_keyed(); t_cat_vfo_keyed();
    t_cat_fill(); t_idle(); t_resync(); t_idle_hunt();
    if (fails) { printf("%d CHECK(s) failed\n", fails); return 1; }
    test_off_feed();
    if (fails) return 1;
    printf("all firmware/cat + channel_manager self-tests passed\n");
    return 0;
}
