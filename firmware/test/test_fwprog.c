/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host tests for fwprog (the writer program's frame dispatch) against fake links and a fake flash. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fwprog.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint8_t flash[16 * FW_SECTOR_SIZE];
static uint32_t now;
static int f_erase(void *c, uint32_t s) { (void)c; memset(flash + s * FW_SECTOR_SIZE, 0xFF, FW_SECTOR_SIZE); return 0; }
static int f_prog(void *c, uint32_t a, const uint8_t *w) { (void)c; memcpy(flash + (a - FW_FLASH_BASE), w, FW_WORD); return 0; }
static int f_read(void *c, uint32_t a, uint8_t *d, uint32_t n) { (void)c; memcpy(d, flash + (a - FW_FLASH_BASE), n); return 0; }
static uint32_t f_now(void *c) { (void)c; return now; }

static fwp_t P;
static int pushes;
static void f_changed(void *c) { (void)c; pushes++; fwp_push_state(&P); }

/* what came back: the last message of each type on each link */
typedef struct { int n; struct oproto_msg m; uint8_t data[OPROTO_PAYLOAD_MAX]; } got_t;
static got_t got[2][256];
static struct oproto_dec rx[2];
static uint8_t cur_link;
static void on_reply(void *ctx, uint8_t type, uint8_t seq, const uint8_t *pl, uint16_t len)
{
    (void)ctx; (void)seq;
    got_t *g = &got[cur_link][type];
    CHECK(oproto_msg_decode(type, pl, len, &g->m) == OPE_OK);
    g->n++;
    if (type == OP_FLASH_DATA) { memcpy(g->data, g->m.u.flash_data.data, g->m.u.flash_data.len); g->m.u.flash_data.data = g->data; }
    if (type == OP_HELLO_ACK && g->m.u.hello_ack.name) { memcpy(g->data, g->m.u.hello_ack.name, g->m.u.hello_ack.name_len); g->m.u.hello_ack.name = g->data; }
}
static void f_send(void *ctx, uint8_t link, const uint8_t *p, size_t n)
{
    (void)ctx;
    cur_link = link;
    for (size_t i = 0; i < n; i++) oproto_dec_feed(&rx[link], p[i], now, on_reply, NULL);
}

static uint8_t frame[OPROTO_FRAME_MAX];
static void send_c(uint8_t link, const struct oproto_msg *m)
{
    size_t n = oproto_frame_msg(m, 9, frame, sizeof frame);
    CHECK(n > 0);
    now += 1;
    fwp_rx(&P, link, frame, n, now);
}

#define IMG 70000u
static uint8_t img[IMG + 32];

/* layout-11 (review 2, 4): an image in sector 9 is handed over, then a later UPDATE_BEGIN brings one past it, over an old
 * settings page and a good CHS2 header with nothing behind it. The writer goes by the hand-over, not by the header: at
 * the start, part-way through the erase, with chunks written, on Bluetooth, and in a rescue; only a store the firmware
 * had in use lets it over. */
static void t_later_begin(const fw_ops_t *ops, fw_config_t cfg)
{
    static const uint32_t mark[8] = { 0x31373150u, 0x726F7473u, 0x76636572u, 1u, 0xCEC8CEAFu, 0x8D908B8Cu, 0x899C9A8Du, 0xFFFFFFFEu };
    static uint8_t keep[16 * FW_SECTOR_SIZE];
    uint8_t *p10 = flash + 10 * FW_SECTOR_SIZE, *h = flash + 12 * FW_SECTOR_SIZE;
    memcpy(keep, flash, sizeof keep);
    for (int k = 0; k < 2 * 5; k++) {
        const int use = k & 1, when = k >> 1;            /* 0 at once; 1 in the erase; 2 receiving; 3 the link back; 4 a rescue */
        struct oproto_msg m;
        fw_begin_t b = { .size = IMG, .model = 7, .variant = 1, .chunk = 992 };
        memset(flash, 0xFF, sizeof flash);
        memset(flash + FW_SECTOR_SIZE, 0x5A, 9 * FW_SECTOR_SIZE);
        memcpy(p10, mark, 32); memset(p10 + 64, 0x5A, 4096);
        memset(h, 0x11, 32); memcpy(h, "CHS1", 4); h[14] = 0x83;
        const uint32_t c = fw_crc32(0, h, 28); memcpy(h + 28, &c, 4);
        memcpy(b.first, img, 32);
        memset(got, 0, sizeof got); oproto_dec_init(&rx[0]); oproto_dec_init(&rx[1]);
        cfg.store_in_use = (uint8_t)(use && when != 4);
        fwp_init(&P, ops, &cfg, 3900, f_send, NULL);
        if (when == 4) P.rescue = 1;
        else CHECK(fwp_start(&P, FW_LINK_USB, &b) == 0);
        memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.minor = 5; m.u.hello.max_payload = 1024;
        send_c(FW_LINK_USB, &m);
        for (int i = 0; i < (when == 1 ? 2 : when == 2 ? 100 : 0) && P.fw.state == FW_S_ERASING; i++) fw_poll(&P.fw);
        if (when == 3) { fwp_link_lost(&P, FW_LINK_USB); send_c(FW_LINK_USB, &m); }
        memset(&m, 0, sizeof m); m.type = OP_UPDATE_BEGIN;
        m.u.upd_begin.size = 9u * FW_SECTOR_SIZE + 32u; m.u.upd_begin.model = 7; m.u.upd_begin.variant = 1; m.u.upd_begin.chunk = 992;
        memcpy(m.u.upd_begin.first, img, 32);
        send_c(FW_LINK_USB, &m);
        const uint8_t st = got[0][OP_UPDATE_STATE].m.u.upd_state.state, why = got[0][OP_UPDATE_STATE].m.u.upd_state.reason;
        for (int i = 0; i < 100 && P.fw.state == FW_S_ERASING; i++) fw_poll(&P.fw);
        if (use && when != 4) CHECK(st == FW_S_ERASING && p10[0] == 0xFF);
        else CHECK(st == FW_S_REFUSED && why == FW_R_IMAGE && !memcmp(p10, mark, 32) && p10[64] == 0x5A);
    }
    memcpy(flash, keep, sizeof flash);
}

/* stock mode in the writer program: a stock handoff, the hardware check, a link's stock BEGIN, a cut write taken again */
#define STK 1369216u                                                     /* V3.7.7's padded size: to sector 11 */
static uint8_t stk[STK];
static void stk_chunks(uint32_t from, uint32_t to)
{
    struct oproto_msg m;
    for (uint32_t off = from; off < to; off += 992u) {
        uint32_t n = STK - off < 992u ? STK - off : 992u;
        memset(&m, 0, sizeof m); m.type = OP_UPDATE_CHUNK; m.u.upd_chunk.offset = off; m.u.upd_chunk.len = (uint16_t)n;
        m.u.upd_chunk.data = stk + off; m.u.upd_chunk.crc = fw_crc32(0, stk + off, n);
        send_c(FW_LINK_USB, &m);
    }
}
static int all(uint32_t from, uint32_t len, uint8_t v)
{
    for (uint32_t i = 0; i < len; i++) if (flash[from + i] != v) return 0;
    return 1;
}
static void t_stock(const fw_ops_t *ops)
{
    fw_config_t cfg;
    fw_begin_t b;
    fw_sha256_t s;
    struct oproto_msg m;
    for (uint32_t i = 0; i < STK; i++) stk[i] = (uint8_t)(i * 13u + 5u);
    stk[0] = 0x00; stk[1] = 0x00; stk[2] = 0x08; stk[3] = 0x24;           /* SP 0x24080000 */
    stk[4] = 0x01; stk[5] = 0x02; stk[6] = 0x02; stk[7] = 0x08;           /* reset 0x08020201 */
    memset(flash, 0x5A, sizeof flash);                                    /* 0 and 12-15 must keep this */
    memset(got, 0, sizeof got);
    fw_config_default(&cfg, FW_MODEL_PMR171, 0);
    cfg.floor_mv = 3300;
    fwp_init(&P, ops, &cfg, 3900, f_send, NULL);
    memset(&b, 0, sizeof b);
    b.size = STK; b.model = FW_MODEL_PMR171; b.variant = FW_NOT_STATED; b.chunk = 992; b.stock = 1; b.erase = 1;
    fw_sha256_init(&s); fw_sha256_update(&s, stk, STK); fw_sha256_final(&s, b.sha256);
    memcpy(b.first, stk, 32);

    /* before any start: the OpenPMR reach, 1-11, never 0 or 12-15 */
    for (uint32_t n = 0; n < 16; n++) CHECK(fw_hw_sector_ok(&P.fw, n) == (n >= 1 && n <= 11));
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.minor = 5; m.u.hello.max_payload = 1024;
    send_c(FW_LINK_USB, &m);
    /* a link's stock BEGIN with no stock handoff: refused (6), nothing erased */
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_BEGIN; m.u.upd_begin.size = STK; memcpy(m.u.upd_begin.sha256, b.sha256, 32);
    m.u.upd_begin.model = b.model; m.u.upd_begin.variant = b.variant; m.u.upd_begin.chunk = 992;
    memcpy(m.u.upd_begin.first, b.first, 32); m.u.upd_begin.flags = OPROTO_UPD_FLAG_STOCK;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_UPDATE_STATE].m.u.upd_state.state == FW_S_REFUSED && got[0][OP_UPDATE_STATE].m.u.upd_state.reason == FW_R_IMAGE);
    CHECK(P.fw.state == FW_S_IDLE && all(FW_SECTOR_SIZE, FW_SECTOR_SIZE, 0x5A));

    /* a listed file without the stock flag: refused (10), nothing begun */
    static const uint8_t v376[32] = { 0x6e, 0xc1, 0x0f, 0x71, 0xd1, 0x3e, 0x7a, 0xca, 0x1e, 0x2c, 0xf4, 0xc2, 0x43, 0x73, 0x63, 0x71,
        0xbb, 0x24, 0x47, 0xae, 0xe7, 0x10, 0x13, 0x44, 0x5a, 0xc9, 0xa5, 0x15, 0x6e, 0xaf, 0x92, 0x09 };
    struct oproto_msg u = m;
    u.u.upd_begin.size = 1134380u; memcpy(u.u.upd_begin.sha256, v376, 32); u.u.upd_begin.flags = 0;
    send_c(FW_LINK_USB, &u);
    CHECK(got[0][OP_UPDATE_STATE].m.u.upd_state.reason == FW_R_STOCK && P.fw.state == FW_S_IDLE);
    /* the hand-off's own start: its stock and erase flags reach the writer; a file not on the list starts nothing */
    static fw_handoff_t h;
    static fwp_t save;
    save = P;
    h.link = FW_LINK_USB; h.model = FW_MODEL_PMR171; h.image_model = FW_MODEL_PMR171; h.image_variant = FW_NOT_STATED; h.chunk = 992;
    h.image_size = 1134380u; memcpy(h.sha256, v376, 32); memcpy(h.first, stk, 32); h.stock = 1; h.erase = 1;
    CHECK(fwp_start_handoff(&P, &h) == 0 && P.fw.stock != NULL && P.fw.img.erase == 1u && P.stock_ok);
    P = save; h.erase = 0;
    CHECK(fwp_start_handoff(&P, &h) == 0 && P.fw.stock != NULL && P.fw.img.erase == 0u);
    P = save; h.sha256[0] ^= 1u;
    CHECK(fwp_start_handoff(&P, &h) == FW_R_IMAGE && P.fw.state == FW_S_IDLE);
    P = save; h.stock = 0; h.erase = 1;
    CHECK(fwp_start_handoff(&P, &h) == 0 && P.fw.stock == NULL && P.fw.img.erase == 0u);
    P = save;
    /* the screen's hints: 26 characters at most, on a wait and a failure only */
    for (uint8_t st = FW_S_IDLE; st <= FW_S_WAITING; st++)
        for (int l = 0; l < 2; l++) CHECK(!fwp_hint(st, l) || strlen(fwp_hint(st, l)) <= 26u);
    CHECK(strstr(fwp_hint(FW_S_FAILED, 0), "APP") && strstr(fwp_hint(FW_S_FAILED, 1), "STICK") && strstr(fwp_hint(FW_S_WAITING, 1), "SAME FILE") && !fwp_hint(FW_S_WAITING, 0));

    /* the stock handoff: the reach is 1-11, never 0 or 12-15 */
    CHECK(fwp_start_stock(&P, FW_LINK_USB, &b) == 0);
    for (uint32_t n = 0; n < 16; n++) CHECK(fw_hw_sector_ok(&P.fw, n) == (n >= 1 && n <= 11));
    CHECK(fw_hw_range_ok(&P.fw, FW_FLASH_BASE + 12u * FW_SECTOR_SIZE - FW_WORD, FW_WORD));
    CHECK(!fw_hw_range_ok(&P.fw, FW_FLASH_BASE + 12u * FW_SECTOR_SIZE, FW_WORD));
    CHECK(!fw_hw_range_ok(&P.fw, FW_APP_BASE - FW_WORD, FW_WORD));
    CHECK(!fw_hw_range_ok(&P.fw, FW_FLASH_BASE + 12u * FW_SECTOR_SIZE - FW_WORD, 2u * FW_WORD));
    CHECK(!fw_hw_range_ok(&P.fw, 0xFFFFFFE0u, FW_WORD));
    for (int i = 0; i < 100 && P.fw.state == FW_S_ERASING; i++) fw_poll(&P.fw);
    CHECK(P.fw.state == FW_S_RECEIVING);
    CHECK(all(10u * FW_SECTOR_SIZE, 2u * FW_SECTOR_SIZE, 0xFF));          /* 10-11 erased before data */

    /* another stock file from the link during the write: refused (6), the write goes on */
    m.u.upd_begin.sha256[0] ^= 1u;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_UPDATE_STATE].m.u.upd_state.reason == FW_R_IMAGE && P.fw.state == FW_S_RECEIVING);
    m.u.upd_begin.sha256[0] ^= 1u;

    /* half the image, then the link is cut */
    const uint32_t half = 690u * 992u;
    stk_chunks(0, half);
    CHECK(P.fw.next == half);
    fwp_link_lost(&P, FW_LINK_USB);
    /* the app comes back: HELLO, the same stock BEGIN; the writer takes it and the write runs to its end */
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.minor = 5; m.u.hello.max_payload = 1024;
    send_c(FW_LINK_USB, &m);
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_BEGIN; m.u.upd_begin.size = STK; memcpy(m.u.upd_begin.sha256, b.sha256, 32);
    m.u.upd_begin.model = b.model; m.u.upd_begin.variant = b.variant; m.u.upd_begin.chunk = 992;
    memcpy(m.u.upd_begin.first, b.first, 32); m.u.upd_begin.flags = OPROTO_UPD_FLAG_STOCK;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_UPDATE_STATE].m.u.upd_state.state != FW_S_REFUSED);
    CHECK(P.fw.stock != NULL && P.fw.img.erase == 1u);                    /* the radio's yes, not the link's flags */
    for (int i = 0; i < 100 && P.fw.state == FW_S_ERASING; i++) fw_poll(&P.fw);
    CHECK(P.fw.state == FW_S_RECEIVING);
    stk_chunks(P.fw.next, STK);
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_END;
    send_c(FW_LINK_USB, &m);
    CHECK(P.fw.state == FW_S_DONE);
    CHECK(!memcmp(flash + FW_SECTOR_SIZE, stk, STK));
    CHECK(all(FW_SECTOR_SIZE + STK, 12u * FW_SECTOR_SIZE - FW_SECTOR_SIZE - STK, 0xFF));
    CHECK(all(0, FW_SECTOR_SIZE, 0x5A) && all(12u * FW_SECTOR_SIZE, 4u * FW_SECTOR_SIZE, 0x5A));   /* 0 and 12-15 untouched */
}

/* the writer's screen, cut from fwprog_main.c with its two text helpers: which lines it draws for a state */
static struct { uint8_t state; uint32_t next; } scr = { 0xFF, 0xFFFFFFFFu };
#define shown_state scr.state
#define shown_next scr.next
static uint32_t shown_ms;
static uint8_t rescue, rescue_page;
static char lines[8][40];
static void fpl_line(int row, const char *t, uint16_t colour) { (void)colour; snprintf(lines[row], sizeof lines[row], "%s", t ? t : ""); }
static void fpl_bar(uint32_t a, uint32_t b) { (void)a; (void)b; }
static uint32_t fp_now_ms(void) { return now; }
static void show_rescue(uint8_t st) { (void)st; }
#include SHOW
static void t_screen(void)
{
    P.fw.state = FW_S_RECEIVING; now += 1000u; show();
    CHECK(!strcmp(lines[5], "DO NOT REMOVE THE BATTERY") && !lines[6][0]);
    P.fw.state = FW_S_FAILED; P.fw.reason = FW_R_FLASH; P.fw.flash_sector = 7; now += 1000u; show();
    CHECK(!strcmp(lines[3], "FAILED: FLASH SECTOR 7") && !strcmp(lines[5], "TRY AGAIN IN THE APP") && !strcmp(lines[6], "OR USE THE USB STICK"));
    P.fw.state = FW_S_WAITING; now += 1000u; show();
    CHECK(!strcmp(lines[3], "WAITING FOR THE APP") && !strcmp(lines[5], "DO NOT REMOVE THE BATTERY") && !strcmp(lines[6], "PICK THE SAME FILE IN IT"));
}

/* a file begun again after FAILED: the battery is read then, not taken from the hand-off; no reading leaves the last one */
static uint16_t volts;
static uint16_t f_supply(void *c) { (void)c; return volts; }
static void t_supply(const fw_ops_t *ops)
{
    fw_config_t cfg;
    fw_begin_t b;
    fw_sha256_t s;
    struct oproto_msg m;
    fw_config_default(&cfg, 7, 1);
    cfg.floor_mv = 3300;
    fwp_init(&P, ops, &cfg, 3900, f_send, NULL);
    P.supply = f_supply;
    memset(&b, 0, sizeof b);
    b.size = IMG; b.model = 7; b.variant = 1; b.chunk = 992;
    fw_sha256_init(&s); fw_sha256_update(&s, img, (IMG + 31u) & ~31u); fw_sha256_final(&s, b.sha256);
    memcpy(b.first, img, 32);
    CHECK(fwp_start(&P, FW_LINK_USB, &b) == 0);
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_BEGIN; m.u.upd_begin.size = IMG; memcpy(m.u.upd_begin.sha256, b.sha256, 32);
    m.u.upd_begin.model = 7; m.u.upd_begin.variant = 1; m.u.upd_begin.chunk = 992; memcpy(m.u.upd_begin.first, b.first, 32);
    const struct { uint16_t mv; int ok; } at[] = { { 3299, 0 }, { 0, 0 }, { 3300, 1 }, { 0, 1 } };
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
        P.fw.state = FW_S_FAILED; volts = at[i].mv;
        send_c(FW_LINK_USB, &m);
        const uint8_t st = got[0][OP_UPDATE_STATE].m.u.upd_state.state, why = got[0][OP_UPDATE_STATE].m.u.upd_state.reason;
        CHECK(at[i].ok ? st == FW_S_ERASING && P.fw.state == FW_S_ERASING : st == FW_S_REFUSED && why == FW_R_FLOOR && P.fw.state == FW_S_FAILED);
    }
}

int main(void)
{
    fw_ops_t ops = { f_erase, f_prog, f_read, f_now, NULL, f_changed, NULL };
    fw_config_t cfg;
    struct oproto_msg m;
    fw_begin_t b;
    uint32_t padded = (IMG + 31u) & ~31u;
    fw_sha256_t s;

    srand(7);
    for (uint32_t i = 0; i < IMG; i++) img[i] = (uint8_t)rand();
    memset(img + IMG, 0xFF, 32);
    img[0] = 0x00; img[1] = 0x00; img[2] = 0x08; img[3] = 0x24;           /* SP 0x24080000 */
    img[4] = 0x01; img[5] = 0x02; img[6] = 0x02; img[7] = 0x08;           /* reset 0x08020201 */
    memset(flash, 0xFF, sizeof flash);
    memset(flash + FW_SECTOR_SIZE, 0x5A, 3 * FW_SECTOR_SIZE);             /* an old image in 1-3 */
    oproto_dec_init(&rx[0]); oproto_dec_init(&rx[1]);

    fw_config_default(&cfg, 7, 1);
    cfg.floor_mv = 3300;
    t_later_begin(&ops, cfg);
    memset(got, 0, sizeof got); oproto_dec_init(&rx[0]); oproto_dec_init(&rx[1]); pushes = 0;
    fwp_init(&P, &ops, &cfg, 3900, f_send, NULL);

    b.size = IMG; b.model = 7; b.variant = 1; b.chunk = 992;
    fw_sha256_init(&s); fw_sha256_update(&s, img, padded); fw_sha256_final(&s, b.sha256);
    memcpy(b.first, img, 32);
    CHECK(fwp_start(&P, FW_LINK_USB, &b) == 0);

    /* HELLO on USB: HELLO_ACK (bit 28 only, "updater", control) and the state */
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.minor = 5; m.u.hello.max_payload = 1024;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_HELLO_ACK].n == 1);
    CHECK(got[0][OP_HELLO_ACK].m.u.hello_ack.caps == (OPROTO_CAP_UPDATE | OPROTO_CAP_UPD11));
    CHECK(got[0][OP_HELLO_ACK].m.u.hello_ack.access == OPA_CONTROL);
    CHECK(got[0][OP_HELLO_ACK].m.u.hello_ack.model == 7 && got[0][OP_HELLO_ACK].m.u.hello_ack.variant == 1);
    CHECK(got[0][OP_HELLO_ACK].m.u.hello_ack.name_len == 7 && !memcmp(got[0][OP_HELLO_ACK].data, "updater", 7));
    CHECK(got[0][OP_UPDATE_STATE].n >= 1);

    /* HELLO on Bluetooth: it may only watch; its chunk is busy */
    send_c(FW_LINK_BT, &m);
    CHECK(got[1][OP_HELLO_ACK].m.u.hello_ack.access == OPA_LISTEN);

    /* PING answers PONG; anything else ERROR 7 */
    memset(&m, 0, sizeof m); m.type = OP_PING; m.u.ping.token = 0x1234;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_PONG].n == 1 && got[0][OP_PONG].m.u.ping.token == 0x1234);
    m.type = OP_PONG;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_ERROR].n == 1 && got[0][OP_ERROR].m.u.error.code == OPE_BUSY && got[0][OP_ERROR].m.u.error.about_type == OP_PONG);

    /* erase */
    for (int i = 0; i < 100 && P.fw.state == FW_S_ERASING; i++) fw_poll(&P.fw);
    CHECK(P.fw.state == FW_S_RECEIVING);
    CHECK(pushes > 0 && got[1][OP_UPDATE_STATE].n > 0);

    /* chunks, the Bluetooth one first (busy) */
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_CHUNK; m.u.upd_chunk.offset = 0; m.u.upd_chunk.len = 992;
    m.u.upd_chunk.data = img; m.u.upd_chunk.crc = fw_crc32(0, img, 992);
    send_c(FW_LINK_BT, &m);
    CHECK(got[1][OP_ERROR].n == 1 && got[1][OP_ERROR].m.u.error.code == OPE_BUSY);
    m.u.upd_chunk.crc ^= 1;                                               /* a bad CRC first */
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_UPDATE_ACK].m.u.upd_ack.status == FW_A_CRC && got[0][OP_UPDATE_ACK].m.u.upd_ack.next == 0);
    int acks_ok = 1;
    for (uint32_t off = 0; off < padded; off += 992) {
        uint32_t n = padded - off < 992 ? padded - off : 992;
        m.u.upd_chunk.offset = off; m.u.upd_chunk.len = (uint16_t)n; m.u.upd_chunk.data = img + off;
        m.u.upd_chunk.crc = fw_crc32(0, img + off, n);
        send_c(FW_LINK_USB, &m);
        if (got[0][OP_UPDATE_ACK].m.u.upd_ack.status != FW_A_OK || got[0][OP_UPDATE_ACK].m.u.upd_ack.next != off + n) acks_ok = 0;
    }
    CHECK(acks_ok);

    /* FLASH_READ inside 1-11 and outside */
    memset(&m, 0, sizeof m); m.type = OP_FLASH_READ; m.u.flash_read.offset = 1024; m.u.flash_read.len = 64;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_FLASH_DATA].n == 1 && got[0][OP_FLASH_DATA].m.u.flash_data.len == 64 && !memcmp(got[0][OP_FLASH_DATA].data, img + 1024, 64));
    {   /* past sector 11: the codec refuses to frame it, and the core refuses it too */
        uint8_t buf[64];
        m.u.flash_read.offset = FW_IMAGE_MAX - 32;
        CHECK(oproto_frame_msg(&m, 9, frame, sizeof frame) == 0);
        CHECK(fw_read(&P.fw, FW_IMAGE_MAX - 32, buf, 64) != 0);
    }

    /* END: checked, vectors last, done */
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_END;
    send_c(FW_LINK_USB, &m);
    CHECK(fwp_done(&P));
    CHECK(got[0][OP_UPDATE_STATE].m.u.upd_state.state == FW_S_DONE);
    CHECK(got[1][OP_UPDATE_STATE].m.u.upd_state.state == FW_S_DONE);
    CHECK(!memcmp(flash + FW_SECTOR_SIZE, img, padded));
    CHECK(flash[FW_SECTOR_SIZE + padded] == 0xFF && flash[3 * FW_SECTOR_SIZE] == 0xFF);   /* old sectors erased */

    /* UPDATE_GET with a size: the hash of flash */
    memset(&m, 0, sizeof m); m.type = OP_UPDATE_GET; m.u.upd_get.has_size = 1; m.u.upd_get.size = padded;
    send_c(FW_LINK_BT, &m);
    CHECK(!memcmp(got[1][OP_UPDATE_STATE].m.u.upd_state.sha256, b.sha256, 32));

    /* BYE: no more pushes on that link */
    int before = got[1][OP_UPDATE_STATE].n;
    memset(&m, 0, sizeof m); m.type = OP_BYE;
    send_c(FW_LINK_BT, &m);
    fwp_push_state(&P);
    CHECK(got[1][OP_UPDATE_STATE].n == before);

    t_stock(&ops);
    t_supply(&ops);
    t_screen();
    printf("test_fwprog: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
