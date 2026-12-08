/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/musicapp: the MUSIC app's keys, the volume command per
 * module family, the route on and off through btmod, the end on each cause (the
 * screen left, a PTT press, a TX request) before the key-up's first expander write,
 * and the refusal when the route can't come out. */
#include <stdio.h>
#include <string.h>
#include "btmod.h"
#include "kissport.h"
#include "musicapp.h"
#include "uikeys.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* The module and the expanders, faked: every route write and the key-up go in one log */
static char sent[32][32]; static int nsent;
static char log_[64]; static int nlog;
static int route_fails;
static uint16_t ex[3];
static int f_send(void *u, const char *c) { (void)u; snprintf(sent[nsent++ & 31], 32, "%s", c); return 0; }
static void f_baud(void *u, uint32_t b) { (void)u; (void)b; }
static int f_route(void *u, unsigned e, uint16_t m, uint16_t v)
{
    (void)u;
    if (route_fails) return -1;
    ex[e] = (uint16_t)((ex[e] & ~m) | (v & m));
    log_[nlog++ & 63] = 'R';
    return 0;
}
static int f_check(void *u) { (void)u; return 0; }
static void f_ptt(void *u, int on) { (void)u; (void)on; }
static int f_byte(void *u, uint8_t b) { (void)u; (void)b; return 0; }
static int f_intx(void *u) { (void)u; return 0; }
static int f_kiss(void *u, uint8_t b) { (void)u; (void)b; return -1; }
static const bt_ops_t bops = { f_send, f_baud, f_route, f_check, f_ptt, f_byte, f_byte, NULL, f_intx, f_kiss };

static bt_t bt; static uint32_t now; static int owed;
static void reply(const char *s) { bt_rx(&bt, (const uint8_t *)s, (uint32_t)strlen(s), now); bt_poll(&bt, now); }
static void wait_ms(uint32_t ms) { now += ms; bt_poll(&bt, now); }
static void ready(uint8_t fam)
{
    nsent = nlog = route_fails = owed = 0; now = 0; memset(ex, 0, sizeof ex);
    bt_init(&bt, &bops, bt_model_for(6, 1), BT_VOL_DEFAULT, BT_MIC_DEFAULT, BT_MUSIC_DEFAULT, 0);
    bt_poll(&bt, now);
    if (fam == BT_FAM_A) {
        reply("QV1.2\r\n"); reply("PMR-171-BT\r\n"); reply("PMR-171-BT\r\n"); reply("OK\r\n"); reply("OK\r\n");
        reply("FFF0\r\n"); reply("FFF1\r\n"); reply("FFF2\r\n");
    } else {
        wait_ms(BT_REPLY_MS); reply("+BAUD=8\r\n"); reply("+NAMA=PMR-171-BT\r\n");
        for (int i = 0; i < 5; i++) reply("OK\r\n");
    }
    nsent = nlog = 0; memset(log_, 0, sizeof log_);
}
/* The route owner as the glue's: on while the route is in or its close is owed */
static int is_on(void *u) { (void)u; return bt.music || owed; }
static int do_close(void *u) { (void)u; owed = bt_music(&bt, 0) != 0; return owed ? -1 : 0; }
static const mu_ops_t mops = { is_on, do_close, NULL };
/* The TX request as radio_management's: MUSIC ends first; a stuck route refuses */
static uint8_t last;
static int tx_request(unsigned cause)
{
    if (mu_end(&mops, cause, &last)) return 1;
    log_[nlog++ & 63] = 'K';           /* the TX switch's first expander write */
    return 0;
}

static void test_keys(void)
{
    mu_cmd_t c = mu_key(UK_ENC, 0, 0);  CHECK(c.op == MU_OP_TOGGLE);
    c = mu_key(UK_ENC, 1, 0);           CHECK(c.op == MU_OP_NONE);   /* held: back, uiapps' */
    c = mu_key(UK_TURN, 0, -2);         CHECK(c.op == MU_OP_VOL && c.val == -2);
    c = mu_key(UK_LR, 0, 1);            CHECK(c.op == MU_OP_VOL && c.val == 1);
    c = mu_key(UK_TURN, 0, 0);          CHECK(c.op == MU_OP_NONE);
    c = mu_key(UK_NUM, 0, 3);           CHECK(c.op == MU_OP_NONE);   /* no play/pause or next: not known */
    c = mu_unpack(mu_pack(mu_key(UK_TURN, 0, -40))); CHECK(c.op == MU_OP_VOL && c.val == -15);
}

static void test_volume(void)
{
    CHECK(mu_vol_known(BT_FAM_A) && mu_vol_known(BT_FAM_B) && !mu_vol_known(BT_FAM_NONE) && !mu_vol_known(BT_FAM_PROBING));
    CHECK(mu_vol_arg(BT_FAM_A, 15) == 30 && mu_vol_arg(BT_FAM_A, 4) == 8);
    CHECK(mu_vol_arg(BT_FAM_B, 15) == 15 && mu_vol_arg(BT_FAM_B, 99) == 15);
    CHECK(mu_vol_arg(BT_FAM_NONE, 3) == MU_VOL_STOCK);
    CHECK(mu_vol_step(14, 3) == 15 && mu_vol_step(1, -4) == 0 && mu_vol_step(7, 1) == 8);
    /* the command each family takes, through btmod while MUSIC is open */
    ready(BT_FAM_B);
    CHECK(bt_music(&bt, 1) == 0);
    bt_set_music_volume(&bt, mu_vol_step(BT_MUSIC_DEFAULT, -6)); wait_ms(1);
    CHECK(nsent == 1 && !strcmp(sent[0], "AT+VOLUME9"));
    ready(BT_FAM_A);
    CHECK(bt_music(&bt, 1) == 0);
    bt_set_music_volume(&bt, 6); wait_ms(1);
    CHECK(nsent == 1 && !strcmp(sent[0], "AT+CA12"));
}

static void test_route(void)
{
    ready(BT_FAM_B);
    CHECK(bt_music(&bt, 1) == 0 && bt.music && (ex[0] & 0x4100) == 0x0100 && (ex[2] & 0x3800) == 0);
    CHECK(bt_music(&bt, 0) == 0 && !bt.music && (ex[0] & 0x4100) == 0x4000 && (ex[2] & 0x3800) == 0x1800);
}

static void test_end(void)
{
    static const unsigned causes[] = { MU_END_LEAVE, MU_END_PTT, MU_END_TX };
    for (unsigned i = 0; i < 3; i++) {
        ready(BT_FAM_B);
        CHECK(bt_music(&bt, 1) == 0);
        wait_ms(1); reply("OK\r\n"); nsent = nlog = 0; last = MU_END_NONE; memset(log_, 0, sizeof log_);
        if (causes[i] == MU_END_LEAVE)
            CHECK(mu_end(&mops, MU_END_LEAVE, &last) == 0);
        else
            CHECK(tx_request(causes[i]) == 0);
        CHECK(!bt.music && last == causes[i]);
        CHECK((ex[0] & 0x4100) == 0x4000 && (ex[2] & 0x3800) == 0x1800);   /* the route back to receive */
        /* the route's writes all come before the key-up's, none after */
        CHECK(causes[i] == MU_END_LEAVE ? !strcmp(log_, "RR") : !strcmp(log_, "RRK"));
        memset(log_, 0, sizeof log_);
        wait_ms(1);
        CHECK(nsent >= 1 && !strcmp(sent[0], "AT+DISC"));                  /* the phone told to stop */
    }
    /* MUSIC off: nothing written, the request goes on at once */
    ready(BT_FAM_B); last = MU_END_NONE;
    CHECK(tx_request(MU_END_TX) == 0 && !strcmp(log_, "K") && last == MU_END_NONE);
    memset(log_, 0, sizeof log_);
    /* a route write that fails: refused, nothing keys up, the close is owed */
    ready(BT_FAM_B);
    CHECK(bt_music(&bt, 1) == 0);
    route_fails = 1; nlog = 0;
    CHECK(tx_request(MU_END_TX) == 1 && nlog == 0 && last == MU_END_FAILED && owed);
    route_fails = 0;
    CHECK(tx_request(MU_END_PTT) == 0 && last == MU_END_PTT && !owed && (ex[0] & 0x4100) == 0x4000);
    CHECK(mu_end(NULL, MU_END_TX, &last) == 1);
}

static void test_rows(void)
{
    mu_row_t r[MU_ROWS];
    mu_screen_t in = { 1, 0, BT_FAM_B, 1, 9, MU_E_NONE, MU_END_NONE };
    CHECK(mu_rows(&in, r) == MU_ROWS);
    CHECK(!strcmp(r[0].value, "On") && !strcmp(r[1].value, "Connected") && !strcmp(r[2].value, "Family B") && !strcmp(r[3].value, "9 of 15"));
    in.on = 0; in.ended = MU_END_PTT; in.link = 0; in.family = BT_FAM_NONE;
    mu_rows(&in, r);
    CHECK(!strcmp(r[0].value, "Off: PTT pressed") && !strcmp(r[1].value, "Not connected") && !strcmp(r[2].value, "Not found") && !strcmp(r[3].value, "-"));
    in.err = MU_E_ROUTE; mu_rows(&in, r); CHECK(!strcmp(r[0].value, "No route here"));
    in.err = MU_E_TX; mu_rows(&in, r); CHECK(!strcmp(r[0].value, "Off: in TX"));
    in.err = MU_E_NONE; in.waiting = 1; mu_rows(&in, r); CHECK(!strcmp(r[0].value, "Waiting for FM"));
}

int main(void)
{
    test_keys();
    test_volume();
    test_route();
    test_end();
    test_rows();
    if (failures) { printf("test_musicapp: %d failed\n", failures); return 1; }
    printf("test_musicapp: ok\n");
    return 0;
}
