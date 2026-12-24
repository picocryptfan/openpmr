#define _DEFAULT_SOURCE   /* mmap, mprotect: the probe's faulting pages */
/* Host tests: the channel store against a fake flash with power cuts, and the
 * stock import from a made-up sector-14 block (no unit's data). */
#include "chanstore.h"
#include "chanimport.h"
#include "calib.h"
#include "channel_manager.h"

#include <stddef.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

/* ---- fake flash: sectors 12 and 13; a word is programmed once between erases */
static uint8_t fl[2][CHANSTORE_SECTOR_SIZE];
static long ops, cut_at = -1, erases[2];
static int dead, refused, torn_mode;   /* torn_mode 0: half the word, 1: garbage bits */

static int si(unsigned sec) { return sec == 12 ? 0 : sec == 13 ? 1 : -1; }
static const uint8_t *f_map(void *c, unsigned sec) { (void)c; return si(sec) < 0 ? NULL : fl[si(sec)]; }
static int f_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[32])
{
    (void)c;
    if (si(sec) < 0 || off % 32 || off >= CHANSTORE_SECTOR_SIZE) { refused++; return -1; }
    if (dead) return -1;
    uint8_t *p = fl[si(sec)] + off;
    for (int i = 0; i < 32; i++) if (p[i] != 0xFF) { refused++; return -1; }
    if (ops++ == cut_at) {
        for (int i = 0; i < 32; i++)
            p[i] = torn_mode ? (uint8_t)(w[i] & (0x5A ^ i)) : (i < 16 ? w[i] : 0xFF);
        dead = 1;
        return -1;
    }
    memcpy(p, w, 32);
    return 0;
}
static int f_erase(void *c, unsigned sec)
{
    (void)c;
    if (si(sec) < 0) { refused++; return -1; }
    if (dead) return -1;
    if (ops++ == cut_at) { memset(fl[si(sec)], 0xFF, CHANSTORE_SECTOR_SIZE / 2); dead = 1; return -1; }
    memset(fl[si(sec)], 0xFF, CHANSTORE_SECTOR_SIZE);
    erases[si(sec)]++;
    return 0;
}
static const struct chanstore_flash F = { NULL, f_map, f_prog, f_erase, NULL };

static struct chanstore st;
static uint8_t snap[2][CHANSTORE_SECTOR_SIZE];

static void wipe(void) { memset(fl, 0xFF, sizeof fl); ops = 0; cut_at = -1; dead = 0; }
static void boot(void) { dead = 0; cut_at = -1; CHECK(chanstore_open(&st, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK); }

static void rec_of(uint8_t *r, uint16_t ch, uint32_t ver)
{
    for (int i = 0; i < 116; i++) r[i] = (uint8_t)(ch * 7 + ver * 13 + i);
    memcpy(r, &ver, 4);
}
static uint32_t ver_of(uint16_t ch)   /* 0 none, else the version stored, ~0 if garbled */
{
    const uint8_t *p = chanstore_get(&st, ch);
    if (!p) return 0;
    uint32_t v; memcpy(&v, p, 4);
    uint8_t r[116]; rec_of(r, ch, v);
    return memcmp(r, p, 116) ? 0xFFFFFFFFu : v;
}

static void t_basics(void)
{
    wipe(); boot();
    CHECK(chanstore_blank(&st));
    CHECK(chanstore_get(&st, 5) == NULL);
    CHECK(chanstore_model_find(CHANSTORE_MODEL_PMR171)->channels == 1000);
    CHECK(chanstore_model_find(0) == NULL);
    uint8_t r[116]; rec_of(r, 5, 1);
    CHECK(chanstore_put(&st, 5, r, false) == CHS_OK);
    CHECK(chanstore_put(&st, 1000, r, false) == CHS_ERR_ARG);
    boot();
    CHECK(!chanstore_blank(&st) && ver_of(5) == 1 && ver_of(4) == 0);
    uint8_t x[16] = { 1, 1 };
    CHECK(chanstore_put_ext(&st, 5, x, false) == CHS_OK);
    boot();
    uint8_t g[16];
    CHECK(chanstore_get_ext(&st, 5, g) && memcmp(g, x, 16) == 0 && ver_of(5) == 1);
    /* sectors other than 12 and 13 refused before any flash call */
    struct chanstore z;
    long o = ops; int rf = refused;
    for (unsigned s = 0; s < 16; s++)
        if (s != 12 && s != 13) {
            CHECK(chanstore_open(&z, &F, s, 13, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
            CHECK(chanstore_open(&z, &F, 12, s, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
        }
    CHECK(chanstore_open(&z, &F, 12, 12, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
    CHECK(ops == o && refused == rf);
}

/* Fill: channels 0..n-1 at version 1. */
static void fill(uint16_t n)
{
    wipe(); boot();
    uint8_t r[116];
    for (uint16_t c = 0; c < n; c++) { rec_of(r, c, 1); CHECK(chanstore_put(&st, c, r, true) == CHS_OK); }
}

static int check_all(uint16_t n, uint16_t edited, uint32_t old, uint32_t now)
{
    int bad = 0;
    for (uint16_t c = 0; c < n; c++) {
        uint32_t v = ver_of(c);
        if (c == edited ? (v != old && v != now) : v != 1) bad++;
    }
    return bad;
}

/* A cut at every program step of a save, both kinds of torn word. */
static void t_cut_save(void)
{
    for (torn_mode = 0; torn_mode < 2; torn_mode++) {
        fill(10);
        memcpy(snap, fl, sizeof fl);
        int bad = 0, steps = 0;
        for (long k = 0; ; k++) {
            memcpy(fl, snap, sizeof fl); boot();
            uint8_t r[116]; rec_of(r, 3, 2);
            ops = 0; cut_at = k;
            int res = chanstore_put(&st, 3, r, false);
            if (res == CHS_OK) break;
            steps++;
            boot();
            bad += check_all(10, 3, 1, 2);
            rec_of(r, 3, 3);
            if (chanstore_put(&st, 3, r, false) != CHS_OK) bad++;
            boot();
            bad += check_all(10, 3, 3, 3);
        }
        CHECK(steps == 4);
        CHECK(bad == 0);
    }
    torn_mode = 0;
}

/* Edit channel 0 until the next save copies; cut at every step of that save. */
static void t_cut_compact(void)
{
    const uint16_t n = 100;
    fill(n);
    uint8_t r[116];
    uint32_t v = 1;
    int compactions = 0;
    while (compactions < 2) {          /* the second copy also has an erase to do first */
        uint32_t gen = st.gen;
        if ((uint32_t)st.next + 4u > CHANSTORE_WORDS && compactions == 1) break;
        rec_of(r, 0, ++v);
        CHECK(chanstore_put(&st, 0, r, true) == CHS_OK);
        if (st.gen != gen) compactions++;
    }
    CHECK(st.dirty[1 - st.active]);
    memcpy(snap, fl, sizeof fl);
    int bad = 0; long steps = 0;
    for (long k = 0; ; k++) {
        memcpy(fl, snap, sizeof fl); boot();
        rec_of(r, 0, v + 1);
        ops = 0; cut_at = k;
        if (chanstore_put(&st, 0, r, true) == CHS_OK) break;
        steps++;
        boot();
        if (check_all(n, 0, v, v + 1)) bad++;
        (void)chanstore_service(&st, true);
        rec_of(r, 0, v + 2);
        if (chanstore_put(&st, 0, r, true) != CHS_OK) bad++;
        boot();
        if (check_all(n, 0, v + 2, v + 2)) bad++;
    }
    printf("chanstore: a copy of %u channels cut at each of its %ld steps\n", n, steps);
    CHECK(steps == 1 + 4 * n + 1 + 4);   /* erase, copy, header, the new entry */
    CHECK(bad == 0);
    /* both sectors with good headers: the newer one wins, the older waits for an erase */
    memcpy(fl, snap, sizeof fl); boot();
    rec_of(r, 0, v + 1);
    CHECK(chanstore_put(&st, 0, r, true) == CHS_OK);
    boot();
    CHECK(check_all(n, 0, v + 1, v + 1) == 0 && st.dirty[1 - st.active]);
    CHECK(chanstore_service(&st, false));
    CHECK(!chanstore_service(&st, true));
    boot();
    CHECK(!st.dirty[0] && !st.dirty[1] && check_all(n, 0, v + 1, v + 1) == 0);
}

static void t_bad_crc_busy_full(void)
{
    fill(10);
    uint8_t r[116]; rec_of(r, 2, 2);
    CHECK(chanstore_put(&st, 2, r, false) == CHS_OK);
    uint8_t *p = (uint8_t *)chanstore_get(&st, 2);
    p[40] ^= 0x10;                      /* the newest copy of 2 goes bad */
    boot();
    CHECK(ver_of(2) == 1 && check_all(10, 2, 1, 1) == 0);
    /* busy: a copy needed, the other sector waiting for an erase, no erase allowed */
    fill(900);
    uint32_t v = 1; int busy = 0;
    for (int i = 0; i < 2000 && !busy; i++) {
        rec_of(r, 7, ++v);
        int res = chanstore_put(&st, 7, r, false);
        if (res == CHS_BUSY) { busy = 1; v--; }
        else CHECK(res == CHS_OK);
    }
    CHECK(busy);
    CHECK(check_all(900, 7, v, v) == 0);
    rec_of(r, 7, ++v);
    CHECK(chanstore_put(&st, 7, r, true) == CHS_OK);
    boot();
    CHECK(check_all(900, 7, v, v) == 0);
    /* full: 1000 channels fit, then exts that need a word each (not inline, chanstore.h)
     * until there is no room; inline ones: t_capacity */
    fill(1000);
    uint8_t x[16] = { 2 };
    int full = 0, ok = 0;
    for (uint16_t c = 0; c < 1000 && !full; c++) {
        int res = chanstore_put_ext(&st, c, x, true);
        if (res == CHS_ERR_FULL) full = 1; else if (res == CHS_OK) ok++;
    }
    CHECK(full && ok == (int)(CHANSTORE_WORDS - 1 - 4000 - CHANSTORE_EXT_RESERVE));
    rec_of(r, 9, 1);
    CHECK(chanstore_put(&st, 9, r, true) == CHS_OK);   /* a channel edit still fits */
    boot();
    CHECK(check_all(1000, 9, 1, 1) == 0);
}

/* A made-up stock block: magic 1, three channels with frequencies. */
static uint8_t blk[CALIB_STORE_SIZE];

/* What the import should store for stock record sr: its byte i at i + 0x24, its
 * last 0x24 bytes at 0x00 (chan_record_t counts from the block, channel_manager.h). */
static int same_as_stock(const uint8_t *got, const uint8_t *sr)
{
    return got && memcmp(got + 0x24, sr, 0x50) == 0 && memcmp(got, sr + 0x50, 0x24) == 0;
}
static void t_import(void)
{
    memset(blk, 0, sizeof blk);
    blk[0] = 1;
    const uint16_t chs[3] = { 0, 17, 999 };
    for (int i = 0; i < 3; i++) {
        uint8_t *rr = blk + CALIB_CHANNEL_BASE + chs[i] * CALIB_CHANNEL_SIZE;
        for (int b = 0; b < 0x74; b++) rr[b] = (uint8_t)(b + i);
        uint32_t f = 145500000u + i * 25000u;
        memcpy(rr + 0x18, &f, 4);
    }
    uint8_t *w1000 = blk + CALIB_CHANNEL_BASE + 1000 * CALIB_CHANNEL_SIZE;
    w1000[0x18] = 1;                    /* record 1000: not one of ours */
    static uint8_t copy[CALIB_STORE_SIZE];
    memcpy(copy, blk, sizeof blk);
    CHECK(chanimport_valid(blk, sizeof blk));
    CHECK(!chanimport_valid(blk, 100));
    struct chanimport im = { blk, sizeof blk, 0, 0, 0, 0 };
    wipe(); boot();
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    boot();
    int n = 0;
    for (uint16_t c = 0; c < 1000; c++) if (chanstore_get(&st, c)) n++;
    CHECK(n == 3);
    for (int i = 0; i < 3; i++)
        CHECK(same_as_stock(chanstore_get(&st, chs[i]), blk + CALIB_CHANNEL_BASE + chs[i] * CALIB_CHANNEL_SIZE));
    CHECK(memcmp(copy, blk, sizeof blk) == 0);
    /* a cut during the import leaves a blank store, and it runs again */
    for (long k = 0; k < 4; k++) {
        wipe(); boot(); cut_at = k;
        CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) != CHS_OK);
        boot();
        CHECK(chanstore_blank(&st));
        CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
        boot();
        CHECK(!chanstore_blank(&st) && chanstore_get(&st, 17));
    }
    /* importing again on purpose replaces what was there */
    uint8_t r[116]; rec_of(r, 5, 1);
    CHECK(chanstore_put(&st, 5, r, true) == CHS_OK);
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    boot();
    CHECK(chanstore_get(&st, 5) == NULL && chanstore_get(&st, 999));
    memset(blk, 0xFF, 4);
    CHECK(!chanimport_valid(blk, sizeof blk));
}

/* Wear: erases per sector for edits of one channel with n in use. */
static void t_wear(void)
{
    const uint16_t ns[3] = { 100, 500, 1000 };
    for (int i = 0; i < 3; i++) {
        fill(ns[i]);
        erases[0] = erases[1] = 0;
        uint8_t r[116];
        const long edits = 20000;
        for (long e = 0; e < edits; e++) {
            rec_of(r, 1, (uint32_t)e + 2);
            if (chanstore_put(&st, 1, r, true) != CHS_OK) { fails++; break; }
        }
        double per = (double)edits / (double)(erases[0] + erases[1]);
        printf("chanstore: %u channels in use: %.0f edits per erase; 10 years at 50 a day: %.0f erases per sector\n",
               ns[i], per, 50.0 * 3652 / per / 2);
    }
}

/* ---- a fake flash whose marked pages fault on any read (mprotect): the probe */
static uint8_t *pf;
static uint8_t prot[2][CHANSTORE_SECTOR_SIZE / 4096];
static const uint8_t *p_map(void *c, unsigned sec) { (void)c; return si(sec) < 0 ? NULL : pf + (size_t)si(sec) * CHANSTORE_SECTOR_SIZE; }
static int p_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[32]) { (void)c; (void)sec; (void)off; (void)w; refused++; return -1; }
static int p_erase(void *c, unsigned sec) { (void)c; (void)sec; refused++; return -1; }
static int p_read(void *c, unsigned sec, uint32_t off) { (void)c; return si(sec) >= 0 && !prot[si(sec)][off / 4096]; }
static const struct chanstore_flash P = { NULL, p_map, p_prog, p_erase, p_read };
static int p_open(struct chanstore *ps)   /* fl copied in, then the marked pages made unreadable */
{
    mprotect(pf, 2u * CHANSTORE_SECTOR_SIZE, PROT_READ | PROT_WRITE);
    memcpy(pf, fl, sizeof fl);
    for (int i = 0; i < 2; i++)
        for (unsigned g = 0; g < sizeof prot[0]; g++)
            if (prot[i][g]) mprotect(pf + (size_t)i * CHANSTORE_SECTOR_SIZE + g * 4096u, 4096, PROT_NONE);
    return chanstore_open(ps, &P, 12, 13, CHANSTORE_MODEL_PMR171);
}

static void t_probe(void)
{
    pf = mmap(NULL, 2u * CHANSTORE_SECTOR_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(pf != MAP_FAILED && sysconf(_SC_PAGESIZE) == 4096);
    if (pf == MAP_FAILED || sysconf(_SC_PAGESIZE) != 4096) return;
    static struct chanstore ps;
    fill(200);                                  /* sector 12: header, channels 0-199 in words 1-800 */
    const int r0 = refused;
    memset(prot, 0, sizeof prot); prot[0][2] = 1;   /* words 256-383 fault: channels 63-95 */
    CHECK(p_open(&ps) == CHS_OK && !chanstore_blank(&ps));
    CHECK(chanstore_get(&ps, 0) && chanstore_get(&ps, 199) && !chanstore_get(&ps, 70) && !chanstore_get(&ps, 64));
    memset(prot, 0, sizeof prot); prot[0][0] = 1;   /* a torn header: bad, and its sector dirty */
    CHECK(p_open(&ps) == CHS_OK && chanstore_blank(&ps) && chanstore_service(&ps, false));
    memset(prot, 0, sizeof prot); prot[1][31] = 1;  /* sector 13 cut mid-erase: blank bytes, a faulting page */
    CHECK(p_open(&ps) == CHS_OK && !chanstore_blank(&ps) && chanstore_service(&ps, false));
    memset(prot, 0, sizeof prot);
    CHECK(p_open(&ps) == CHS_OK && !chanstore_service(&ps, false));
    CHECK(refused == r0);
    munmap(pf, 2u * CHANSTORE_SECTOR_SIZE);
}

static bool src_none(void *c, uint16_t ch, uint8_t *rec) { (void)c; (void)ch; (void)rec; return false; }

static void t_tx_copy(void)
{
    fill(1000);
    uint8_t r[116];
    uint32_t v = 2;
    while (st.next + 4u <= CHANSTORE_WORDS) { rec_of(r, 5, v++); CHECK(chanstore_put(&st, 5, r, true) == CHS_OK); }
    const long o = ops;
    rec_of(r, 5, v);
    CHECK(chanstore_put(&st, 5, r, false) == CHS_BUSY && ops == o && ver_of(5) == v - 1);
    CHECK(chanstore_rebuild(&st, src_none, NULL, false) == CHS_BUSY && ops == o);
    CHECK(chanstore_put(&st, 5, r, true) == CHS_OK && ver_of(5) == v && ops > o);
}

static void t_same(void)
{
    fill(10);
    uint8_t r[116], x[CHANSTORE_EXT_SIZE] = { 1, 2 };
    rec_of(r, 3, 1);
    long o = ops;
    CHECK(chanstore_put(&st, 3, r, true) == CHS_OK && ops == o);
    rec_of(r, 3, 2);
    CHECK(chanstore_put(&st, 3, r, true) == CHS_OK && ops == o + 4);
    CHECK(chanstore_put_ext(&st, 3, x, true) == CHS_OK);
    o = ops;
    CHECK(chanstore_put_ext(&st, 3, x, true) == CHS_OK && ops == o);
    boot();
    uint8_t g[16];
    CHECK(ver_of(3) == 2 && chanstore_get_ext(&st, 3, g) && g[1] == 2);
}

static void set_hdr(int i, uint8_t layout, uint32_t gen)
{
    uint8_t *h = fl[i];
    h[14] = layout;
    memcpy(h + 4, &gen, 4);
    const uint32_t c = chanstore_crc32(h, 28);
    memcpy(h + 28, &c, 4);
}

static void t_layout(void)
{
    fill(20);                                   /* sector 12: layout 2, generation 1 */
    set_hdr(0, CHANSTORE_REC_LAYOUT + 1, 1);
    memcpy(snap, fl, sizeof fl);
    const long e0 = erases[0] + erases[1], o = ops;
    boot();
    CHECK(chanstore_readonly(&st) && chanstore_blank(&st) && !chanstore_import_ok(&st));
    uint8_t r[116], x[CHANSTORE_EXT_SIZE] = { 1 };
    rec_of(r, 1, 9);
    CHECK(chanstore_put(&st, 1, r, true) == CHS_ERR_LAYOUT && chanstore_put_ext(&st, 1, x, true) == CHS_ERR_LAYOUT);
    CHECK(chanstore_rebuild(&st, src_none, NULL, true) == CHS_ERR_LAYOUT && !chanstore_service(&st, true));
    CHECK(ops == o && erases[0] + erases[1] == e0 && !memcmp(snap, fl, sizeof fl));
    set_hdr(0, CHANSTORE_REC_LAYOUT, 1);        /* the matching image back: nothing lost */
    boot();
    CHECK(!chanstore_readonly(&st) && ver_of(19) == 1);
    memcpy(fl[1], fl[0], 32);                   /* sector 13: a newer store of another layout */
    set_hdr(1, CHANSTORE_REC_LAYOUT + 1, 2);
    memcpy(snap, fl, sizeof fl);
    boot();
    CHECK(chanstore_readonly(&st) && ver_of(19) == 1 && chanstore_put(&st, 19, r, true) == CHS_ERR_LAYOUT);
    CHECK(!chanstore_service(&st, true) && !memcmp(snap, fl, sizeof fl));
    wipe();                                     /* a torn header with our magic: no import */
    memset(fl[0], 0, 32);
    const uint32_t m = CHANSTORE_MAGIC;
    memcpy(fl[0], &m, 4);
    boot();
    CHECK(chanstore_blank(&st) && !chanstore_import_ok(&st) && !chanstore_readonly(&st));
    wipe(); boot();
    CHECK(chanstore_import_ok(&st));
}

static void t_import_range(void)
{
    memset(blk, 0, sizeof blk);
    blk[0] = 1;
    for (int i = 0; i < 3; i++) {
        uint8_t *rr = blk + CALIB_CHANNEL_BASE + i * CALIB_CHANNEL_SIZE;
        const uint32_t f = i == 1 ? 9000000u : 145500000u;   /* channel 1: below the range */
        memcpy(rr + 0x18, &f, 4);
        memcpy(rr + 0x1C, &f, 4);
        rr[0x21] = rr[0x22] = i == 2 ? 12 : 6;               /* channel 2: no such mode */
    }
    struct chanimport im = { blk, sizeof blk, 100000000u, 480000000u, 9, 0 };
    wipe(); boot();
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    CHECK(im.skipped == 2 && chanstore_get(&st, 0) && !chanstore_get(&st, 1) && !chanstore_get(&st, 2));
}

/* scan-remote-stop: the record the stock writes when a channel never stored is stepped onto (its fields, made up here
 * from the disassembly at 0x080556D0): skipped, not counted. Anything the user changed in it, and it is kept. */
static void stock_empty(uint8_t *rr, uint16_t ch)
{
    const uint32_t f = 100000u;
    memset(rr, 0, CALIB_CHANNEL_SIZE);
    memcpy(rr, &ch, 2);
    memcpy(rr + 0x03, "RENAME", 6);
    memcpy(rr + 0x18, &f, 4); memcpy(rr + 0x1C, &f, 4);
    rr[0x21] = rr[0x22] = 5;                                  /* WFM */
    rr[0x24] = 0x80; rr[0x2F] = 4; rr[0x30] = 2; rr[0x3E] = 50;
    rr[0x40] = 0x36; rr[0x45] = 12; rr[0x4B] = 0x11;          /* from the radio's state: any value */
}
static void t_import_empty(void)
{
    memset(blk, 0, sizeof blk);
    blk[0] = 1;
#define RR(c) (blk + CALIB_CHANNEL_BASE + (c) * CALIB_CHANNEL_SIZE)
    for (uint16_t c = 0; c < 16; c++) stock_empty(RR(c), c);
    RR(1)[0x40] = 0x11; RR(1)[0x45] = 3; RR(1)[0x4B] = 5;     /* another squelch, gain and band: still the stock's */
    const uint32_t vhf = 145500000u, lw = 198000u, tone = 12;
    memcpy(RR(2) + 0x18, &vhf, 4); memcpy(RR(2) + 0x1C, &vhf, 4);   /* a station under the name RENAME */
    memcpy(RR(3) + 0x18, &lw, 4);                             /* RX moved */
    memcpy(RR(4) + 0x1C, &vhf, 4);                             /* TX moved */
    memcpy(RR(5) + 0x03, "RENAMED", 7);                       /* a name of the user's */
    memset(RR(6) + 0x03, 0, 6);                               /* no name */
    RR(7)[0x21] = 2;                                          /* RX mode */
    RR(8)[0x22] = 6;                                          /* TX mode */
    memcpy(RR(9) + 0x34, &tone, 4);                           /* TX tone */
    memcpy(RR(10) + 0x38, &tone, 4);                          /* RX tone */
    RR(11)[0x02] = 1;                                         /* DMR */
    RR(12)[0x24] = 0x81;                                      /* another flag */
    RR(13)[0x00] = 99;                                        /* another channel's number */
    struct chanimport im = { blk, sizeof blk, 100000u, 480000000u, 9, 0 };
    wipe(); boot();
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    boot();
    for (uint16_t c = 0; c < 16; c++) {
        const int kept = c >= 2 && c <= 13;
        if (!!chanstore_get(&st, c) != kept) printf("import empty: channel %u\n", c);
        CHECK(!!chanstore_get(&st, c) == kept);
    }
    CHECK(im.skipped == 0);
    /* nothing else stored: the store is made all the same, and the next start doesn't import again */
    memset(blk, 0, sizeof blk);
    blk[0] = 1;
    for (uint16_t c = 0; c < 34; c++) stock_empty(RR(c), c);
    wipe(); boot();
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    boot();
    CHECK(!chanstore_import_ok(&st) && !chanstore_get(&st, 0) && !chanstore_get(&st, 33));
#undef RR
}

/* One channel set from the stock record's own layout (docs/stock-firmware.md
 * § Channel record, offsets from the record's start), read back by field. */
static void t_import_fields(void)
{
    memset(blk, 0, sizeof blk);
    blk[0] = 1;
    uint8_t *rr = blk + CALIB_CHANNEL_BASE + 42 * CALIB_CHANNEL_SIZE;
    const uint16_t num = 42; const uint32_t rx = 145500000u, tx = 145100000u, fl = 0x80u,
        ttone = 12, rtone = 19, dmrid = 0x00123456u;
    const uint16_t fpath = 37;
    memcpy(rr + 0x00, &num, 2);
    rr[0x02] = 0;                                   /* analogue */
    memcpy(rr + 0x03, "REPEATER-1\0\0", 12);
    memcpy(rr + 0x18, &rx, 4);
    memcpy(rr + 0x1C, &tx, 4);
    rr[0x21] = 6; rr[0x22] = 5;                     /* RX, TX CAT modes */
    memcpy(rr + 0x24, &fl, 4);
    memcpy(rr + 0x32, &fpath, 2);
    memcpy(rr + 0x34, &ttone, 4);
    memcpy(rr + 0x38, &rtone, 4);
    rr[0x4B] = 9;                                   /* band */
    memcpy(rr + 0x50, &dmrid, 4);
    rr[0x73] = 0xA5;                                /* the record's last byte */
    struct chanimport im = { blk, sizeof blk, 100000000u, 480000000u, 9, 0 };
    wipe(); boot();
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    const uint8_t *g = chanstore_get(&st, 42);
    CHECK(g != NULL);
    if (!g) return;
    chan_record_t r; memcpy(&r, g, sizeof r);
    uint16_t n2; memcpy(&n2, &r._pre[0x24], 2);
    uint32_t id2; memcpy(&id2, &r._pre[0x00], 4);   /* the record's +0x50, at 0x00 */
    CHECK(n2 == num && r._pre[0x26] == 0);
    CHECK(memcmp(r.name, "REPEATER-1", 10) == 0 && r.name[10] == 0);
    CHECK(r.rx_hz == rx && r.tx_hz == tx);
    CHECK(r.rx_mode == 6 && r.tx_mode == 5);
    CHECK(r.flags == fl && r.filter_path == fpath);
    CHECK(r.tx_ctcss == ttone && r.rx_ctcss == rtone && r.band == 9);
    CHECK(id2 == dmrid && ((const uint8_t *)&r)[0x23] == 0xA5);
}

static void t_wear_ext(void)
{
    fill(1000);
    uint8_t x[CHANSTORE_EXT_SIZE] = { 1 }, r[116];
    uint16_t n = 0;
    while (n < 1000 && chanstore_put_ext(&st, n, x, true) == CHS_OK) n++;
    erases[0] = erases[1] = 0;
    const long edits = 20000;
    for (long e = 0; e < edits; e++) {
        rec_of(r, 1, (uint32_t)e + 2);
        if (chanstore_put(&st, 1, r, true) != CHS_OK) { fails++; break; }
    }
    const double per = (double)edits / (double)(erases[0] + erases[1]);
    const double ten = 50.0 * 3652 / per / 2;
    printf("chanstore: 1000 channels and %u exts: %.0f edits per erase; 10 years at 50 a day: %.0f erases per sector\n",
           n, per, ten);
    CHECK(n > 0 && ten < 10000.0);
}

/* rx-readback: a copy whose first program fails without landing leaves nothing to erase */
static bool one_src(void *ctx, uint16_t c, uint8_t *rec)
{
    (void)ctx;
    if (c)
        return false;
    rec_of(rec, 0, 1);
    return true;
}
static void t_failed_copy(void)
{
    wipe();
    boot();
    CHECK(chanstore_import_ok(&st));
    dead = 1;
    CHECK(chanstore_rebuild(&st, one_src, NULL, true) != CHS_OK);
    dead = 0;
    const long e = erases[0] + erases[1];
    CHECK(!chanstore_service(&st, true) && erases[0] + erases[1] == e);
    boot();
    CHECK(chanstore_import_ok(&st) && chanstore_rebuild(&st, one_src, NULL, true) == CHS_OK && ver_of(0) == 1);
    CHECK(erases[0] + erases[1] == e);
}

/* pf2-fix: an erase that keeps failing is tried CHANSTORE_ERASE_TRIES times, then not again */
static long erase_calls;
static int erase_bad;
static int b_erase(void *c, unsigned sec) { erase_calls++; return erase_bad ? -1 : f_erase(c, sec); }
static void t_erase_cap(void)
{
    static const struct chanstore_flash B = { NULL, f_map, f_prog, b_erase, NULL };
    wipe();
    CHECK(chanstore_open(&st, &B, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
    uint8_t r[CHANSTORE_MAX_REC];
    uint32_t v = 1;
    while (st.active < 0 || !st.dirty[1 - st.active]) {   /* edits until a copy leaves a sector to erase */
        rec_of(r, 1, v++);
        if (chanstore_put(&st, 1, r, true) != CHS_OK || v > 100000u) { fails++; return; }
    }
    erase_bad = 1;
    erase_calls = 0;
    CHECK(chanstore_erase_stuck(&st) == 0);
    for (int k = 0; k < 10; k++)
        (void)chanstore_service(&st, true);
    CHECK(erase_calls == CHANSTORE_ERASE_TRIES);
    CHECK(chanstore_erase_stuck(&st) == st.sector[1 - st.active]);
    CHECK(chanstore_service(&st, true));             /* still waits for its erase */
    rec_of(r, 2, 7);
    CHECK(chanstore_put(&st, 2, r, true) == CHS_OK);   /* the active sector still takes saves */
    erase_bad = 0;
    boot();                                           /* the next boot tries again */
    CHECK(chanstore_erase_stuck(&st) == 0);
    CHECK(!chanstore_service(&st, true) && erase_calls == CHANSTORE_ERASE_TRIES);   /* f_erase now, not b_erase */
    CHECK(ver_of(2) == 7);
}

/* ---- chan-capacity: 1000 channels, each with its ext */
static void ext_of(uint8_t *x, uint16_t ch, uint8_t v)   /* an inline ext: version 1, bytes 2-5 */
{
    memset(x, 0, CHANSTORE_EXT_SIZE);
    x[0] = 1; x[2] = (uint8_t)(v % 6); x[3] = (uint8_t)(ch % 105); x[4] = (uint8_t)(ch & 1); x[5] = (uint8_t)(v + ch % 25);
}
static int ext_is(uint16_t ch, const uint8_t *x)
{
    uint8_t g[CHANSTORE_EXT_SIZE];
    return chanstore_get_ext(&st, ch, g) && !memcmp(g, x, CHANSTORE_EXT_SIZE);
}
static int exts_bad(uint16_t skip, uint8_t v)   /* channels other than skip: ext_of(c, v), 7 as v too */
{
    int bad = 0;
    uint8_t x[CHANSTORE_EXT_SIZE];
    for (uint16_t c = 0; c < 1000; c++) { ext_of(x, c, v); if (c != skip && !ext_is(c, x)) bad++; }
    return bad;
}
static int all_exts(uint16_t from, uint16_t to, uint8_t v)
{
    int bad = 0;
    uint8_t x[CHANSTORE_EXT_SIZE];
    for (uint16_t c = from; c < to; c++) { ext_of(x, c, v); if (chanstore_put_ext(&st, c, x, true) != CHS_OK) bad++; }
    return bad;
}

static void t_capacity(void)
{
    fill(1000);
    CHECK(all_exts(0, 1000, 1) == 0 && chanstore_live_words(&st) == 4001);
    boot();
    CHECK(exts_bad(0xFFFF, 1) == 0 && check_all(1000, 0xFFFF, 1, 1) == 0);
    uint8_t x[CHANSTORE_EXT_SIZE], r[116];
    int bad = 0;
    for (uint16_t c = 0; c < 1000; c++) {      /* every channel saved with its ext (CHAN_SET, the panel) */
        rec_of(r, c, 2); ext_of(x, c, 2);
        if (chanstore_put_both(&st, c, r, x, true) != CHS_OK) bad++;
    }
    CHECK(bad == 0);
    rec_of(r, 10, 3);                           /* a record alone keeps the inline ext */
    CHECK(chanstore_put(&st, 10, r, true) == CHS_OK);
    boot();
    CHECK(exts_bad(0xFFFF, 2) == 0 && ver_of(10) == 3 && ver_of(999) == 2);
    /* an ext of another form needs a word: the reserve holds, a refused save writes nothing */
    uint8_t y[CHANSTORE_EXT_SIZE] = { 2 };
    int full = 0, ok = 0;
    for (uint16_t c = 0; c < 1000 && !full; c++) {
        int res = chanstore_put_ext(&st, c, y, true);
        if (res == CHS_ERR_FULL) full = 1; else if (res == CHS_OK) ok++;
    }
    CHECK(full && ok == (int)(CHANSTORE_WORDS - 1 - 4000 - CHANSTORE_EXT_RESERVE));
    memcpy(snap, fl, sizeof fl);
    const long o = ops;
    rec_of(r, 999, 4);
    CHECK(chanstore_put_both(&st, 999, r, y, true) == CHS_ERR_FULL && ops == o && !memcmp(snap, fl, sizeof fl));
    boot();
    ext_of(x, 999, 2);
    CHECK(ver_of(999) == 2 && ext_is(999, x));
}

/* A cut at every program and erase step of a record-and-ext save that copies first. */
static void t_cut_both(void)
{
    for (torn_mode = 0; torn_mode < 2; torn_mode++) {
        fill(1000);
        CHECK(all_exts(0, 1000, 1) == 0);
        uint8_t x1[CHANSTORE_EXT_SIZE], x2[CHANSTORE_EXT_SIZE], x3[CHANSTORE_EXT_SIZE], r[116];
        ext_of(x1, 7, 1); ext_of(x3, 7, 3);
        while (st.next + 4u <= CHANSTORE_WORDS) {   /* the sector to its end: the save copies */
            CHECK(chanstore_put_ext(&st, 7, x3, true) == CHS_OK);
            CHECK(chanstore_put_ext(&st, 7, x1, true) == CHS_OK);
        }
        memcpy(snap, fl, sizeof fl);
        ext_of(x1, 5, 1); ext_of(x2, 5, 2); rec_of(r, 5, 2);
        boot();                                 /* the steps of the save: a copy and the entry */
        long n = ops;
        CHECK(chanstore_put_both(&st, 5, r, x2, true) == CHS_OK);
        n = ops - n;
        CHECK(n > 4000);
        const long edge = torn_mode ? 8 : 48, every = torn_mode ? 61 : 11;   /* each step near the ends */
        int done = 0, cuts = 0;
        for (long k = 0; k <= n && !done; k++) {
            if (k > edge && k < n - edge && k % every)
                continue;
            memcpy(fl, snap, sizeof fl);
            boot();
            cut_at = ops + k;
            const int res = chanstore_put_both(&st, 5, r, x2, true);
            const int hit = dead;
            boot();
            const int was = ver_of(5) == 1 && ext_is(5, x1), now = ver_of(5) == 2 && ext_is(5, x2);
            CHECK(was || now);
            if (k % 100 == 0 || !hit)
                CHECK(check_all(1000, 5, 1, 2) == 0 && exts_bad(5, 1) == 0);
            if (!hit) { CHECK(res == CHS_OK && now); done = 1; } else cuts++;
        }
        CHECK(done); CHECK(cuts > 60);
    }
    torn_mode = 0;
}

/* A layout 2 store (what builds before chan-capacity wrote) opens, fills and moves to layout 3. */
static void t_old_store(void)
{
    fill(1000);
    CHECK(all_exts(0, 55, 1) == 0);             /* the 55 exts a layout 2 store had room for */
    set_hdr(0, CHANSTORE_REC_LAYOUT_2, 1);
    boot();
    CHECK(!chanstore_readonly(&st) && st.layout == CHANSTORE_REC_LAYOUT_2);
    CHECK(check_all(1000, 0xFFFF, 1, 1) == 0 && exts_bad(0xFFFF, 1) == 1000 - 55);
    uint8_t x[CHANSTORE_EXT_SIZE], r[116];
    rec_of(r, 60, 2); ext_of(x, 60, 2);
    memcpy(snap, fl, sizeof fl);
    const long o = ops;
    CHECK(chanstore_put_both(&st, 60, r, x, false) == CHS_BUSY && ops == o && !memcmp(snap, fl, sizeof fl));
    CHECK(all_exts(55, 1000, 1) == 0);          /* ext words until the sector fills, then the copy */
    CHECK(st.layout == CHANSTORE_REC_LAYOUT && fl[st.active][14] == CHANSTORE_REC_LAYOUT);
    CHECK(chanstore_put_both(&st, 60, r, x, true) == CHS_OK);
    boot();
    CHECK(st.layout == CHANSTORE_REC_LAYOUT && check_all(1000, 60, 2, 2) == 0 && exts_bad(60, 1) == 0 && ext_is(60, x));
}

/* chan-capacity review: a check for each store rule the tests above let a mutant through */
static void t_review(void)
{
    uint8_t r[116], x[CHANSTORE_EXT_SIZE], y[CHANSTORE_EXT_SIZE], g[CHANSTORE_EXT_SIZE], e20[CHANSTORE_EXT_SIZE];
    /* an ext with byte 1 or a byte past 5 set is not inline: kept whole, now and after a copy */
    fill(10);
    ext_of(x, 1, 1); x[1] = 7;
    ext_of(y, 2, 1); y[15] = 9;
    CHECK(!chanstore_ext_inline(&st, x) && !chanstore_ext_inline(&st, y));
    rec_of(r, 1, 2); CHECK(chanstore_put_both(&st, 1, r, x, true) == CHS_OK && ext_is(1, x));
    rec_of(r, 2, 2); CHECK(chanstore_put_both(&st, 2, r, y, true) == CHS_OK && ext_is(2, y));
    /* a channel with an ext and no record: its inline ext still takes a word, and a copy keeps it */
    ext_of(e20, 20, 1); CHECK(chanstore_put_ext(&st, 20, e20, true) == CHS_OK);
    CHECK(chanstore_live_words(&st) == 1u + 40u + 3u);
    ext_of(g, 7, 3);
    const int a = st.active;
    for (int i = 0; i < 5000 && st.active == a; i++) { g[2] ^= 1; CHECK(chanstore_put_ext(&st, 7, g, true) == CHS_OK); }
    CHECK(st.active != a);
    boot();
    CHECK(ver_of(1) == 2 && ext_is(1, x) && ver_of(2) == 2 && ext_is(2, y) && ext_is(20, e20) && ext_is(7, g));
    /* a chan+ext entry with a byte of its inline ext changed fails its CRC: the older entries stand */
    rec_of(r, 3, 2); ext_of(x, 3, 2);
    CHECK(chanstore_put_both(&st, 3, r, x, true) == CHS_OK && ver_of(3) == 2 && ext_is(3, x));
    fl[st.active][(uint32_t)st.chan[3] * CHANSTORE_FW + 4u + 116u] ^= 0x01;
    boot();
    CHECK(ver_of(3) == 1 && !chanstore_get_ext(&st, 3, g));
    /* the same kind of entry in a sector whose header says layout 2 is not read */
    rec_of(r, 4, 2); ext_of(x, 4, 2);
    CHECK(chanstore_put_both(&st, 4, r, x, true) == CHS_OK && ver_of(4) == 2);
    set_hdr(st.active, CHANSTORE_REC_LAYOUT_2, st.gen);
    boot();
    CHECK(st.layout == CHANSTORE_REC_LAYOUT_2 && ver_of(4) == 1 && !chanstore_get_ext(&st, 4, g));
    /* the reserve full of exts that need a word: an inline ext of a channel with a record is still taken */
    fill(1000);
    CHECK(all_exts(0, 1000, 1) == 0);
    uint8_t q[CHANSTORE_EXT_SIZE] = { 2 };
    int n = 0;
    for (uint16_t c = 0; c < 1000 && chanstore_put_ext(&st, c, q, true) == CHS_OK; c++) n++;
    CHECK(n == (int)(CHANSTORE_WORDS - 1 - 4000 - CHANSTORE_EXT_RESERVE));
    ext_of(x, 998, 4);
    CHECK(chanstore_put_ext(&st, 998, x, true) == CHS_OK && ext_is(998, x));
    /* a record and an ext that needs a word, saved at the sector's last 4 words: copied first, both kept */
    for (int i = 0; i < 200 && st.next != CHANSTORE_WORDS - 4u; i++) { x[2] ^= 1; CHECK(chanstore_put_ext(&st, 998, x, true) == CHS_OK); }
    CHECK(st.next == CHANSTORE_WORDS - 4u);
    uint8_t q2[CHANSTORE_EXT_SIZE] = { 2, 1 };
    rec_of(r, 0, 2);
    CHECK(chanstore_put_both(&st, 0, r, q2, true) == CHS_OK && ver_of(0) == 2 && ext_is(0, q2));
    boot();
    CHECK(ver_of(0) == 2 && ext_is(0, q2) && check_all(1000, 0, 1, 2) == 0);
    /* exts with no record take a word each; records then fill the sector, and the one that
     * doesn't fit is refused with nothing written */
    wipe(); boot();
    n = 0;
    for (uint16_t c = 0; c < 1000; c++) n += chanstore_put_ext(&st, c, q, true) == CHS_OK;
    CHECK(n == 1000);
    n = 0;
    for (uint16_t c = 0; c < 773; c++) { rec_of(r, c, 1); n += chanstore_put(&st, c, r, true) == CHS_OK; }
    CHECK(n == 773);
    memcpy(snap, fl, sizeof fl);
    const long o = ops;
    rec_of(r, 773, 1);
    CHECK(chanstore_put(&st, 773, r, true) == CHS_ERR_FULL && ops == o && !memcmp(snap, fl, sizeof fl));
}

int main(void)
{
    t_basics();
    t_cut_save();
    t_cut_compact();
    t_bad_crc_busy_full();
    t_import();
    t_import_fields();
    t_wear();
    t_probe();
    t_tx_copy();
    t_same();
    t_layout();
    t_import_range();
    t_import_empty();
    t_wear_ext();
    t_failed_copy();
    t_erase_cap();
    t_capacity();
    t_cut_both();
    t_old_store();
    t_review();
    printf("chanstore: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
