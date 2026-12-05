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
    fwp_init(&P, &ops, &cfg, 3900, f_send, NULL);

    b.size = IMG; b.model = 7; b.variant = 1; b.chunk = 992;
    fw_sha256_init(&s); fw_sha256_update(&s, img, padded); fw_sha256_final(&s, b.sha256);
    memcpy(b.first, img, 32);
    CHECK(fwp_start(&P, FW_LINK_USB, &b) == 0);

    /* HELLO on USB: HELLO_ACK (bit 28 only, "updater", control) and the state */
    memset(&m, 0, sizeof m); m.type = OP_HELLO; m.u.hello.major = 1; m.u.hello.minor = 5; m.u.hello.max_payload = 1024;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_HELLO_ACK].n == 1);
    CHECK(got[0][OP_HELLO_ACK].m.u.hello_ack.caps == OPROTO_CAP_UPDATE);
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

    /* FLASH_READ inside 1-9 and outside */
    memset(&m, 0, sizeof m); m.type = OP_FLASH_READ; m.u.flash_read.offset = 1024; m.u.flash_read.len = 64;
    send_c(FW_LINK_USB, &m);
    CHECK(got[0][OP_FLASH_DATA].n == 1 && got[0][OP_FLASH_DATA].m.u.flash_data.len == 64 && !memcmp(got[0][OP_FLASH_DATA].data, img + 1024, 64));
    {   /* past sector 9: the codec refuses to frame it, and the core refuses it too */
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

    printf("test_fwprog: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
