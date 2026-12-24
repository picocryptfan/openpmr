/* The serial update's answers in the running app (fwupdate/serupd.c): BEGIN's refusals in order, and
 * UPDATE_GET's hash spread over passes. */
#include <stdio.h>
#include <string.h>
#include "serupd.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); fails++; } } while (0)

static uint8_t img[3000];
static unsigned calls;
static const uint8_t *at(void *ctx, uint32_t off, uint32_t len) { (void)ctx; (void)len; calls++; return img + off; }

/* the writer's block from a BEGIN, field by field, over a block full of 0xEE */
static void t_handoff(void)
{
    static fw_handoff_t h;
    fw_begin_t b;
    for (unsigned i = 0; i < 32; i++) { b.sha256[i] = (uint8_t)(0x40 + i); b.first[i] = (uint8_t)(0x80 + i); }
    b.size = 1000003u; b.model = 6; b.variant = FW_NOT_STATED; b.chunk = 992;
    memset(&h, 0xEE, sizeof h);
    su_handoff_fill(&h, &b, FW_LINK_BT, 6, 0, 15120);
    CHECK(h.magic == FW_HANDOFF_MAGIC && h.version == FW_HANDOFF_VERSION && h.size == sizeof h, "handoff: magic, version, size");
    CHECK(h.link == FW_LINK_BT && h.model == 6 && h.variant == 0 && h.takeover_links == 0, "handoff: link, model, variant, no takeover");
    CHECK(h.image_size == 1000003u && !memcmp(h.sha256, b.sha256, 32) && !memcmp(h.first, b.first, 32), "handoff: size, SHA-256, first 32 bytes");
    CHECK(h.image_model == 6 && h.image_variant == FW_NOT_STATED && h.chunk == 992, "handoff: the image's model, variant, chunk");
    CHECK(h.battery_mv == 15120 && h.floor_mv == SU_FLOOR_MV, "handoff: battery and floor");
    int zero = 1;
    for (const uint8_t *p = &h.n_desc; p < (const uint8_t *)(&h + 1); p++) if (*p) zero = 0;
    CHECK(zero, "handoff: n_desc to crc zero, for Pmr171Update_Handoff");
    su_handoff_fill(&h, &b, FW_LINK_USB, 6, 0, 70000);
    CHECK(h.link == FW_LINK_USB && h.battery_mv == 0xFFFFu, "handoff: USB, the battery capped");
}

/* the confirm's Yes: the save once before the handoff (the writer, whose first erase is the update's first),
 * none in stock mode */
static char ylog[8];
static unsigned ylen;
static int y_writer, y_fail;
static void y_put(char c) { if (ylen < sizeof ylog - 1) ylog[ylen++] = c; }
static int y_ready(void *x) { (void)x; return y_writer; }
static int y_save(void *x) { (void)x; y_put('S'); return y_fail; }
static void y_saved(void *x, int ok) { (void)x; y_put(ok ? 'k' : 'f'); }
static void y_handoff(void *x) { CHECK(x == ylog, "yes: the handoff gets ctx"); y_put('H'); }
static const char *y_run(int stock, int writer, int fail)
{
    const su_yes_hooks_t k = { y_ready, y_save, y_saved, y_handoff, ylog };
    memset(ylog, 0, sizeof ylog); ylen = 0; y_writer = writer; y_fail = fail;
    su_yes(stock, &k);
    return ylog;
}
static void t_yes(void)
{
    CHECK(!strcmp(y_run(0, 1, 0), "SkH"), "yes, OpenPMR image: one save, told it saved, then the handoff");
    CHECK(!strcmp(y_run(0, 1, 1), "SfH"), "yes, a failed save: told it failed, the handoff still goes");
    CHECK(!strcmp(y_run(1, 1, 0), "H"), "yes, stock mode: no save, the handoff");
    CHECK(!strcmp(y_run(0, 0, 0), ""), "yes, no writer: no save, no handoff");
    CHECK(!strcmp(y_run(1, 0, 0), ""), "yes, no writer in stock mode: nothing");
    CHECK(FW_R_NOT_SAVED == 9 && FW_R_SHA == 8, "yes: a failed save's reason is 9, after the writer's 8");
}

int main(void)
{
    t_handoff();
    t_yes();
    for (unsigned i = 0; i < sizeof img; i++) img[i] = (uint8_t)(i * 7u + 3u);
    /* a good image: SP inside the bootloader's window, the reset vector inside sector 1-9's span */
    static uint8_t first[32];
    const uint32_t sp = FW_SP_LOW + 0x1000u, pc = FW_APP_BASE + 0x201u;
    memcpy(first, &sp, 4); memcpy(first + 4, &pc, 4);
    fw_begin_t b; memset(&b, 0, sizeof b);
    b.size = 4096; b.model = FW_NOT_STATED; b.variant = FW_NOT_STATED; b.chunk = 992; memcpy(b.first, first, 32);
    const fu_env_t ok = { 0 };
    CHECK(fw_check_image(&b, 6, 0) == 0, "the test image passes fw_check_image");
    CHECK(su_begin_why(&ok, &b, 6, 0, 15000) == 0, "a good BEGIN");
    CHECK(su_begin_why(&ok, &b, 6, 0, SU_FLOOR_MV) == 0 && SU_FLOOR_MV == 11000u, "at the floor: 11.0 V passes");
    CHECK(su_begin_why(&ok, &b, 6, 0, SU_FLOOR_MV - 1) == FW_R_FLOOR, "under the floor: 4");
    CHECK(su_begin_why(&ok, &b, 6, 0, 0) == FW_R_FLOOR, "no battery reading: 4");
    fw_begin_t x = b; x.model = 7;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_MODEL, "model mismatch: 5");
    x = b; x.variant = 1;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_MODEL, "variant mismatch: 5");
    x = b; x.model = 6; x.variant = 0;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == 0, "model and variant stated and matching");
    x = b; x.chunk = 33;
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_IMAGE, "a bad chunk size: 6");
    x = b; memset(x.first, 0xFF, 32);
    CHECK(su_begin_why(&ok, &x, 6, 0, 15000) == FW_R_IMAGE, "a blank first word: 6");
    fu_env_t e = ok; e.tx = 1;
    CHECK(su_begin_why(&e, &b, 6, 0, 15000) == FW_R_TX, "transmitting: 1");
    e = ok; e.tx_pending = 1;
    CHECK(su_begin_why(&e, &b, 6, 0, 15000) == FW_R_TX_PENDING, "a send waiting: 2");
    e = ok; e.battery_low = 1;
    CHECK(su_begin_why(&e, &b, 6, 0, 15000) == FW_R_BATTERY, "the low-battery warning: 3");
    x = b; x.model = 7; e = ok; e.tx = 1;
    CHECK(su_begin_why(&e, &x, 6, 0, 0) == FW_R_MODEL, "the image checks come first");
    CHECK(su_begin_why(&e, &b, 6, 0, 0) == FW_R_TX, "fu_why before the floor");

    /* the hash: the same as one pass, in steps of the budget */
    su_hash_t h; memset(&h, 0, sizeof h);
    uint8_t want[32], got[32];
    fw_sha256_t s; fw_sha256_init(&s); fw_sha256_update(&s, img, 2999); fw_sha256_final(&s, want);
    CHECK(su_hash_step(&h, at, NULL, 64, got) == -1, "no hash running");
    CHECK(su_hash_start(&h, FW_IMAGE_MAX + 1u) == -1 && !h.busy, "a size past sector 9");
    CHECK(su_hash_start(&h, 2999) == 0 && h.busy, "start");
    int r, passes = 0; calls = 0;
    while ((r = su_hash_step(&h, at, NULL, 1000, got)) == 0) passes++;
    CHECK(r == 1 && passes == 2 && calls == 3 && !h.busy && !memcmp(got, want, 32), "2999 bytes in three passes of 1000");
    static const uint8_t empty[4] = { 0xe3, 0xb0, 0xc4, 0x42 };   /* SHA-256 of nothing */
    CHECK(su_hash_start(&h, 0) == 0 && su_hash_step(&h, at, NULL, 1000, got) == 1 && !memcmp(got, empty, 4), "size 0: the empty hash at once");
    CHECK(SU_HASH_STEP <= 16384u, "a pass hashes at most 16 KB");

    /* held: sectors 1-9 that aren't blank, as the writer counts them */
    static uint8_t sec[9 * 256];
    memset(sec, 0xFF, sizeof sec);
    CHECK(su_held(sec, 256) == 0, "held: all blank");
    sec[0] = 0; sec[6 * 256 + 17] = 0x7F; sec[9 * 256 - 1] = 0xFE;
    CHECK(su_held(sec, 256) == ((1u << 1) | (1u << 7) | (1u << 9)), "held: sectors 1, 7 and 9 (its last byte)");

    printf("test_serupd: %s (%d failing)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
