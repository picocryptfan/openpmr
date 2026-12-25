/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host tests for fwwriter (the serial update's writer core) against a fake flash grown from
 * test_flash_store.c's model: 16 sectors of 128 KB in two banks (0-7, 8-15) at their real
 * addresses, 32-byte words written once and erased to 0xFF, injected erase, program and
 * read-back failures, and a power cut after any number of erases and programs. Any erase or
 * program outside sectors 1-11 is counted as a violation. */
#include "fwwriter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

#define SEC   FW_SECTOR_SIZE
#define FSIZE (16u * SEC)
#define NW    (FSIZE / 32u)
#define MODEL 0x71
#define VARIANT 2

static uint8_t fl[FSIZE], wr[NW], ecc[NW];
static const uint32_t reach = 11;   /* the fake flash's last sector */
static struct {
    long ops_left, ops, violations, word0_op;
    int dead, erase_fail_n, prog_fail_n, wrong_n, rot_after_word0, kicks, changes;
    uint32_t erase_fail_sector, prog_fail_addr, wrong_addr, rot_addr, ms;
    uint8_t seq[128];
    int nseq;
} F;

static int f_erase(void *c, uint32_t s)
{
    (void)c;
    if (s < 1 || s > reach) { F.violations++; return -1; }
    if (F.dead) return -1;
    F.ops++;
    if (F.ops_left == 0) { F.dead = 1; memset(fl + s * SEC, 0xFF, SEC / 2); memset(wr + s * SEC / 32, 0, SEC / 64); return -1; }
    if (F.ops_left > 0) F.ops_left--;
    if (F.nseq < (int)sizeof F.seq) F.seq[F.nseq++] = (uint8_t)s;
    if (F.erase_fail_n && s == F.erase_fail_sector) { F.erase_fail_n--; return -1; }
    memset(fl + s * SEC, 0xFF, SEC);
    memset(wr + s * SEC / 32, 0, SEC / 32);
    memset(ecc + s * SEC / 32, 0, SEC / 32);
    return 0;
}

static int f_program(void *c, uint32_t a, const uint8_t *w)
{
    (void)c;
    uint32_t s = (a - FW_FLASH_BASE) / SEC;
    if (a < FW_FLASH_BASE || a >= FW_FLASH_BASE + FSIZE || s < 1 || s > reach) { F.violations++; return -1; }
    if (F.dead || (a & 31)) return -1;
    uint32_t i = a - FW_FLASH_BASE, n = i / 32;
    F.ops++;
    if (a == FW_APP_BASE) F.word0_op = F.ops - 1;
    if (F.ops_left == 0) { F.dead = 1; fl[i] ^= 0x5A; wr[n] = 1; ecc[n] = 1; return -1; }   /* cut mid-word */
    if (F.ops_left > 0) F.ops_left--;
    if (wr[n]) return -1;                                                 /* written once */
    if (F.prog_fail_n && a == F.prog_fail_addr) { F.prog_fail_n--; return -1; }
    memcpy(fl + i, w, 32);
    wr[n] = 1;
    if (F.wrong_n && a == F.wrong_addr) { F.wrong_n--; fl[i + 3] ^= 0x10; }   /* lands wrong */
    return 0;
}

static uint32_t unkicked, most_unkicked;   /* bytes read since the last watchdog kick, and the most */
static int f_read(void *c, uint32_t a, uint8_t *d, uint32_t n)
{
    (void)c;
    unkicked += n;
    if (unkicked > most_unkicked) most_unkicked = unkicked;
    if (a < FW_FLASH_BASE || n == 0 || a - FW_FLASH_BASE + n > FSIZE) return -1;
    uint32_t i = a - FW_FLASH_BASE;
    for (uint32_t w = i / 32; w <= (i + n - 1) / 32; w++) if (ecc[w]) return -1;
    memcpy(d, fl + i, n);
    if (F.rot_after_word0 && wr[(FW_APP_BASE - FW_FLASH_BASE) / 32] && F.rot_addr >= a && F.rot_addr < a + n)
        d[F.rot_addr - a] ^= 1;
    return 0;
}

static uint32_t f_now(void *c) { (void)c; return F.ms; }
static void f_kick(void *c) { (void)c; F.kicks++; unkicked = 0; }
static void f_changed(void *c) { (void)c; F.changes++; }

static uint8_t pat(uint32_t i) { return (uint8_t)(0xA5 ^ (i * 7) ^ (i >> 9)); }

/* sectors 0 and 12-15 hold a pattern; with old, sectors 1-5, 8 and 10 hold an old image */
static uint8_t ref[FSIZE];
static void reset_flash(int old)
{
    if (!ref[0]) for (uint32_t i = 0; i < FSIZE; i++) ref[i] = pat(i);
    memset(fl, 0xFF, sizeof fl); memset(wr, 0, sizeof wr); memset(ecc, 0, sizeof ecc);
    for (uint32_t s = 0; s < 16; s++)
        if (s == 0 || s >= 12 || (old && (s <= 5 || s == 8 || s == 10))) {
            memcpy(fl + s * SEC, ref + s * SEC, SEC);
            memset(wr + s * SEC / 32, 1, SEC / 32);
        }
}

static int protected_intact(void)
{
    return !memcmp(fl, ref, SEC) && !memcmp(fl + 12 * SEC, ref + 12 * SEC, 4 * SEC);
}

static uint8_t img[FW_ERASE_MAX * SEC];   /* sectors 1-11: stock mode's most */
static uint32_t pad32(uint32_t n) { return (n + 31) & ~31u; }

static void make_image(uint32_t size, uint32_t seed)
{
    uint32_t x = seed * 2654435761u + 1;
    for (uint32_t i = 0; i < size; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; img[i] = (uint8_t)x; }
    memset(img + size, 0xFF, pad32(size) - size);
    const uint32_t sp = 0x24080000u, rv = FW_APP_BASE + 0x401u;
    memcpy(img, &sp, 4);
    memcpy(img + 4, &rv, 4);
}

static void sha(const void *p, size_t n, uint8_t out[32])
{
    fw_sha256_t s;
    fw_sha256_init(&s); fw_sha256_update(&s, p, n); fw_sha256_final(&s, out);
}

static void begin_for(fw_begin_t *b, uint32_t size, uint16_t chunk)
{
    memset(b, 0, sizeof *b);
    b->size = size;
    sha(img, pad32(size), b->sha256);
    b->model = FW_NOT_STATED; b->variant = FW_NOT_STATED;
    b->chunk = chunk;
    memcpy(b->first, img, 32);
}

static fw_t W;
static fw_ops_t OPS = { f_erase, f_program, f_read, f_now, f_kick, f_changed, NULL };
static fw_config_t CFG;

static void setup(void)
{
    memset(&F, 0, sizeof F);
    F.ops_left = -1;
    F.word0_op = -1;
    fw_config_default(&CFG, MODEL, VARIANT);
    CFG.floor_mv = 3300;
    fw_init(&W, &OPS, &CFG);
}

static uint8_t st_state(void) { fw_status_t st; fw_status(&W, &st); return st.state; }
static uint32_t st_next(void) { fw_status_t st; fw_status(&W, &st); return st.next; }

static int flash_acks;
/* The page: chunks in order as UPDATE_STATE and the ACKs ask; END once all are sent. drop: after that
 * many chunks the link drops (and a HELLO on it resumes); poll: erase by fw_poll, else by the chunks. */
static int run(uint32_t size, uint16_t chunk, uint8_t link, long drop, int poll)
{
    uint32_t padded = pad32(size);
    long sent = 0;
    for (int guard = 0; guard < 400000; guard++) {
        uint8_t s = W.state;
        if (s == FW_S_FAILED || s == FW_S_DONE) return s;
        if (s == FW_S_ERASING && poll) { fw_poll(&W); continue; }
        uint32_t off = st_next();
        if (s == FW_S_RECEIVING && off >= padded) { if (fw_end(&W, link) == FW_BUSY) return -2; continue; }
        if (sent == drop) {
            fw_link_lost(&W, link);
            CHECK(st_state() == FW_S_WAITING, "waiting after a drop at chunk %ld", drop);
            fw_ack_t a;
            CHECK(fw_chunk(&W, link, off, 0, img, 32, &a) == FW_BUSY, "no chunk before the HELLO");
            CHECK(fw_hello(&W, link) == 0, "HELLO resumes");
            off = st_next();
        }
        uint32_t n = padded - off < chunk ? padded - off : chunk;
        fw_ack_t a;
        if (fw_chunk(&W, link, off, fw_crc32(0, img + off, n), img + off, n, &a) == FW_BUSY) return -3;
        if (a.status == FW_A_FLASH) flash_acks++;
        sent++;
    }
    return -1;
}

static int begin_run(uint32_t size, uint16_t chunk, uint8_t link, long drop, int poll)
{
    fw_begin_t b;
    begin_for(&b, size, chunk);
    int r = fw_begin(&W, link, &b, 3700);
    if (r) return -100 - r;
    return run(size, chunk, link, drop, poll);
}

/* 1-11 hold the image and 0xFF past it; 0 and 12-15 untouched; nothing outside 1-11 asked */
static int image_ok(uint32_t size)
{
    uint32_t base = FW_APP_BASE - FW_FLASH_BASE, padded = pad32(size);
    if (memcmp(fl + base, img, padded)) return 0;
    for (uint32_t i = base + padded; i < FW_APP_END - FW_FLASH_BASE; i++) if (fl[i] != 0xFF) return 0;
    return protected_intact() && F.violations == 0 && W.guard_refused == 0;
}

static int word0_blank(void)
{
    uint32_t w = (FW_APP_BASE - FW_FLASH_BASE) / 32;
    if (ecc[w]) return 0;
    for (int i = 0; i < 32; i++) if (fl[w * 32 + i] != 0xFF) return 0;
    return 1;
}

static int boot_check(void)            /* the bootloader: the stack pointer strictly inside AXI SRAM */
{
    uint32_t w = (FW_APP_BASE - FW_FLASH_BASE) / 32, sp;
    if (ecc[w]) return 0;
    memcpy(&sp, fl + w * 32, 4);
    return sp > FW_SP_LOW && sp < FW_SP_HIGH;
}

static void hex(const uint8_t *d, int n, char *out) { for (int i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", d[i]); }

static void test_hashes(void)
{
    static const struct { const char *in, *want; } v[] = {
        { "", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" },
        { "abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" },
        { "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" } };
    uint8_t h[32];
    char s[65];
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
        sha(v[i].in, strlen(v[i].in), h); hex(h, 32, s);
        CHECK(!strcmp(s, v[i].want), "sha256(\"%s\") = %s", v[i].in, s);
    }
    fw_sha256_t c;
    static char a[1000];
    memset(a, 'a', sizeof a);
    fw_sha256_init(&c);
    for (int i = 0; i < 1000; i++) fw_sha256_update(&c, a, i & 1 ? 1 : 999), fw_sha256_update(&c, a, i & 1 ? 999 : 1);
    fw_sha256_final(&c, h); hex(h, 32, s);
    CHECK(!strcmp(s, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"), "million a: %s", s);
    CHECK(fw_crc32(0, "123456789", 9) == 0xCBF43926u, "crc32 check value");
    CHECK(fw_crc32(0, "", 0) == 0, "crc32 empty");
    const char *q = "The quick brown fox jumps over the lazy dog";
    CHECK(fw_crc32(0, q, strlen(q)) == 0x414FA339u, "crc32 fox");
    CHECK(fw_crc32(fw_crc32(0, q, 10), q + 10, strlen(q) - 10) == 0x414FA339u, "crc32 chained");
}

static void test_guard(void)
{
    for (uint32_t s = 0; s < 16; s++) CHECK(fw_guard_sector(s) == (s >= 1 && s <= 11), "sector %u", s);
    CHECK(!fw_guard_sector(0xFFFFFFFFu), "sector -1");
    CHECK(fw_guard_range(0x08020000u, 32) && fw_guard_range(0x0813FFE0u, 64) && fw_guard_range(0x08140000u, 32)
          && fw_guard_range(0x0817FFE0u, 32) && fw_guard_range(0x08020000u, FW_IMAGE_MAX), "1-11 in");
    CHECK(!fw_guard_range(0x08000000u, 32) && !fw_guard_range(0x0801FFE0u, 64), "sector 0 out");
    CHECK(!fw_guard_range(0x0817FFE0u, 64) && !fw_guard_range(0x08180000u, 32) && !fw_guard_range(0x081C0000u, 32), "12-15 out");
    CHECK(!fw_guard_range(0x1FF00000u, 32) && !fw_guard_range(0x52002000u, 32), "system memory, flash registers out");
    CHECK(!fw_guard_range(0xFFFFFFE0u, 64) && !fw_guard_range(0x08020000u, 0) && !fw_guard_range(0x08020000u, 0xFFFFFFFFu), "wrap, empty");
    setup(); reset_flash(0);
    static const uint32_t bad_s[] = { 0, 12, 13, 14, 15, 16, 31, 0x80000000u, 0xFFFFFFFFu };
    for (unsigned i = 0; i < sizeof bad_s / sizeof bad_s[0]; i++) CHECK(fw_flash_erase(&W, bad_s[i]) == -1, "erase %u refused", bad_s[i]);
    static const uint32_t bad_a[] = { 0x08000000u, 0x0801FFE0u, 0x08180000u, 0x081C0000u, 0x081FFFE0u, 0x1FF00000u,
                                      0x52002000u, 0x08020010u, 0xFFFFFFE0u };
    uint8_t wd[32] = { 0 };
    for (unsigned i = 0; i < sizeof bad_a / sizeof bad_a[0]; i++) CHECK(fw_flash_program(&W, bad_a[i], wd) == -1, "program %08x refused", bad_a[i]);
    CHECK(F.ops == 0 && F.violations == 0 && W.guard_refused == 18 && protected_intact(), "nothing reached the flash");
    uint8_t b[64];
    CHECK(fw_read(&W, FW_IMAGE_MAX - 16, b, 32) == -1 && fw_read(&W, FW_IMAGE_MAX, b, 1) == -1
          && fw_read(&W, 0xFFFFFFF0u, b, 32) == -1 && fw_read(&W, 0, b, 0) == -1, "FLASH_READ outside 1-11 refused");
}

static void test_refusals(void)
{
    fw_begin_t b, x;
    make_image(200000, 1);
    begin_for(&b, 200000, 992);
    CHECK(fw_check_image(&b, MODEL, VARIANT) == 0, "a good image");
    x = b; x.model = MODEL; x.variant = VARIANT; CHECK(fw_check_image(&x, MODEL, VARIANT) == 0, "model and variant stated");
    x = b; x.model = MODEL + 1; CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_MODEL, "model mismatch");
    x = b; x.variant = VARIANT + 1; CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_MODEL, "variant mismatch");
    x = b; x.size = FW_IMAGE_MAX; CHECK(fw_check_image(&x, MODEL, VARIANT) == 0, "the end of sector 11");
    x = b; x.size = FW_IMAGE_MAX + 1; CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_IMAGE, "past sector 11");
    x = b; x.size = 0x1E0000; CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_IMAGE, "into sectors 12-15");
    x = b; x.size = 7; CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_IMAGE, "too short");
    static const uint32_t sps[] = { 0x24000000u, 0x24100000u, 0x20020000u, 0xFFFFFFFFu, 0 };
    for (unsigned i = 0; i < 5; i++) { x = b; memcpy(x.first, &sps[i], 4); CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_IMAGE, "sp %08x", sps[i]); }
    uint32_t ok_sp = 0x240FFFFCu; x = b; memcpy(x.first, &ok_sp, 4); CHECK(fw_check_image(&x, MODEL, VARIANT) == 0, "sp at the top");
    static const uint32_t rvs[] = { FW_APP_BASE + 0x400u, 0x08000401u, FW_APP_BASE + 200000u + 1u, 0xFFFFFFFFu };
    for (unsigned i = 0; i < 4; i++) { x = b; memcpy(x.first + 4, &rvs[i], 4); CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_IMAGE, "reset %08x", rvs[i]); }
    static const uint16_t chs[] = { 0, 16, 33, 1000, 1024 };
    for (unsigned i = 0; i < 5; i++) { x = b; x.chunk = chs[i]; CHECK(fw_check_image(&x, MODEL, VARIANT) == FW_R_IMAGE, "chunk %u", chs[i]); }
    x = b; x.chunk = 32; CHECK(fw_check_image(&x, MODEL, VARIANT) == 0, "chunk 32");

    setup(); reset_flash(1);
    CFG.floor_mv = 0; fw_init(&W, &OPS, &CFG);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 4200) == FW_R_FLOOR, "floor not set: refused");
    CFG.floor_mv = 3300; fw_init(&W, &OPS, &CFG);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3299) == FW_R_FLOOR && fw_begin(&W, FW_LINK_USB, &b, 0) == FW_R_FLOOR, "under the floor");
    x = b; x.model = MODEL + 1; CHECK(fw_begin(&W, FW_LINK_USB, &x, 3700) == FW_R_MODEL, "model refused at BEGIN");
    x = b; x.size = FW_IMAGE_MAX + 32; CHECK(fw_begin(&W, FW_LINK_USB, &x, 3700) == FW_R_IMAGE, "past sector 11 at BEGIN");
    x = b; x.first[4] &= 0xFE; CHECK(fw_begin(&W, FW_LINK_USB, &x, 3700) == FW_R_IMAGE, "reset vector at BEGIN");
    x = b; x.first[3] = 0x20; CHECK(fw_begin(&W, FW_LINK_USB, &x, 3700) == FW_R_IMAGE, "stack pointer at BEGIN");
    for (unsigned set = 0; set < 256u; set++)                                /* fix-361-2: the models an image names */
        for (unsigned mod = 0; mod < 10u; mod++) {
            x = b; x.model = FW_NOT_STATED; x.variant = FW_NOT_STATED; x.first[28] = (uint8_t)set; memcpy(&x.first[29], "OPM", 3);
            const int in = mod < 8u && (set >> mod & 1u);
            CHECK(fw_check_image(&x, (uint8_t)mod, 0) == (in ? 0 : FW_R_MODEL), "mark %02x on model %u", set, mod);
            for (int i = 0; i < 4; i++) x.first[28 + i] = 0;                 /* none: the stock, our older releases */
            CHECK(fw_check_image(&x, (uint8_t)mod, 0) == 0, "no mark, model %u", mod);
            memcpy(&x.first[28], "\x01OPN", 4);
            CHECK(fw_check_image(&x, (uint8_t)mod, 0) == 0, "another word there is no mark");
        }
    CHECK((FW_MARK_MAGIC | FW_MARK_PMR171) == 0x4D504F40, "the word the start-up file and the layout check hold");
    fw_ack_t a;
    CHECK(fw_chunk(&W, FW_LINK_USB, 0, 0, img, 992, &a) == FW_BUSY && fw_end(&W, FW_LINK_USB) == FW_BUSY, "nothing before BEGIN");
    CHECK(F.ops == 0 && W.state == FW_S_IDLE, "refusals touch nothing");
}

/* fwprog's open risk: fw_end's two SHA-256 passes over up to 1.1 MB feed the watchdog at each pass's
 * start and every 64 KB of the image, whatever the chunk size (992 leaves the held first chunk's
 * offsets off every 4 KB line). */
static void test_end_kicks(void)
{
    static const uint16_t chunk[] = { 992, 512, 32 };
    for (unsigned i = 0; i < sizeof chunk / sizeof chunk[0]; i++) {
        const uint32_t size = FW_IMAGE_MAX - 4001, padded = pad32(size);
        setup(); reset_flash(1); make_image(size, 40 + i);
        fw_begin_t b;
        begin_for(&b, size, chunk[i]);
        CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0, "begin (%u)", i);
        for (int guard = 0; guard < 400000 && W.state != FW_S_FAILED; guard++) {
            if (W.state == FW_S_ERASING) { fw_poll(&W); continue; }
            uint32_t off = st_next(), n = padded - off < chunk[i] ? padded - off : chunk[i];
            if (off >= padded) break;
            fw_ack_t a;
            fw_chunk(&W, FW_LINK_USB, off, fw_crc32(0, img + off, n), img + off, n, &a);
        }
        F.kicks = 0; unkicked = 0; most_unkicked = 0;
        fw_end(&W, FW_LINK_USB);
        CHECK(W.state == FW_S_DONE && image_ok(size), "the end of a whole write (%u): state %u", i, W.state);
        CHECK(F.kicks >= 2 * (int)(padded / 0x10000u), "fw_end kicked %d times over two passes of %u bytes (%u)", F.kicks, padded, i);
        CHECK(most_unkicked <= 0x10000u + 256u, "at most 64 KB read between kicks: %u (%u)", most_unkicked, i);
    }
}

static void test_whole(void)
{
    static const struct { uint32_t size; uint16_t chunk; int old, poll; } v[] = {
        { 131072 + 4001, 992, 1, 1 }, { 131072 + 4001, 32, 1, 0 }, { 300000, 512, 0, 1 },
        { FW_IMAGE_MAX, 992, 1, 0 }, { 5000, 992, 1, 1 } };
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
        setup(); reset_flash(v[i].old); make_image(v[i].size, 10 + i);
        int r = begin_run(v[i].size, v[i].chunk, FW_LINK_USB, -1, v[i].poll);
        CHECK(r == FW_S_DONE && image_ok(v[i].size), "whole write %u: %d", i, r);
        CHECK(F.seq[0] == 1 && F.word0_op == F.ops - 1, "sector 1 erased first, word 0 written last (%u)", i);
        CHECK(F.kicks >= 2 * F.nseq && F.changes > 0, "watchdog around each erase, state pushed (%u)", i);
        uint8_t h[32], want[32];
        sha(img, pad32(v[i].size), want);
        CHECK(fw_hash(&W, pad32(v[i].size), h) == 0 && !memcmp(h, want, 32), "UPDATE_GET's hash (%u)", i);
    }
    /* old image in 1-5, 8 and 10, new in 1-2: erase 1, 2, then 3, 4, 5, 8 and 10 (not blank), in that order */
    setup(); reset_flash(1); make_image(131072 + 4001, 3);
    CHECK(begin_run(131072 + 4001, 992, FW_LINK_USB, -1, 1) == FW_S_DONE, "old image replaced");
    CHECK(F.nseq == 7 && !memcmp(F.seq, "\1\2\3\4\5\10\12", 7), "erase list 1 2 3 4 5 8 10");
    fw_status_t st; fw_status(&W, &st);
    CHECK(st.held == 0x6 && st.erased == 7 && st.to_erase == 7 && st.reason == 0, "status held %03x", st.held);
    uint8_t b[64];
    CHECK(fw_read(&W, 0, b, 64) == 0 && !memcmp(b, img, 64), "FLASH_READ");
}

static long test_power_cuts(void)
{
    const uint32_t size = 131072 + 4001;
    make_image(size, 7);
    setup(); reset_flash(1);
    CHECK(begin_run(size, 992, FW_LINK_USB, -1, 1) == FW_S_DONE, "the uncut write");
    long n = F.ops, w0 = F.word0_op, bad = 0;
    for (long k = 0; k < n; k++) {
        setup(); reset_flash(1);
        F.ops_left = k;
        int r = begin_run(size, 992, FW_LINK_USB, -1, 1);
        int ok = r == FW_S_FAILED && F.violations == 0 && protected_intact() && !boot_check()
                 && (k < w0 ? word0_blank() : ecc[(FW_APP_BASE - FW_FLASH_BASE) / 32]);
        if (!ok && bad++ < 5) CHECK(0, "power cut after %ld of %ld steps: state %d, word 0 %s", k, n, r, word0_blank() ? "blank" : "set");
    }
    CHECK(bad == 0, "%ld of %ld power cuts wrong", bad, n);
    CHECK(w0 == n - 1, "word 0 the last of %ld steps (%ld)", n, w0);
    return n;
}

static long test_drops(void)
{
    const uint32_t size = 131072 + 4001;
    const long chunks = (pad32(size) + 991) / 992;
    long bad = 0;
    make_image(size, 9);
    for (long d = 0; d < chunks; d++) {
        setup(); reset_flash(1);
        int r = begin_run(size, 992, FW_LINK_BT, d, d & 1);
        if (!(r == FW_S_DONE && image_ok(size)) && bad++ < 5) CHECK(0, "drop at chunk %ld: %d", d, r);
    }
    CHECK(bad == 0, "%ld of %ld drops wrong", bad, chunks);

    /* a drop while erasing; then another link: refused by default, taken over when allowed */
    fw_begin_t b; fw_ack_t a;
    setup(); reset_flash(1); begin_for(&b, size, 992);
    CHECK(fw_begin(&W, FW_LINK_BT, &b, 3700) == 0 && W.state == FW_S_ERASING, "BEGIN on Bluetooth");
    fw_link_lost(&W, FW_LINK_BT);
    fw_poll(&W);
    CHECK(st_state() == FW_S_WAITING && W.n_erased == 1, "erasing goes on while waiting");
    CHECK(fw_hello(&W, FW_LINK_USB) == FW_BUSY && fw_begin(&W, FW_LINK_USB, &b, 3700) == FW_BUSY
          && fw_chunk(&W, FW_LINK_USB, 0, fw_crc32(0, img, 992), img, 992, &a) == FW_BUSY, "USB can't take over by default");
    CHECK(fw_hello(&W, FW_LINK_BT) == 0 && run(size, 992, FW_LINK_BT, -1, 1) == FW_S_DONE && image_ok(size), "resumed on Bluetooth");

    setup(); CFG.takeover_links = 1u << FW_LINK_USB; fw_init(&W, &OPS, &CFG); reset_flash(1);
    CHECK(fw_begin(&W, FW_LINK_BT, &b, 3700) == 0, "BEGIN on Bluetooth");
    for (int i = 0; i < 40; i++) {
        uint32_t o = st_next();
        if (W.state == FW_S_ERASING) { fw_poll(&W); continue; }
        fw_chunk(&W, FW_LINK_BT, o, fw_crc32(0, img + o, 992), img + o, 992, &a);
    }
    fw_link_lost(&W, FW_LINK_BT);
    CHECK(fw_hello(&W, FW_LINK_USB) == 0 && st_state() == FW_S_RECEIVING, "USB takes over when allowed");
    CHECK(fw_chunk(&W, FW_LINK_BT, st_next(), 0, img, 992, &a) == FW_BUSY, "Bluetooth then only watches");
    CHECK(run(size, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && image_ok(size), "finished over USB");

    /* quiet past idle_ms: waiting; the update's link carries on with its next chunk */
    setup(); reset_flash(0);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0, "BEGIN");
    while (W.state == FW_S_ERASING) fw_poll(&W);
    F.ms += 10001; fw_poll(&W);
    CHECK(st_state() == FW_S_WAITING, "waiting after 10 s quiet");
    CHECK(fw_chunk(&W, FW_LINK_USB, 0, fw_crc32(0, img, 992), img, 992, &a) == 0 && a.status == FW_A_OK
          && st_state() == FW_S_RECEIVING, "the next chunk resumes");
    CHECK(run(size, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && image_ok(size), "finished after the quiet");
    return chunks;
}

static void test_bad_chunks(void)
{
    const uint32_t size = 131072 + 4001;
    fw_begin_t b; fw_ack_t a;
    make_image(size, 11);
    setup(); reset_flash(1); begin_for(&b, size, 992);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0, "BEGIN");
    CHECK(fw_end(&W, FW_LINK_USB) == FW_BUSY, "END while erasing");
    /* chunk 0 differing from BEGIN's first 32 bytes */
    uint8_t c0[992]; memcpy(c0, img, 992); c0[8] ^= 1;
    CHECK(fw_chunk(&W, FW_LINK_USB, 0, fw_crc32(0, c0, 992), c0, 992, &a) == 0 && a.status == FW_A_CRC && a.next == 0, "first chunk vs BEGIN");
    CHECK(W.state == FW_S_RECEIVING, "the chunk finished the erase first");
    CHECK(fw_chunk(&W, FW_LINK_USB, 0, fw_crc32(0, img, 992), img, 992, &a) == 0 && a.status == FW_A_OK && a.next == 992, "chunk 0");
    CHECK(fw_end(&W, FW_LINK_USB) == FW_S_RECEIVING && st_next() == 992, "END early: the next offset");
    CHECK(fw_chunk(&W, FW_LINK_USB, 1984, fw_crc32(0, img + 1984, 992), img + 1984, 992, &a) == 0 && a.status == FW_A_OFFSET && a.next == 992, "ahead");
    CHECK(fw_chunk(&W, FW_LINK_USB, 0, fw_crc32(0, img, 992), img, 992, &a) == 0 && a.status == FW_A_OFFSET && a.next == 992, "a resend");
    CHECK(fw_chunk(&W, FW_LINK_USB, 992, fw_crc32(0, img + 992, 960), img + 992, 960, &a) == 0 && a.status == FW_A_CRC, "short");
    uint32_t base = FW_APP_BASE - FW_FLASH_BASE;
    int blank = 1;
    for (uint32_t i = 992; i < 2976; i++) if (fl[base + i] != 0xFF) blank = 0;
    CHECK(blank, "refused chunks not written");
    for (int i = 2; i <= FW_BAD_TRIES; i++) {
        CHECK(fw_chunk(&W, FW_LINK_USB, 992, 0x1234, img + 992, 992, &a) == 0 && a.status == FW_A_CRC && a.next == 992, "bad CRC %d", i);
        CHECK(st_state() == (i < FW_BAD_TRIES ? FW_S_RECEIVING : FW_S_WAITING), "after %d bad tries", i);
    }
    CHECK(fw_chunk(&W, FW_LINK_USB, 992, fw_crc32(0, img + 992, 992), img + 992, 992, &a) == FW_BUSY, "stopped until a HELLO");
    CHECK(fw_hello(&W, FW_LINK_USB) == 0 && run(size, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && image_ok(size), "then finished");

    /* a new BEGIN halfway starts again, sector 1 first */
    setup(); reset_flash(1); make_image(size, 12); begin_for(&b, size, 992);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0, "BEGIN");
    for (int i = 0; i < 70; i++) {
        uint32_t o = st_next();
        fw_chunk(&W, FW_LINK_USB, o, fw_crc32(0, img + o, 992), img + o, 992, &a);
    }
    CHECK(fw_begin(&W, FW_LINK_BT, &b, 3700) == FW_BUSY, "BEGIN from the other link refused");
    make_image(250000, 13);
    F.nseq = 0;
    CHECK(begin_run(250000, 512, FW_LINK_USB, -1, 0) == FW_S_DONE && image_ok(250000) && F.seq[0] == 1, "a new image begun again");
}

static void test_flash_errors(void)
{
    const uint32_t size = 300000;
    const uint32_t s2 = FW_APP_BASE + SEC + 64, s1w = FW_APP_BASE + 64;
    static const struct { int kind, n; uint32_t at; int ok; } v[] = {
        { 0, 1, 0, 1 }, { 0, 2, 0, 1 }, { 0, 3, 0, 0 },          /* program fails in sector 2 */
        { 1, 1, 0, 1 }, { 1, 3, 0, 0 },                          /* read-back differs */
        { 2, 2, 3, 1 }, { 2, 3, 3, 0 }, { 2, 3, 8, 0 },          /* erase fails */
        { 3, 1, 0, 1 }, { 4, 1, 0, 1 }, { 4, 3, 0, 0 } };        /* the vectors: chunk 0's word 2, word 0 */
    make_image(size, 21);
    flash_acks = 0;
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
        setup(); reset_flash(1);
        uint32_t sector = 2;
        switch (v[i].kind) {
        case 0: F.prog_fail_addr = s2; F.prog_fail_n = v[i].n; break;
        case 1: F.wrong_addr = s2; F.wrong_n = v[i].n; break;
        case 2: F.erase_fail_sector = v[i].at; F.erase_fail_n = v[i].n; sector = v[i].at; break;
        case 3: F.prog_fail_addr = s1w; F.prog_fail_n = v[i].n; sector = 1; break;
        case 4: F.prog_fail_addr = FW_APP_BASE; F.prog_fail_n = v[i].n; sector = 1; break;
        }
        int r = begin_run(size, 992, FW_LINK_USB, -1, i & 1);
        fw_status_t st; fw_status(&W, &st);
        if (v[i].ok) CHECK(r == FW_S_DONE && image_ok(size) && st.reason == 0, "flash error case %u recovered: %d", i, r);
        else CHECK(r == FW_S_FAILED && st.reason == FW_R_FLASH && st.flash_sector == sector && word0_blank()
                   && !boot_check() && protected_intact() && F.violations == 0, "flash error case %u: %d reason %u sector %u", i, r, st.reason, st.flash_sector);
    }
    CHECK(flash_acks > 0, "flash errors answered with ACK status 3 (%d)", flash_acks);
}

static void test_sha_mismatch(void)
{
    const uint32_t size = 200000;
    fw_begin_t b;
    make_image(size, 31);
    setup(); reset_flash(1); begin_for(&b, size, 992); b.sha256[5] ^= 1;
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0, "BEGIN");
    int r = run(size, 992, FW_LINK_USB, -1, 1);
    fw_status_t st; fw_status(&W, &st);
    int ones = 0;
    for (int i = 0; i < F.nseq; i++) ones += F.seq[i] == 1;
    CHECK(r == FW_S_FAILED && st.reason == FW_R_SHA && ones == 2 && word0_blank() && !boot_check(), "SHA-256 differs: asked again once, then failed, word 0 blank (%d, %d)", r, ones);

    /* the image changes under the writer once word 0 is written: sector 1 erased again, no done */
    setup(); reset_flash(1); F.rot_addr = FW_APP_BASE + 150000; F.rot_after_word0 = 1;
    r = begin_run(size, 992, FW_LINK_USB, -1, 1);
    fw_status(&W, &st);
    CHECK(r == FW_S_FAILED && st.reason == FW_R_SHA && word0_blank() && !boot_check() && F.violations == 0,
          "the check after word 0 fails: sector 1 erased (%d)", r);
}

/* a stock-sized image (the largest maker's file measured: 1,134,380 bytes, its last byte in sector 9), the model
 * stated: only sectors of 1-10 erased, sector 1 first; 10 (other bytes there) erased; 0 and
 * 12-15 (OpenPMR's store, the unit's own) untouched */
static void test_stock_size(void)
{
    const uint32_t size = 1134380u;
    fw_begin_t b;
    setup(); reset_flash(1); make_image(size, 91);
    begin_for(&b, size, 992);
    b.model = MODEL;
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0, "stock-sized BEGIN with the model stated");
    CHECK(run(size, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && image_ok(size), "stock-sized image written, 0 and 12-15 untouched");
    int inside = F.nseq > 0 && F.seq[0] == 1;
    for (int i = 0; i < F.nseq; i++) if (F.seq[i] < 1 || F.seq[i] > 10) inside = 0;
    CHECK(inside, "erased sector 1 first and nothing outside 1-10 (%d erases)", F.nseq);
    b.model = (uint8_t)(MODEL ^ 1);
    setup(); reset_flash(1);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == FW_R_MODEL && F.nseq == 0 && protected_intact(),
          "another model's image refused, nothing erased");
}

/* layout-11: an older build's settings pages in sectors 10-11 (uhsdr_flash.c's marks), the CHS2 store in 12-13 */
static void old_page(uint32_t s, uint32_t fill)
{
    static const uint32_t recv[8] = { 0x31373150u, 0x726F7473u, 0x76636572u, 1u, 0xCEC8CEAFu, 0x8D908B8Cu, 0x899C9A8Du, 0xFFFFFFFEu };
    memset(fl + s * SEC, 0xFF, SEC);
    memcpy(fl + s * SEC, recv, 32);
    memset(fl + s * SEC + 32, (int)fill, 4096);                              /* settings, and a key slot's bytes */
    memset(wr + s * SEC / 32, 1, 129);
}
static void chs2_head(uint32_t s)
{
    uint8_t *h = fl + s * SEC;
    memset(h, 0x11, 32);
    memcpy(h, "CHS1", 4); h[14] = 0x83;
    const uint32_t c = fw_crc32(0, h, 28);
    for (int i = 0; i < 4; i++) h[28 + i] = (uint8_t)(c >> 8 * i);
}
static uint8_t past9(uint32_t size)
{
    fw_begin_t b;
    make_image(size, 57); begin_for(&b, size, 992);
    return (uint8_t)fw_begin(&W, FW_LINK_USB, &b, 3700);
}
static void test_old_settings(void)
{
    static uint8_t was[2 * SEC], got[FW_CHUNK_MAX];
    const uint32_t nine = 9 * SEC, ten = 9 * SEC + 1;
    CHECK(FW_APP_END == 0x08180000u && FW_IMAGE_MAX == 1441792u, "the window is sectors 1-11");
    for (uint32_t p = 10; p <= 11; p++)                                     /* the page in use: either sector */
        for (int store = 0; store < 5; store++) {                           /* none; in 12; in 13; its CRC wrong; test.13's channels */
            setup(); reset_flash(1); memset(fl + 10 * SEC, 0xFF, 4 * SEC); old_page(p, 0x5A);
            if (store) chs2_head(store == 2 ? 13 : 12);
            if (store == 3) fl[12 * SEC + 5] ^= 1;
            W.cfg.store_in_use = 1;                                         /* the firmware that handed over says so */
            if (store == 4) { fl[12 * SEC + 14] = 3; const uint32_t c = fw_crc32(0, fl + 12 * SEC, 28); memcpy(fl + 12 * SEC + 28, &c, 4); }
            const int moved = store == 1 || store == 2;
            CHECK(past9(ten) == (moved ? 0 : FW_R_IMAGE), "page in %u, store %d: an image over sector 10", p, store);
            CHECK(past9(FW_IMAGE_MAX) == (moved ? 0 : FW_R_IMAGE), "page in %u, store %d: an image to the end of 11", p, store);
            CHECK(F.ops == 0, "BEGIN alone erases nothing");
        }
    setup(); reset_flash(1); memset(fl + 10 * SEC, 0xFF, 4 * SEC);
    CHECK(past9(FW_IMAGE_MAX) == 0, "no old page and no store (a radio from the stock firmware): goes on");

    /* review 3 and 5: a good header proves nothing when no running firmware has the store in use, so a rescue refuses
     * with a page there; a page's first word that can't be read counts as a page, unless the settings are known to have moved */
    for (int k = 0; k < 16; k++) {
        const int resc = k & 1, page = k >> 1 & 1, unread = k >> 2 & 1, store = k >> 3 & 1;
        setup(); W.cfg.store_in_use = (uint8_t)!resc; reset_flash(1); memset(fl + 10 * SEC, 0xFF, 4 * SEC);
        if (page) old_page(11, 0x5A);
        if (store) chs2_head(12);
        ecc[10 * SEC / 32] = (uint8_t)unread;
        const int no = (page || unread) && !(store && !resc);
        CHECK(past9(ten) == (no ? FW_R_IMAGE : 0) && F.ops == 0, "rescue %d, page %d, unread %d, header %d", resc, page, unread, store);
        CHECK(past9(nine) == 0, "one in sector 9 always goes (%d)", k);
    }
    fw_config_t dflt; memset(&dflt, 0xFF, sizeof dflt); fw_config_default(&dflt, 7, 1);
    CHECK(dflt.store_in_use == 0, "a writer told nothing refuses: the store is not in use");
    /* review 11: a page whose first word is gone still holds keys: 10-11 read as blank until this writer erased them */
    setup(); reset_flash(1); old_page(10, 0x5A); old_page(11, 0xA5);
    memset(fl + 10 * SEC, 0, 32); memset(fl + 11 * SEC, 0xFF, 32);
    int none = 1;
    for (uint32_t off = nine; off < FW_IMAGE_MAX; off += 992) {
        const uint32_t n = FW_IMAGE_MAX - off < 992 ? FW_IMAGE_MAX - off : 992;
        CHECK(fw_read(&W, off, got, n) == 0, "FLASH_READ at %u", off);
        for (uint32_t i = 0; i < n; i++) none &= got[i] == 0xFF;
    }
    CHECK(none, "nothing of a half-erased page is read out");

    /* an image that ends in sector 9 leaves both pages as they are; read out, they are blank, and not held */
    setup(); reset_flash(1); old_page(10, 0x5A); old_page(11, 0xA5);
    memcpy(was, fl + 10 * SEC, sizeof was);
    CHECK(past9(nine) == 0 && run(nine, 992, FW_LINK_USB, -1, 1) == FW_S_DONE, "an image to the end of sector 9 is written");
    CHECK(!memcmp(fl + 10 * SEC, was, sizeof was) && protected_intact() && F.violations == 0, "the old settings pages stay");
    fw_status_t st; fw_status(&W, &st);
    CHECK(!(st.held & 0xC00u), "an old page isn't held (%x)", st.held);
    int blank_all = 1, image = 1;
    for (uint32_t off = nine - 480; off < FW_IMAGE_MAX; off += sizeof got) {
        const uint32_t n = FW_IMAGE_MAX - off < sizeof got ? FW_IMAGE_MAX - off : (uint32_t)sizeof got;
        CHECK(fw_read(&W, off, got, n) == 0, "FLASH_READ at %u", off);
        for (uint32_t i = 0; i < n; i++) {
            if (off + i < nine) image &= got[i] == img[off + i];
            else blank_all &= got[i] == 0xFF;
        }
    }
    CHECK(image && blank_all, "FLASH_READ gives the image and nothing of an old page");
    uint8_t h1[32], h2[32];
    CHECK(fw_hash(&W, FW_IMAGE_MAX, h1) == 0, "the hash over 1-11");
    memset(fl + 10 * SEC, 0xFF, 2 * SEC);
    CHECK(fw_hash(&W, FW_IMAGE_MAX, h2) == 0 && !memcmp(h1, h2, 32), "the hash tells nothing of an old page");

    /* moved, and the image reaches sector 10: 10 is written, the page in 11 stays */
    setup(); reset_flash(1); memset(fl + 10 * SEC, 0xFF, 4 * SEC); old_page(10, 1); old_page(11, 2); chs2_head(13);
    W.cfg.store_in_use = 1;
    CHECK(past9(ten) == 0 && run(ten, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && !memcmp(fl + SEC, img, pad32(ten)), "over sector 10 once moved");
    CHECK(fl[11 * SEC + 40] == 2 && fl[11 * SEC] == 0x50, "the page in 11 stays");
    CHECK(fw_read(&W, nine, got, 32) == 0 && got[0] == img[nine] && got[1] == 0xFF, "sector 10, written here, reads out as written");
}

/* The writer's stock mode (docs/reports/stock-answers.md): the PMR-171's layout row, the stock guard (1-11 only,
 * never 0 or 12-15, nothing for a row past 11), OpenPMR mode unchanged, the store's 10-11 erased before any chunk,
 * and a V3.7.7-sized image (1,369,200 bytes, to sector 11) written with 0 and 12-15 untouched. */
static int intact(uint32_t s) { return !memcmp(fl + s * SEC, ref + s * SEC, SEC); }
static int all_ff(uint32_t from, uint32_t to) { for (uint32_t i = from; i < to; i++) if (fl[i] != 0xFF) return 0; return 1; }
static void setup_pmr171(void) { setup(); CFG.model = FW_MODEL_PMR171; fw_init(&W, &OPS, &CFG); }
static void test_stock_mode(void)
{
    const uint32_t big = 1369200u, small = 1134380u, base = FW_APP_BASE - FW_FLASH_BASE;
    const fw_layout_t *l = fw_layout(FW_MODEL_PMR171);
    const fw_layout_t past = { FW_MODEL_PMR171, 12u, 10u, 13u }, low = { FW_MODEL_PMR171, 8u, 10u, 13u };
    fw_begin_t b, x;

    CHECK(l && l->stock_last == 11 && l->store_first == 10 && l->store_last == 13, "PMR-171 row: stock to 11, store 10-13");
    CHECK(!fw_layout(MODEL) && !fw_layout(FW_NOT_STATED), "a model with no row: none");
    for (uint32_t s = 0; s < 16; s++) CHECK(fw_stock_sector(l, s) == (s >= 1 && s <= 11), "stock guard, sector %u", s);
    CHECK(!fw_stock_sector(l, 0xFFFFFFFFu), "stock guard, sector -1");
    CHECK(fw_stock_range(l, 0x08020000u, 32) && fw_stock_range(l, 0x0817FFE0u, 32) && fw_stock_range(l, 0x08020000u, 11 * SEC),
          "stock guard: 1-11 in");
    CHECK(!fw_stock_range(l, 0x08000000u, 32) && !fw_stock_range(l, 0x0801FFE0u, 64), "stock guard: sector 0 out");
    CHECK(!fw_stock_range(l, 0x0817FFE0u, 64) && !fw_stock_range(l, 0x08180000u, 32) && !fw_stock_range(l, 0x081C0000u, 32) &&
          !fw_stock_range(l, 0x081E0000u, 32), "stock guard: 12-15 out");
    CHECK(!fw_stock_range(l, 0xFFFFFFE0u, 64) && !fw_stock_range(l, 0x08020000u, 0) && !fw_stock_range(l, 0x08020000u, 0xFFFFFFFFu),
          "stock guard: wrap, empty");
    int none = 1;
    for (uint32_t s = 0; s < 16; s++) if (fw_stock_sector(&past, s) || fw_stock_sector(&low, s) || fw_stock_sector(NULL, s)) none = 0;
    CHECK(none && !fw_stock_range(&past, 0x08020000u, 32) && !fw_stock_range(&low, 0x08020000u, 32) &&
          !fw_stock_range(NULL, 0x08020000u, 32), "a row past sector 11, below 9, or none: reaches nothing");

    /* OpenPMR mode unchanged: the update guard stops at 9 and a V3.7.7-sized image is refused */
    make_image(big, 93);
    begin_for(&b, big, 992); b.model = FW_MODEL_PMR171;
    setup_pmr171(); reset_flash(1); old_page(10, 0x5A); old_page(11, 0xA5);
    W.cfg.store_in_use = 0;
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == FW_R_IMAGE && F.nseq == 0 && protected_intact(),
          "OpenPMR mode: over an old settings page refused, nothing erased");
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0, "stock mode: the same file over the same page goes: the radio asked (L2)");
    CHECK(fw_guard_sector(11) && !fw_guard_sector(12) && !fw_guard_sector(0) && !fw_guard_range(0x08180000u, 32), "the update guard ends at 11");

    /* stock mode's refusals, nothing erased */
    x = b; x.model = FW_NOT_STATED;
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &x, 3700) == FW_R_MODEL && F.nseq == 0, "stock: model not stated refused");
    x = b; x.model = MODEL;
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &x, 3700) == FW_R_MODEL && F.nseq == 0, "stock: another model refused");
    x = b; x.size = 11 * SEC + 32;
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &x, 3700) == FW_R_IMAGE && F.nseq == 0, "stock: past sector 11 refused");
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3299) == FW_R_FLOOR && F.nseq == 0, "stock: under the floor refused");
    setup(); reset_flash(1);                              /* a radio whose model has no row */
    x = b; x.model = MODEL;
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &x, 3700) == FW_R_MODEL && F.nseq == 0 && protected_intact(),
          "stock: a radio with no layout row refused");

    /* a stock file that ends in 9: the store's 10-11 erased before any chunk is taken, 12-15 untouched */
    make_image(small, 94);
    begin_for(&b, small, 992); b.model = FW_MODEL_PMR171; b.erase = 1;
    setup_pmr171(); reset_flash(1);
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0, "stock BEGIN, a file to sector 9");
    for (int i = 0; i < 100 && W.state == FW_S_ERASING; i++) fw_poll(&W);
    CHECK(W.state == FW_S_RECEIVING && st_next() == 0 && all_ff(10 * SEC, 12 * SEC) && F.word0_op == -1,
          "the store's 10-11 blank before the first chunk");
    CHECK(run(small, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && !memcmp(fl + base, img, pad32(small)) &&
          all_ff(base + pad32(small), 12 * SEC), "written; 0xFF after it to the end of 11");
    CHECK(intact(0) && intact(12) && intact(13) && intact(14) && intact(15) && F.violations == 0 && W.guard_refused == 0,
          "0 and 12-15 untouched, nothing refused");

    /* the power gone in or after each erase (review 2, finding 3; L1): a sector with an old settings page goes while OpenPMR
     * is whole, and from sector 1 on nothing of the page is left. One with OpenPMR's own code goes only after sector 1, so
     * no half of it can start. 0: pages in both; 1: code in both; 2: code in 10, a page in 11; 3: pages with no mark left */
    static uint8_t was[11 * SEC];
    for (int kind = 0; kind < 4; kind++) for (int cut = 0; cut <= 11; cut++) {
        const int pages = kind == 0 ? 2 : kind == 2 ? 1 : 0;
        make_image(small, 94);
        begin_for(&b, small, 992); b.model = FW_MODEL_PMR171; b.erase = 1;
        setup_pmr171(); reset_flash(1);
        if (kind == 0 || kind == 3) old_page(10, 0x5A);
        if (kind != 1) old_page(11, 0xA5);
        if (kind == 3) { memset(fl + 10 * SEC, 0, 32); memset(fl + 11 * SEC, 0, 32); }
        memcpy(was, fl + SEC, sizeof was);
        (void)fw_begin_stock(&W, FW_LINK_USB, &b, 3700);
        for (int i = 0; i < 100 && F.nseq < cut && W.state == FW_S_ERASING; i++) fw_poll(&W);
        const int whole = !memcmp(was, fl + SEC, 9 * SEC), code = kind == 1 ? 2 : kind == 2 ? 1 : 0;   /* code from sector 10 on */
        CHECK(F.nseq == cut && whole == (cut <= pages) && (cut < pages || pages == 0 || all_ff((12u - (uint32_t)pages) * SEC, 12 * SEC))
              && (cut < 11 || all_ff(10 * SEC, 12 * SEC)) && intact(12) && intact(13), "kind %d, cut after %d erases: OpenPMR whole, or the old page gone", kind, cut);
        CHECK(!whole || !memcmp(was + 9 * SEC, fl + 10 * SEC, (size_t)code * SEC), "kind %d, cut after %d: no half of OpenPMR behind a whole sector 1 (L1)", kind, cut);
    }

    /* a page whose first word can't be read isn't known to be one: it waits for sector 1, as code does (L1) */
    make_image(small, 94);
    begin_for(&b, small, 992); b.model = FW_MODEL_PMR171; b.erase = 1;
    setup_pmr171(); reset_flash(1); old_page(10, 0x5A); old_page(11, 0xA5); ecc[10 * SEC / 32] = 1;
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0 && W.erase_list[0] == 11 && W.erase_list[1] == 1 && W.erase_list[W.n_erase - 1] == 10,
          "10 can't be read: 11, then 1, and 10 last (%u, %u, %u)", W.erase_list[0], W.erase_list[1], W.erase_list[W.n_erase - 1]);
    CHECK(run(small, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && all_ff(10 * SEC, 12 * SEC), "and it is blank at the end");

    /* nothing of 10-11 is given out in stock mode before the writer has erased it: a page holds key slots */
    for (int erase = 0; erase < 2; erase++) {
        uint8_t out[992], none_h[32], h[32];
        begin_for(&b, small, 992); b.model = FW_MODEL_PMR171; b.erase = (uint8_t)erase;
        setup_pmr171(); reset_flash(1);
        CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0 && fw_hash(&W, 11 * SEC, none_h) == 0, "stock BEGIN over blank 11, code in 10");
        setup_pmr171(); reset_flash(1); old_page(10, 0x5A); old_page(11, 0xA5);
        CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0 && F.nseq == 0 && fw_hash(&W, 11 * SEC, h) == 0 && !memcmp(h, none_h, 32),
              "erase %d: the hash of 1-11 says nothing of the pages", erase);
        for (uint32_t s = 10; s <= 11; s++) {
            memset(out, 0, sizeof out);
            int ff = fw_read(&W, (s - 1) * SEC, out, sizeof out) == 0;
            for (unsigned i = 0; i < sizeof out; i++) if (out[i] != 0xFF) ff = 0;
            CHECK(ff && fl[s * SEC] != 0xFF, "erase %d: a page in sector %u reads as blank", erase, s);
        }
    }

    /* V3.7.7's size: to sector 11 */
    make_image(big, 95);
    begin_for(&b, big, 992); b.model = FW_MODEL_PMR171; b.erase = 1;
    setup_pmr171(); reset_flash(1); old_page(10, 0x5A); old_page(11, 0xA5); W.cfg.store_in_use = 0;   /* 12-13 erased by the firmware: no store counts (L2) */
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0, "stock BEGIN, a V3.7.7-sized file");
    CHECK(run(big, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && !memcmp(fl + base, img, pad32(big)) &&
          all_ff(base + pad32(big), 12 * SEC), "V3.7.7-sized image written to sector 11");
    int order = F.nseq > 2 && F.seq[0] == 10 && F.seq[1] == 11 && F.seq[2] == 1, e10 = 0, e11 = 0;
    for (int i = 0; i < F.nseq; i++) { if (F.seq[i] < 1 || F.seq[i] > 11) order = 0; e10 |= F.seq[i] == 10; e11 |= F.seq[i] == 11; }
    CHECK(order && e10 && e11, "10 and 11 erased first, then sector 1, nothing outside 1-11 (%d erases)", F.nseq);
    CHECK(F.nseq == 11 && e10 + e11 == 2, "each sector once");
    CHECK(intact(0) && intact(12) && intact(13) && intact(14) && intact(15) && F.violations == 0 && W.guard_refused == 0,
          "0 and 12-15 untouched");
    CHECK(fw_flash_erase(&W, 12) == -1 && fw_flash_erase(&W, 0) == -1 && W.guard_refused == 2 && intact(0) && intact(12),
          "stock mode: the writer's own erase of 0 or 12 refused");

    /* the store kept (L5): a file that ends in 9 leaves an old settings page in 10-11, and only that: OpenPMR's code there goes */
    for (int kind = 0; kind < 3; kind++) {                /* pages in both; code in 10, a page in 11; code in both */
        make_image(small, 97);
        begin_for(&b, small, 992); b.model = FW_MODEL_PMR171;
        setup_pmr171(); reset_flash(1);
        if (kind == 0) old_page(10, 0x5A);
        if (kind < 2) old_page(11, 0xA5);
        memcpy(was, fl + 10 * SEC, 2 * SEC);
        CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0 && W.erase_list[0] == 1 && run(small, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && !memcmp(fl + base, img, pad32(small))
              && intact(0) && intact(12) && intact(13) && intact(14) && intact(15) && F.violations == 0, "store kept, kind %d: written, 0 and 12-15 as they were", kind);
        CHECK(kind == 0 ? !memcmp(fl + 10 * SEC, was, SEC) : all_ff(10 * SEC, 11 * SEC), "store kept, kind %d: sector 10", kind);
        CHECK(kind < 2 ? !memcmp(fl + 11 * SEC, was + SEC, SEC) : all_ff(11 * SEC, 12 * SEC), "store kept, kind %d: sector 11", kind);
    }
    make_image(big, 98);
    begin_for(&b, big, 992); b.model = FW_MODEL_PMR171;
    setup_pmr171(); reset_flash(1);
    CHECK(fw_begin_stock(&W, FW_LINK_USB, &b, 3700) == 0 && run(big, 992, FW_LINK_USB, -1, 1) == FW_S_DONE && !memcmp(fl + base, img, pad32(big))
          && intact(12) && intact(13) && F.violations == 0, "store kept: a file to sector 11 is written whole, 12-13 as they were");

    /* a new OpenPMR BEGIN on the same writer drops stock mode */
    make_image(small, 96);
    begin_for(&b, small, 992);
    CHECK(fw_begin(&W, FW_LINK_USB, &b, 3700) == 0 && W.stock == NULL && fw_flash_erase(&W, 12) == -1 && fw_flash_erase(&W, 0) == -1,
          "OpenPMR BEGIN after a stock one: its own guard");
}

int main(void)
{
    test_old_settings();
    test_hashes();
    test_guard();
    test_refusals();
    test_whole();
    test_stock_size();
    test_stock_mode();
    test_end_kicks();
    long cuts = test_power_cuts();
    long drops = test_drops();
    test_bad_chunks();
    test_flash_errors();
    test_sha_mismatch();
    printf("test_fwwriter: %s (%d checks, %d failed; %ld power cuts, %ld link drops)\n",
           fails ? "FAIL" : "ok", checks, fails, cuts, drops);
    return fails != 0;
}
