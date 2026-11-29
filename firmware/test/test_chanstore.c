/* Host tests: the channel store against a fake flash with power cuts, and the
 * stock import from a made-up sector-14 block (no unit's data). */
#include "chanstore.h"
#include "chanimport.h"
#include "calib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
static const struct chanstore_flash F = { NULL, f_map, f_prog, f_erase };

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
    CHECK(chanstore_get_ext(&st, 5) && memcmp(chanstore_get_ext(&st, 5), x, 16) == 0 && ver_of(5) == 1);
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
    /* full: 1000 channels fit, then ext entries until there is no room */
    fill(1000);
    uint8_t x[16] = { 1 };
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
    struct chanimport im = { blk, sizeof blk };
    wipe(); boot();
    CHECK(chanstore_rebuild(&st, chanimport_src, &im, true) == CHS_OK);
    boot();
    int n = 0;
    for (uint16_t c = 0; c < 1000; c++) if (chanstore_get(&st, c)) n++;
    CHECK(n == 3);
    for (int i = 0; i < 3; i++)
        CHECK(chanstore_get(&st, chs[i]) &&
              memcmp(chanstore_get(&st, chs[i]), blk + CALIB_CHANNEL_BASE + chs[i] * CALIB_CHANNEL_SIZE, 0x74) == 0);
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

int main(void)
{
    t_basics();
    t_cut_save();
    t_cut_compact();
    t_bad_crc_busy_full();
    t_import();
    t_wear();
    printf("chanstore: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails ? 1 : 0;
}
