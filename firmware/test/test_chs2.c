/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the combined store (firmware/chanstore/chs2.c): the migration from
 * a v1 radio's stores, copies and the migration cut by a power loss at every
 * flash step, 1000 channels with every setting and key, the v1 reader's view,
 * and the sectors the store may touch (12 and 13 only).
 */
#include "chs2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SEC CHANSTORE_SECTOR_SIZE
#define NW  CHANSTORE_WORDS
#define NCH 1000u
#define REC 116u
static uint8_t fl[2][SEC];
static uint8_t bad[2][NW];           /* a torn program: 1 the word faults on read, 2 it reads; either takes no program */
static long ops, cut_at = -1;
static int dead, reprog, outside;

static int si(unsigned sec) { return sec == 12 ? 0 : sec == 13 ? 1 : -1; }
static const uint8_t *f_map(void *c, unsigned sec) { (void)c; return si(sec) < 0 ? NULL : fl[si(sec)]; }
static int f_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[32])
{
    (void)c;
    const int i = si(sec);
    if (i < 0 || off % 32 || off >= SEC) { outside++; return -1; }
    if (dead) return -1;
    if (bad[i][off / 32]) { reprog++; return -1; }   /* not virgin: its ECC cells changed (store-v2-fix 4) */
    for (int k = 0; k < 32; k++)
        if (fl[i][off + k] != 0xFF) reprog++;
    if (ops++ == cut_at) {               /* torn: half the word, and every other cut a fault */
        memcpy(fl[i] + off, w, 16);
        bad[i][off / 32] = (uint8_t)(cut_at & 1 ? 1 : 2);
        dead = 1;
        return -1;
    }
    memcpy(fl[i] + off, w, 32);
    return 0;
}
static long n_erase;                              /* store-v2-fix-3 3: erases asked for */
/* store-next-4: what a cut erase leaves isn't known for this chip, so each kind the review of store-next used:
 * cut_part words from the front erased, or at zero, or unreadable (8 at most), or all from there on erased; bits
 * risen here and there with some words unreadable; or nothing changed */
enum { E_FRONT, E_ZERO, E_NOREAD, E_TAIL, E_BITS, E_NONE, E_KINDS };
static int cut_kind;
static uint32_t cut_part = NW / 2, cut_seed = 1;
static uint32_t cut_rnd(void) { cut_seed ^= cut_seed << 13; cut_seed ^= cut_seed >> 17; cut_seed ^= cut_seed << 5; return cut_seed; }
static void cut_erase(int i)
{
    for (uint32_t w = 0; w < NW; w++) {
        uint8_t *p = fl[i] + w * 32;
        const bool front = w < cut_part;
        if (cut_kind == E_FRONT ? front : cut_kind == E_TAIL && !front) { memset(p, 0xFF, 32); bad[i][w] = 0; }
        else if (cut_kind == E_ZERO && front) { memset(p, 0, 32); bad[i][w] = 2; }
        else if (cut_kind == E_NOREAD && front && w < 8) bad[i][w] = 1;
        else if (cut_kind == E_BITS) {
            for (int k = 0; k < 32; k++) p[k] |= (uint8_t)(cut_rnd() & cut_rnd() & cut_rnd());
            bad[i][w] = cut_rnd() % 4u ? 2 : 1;
        }
    }
}
static int f_erase(void *c, unsigned sec)
{
    n_erase++;
    (void)c;
    const int i = si(sec);
    if (i < 0) { outside++; return -1; }
    if (dead) return -1;
    if (ops++ == cut_at) {               /* torn: cut_kind and cut_part say what is left */
        cut_erase(i);
        dead = 1;
        return -1;
    }
    memset(fl[i], 0xFF, SEC);
    memset(bad[i], 0, NW);
    return 0;
}
static int f_read(void *c, unsigned sec, uint32_t off) { (void)c; return si(sec) >= 0 && bad[si(sec)][off / 32] != 1; }
static const struct chanstore_flash F = { NULL, f_map, f_prog, f_erase, f_read };

/* the old settings page and key slots (sectors 10-11), as the migration's source sees them */
static uint16_t pg_val[CHS2_SETTINGS];
static uint8_t pg_has[CHS2_SETTINGS], pg_key[CHS2_KEYS][CHS2_KEY_SIZE];
static long src_reads_bad;
static bool s_set(void *c, uint16_t id, uint16_t *v)
{
    (void)c;
    if (id >= CHS2_SETTINGS) { src_reads_bad++; return false; }
    if (!pg_has[id]) return false;
    *v = pg_val[id];
    return true;
}
static int s_key(void *c, uint8_t slot, uint8_t rec[48])
{
    (void)c;
    if (slot >= CHS2_KEYS) { src_reads_bad++; return -1; }
    memcpy(rec, pg_key[slot], 48);
    return rec[0] ? 1 : 0;
}
static bool stock_src(void *c, uint16_t ch, uint8_t *rec);
static const struct chs2_v1 SRC = { NULL, s_set, s_key, NULL, NULL, NULL };
static const struct chs2_v1 SRC_STOCK = { NULL, s_set, s_key, stock_src, NULL, NULL };

/* what the store should hold */
struct want {
    uint8_t rec[NCH][REC]; uint8_t ch[NCH];
    uint8_t ext[NCH][CHANSTORE_EXT_SIZE]; uint8_t x[NCH];
    uint16_t set[CHS2_SETTINGS]; uint8_t sh[CHS2_SETTINGS];
    uint8_t key[CHS2_KEYS][CHS2_KEY_SIZE];
};
static struct want A, B;
int rd_magic_both(void);
static struct chs2 st;
static uint8_t snap[2][SEC], snap_bad[2][NW];

static void save(void) { memcpy(snap, fl, sizeof fl); memcpy(snap_bad, bad, sizeof bad); }
static void restore(void) { memcpy(fl, snap, sizeof fl); memcpy(bad, snap_bad, sizeof bad); }
static void wipe(void) { memset(fl, 0xFF, sizeof fl); memset(bad, 0, sizeof bad); }
static void boot(void) { dead = 0; cut_at = -1; CHECK(chs2_open(&st, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK); }

static void rec_of(uint8_t *r, uint16_t ch, uint32_t ver)
{
    for (unsigned i = 0; i < REC; i++) r[i] = (uint8_t)(ch * 7u + ver * 13u + i * 3u + (ch >> 8));
}
static void ext_of(uint8_t *x, uint16_t ch, uint32_t ver)
{
    for (unsigned i = 0; i < CHANSTORE_EXT_SIZE; i++) x[i] = (uint8_t)(1u + ch + ver * 5u + i);
}
static void key_of(uint8_t *k, uint8_t slot, uint32_t ver)
{
    for (unsigned i = 0; i < CHS2_KEY_SIZE; i++) k[i] = (uint8_t)(0x40u + slot * 11u + ver * 3u + i);
    k[0] = 1;
}

static bool matches(const struct chs2 *s, const struct want *w)
{
    for (uint16_t c = 0; c < NCH; c++) {
        const uint8_t *p = chs2_get(s, c);
        uint8_t x[CHANSTORE_EXT_SIZE];
        const bool hx = chs2_get_ext(s, c, x);
        if ((p != NULL) != (w->ch[c] != 0) || (p && memcmp(p, w->rec[c], REC))) return false;
        if (hx != (w->x[c] != 0) || (hx && memcmp(x, w->ext[c], CHANSTORE_EXT_SIZE))) return false;
    }
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++) {
        uint16_t v = 0;
        const bool has = chs2_set_get(s, id, &v);
        if (has != (w->sh[id] != 0) || (has && v != w->set[id])) return false;
    }
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        uint8_t r[48];
        const int g = chs2_key_get(s, k, r);
        if (g != (w->key[k][0] ? 1 : 0) || (g == 1 && memcmp(r, w->key[k], 48))) return false;
    }
    return true;
}

/* A v1 radio: 1000 channels and 50 exts in CHS1 with a copy behind it (both
 * sectors with a good header), every setting id and 4 keys in the page. */
static void make_v1(struct want *w)
{
    static struct chanstore v1;
    memset(w, 0, sizeof *w);
    wipe();
    CHECK(chanstore_open(&v1, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
    for (uint16_t c = 0; c < NCH; c++) {
        rec_of(w->rec[c], c, 1);
        w->ch[c] = 1;
        CHECK(chanstore_put(&v1, c, w->rec[c], true) == CHS_OK);
    }
    for (uint16_t c = 0; c < 50; c++) {
        ext_of(w->ext[c], c, 1);
        w->x[c] = 1;
        CHECK(chanstore_put_ext(&v1, c, w->ext[c], true) == CHS_OK);
    }
    for (uint32_t v = 2; v < 30; v++) {            /* edits past a v1 copy */
        rec_of(w->rec[5], 5, v);
        CHECK(chanstore_put(&v1, 5, w->rec[5], true) == CHS_OK);
    }
    CHECK(rd_magic_both());
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++) {
        pg_val[id] = w->set[id] = (uint16_t)(id * 31u + 7u);
        pg_has[id] = w->sh[id] = 1;
    }
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        if (k == 2) { memset(pg_key[k], 0, 48); memset(w->key[k], 0, 48); continue; }   /* slot 2 empty */
        key_of(pg_key[k], k, 1);
        memcpy(w->key[k], pg_key[k], 48);
    }
}
int rd_magic_both(void) { return fl[0][0] == 0x43 && fl[1][0] == 0x43; }

static void t_migrate(void)
{
    make_v1(&A);
    save();
    boot();
    CHECK(chs2_needs_migration(&st) && !chs2_import_ok(&st) && st.v1 >= 0);
    const int v1 = st.v1;
    CHECK(chs2_migrate(&st, &SRC, false) == CHS_BUSY && memcmp(fl, snap, sizeof fl) == 0);
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    CHECK(!chs2_needs_migration(&st) && st.active == 1 - v1);
    CHECK(memcmp(fl[v1], snap[v1], SEC) == 0);       /* the v1 store kept whole until the erase */
    CHECK(matches(&st, &A));
    CHECK(chs2_live_words(&st) == 3738u && chs2_free_words(&st) == 4096u - 3738u);   /* store-v3: +4 words, the inline map (these exts are not inline); store-next-5: +1, the generation word */
    boot();
    CHECK(matches(&st, &A) && st.v1 < 0 && !st.dirty[v1]);   /* kept for a downgrade (store-v2-fix 3) */
    /* a v1 build now: the store is another layout, read only; channels as at the migration */
    static struct chanstore old;
    CHECK(chanstore_open(&old, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK && chanstore_readonly(&old));
    CHECK(chanstore_get(&old, 5) && memcmp(chanstore_get(&old, 5), A.rec[5], REC) == 0);
    CHECK(chanstore_put(&old, 1, A.rec[2], true) == CHS_ERR_LAYOUT && !chanstore_service(&old, true));
    boot();
    CHECK(!chs2_service(&st, true) && matches(&st, &A));
    CHECK(memcmp(fl[v1], snap[v1], SEC) == 0);       /* still whole: the first copy that needs it erases it (t_fix) */
    CHECK(src_reads_bad == 0);
}

/* A cut at every flash step of the migration: the old stores whole, or CHS2 whole. */
static void t_migrate_cuts(void)
{
    make_v1(&A);
    save();
    long n_old = 0, n_new = 0, n_bad = 0, n_stop = 0;
    for (long cut = 0;; cut++) {
        restore();
        boot();
        const int v1 = st.v1;
        ops = 0;
        cut_at = cut;
        const int r = chs2_migrate(&st, &SRC, true);
        const bool done = !dead;
        dead = 0;
        cut_at = -1;
        boot();
        if (cut == 0 && chs2_damaged(&st)) {     /* the older build's older copy, what is left of it more than one channel off
                                                  * (review-store-next L5, left as it is): Reset store brings all back */
            CHECK(chs2_reset_sectors(&st) == 1u << (1 - v1));
            memset(fl[1 - v1], 0xFF, SEC);
            memset(bad[1 - v1], 0, NW);
            n_stop++;
            boot();
        }
        if (chs2_needs_migration(&st)) {
            n_old++;
            if (st.v1 != v1 || memcmp(fl[v1], snap[v1], SEC) != 0) n_bad++;
            CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
            boot();
        } else {
            n_new++;
        }
        if (!matches(&st, &A)) n_bad++;
        if (done) { CHECK(r == CHS_OK); break; }
        if (cut == 0 && ++cut_kind < E_KINDS) cut--;   /* the erase, the first step: every kind of leftover */
        else cut_kind = E_FRONT;
    }
    printf("migration cuts: %ld steps, %ld kept the old stores (%ld after Reset store), %ld the new, %ld bad\n",
           n_old + n_new, n_old, n_stop, n_new, n_bad);
    CHECK(n_bad == 0 && n_old > 3000 && n_new >= 1);
}

/* A full store; the log filled with setting edits; then a channel save that needs
 * a copy, cut at every step: before the save, or after it, every other value kept. */
static void t_copy_cuts(void)
{
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {         /* keys through the log too */
        key_of(A.key[k], k, 7);
        CHECK(chs2_key_put(&st, k, A.key[k], true) == CHS_OK);
    }
    for (uint16_t v = 1; chs2_free_words(&st) > 0; v++) {
        const uint16_t ids[2] = { 0, (uint16_t)(1000u + v % 24u) }, vals[2] = { v, (uint16_t)(v ^ 0x5A5Au) };
        CHECK(chs2_set_put(&st, ids, vals, 2, true) == CHS_OK);
        A.set[0] = v;
        A.set[ids[1]] = vals[1];
    }
    CHECK(matches(&st, &A));
    save();
    B = A;
    rec_of(B.rec[7], 7, 99);
    long n_a = 0, n_b = 0, n_bad = 0;
    for (long cut = 0;; cut++) {
        restore();
        boot();
        ops = 0;
        cut_at = cut;
        const int r = chs2_put(&st, 7, B.rec[7], true);
        const bool done = !dead;
        boot();
        if (matches(&st, &A)) n_a++;
        else if (matches(&st, &B)) n_b++;
        else n_bad++;
        if (done) { CHECK(r == CHS_OK && matches(&st, &B)); break; }
        (void)chs2_service(&st, true);           /* the next boot's erase, then a save goes through */
        CHECK(chs2_put(&st, 7, B.rec[7], true) == CHS_OK);
        boot();
        if (!matches(&st, &B)) n_bad++;
        if (cut == 0 && ++cut_kind < E_KINDS) cut--;   /* the erase, the first step: every kind of leftover */
        else cut_kind = E_FRONT;
    }
    printf("copy cuts: %ld steps, %ld before the save, %ld after, %ld bad\n", n_a + n_b + n_bad, n_a, n_b, n_bad);
    CHECK(n_bad == 0 && n_a > 3000 && n_b >= 1);
    CHECK(reprog == 0);
}

/* 1000 channels, every setting, keys, exts up to the limit, hundreds of copies' worth of edits */
static void t_full(void)
{
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    unsigned ext_ok = 0;
    for (uint16_t c = 50; c < NCH; c++) {
        uint8_t x[CHANSTORE_EXT_SIZE];
        ext_of(x, c, 2);
        const int r = chs2_put_ext(&st, c, x, true);
        if (r != CHS_OK) { CHECK(r == CHS_ERR_FULL); break; }
        memcpy(A.ext[c], x, sizeof x);
        A.x[c] = 1;
        ext_ok++;
    }
    printf("full: %u more exts beside 1000 channels (v1: 63 at most), %u log words free\n",
           ext_ok, (unsigned)chs2_free_words(&st));
    CHECK(ext_ok > 100);
    uint32_t gen0 = st.gen;
    for (uint32_t v = 0; v < 3000; v++) {
        const uint16_t id = (uint16_t)(v * 37u % CHS2_SETTINGS), val = (uint16_t)(v * 3u + 1u);
        CHECK(chs2_set_put(&st, &id, &val, 1, true) == CHS_OK);
        A.set[id] = val;
        if (v % 10 == 0) {
            const uint16_t c = (uint16_t)(v % NCH);
            rec_of(A.rec[c], c, v + 100u);
            CHECK(chs2_put(&st, c, A.rec[c], true) == CHS_OK);
        }
        (void)chs2_service(&st, true);
    }
    CHECK(st.gen > gen0 + 5);
    CHECK(matches(&st, &A));
    boot();
    CHECK(matches(&st, &A));
    /* a channel save in TX that needs a copy: CHS_BUSY, nothing programmed */
    while (chs2_free_words(&st) >= 4) {
        const uint16_t id = 9, val = (uint16_t)(st.next);
        CHECK(chs2_set_put(&st, &id, &val, 1, true) == CHS_OK);
        A.set[9] = val;
    }
    const long before = ops;
    rec_of(A.rec[3], 3, 5000);
    CHECK(chs2_put(&st, 3, A.rec[3], false) == CHS_BUSY && ops == before);
    rec_of(A.rec[3], 3, 1);
    CHECK(matches(&st, &A) && reprog == 0 && outside == 0);
}

/* never anything but 12 and 13; a blank radio, a settings-only radio, the stock import */
static unsigned stock_n;
static bool stock_src(void *c, uint16_t ch, uint8_t *rec)
{
    (void)c;
    if (ch >= stock_n) return false;
    rec_of(rec, ch, 77);
    return true;
}
/* store-v2-fix: 3 the v1 sector kept until a copy needs it, 2 a failed first copy retried with
 * the stock import, 4 a word torn with its landed half all ones taken as not erased */
static void t_fix(void)
{
    make_v1(&A);
    save();
    boot();
    const int v1 = st.v1;
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    (void)chs2_service(&st, true);
    boot();
    (void)chs2_service(&st, true);
    CHECK(memcmp(fl[v1], snap[v1], SEC) == 0 && matches(&st, &A));
    static struct chanstore old1;
    CHECK(chanstore_open(&old1, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK && chanstore_get(&old1, 5)
          && memcmp(chanstore_get(&old1, 5), A.rec[5], REC) == 0);   /* a v1 build still shows its channels */
    const uint16_t id = 9;
    for (uint16_t n = 0; n < 400 && st.active != v1; n++) {
        CHECK(chs2_set_put(&st, &id, &n, 1, true) == CHS_OK);
        A.set[9] = n;
    }
    CHECK(st.active == v1 && fl[v1][14] == CHS2_LAYOUT);   /* the first copy that needs it took it */
    boot();
    CHECK(matches(&st, &A));
    wipe();
    memset(&B, 0, sizeof B);
    memset(pg_has, 0, sizeof pg_has);
    memset(pg_key, 0, sizeof pg_key);
    stock_n = 100;
    for (uint16_t c = 0; c < stock_n; c++) { rec_of(B.rec[c], c, 77); B.ch[c] = 1; }
    boot();
    CHECK(chs2_import_ok(&st));
    cut_at = ops + 6;
    CHECK(chs2_migrate(&st, &SRC_STOCK, true) != CHS_OK && chs2_needs_migration(&st));
    dead = 0;
    cut_at = -1;
    rec_of(B.rec[3], 3, 78);
    CHECK(chs2_put(&st, 3, B.rec[3], true) == CHS_OK);   /* the retry imports the stock channels, then the edit */
    boot();
    CHECK(matches(&st, &B));
    wipe();
    bad[0][0] = 2;
    boot();
    CHECK(chs2_migrate(&st, NULL, true) == CHS_OK);
    boot();
    CHECK(!chs2_needs_migration(&st) && reprog == 0);
}
/* store-v2-fix-3 3: one erase a copy, none at a power cycle that copies nothing: the old copy is
 * kept until it is the target, which the copy erases (fix 4's safety, without its extra erase) */
static void t_erase_cost(void)
{
    make_v1(&A);
    save();
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    (void)chs2_service(&st, true);
    boot();
    n_erase = 0;
    (void)chs2_service(&st, true);
    CHECK(n_erase == 0);                          /* a power cycle: nothing erased */
    const int old = st.active;
    const uint16_t id = 9;
    for (uint16_t n = 0; n < 400 && st.active == old; n++) {
        CHECK(chs2_set_put(&st, &id, &n, 1, true) == CHS_OK);
        A.set[9] = n;
    }
    CHECK(st.active != old && n_erase == 1);      /* the copy: its target's erase */
    (void)chs2_service(&st, true);
    boot();
    (void)chs2_service(&st, true);
    CHECK(n_erase == 1 && matches(&st, &A));      /* no erase of the old copy after it, nor at the boot */
    CHECK(fl[old][14] == CHS2_LAYOUT);            /* the old copy still whole */
}

/* store-next-4 (review-store-next L3): a copy cut part way is junk beside the one in use: erased at the next start, once,
 * and not in TX, so no later start reads its torn words. A blank sector asks for no erase. */
static void t_cut_copy_erased(void)
{
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    const int a = st.active, o = 1 - a;
    for (long cut = 1; cut <= 3001; cut += 1500) {       /* the first word of the base, two inside it, each torn */
        ops = 0;
        cut_at = cut;
        CHECK(chs2_turn(&st, true) != CHS_OK && dead == 1);
        boot();
        CHECK(st.active == a && st.dirty[o] && chs2_passed(&st) == 0);
        n_erase = 0;
        CHECK(chs2_service(&st, false) && n_erase == 0);
        CHECK(!chs2_service(&st, true) && n_erase == 1);
        uint32_t left = 0;
        for (uint32_t i = 0; i < SEC; i++) left += fl[o][i] != 0xFF;
        CHECK(left == 0);
        boot();
        CHECK(!st.dirty[o] && !chs2_service(&st, true) && n_erase == 1 && matches(&st, &A));
    }
}

static void t_guard_fresh(void)
{
    static struct chs2 g;
    CHECK(chs2_open(&g, &F, 10, 11, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
    CHECK(chs2_open(&g, &F, 12, 14, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
    CHECK(chs2_open(&g, &F, 0, 13, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
    CHECK(chs2_open(&g, &F, 15, 12, CHANSTORE_MODEL_PMR171) == CHS_ERR_SECTOR);
    CHECK(outside == 0);
    /* blank flash, no page: saves wait for the migration, then a store with nothing */
    wipe();
    memset(pg_has, 0, sizeof pg_has);
    memset(pg_key, 0, sizeof pg_key);
    boot();
    CHECK(chs2_import_ok(&st) && chs2_needs_migration(&st));
    const uint16_t id = 3, val = 4;
    CHECK(chs2_set_put(&st, &id, &val, 1, true) == CHS_ERR_LAYOUT);
    stock_n = 0;
    CHECK(chs2_migrate(&st, NULL, true) == CHS_OK && !chs2_import_ok(&st));
    CHECK(chs2_set_put(&st, &id, &val, 1, true) == CHS_OK);
    boot();
    uint16_t v = 0;
    CHECK(chs2_set_get(&st, 3, &v) && v == 4 && !chs2_get(&st, 0) && !chs2_set_get(&st, 2, &v));
    /* a radio with settings but no channel ever saved, and a stock block: both kept */
    wipe();
    memset(&A, 0, sizeof A);
    for (uint16_t i = 0; i < 671; i++) { pg_val[i] = A.set[i] = (uint16_t)~i; pg_has[i] = A.sh[i] = 1; }
    key_of(pg_key[1], 1, 3);
    memcpy(A.key[1], pg_key[1], 48);
    stock_n = 200;
    for (uint16_t c = 0; c < stock_n; c++) { rec_of(A.rec[c], c, 77); A.ch[c] = 1; }
    boot();
    CHECK(chs2_import_ok(&st));
    CHECK(chs2_migrate(&st, &SRC_STOCK, true) == CHS_OK);
    boot();
    CHECK(matches(&st, &A) && !chs2_import_ok(&st));
    /* a key cleared is 48 zero bytes in flash, not the old key */
    CHECK(chs2_key_put(&st, 1, NULL, true) == CHS_OK);
    memset(A.key[1], 0, 48);
    boot();
    CHECK(matches(&st, &A));
    /* a header of another layout: read only, never migrated, erased or written */
    wipe();
    uint8_t h[32];
    memset(h, 0, sizeof h);
    h[0] = 0x43; h[1] = 0x48; h[2] = 0x53; h[3] = 0x31; h[4] = 1;
    h[8] = 0xE8; h[9] = 0x03; h[10] = 0x74; h[12] = 1; h[13] = 16; h[14] = 9;
    const uint32_t crc = chanstore_crc32(h, 28);
    h[28] = (uint8_t)crc; h[29] = (uint8_t)(crc >> 8); h[30] = (uint8_t)(crc >> 16); h[31] = (uint8_t)(crc >> 24);
    memcpy(fl[0], h, 32);
    fl[1][100] = 0;
    save();
    boot();
    CHECK(chs2_readonly(&st) && !chs2_needs_migration(&st));
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_ERR_LAYOUT && chs2_set_put(&st, &id, &val, 1, true) == CHS_ERR_LAYOUT);
    CHECK(!chs2_service(&st, true) && memcmp(fl, snap, sizeof fl) == 0);
    CHECK(outside == 0 && reprog == 0);
}

/* store-v3: layout 3's inline ext form (chanstore.c ext_inline_form) */
static void ext_in_of(uint8_t *x, uint16_t ch, uint32_t ver)
{
    memset(x, 0, CHANSTORE_EXT_SIZE);
    x[0] = 1;
    for (unsigned i = 2; i < 6; i++) x[i] = (uint8_t)(ch + ver * 3u + i);
}
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
/* a CHS1 store of layout 3 written without chan+ext entries, relabelled as the layout 2 a v1 build wrote */
static int relayout2(void)
{
    int n = 0;
    for (int i = 0; i < 2; i++) {
        uint8_t *h = fl[i];
        if (le32(h) != CHANSTORE_MAGIC || le32(h + 28) != chanstore_crc32(h, 28) || h[14] != CHANSTORE_REC_LAYOUT) continue;
        h[14] = CHANSTORE_REC_LAYOUT_2;
        const uint32_t c = chanstore_crc32(h, 28);
        for (int k = 0; k < 4; k++) h[28 + k] = (uint8_t)(c >> (8 * k));
        n++;
    }
    return n;
}
static long chanx_entries(int i)   /* CHS1 chan+ext entries (tag A5, type 3) on a word start */
{
    long n = 0;
    for (uint32_t w = 1; w < NW; w++) n += fl[i][w * 32] == 0xA5 && fl[i][w * 32 + 1] == 3;
    return n;
}
/* A v1 radio of layout 2 (1000 channels, 50 exts of 16 bytes) or 3 (1000 channels, each with an
 * inline ext in a chan+ext entry), edits past a copy, every setting id and 3 keys in the page. */
static void make_v1x(struct want *w, uint8_t lay)
{
    static struct chanstore v1;
    memset(w, 0, sizeof *w);
    wipe();
    CHECK(chanstore_open(&v1, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
    for (uint16_t c = 0; c < NCH; c++) {
        rec_of(w->rec[c], c, 1);
        w->ch[c] = 1;
        if (lay == 3) {
            ext_in_of(w->ext[c], c, 1);
            w->x[c] = 1;
            CHECK(chanstore_put_both(&v1, c, w->rec[c], w->ext[c], true) == CHS_OK);
        } else {
            CHECK(chanstore_put(&v1, c, w->rec[c], true) == CHS_OK);
        }
    }
    for (uint16_t c = 0; lay == 2 && c < 50; c++) {
        ext_of(w->ext[c], c, 1);
        w->x[c] = 1;
        CHECK(chanstore_put_ext(&v1, c, w->ext[c], true) == CHS_OK);
    }
    for (uint32_t v = 2; v < 30; v++) {
        rec_of(w->rec[5], 5, v);
        if (lay == 3) {
            ext_in_of(w->ext[5], 5, v);
            CHECK(chanstore_put_both(&v1, 5, w->rec[5], w->ext[5], true) == CHS_OK);
        } else {
            CHECK(chanstore_put(&v1, 5, w->rec[5], true) == CHS_OK);
        }
    }
    if (lay == 2)
        CHECK(relayout2() >= 1 && chanx_entries(0) + chanx_entries(1) == 0);
    else
        CHECK(chanx_entries(0) + chanx_entries(1) >= 1000);
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++) {
        pg_val[id] = w->set[id] = (uint16_t)(id * 29u + lay);
        pg_has[id] = w->sh[id] = 1;
    }
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        if (k == 1) { memset(pg_key[k], 0, 48); memset(w->key[k], 0, 48); continue; }
        key_of(pg_key[k], k, 3);
        memcpy(w->key[k], pg_key[k], 48);
    }
}

/* store-v3: the migration from a layout 2 and a layout 3 store, cut at every step */
static void t_layouts(void)
{
    for (uint8_t lay = 2; lay <= 3; lay++) {
        make_v1x(&A, lay);
        save();
        boot();
        CHECK(chs2_needs_migration(&st) && st.v1 >= 0 && st.v1_layout[st.v1] == lay);
        CHECK(!chs2_in_use(&st));   /* store-v3-2: no CHS2 bit before the migration */
        long n_old = 0, n_new = 0, n_bad = 0;
        for (long cut = 0;; cut++) {
            restore();
            boot();
            const int v1 = st.v1;
            ops = 0;
            cut_at = cut;
            const int r = chs2_migrate(&st, &SRC, true);
            const bool done = !dead;
            dead = 0;
            cut_at = -1;
            boot();
            if (chs2_needs_migration(&st)) {
                n_old++;
                if (st.v1 != v1 || memcmp(fl[v1], snap[v1], SEC) != 0) n_bad++;
                CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
                boot();
            } else {
                n_new++;
            }
            if (!matches(&st, &A)) n_bad++;
            if (done) { CHECK(r == CHS_OK); break; }
        }
        printf("layout %u migration cuts: %ld steps, %ld kept the old stores, %ld the new, %ld bad\n",
               lay, n_old + n_new, n_old, n_new, n_bad);
        CHECK(n_bad == 0 && n_old > 3000 && n_new >= 1);
        CHECK(chs2_live_words(&st) == (lay == 3 ? 3838u : 3738u));   /* 1000 inline exts: 4 bytes each */
        CHECK(chs2_in_use(&st));    /* store-v3-2: HELLO_ACK's bit 30 after it */
    }
}

/* store-v3: chan+ext saves, one entry, cut at every step (chan-capacity's finding 1 for any ext) */
static void t_both(void)
{
    make_v1x(&A, 3);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && matches(&st, &A));
    for (int full = 0; full < 2; full++) {
        save();
        B = A;
        rec_of(B.rec[9], 9, 50u + (uint32_t)full);
        if (full) ext_of(B.ext[9], 9, 50); else ext_in_of(B.ext[9], 9, 50);
        const long rp = reprog;
        long n_a = 0, n_b = 0, n_bad = 0;
        for (long cut = 0;; cut++) {
            restore();
            boot();
            const uint32_t f0 = chs2_free_words(&st);
            ops = 0;
            cut_at = cut;
            const int r = chs2_put_both(&st, 9, B.rec[9], B.ext[9], true);
            const bool done = !dead;
            if (done) CHECK(r == CHS_OK && f0 - chs2_free_words(&st) == (full ? 5u : 4u));
            boot();
            if (matches(&st, &A)) n_a++;
            else if (matches(&st, &B)) n_b++;
            else n_bad++;
            if (done) break;
            CHECK(chs2_put_both(&st, 9, B.rec[9], B.ext[9], true) == CHS_OK);
            boot();
            if (!matches(&st, &B)) n_bad++;
        }
        CHECK(n_bad == 0 && n_a == (full ? 5 : 4) && n_b == 1 && reprog == rp);
        boot();
        A = B;
    }
    /* the log filled, then a chan+ext save that needs a copy, cut at every step */
    for (uint16_t v = 1; chs2_free_words(&st) > 4; v++) {
        const uint16_t id = (uint16_t)(v % CHS2_SETTINGS), val = (uint16_t)(v * 7u);
        CHECK(chs2_set_put(&st, &id, &val, 1, true) == CHS_OK);
        A.set[id] = val;
    }
    CHECK(matches(&st, &A));
    save();
    B = A;
    rec_of(B.rec[700], 700, 77);
    ext_of(B.ext[700], 700, 77);                 /* inline before, 16 bytes after */
    const long rp = reprog;
    long n_a = 0, n_b = 0, n_bad = 0;
    for (long cut = 0;; cut++) {
        restore();
        boot();
        ops = 0;
        cut_at = cut;
        const int r = chs2_put_both(&st, 700, B.rec[700], B.ext[700], true);
        const bool done = !dead;
        boot();
        if (matches(&st, &A)) n_a++;
        else if (matches(&st, &B)) n_b++;
        else n_bad++;
        if (done) { CHECK(r == CHS_OK && matches(&st, &B)); break; }
        (void)chs2_service(&st, true);
        CHECK(chs2_put_both(&st, 700, B.rec[700], B.ext[700], true) == CHS_OK);
        boot();
        if (!matches(&st, &B)) n_bad++;
    }
    printf("chan+ext copy cuts: %ld steps, %ld before the save, %ld after, %ld bad\n", n_a + n_b + n_bad, n_a, n_b, n_bad);
    CHECK(n_bad == 0 && n_a > 3000 && n_b >= 1 && reprog == rp);
}

/* store-v3: an ext that grows the next base is refused unless every channel still fits beside it, so
 * channel saves never fill the store and settings saves keep their room */
static void t_reserve(void)
{
    wipe();
    boot();
    CHECK(chs2_migrate(&st, NULL, true) == CHS_OK);
    uint8_t r[REC], x[CHANSTORE_EXT_SIZE];
    unsigned nx = 0, chan_ok = 0, set_ok = 0;
    for (uint16_t c = 0; c < NCH; c++) {
        ext_of(x, c, 1);
        if (chs2_put_ext(&st, c, x, true) != CHS_OK) break;
        nx++;
    }
    CHECK(nx == 638u);                           /* (4096 - 2 - 64) words: 1000 records and 638 exts of 16 bytes (640 before the generation word) */
    ext_in_of(x, 900, 1);
    CHECK(chs2_put_ext(&st, 900, x, true) == CHS_ERR_FULL);
    for (uint16_t c = 0; c < NCH; c++) {
        rec_of(r, c, 1);
        chan_ok += chs2_put(&st, c, r, true) == CHS_OK;
    }
    for (unsigned v = 1; v <= 1500; v++) {
        const uint16_t id = (uint16_t)(v % CHS2_SETTINGS), val = (uint16_t)v;
        set_ok += chs2_set_put(&st, &id, &val, 1, true) == CHS_OK;
    }
    ext_in_of(x, 3, 2);                          /* a 16-byte ext turned inline shrinks the base */
    CHECK(chan_ok == NCH && set_ok == 1500u && chs2_put_ext(&st, 3, x, true) == CHS_OK);
    boot();
    uint8_t g[CHANSTORE_EXT_SIZE];
    CHECK(chs2_get_ext(&st, 3, g) && memcmp(g, x, sizeof g) == 0 && chs2_get(&st, 999) != NULL);
}

/* store-v3-fix-3 1 (store-v3-review finding 1): a layout 3 store of 776 channels, 773 with a 16-byte
 * ext and 2 inline, migrates past the reserve; new channels then stop while every setting and key
 * still has room (before the fix the 999th channel left a base of 4,095 words: every save full) */
static void t_reserve_migrated(void)
{
    static struct chanstore v1;
    uint8_t r[REC], x[CHANSTORE_EXT_SIZE], k[CHS2_KEY_SIZE];
    wipe();
    CHECK(chanstore_open(&v1, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
    for (uint16_t c = 0; c < 776; c++) {
        rec_of(r, c, 1);
        if (c == 773 || c == 774) {
            ext_in_of(x, c, 1);
            CHECK(chanstore_put_both(&v1, c, r, x, true) == CHS_OK);
            continue;
        }
        CHECK(chanstore_put(&v1, c, r, true) == CHS_OK);
        ext_of(x, c, 1);
        if (c < 773)
            CHECK(chanstore_put_ext(&v1, c, x, true) == CHS_OK);
    }
    memset(pg_has, 0, sizeof pg_has);
    memset(pg_key, 0, sizeof pg_key);
    boot();
    CHECK(chs2_needs_migration(&st) && chs2_migrate(&st, &SRC, true) == CHS_OK && chs2_in_use(&st));
    CHECK(chs2_live_words(&st) == 3288u);        /* the review's CHS2 base of 3,286 words, the header and the generation word */
    unsigned added = 0, full = 0;
    for (uint16_t c = 776; c < NCH; c++) {
        rec_of(r, c, 1);
        const int e = chs2_put(&st, c, r, true);
        added += e == CHS_OK;
        full += e == CHS_ERR_FULL;
    }
    printf("migrated past the reserve: %u channels added, %u refused, live %u words\n", added, full, (unsigned)chs2_live_words(&st));
    CHECK(full > 0 && added + full == NCH - 776u && chs2_live_words(&st) + CHS2_EXT_FREE <= NW);
    CHECK(chs2_live_words(&st) + CHS2_EXT_FREE + 4u > NW);   /* the next channel (about 4 words) would pass it */
    unsigned set_ok = 0, key_ok = 0;
    for (unsigned v = 1; v <= 1500; v++) {
        const uint16_t id = (uint16_t)(v % CHS2_SETTINGS), val = (uint16_t)v;
        set_ok += chs2_set_put(&st, &id, &val, 1, true) == CHS_OK;
    }
    for (uint32_t ver = 1; ver <= 40; ver++)
        for (uint8_t s = 0; s < CHS2_KEYS; s++) {
            key_of(k, s, ver);
            key_ok += chs2_key_put(&st, s, k, true) == CHS_OK;
        }
    rec_of(r, 10, 2);                            /* an existing channel's edit doesn't grow the base */
    CHECK(set_ok == 1500u && key_ok == 160u && chs2_put(&st, 10, r, true) == CHS_OK);
    memset(k, 0, sizeof k);
    boot();
    CHECK(chs2_in_use(&st) && chs2_get(&st, 10) && memcmp(chs2_get(&st, 10), r, REC) == 0 && chs2_get(&st, 775 + added)
          && !chs2_get(&st, 776 + added));
}

/* fix-6-1 2: one word of our newest copy's base unreadable, a v1 store beside it: never taken as a
 * cut copy, so no v1 settings come back, nothing is migrated, written or erased */
static void t_damaged(void)
{
    wipe();
    make_v1(&A);
    boot();
    const int v1 = st.v1;
    CHECK(v1 >= 0 && chs2_migrate(&st, &SRC, true) == CHS_OK && st.active == 1 - v1);
    const int a = st.active;
    bad[a][1] = 1;
    save();
    boot();
    CHECK(chs2_damaged(&st) && chs2_readonly(&st) && !chs2_in_use(&st) && st.v1 < 0);
    CHECK(!chs2_needs_migration(&st) && !chs2_import_ok(&st));
    unsigned got = 0;
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++) {
        uint16_t v;
        got += chs2_set_get(&st, id, &v);
    }
    CHECK(got == 0);
    (void)chs2_service(&st, true);
    CHECK(memcmp(fl, snap, sizeof fl) == 0);
    /* the same damage with the other sector blank: still no migration from the old page */
    memset(fl[1 - a], 0xFF, SEC);
    boot();
    CHECK(chs2_damaged(&st) && !chs2_needs_migration(&st) && !chs2_in_use(&st));
    wipe();
}

/* fix-6-2 1: our newest copy with its header word unreadable but a saved entry in its log is damaged:
 * never the CHS1 sector or an older copy used, nothing erased; Reset store erases that sector only */
static void t_hdr_lost(void)
{
    const uint16_t id = 1000, v1 = 0x1234, v2 = 0x4321;
    wipe();
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    const int a = st.active;
    CHECK(chs2_set_put(&st, &id, &v1, 1, true) == CHS_OK);
    bad[a][0] = 1;
    save();
    boot();
    CHECK(chs2_damaged(&st) && !chs2_needs_migration(&st));
    (void)chs2_service(&st, true);
    CHECK(memcmp(fl, snap, sizeof fl) == 0);
    CHECK(chs2_reset_sectors(&st) == 1u << a);            /* the CHS1 sector stays */
    /* two copies of ours: the newest one's header unreadable */
    wipe();
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    const int g = st.active;
    for (uint16_t v = 1; st.active == g && v < 20000; v++) {
        const uint16_t i9 = 9;
        CHECK(chs2_set_put(&st, &i9, &v, 1, true) == CHS_OK);
    }
    CHECK(st.active == 1 - g);
    const int b = st.active;
    CHECK(chs2_set_put(&st, &id, &v2, 1, true) == CHS_OK);
    bad[b][0] = 1;
    save();
    boot();
    CHECK(chs2_damaged(&st) && !chs2_needs_migration(&st));
    (void)chs2_service(&st, true);
    CHECK(memcmp(fl, snap, sizeof fl) == 0);
    CHECK(chs2_reset_sectors(&st) == 1u << b);
    memset(fl[b], 0xFF, SEC);                            /* Reset store: the restart uses the older copy */
    memset(bad[b], 0, NW);
    boot();
    CHECK(!chs2_damaged(&st) && chs2_in_use(&st) && st.active == g);
    wipe();
}

/* fix-6-2 2: one bad entry with a good one after it is a fault: counted for a note, the older value
 * used; a power cut's torn last save is marked by the next save, so never counted */
static void t_mid_bad(void)
{
    const uint16_t i1 = 1000, v1 = 0x1111, i2 = 1002, v2 = 0x2222;
    wipe();
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    const int a = st.active;
    uint16_t old = 0, r1 = 0, r2 = 0;
    const bool had = chs2_set_get(&st, i1, &old);
    const uint16_t w1 = st.next;
    CHECK(chs2_set_put(&st, &i1, &v1, 1, true) == CHS_OK && chs2_set_put(&st, &i2, &v2, 1, true) == CHS_OK);
    bad[a][w1] = 1;
    boot();
    const bool h1 = chs2_set_get(&st, i1, &r1);
    CHECK(!chs2_damaged(&st) && chs2_in_use(&st) && chs2_lost(&st) == 1);
    CHECK(h1 == had && (!had || r1 == old) && chs2_set_get(&st, i2, &r2) && r2 == v2);
    for (uint8_t f = 1; f <= 2; f++) {                  /* the torn word faulting on read, or read */
        wipe();
        make_v1(&A);
        boot();
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
        const uint16_t wt = st.next;
        cut_at = ops;
        CHECK(chs2_set_put(&st, &i1, &v1, 1, true) != CHS_OK);
        bad[st.active][wt] = f;
        boot();
        CHECK(chs2_lost(&st) == 0);
        CHECK(chs2_set_put(&st, &i2, &v2, 1, true) == CHS_OK);
        boot();
        CHECK(chs2_lost(&st) == 0 && chs2_set_get(&st, i2, &r2) && r2 == v2);
        CHECK(chs2_set_put(&st, &i1, &v2, 1, true) == CHS_OK);
        boot();
        CHECK(chs2_lost(&st) == 0 && chs2_set_get(&st, i1, &r1) && r1 == v2);
    }
    wipe();
}

/* fix-6-2 3: a save of 12 settings cut in its second entry: each entry lands whole, so the first 6
 * read new and the rest old (a mix across entries is allowed; no two settings must change together) */
static void t_batch_cut(void)
{
    wipe();
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    uint16_t ids[12], vals[12], old[12];
    bool has[12];
    for (unsigned k = 0; k < 12; k++) {
        ids[k] = (uint16_t)(900u + k);
        vals[k] = (uint16_t)(0x5000u + k);
        has[k] = chs2_set_get(&st, ids[k], &old[k]);
    }
    cut_at = ops + 1;
    CHECK(chs2_set_put(&st, ids, vals, 12, true) != CHS_OK);
    boot();
    unsigned nw = 0, odd = 0;
    for (unsigned k = 0; k < 12; k++) {
        uint16_t v = 0;
        const bool h = chs2_set_get(&st, ids[k], &v);
        if (h && v == vals[k])
            nw += k < CHS2_SET_PAIRS;
        else if (h != has[k] || (h && v != old[k]))
            odd++;
    }
    CHECK(odd == 0 && nw == CHS2_SET_PAIRS);
    wipe();
}

/* fix-6-2 5: erases over 10,000 one-entry saves on a full store (t_full's 1,000 channels and exts) */
static void t_wear(void)
{
    wipe();
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    for (uint16_t c = 50; c < NCH; c++) {
        uint8_t x[CHANSTORE_EXT_SIZE];
        ext_of(x, c, 2);
        if (chs2_put_ext(&st, c, x, true) != CHS_OK)
            break;
    }
    const long e0 = n_erase;
    for (uint32_t v = 0; v < 10000; v++) {
        const uint16_t id = (uint16_t)(v % 50u), val = (uint16_t)(v + 1u);
        CHECK(chs2_set_put(&st, &id, &val, 1, true) == CHS_OK);
        (void)chs2_service(&st, true);
    }
    printf("wear: %ld erases over 10000 one-entry saves on a full store\n", n_erase - e0);
    CHECK(n_erase - e0 <= 10000 / 30);
    wipe();
}

/* fix-6-3 (Aram's follow-up 1): a torn word at the log's end that reads all ones is taken as free
 * space, yet takes no program: the save tries the word after it once, behind a T_GAP, so nothing of
 * the save is dropped and nothing is counted lost; two such words fail that save, and the next lands */
static void t_torn_blank(void)
{
    uint16_t ids[12], vals[12], v = 0;
    for (unsigned k = 0; k < 12; k++) {
        ids[k] = (uint16_t)(900u + k);
        vals[k] = (uint16_t)(0x6000u + k);
    }
    for (unsigned nbad = 1; nbad <= 2; nbad++) {
        wipe();
        make_v1(&A);
        boot();
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
        const uint16_t wt = st.next;
        for (unsigned k = 0; k < nbad; k++)
            bad[st.active][wt + k] = 2;                  /* torn, its cells still all ones */
        boot();
        CHECK(chs2_in_use(&st) && !chs2_damaged(&st) && chs2_lost(&st) == 0 && st.next == wt);
        const int r = chs2_set_put(&st, ids, vals, 12, true);
        CHECK(nbad == 1 ? r == CHS_OK : r != CHS_OK);
        if (nbad == 2)
            CHECK(chs2_set_put(&st, ids, vals, 12, true) == CHS_OK);
        boot();
        unsigned nw = 0;
        for (unsigned k = 0; k < 12; k++)
            nw += chs2_set_get(&st, ids[k], &v) && v == vals[k];
        CHECK(nw == 12 && chs2_lost(&st) == 0 && !chs2_damaged(&st));
    }
    wipe();
}

/* fix-123-1 4: two damaged entries side by side are one lost run: none named */
static void t_lost_run(void)
{
    const uint16_t i1 = 1000, v1 = 0x1111, i2 = 1002, v2 = 0x2222;
    wipe();
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    const int a = st.active;
    const uint16_t w1 = st.next;
    CHECK(chs2_set_put(&st, &i1, &v1, 1, true) == CHS_OK);
    const uint16_t w2 = st.next;
    CHECK(chs2_set_put(&st, &i2, &v2, 1, true) == CHS_OK && chs2_set_put(&st, &i1, &v2, 1, true) == CHS_OK);
    fl[a][w1 * 32u + 6u] ^= 1u;
    fl[a][w2 * 32u + 6u] ^= 1u;
    boot();
    CHECK(chs2_lost(&st) == 1u && chs2_lost_set(&st) == -1);
}
/* store-asks 1: one lost settings entry whose word reads names its setting; an unreadable one, or
 * two lost, name none */
static void t_lost_name(void)
{
    const uint16_t i1 = 1000, v1 = 0x1111, i2 = 1002, v2 = 0x2222;
    for (int f = 0; f < 3; f++) {
        wipe();
        make_v1(&A);
        boot();
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
        const int a = st.active;
        const uint16_t w1 = st.next;
        CHECK(chs2_set_put(&st, &i1, &v1, 1, true) == CHS_OK && chs2_set_put(&st, &i2, &v2, 1, true) == CHS_OK);
        const uint16_t w2 = st.next;
        CHECK(chs2_set_put(&st, &i1, &v2, 1, true) == CHS_OK && chs2_set_put(&st, &i2, &v1, 1, true) == CHS_OK);
        if (f == 1)
            bad[a][w1] = 1;                            /* faults on read: its name can't be read */
        else
            fl[a][w1 * 32u + 6u] ^= 1u;                /* reads, its check fails: the id as read */
        if (f == 2)
            fl[a][w2 * 32u + 6u] ^= 1u;                /* a second lost entry */
        boot();
        CHECK(chs2_lost(&st) == (f == 2 ? 2u : 1u) && chs2_lost_set(&st) == (f == 0 ? 1000 : -1));
    }
}
/* store-next-3: an older build's copy cut in the middle of its header, over entries that check */
static uint32_t v1_end(int i)
{
    uint32_t w = NW;
    while (w > 1 && fl[i][w * 32 - 1] == 0xFF && fl[i][w * 32 - 2] == 0xFF && fl[i][w * 32 - 3] == 0xFF && fl[i][w * 32 - 4] == 0xFF) w--;
    return w;
}
static void v1_add(int i, uint8_t type, uint16_t ch, const uint8_t *p, unsigned n)
{
    const unsigned len = type == 2 ? 32 : 128;
    uint8_t e[128] = { 0xA5, type, (uint8_t)ch, (uint8_t)(ch >> 8) };
    memcpy(e + 4, p, n);
    const uint32_t c = chanstore_crc32(e, len - 4), w = v1_end(i);
    CHECK(w + len / 32 <= NW);
    if (w + len / 32 > NW) return;
    for (int k = 0; k < 4; k++) e[len - 4 + k] = (uint8_t)(c >> (8 * k));
    memcpy(fl[i] + w * 32, e, len);
}
/* the word of channel ch's newest record entry in sector i, or of the one before it */
static uint32_t v1_find(int i, uint16_t ch, bool before)
{
    uint32_t last = 0, prev = 0;
    for (uint32_t w = 1; w + 4 <= NW; w++) {
        const uint8_t *e = fl[i] + w * 32;
        const uint32_t c = chanstore_crc32(e, 124);
        if (e[0] == 0xA5 && (e[1] == 1 || e[1] == 3) && (e[2] | e[3] << 8) == ch && !memcmp(e + 124, &c, 4)) { prev = last; last = w; }
    }
    CHECK(last && (!before || prev));
    return before ? prev : last;
}
/* channel ch's newest record there made another one */
static const uint8_t *v1_other(int i, uint16_t ch)
{
    uint8_t *e = fl[i] + v1_find(i, ch, false) * 32;
    e[20] ^= 0x10;
    const uint32_t c = chanstore_crc32(e, 124);
    memcpy(e + 124, &c, 4);
    return e + 4;
}
/* chanstore.c's own copy, the power gone in its header: A is what the store held before the save that
 * asked for the copy. Returns the cut copy's sector. */
static int make_cut_header(uint8_t lay)
{
    static struct chanstore v1;
    uint8_t r[REC], x[CHANSTORE_EXT_SIZE];
    make_v1x(&A, lay);
    for (uint32_t v = 100; ; v++) {
        CHECK(chanstore_open(&v1, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
        const int from = v1.active;
        const bool full = v1.next + 4u > NW;
        rec_of(r, 5, v);
        ext_in_of(x, 5, v);
        save();
        ops = 0;
        CHECK((lay == 3 ? chanstore_put_both(&v1, 5, r, x, true) : chanstore_put(&v1, 5, r, true)) == CHS_OK);
        if (!full) {
            memcpy(A.rec[5], r, REC);
            if (lay == 3) memcpy(A.ext[5], x, sizeof x);
            continue;
        }
        CHECK(v1.active == 1 - from);
        const long all = ops;                       /* the erase, the copy, the header, the save's 4 words */
        restore();
        CHECK(chanstore_open(&v1, &F, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
        ops = 0;
        cut_at = all - 5;
        (void)(lay == 3 ? chanstore_put_both(&v1, 5, r, x, true) : chanstore_put(&v1, 5, r, true));
        CHECK(dead == 1 && bad[1 - from][0] != 0 && bad[1 - from][1] == 0);
        dead = 0;
        cut_at = -1;
        return 1 - from;
    }
}
/* the start takes the other sector, says so, and the move brings all of A */
static void passes(int t)
{
    boot();
    CHECK(!chs2_damaged(&st) && !chs2_readonly(&st) && st.v1 == 1 - t && chs2_needs_migration(&st));
    CHECK(chs2_passed(&st) == 12u + (unsigned)t && !chs2_import_ok(&st));
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && matches(&st, &A) && chs2_passed(&st) == 12u + (unsigned)t);
    boot();
    CHECK(chs2_in_use(&st) && matches(&st, &A) && chs2_passed(&st) == 0);
}
/* the start stops, writes nothing; Reset store erases the sectors in m */
static void stops(unsigned m)
{
    uint8_t (*was)[SEC] = malloc(sizeof fl);
    memcpy(was, fl, sizeof fl);
    boot();
    CHECK(chs2_damaged(&st) && !chs2_needs_migration(&st) && chs2_passed(&st) == 0 && chs2_blank(&st));
    CHECK(chs2_migrate(&st, &SRC, true) != CHS_OK);
    (void)chs2_service(&st, true);
    CHECK(memcmp(fl, was, sizeof fl) == 0);
    CHECK(chs2_reset_sectors(&st) == m);
    free(was);
}
static void reset_whole(int t)                       /* the user's Reset store, then the start */
{
    memset(fl[t], 0xFF, SEC);
    memset(bad[t], 0, NW);
    boot();
    CHECK(!chs2_damaged(&st) && chs2_migrate(&st, &SRC, true) == CHS_OK && matches(&st, &A));
}
static void t_old_cut(void)
{
    static uint8_t cut[2][SEC], cut_bad[2][NW];
    uint8_t r[REC], x[CHANSTORE_EXT_SIZE];
#define AGAIN() (memcpy(fl, cut, sizeof fl), memcpy(bad, cut_bad, sizeof bad))
    for (uint8_t lay = 2; lay <= 3; lay++) {
        const int t = make_cut_header(lay), o = 1 - t;
        for (uint8_t f = 1; f <= 2; f++) {           /* the header faults on read, or reads as half a header */
            bad[t][0] = f;
            memcpy(cut, fl, sizeof fl);
            memcpy(cut_bad, bad, sizeof bad);
            passes(t);                               /* no channel differs: what a cut leaves */
            /* one channel, both its record and its ext: the other sector's are used, that save is lost */
            AGAIN();
            rec_of(r, 9, 77);
            ext_of(x, 9, 77);
            v1_add(t, 1, 9, r, REC);
            v1_add(t, 2, 9, x, sizeof x);
            passes(t);
            /* a second one, by its record, then by its ext alone: stops */
            AGAIN();
            v1_add(t, 1, 9, r, REC);
            v1_add(t, 1, 10, r, REC);
            stops(1u << t);
            reset_whole(t);
            AGAIN();
            v1_add(t, 1, 9, r, REC);
            v1_add(t, 2, 60, x, sizeof x);
            stops(1u << t);
            AGAIN();
            v1_add(t, 2, 9, x, sizeof x);
            v1_add(t, 2, 60, x, sizeof x);
            stops(1u << t);
            /* the difference on the other side: one channel, then two */
            AGAIN();
            const uint8_t *const r9 = v1_other(o, 9);
            boot();
            CHECK(!chs2_damaged(&st) && st.v1 == o && !memcmp(chs2_get(&st, 9), r9, REC));
            (void)v1_other(o, 10);
            stops(1u << t);
            AGAIN();
            /* one the other sector lacks, then two (its entry made one of no channel, so read past) */
            for (uint16_t ch = 9; ch <= 10; ch++) {
                for (uint32_t w = 1; w + 4 <= NW; w++)
                    if (fl[o][w * 32] == 0xA5 && fl[o][w * 32 + 2] == ch && fl[o][w * 32 + 3] == 0)
                        fl[o][w * 32 + 2] ^= 0x80;
                boot();
                CHECK(chs2_damaged(&st) == (ch == 10) && (ch == 10 || (st.v1 == o && !chs2_get(&st, 9))));
            }
            /* one entry of the copy that doesn't check, or doesn't read: what it held isn't known, so it stops */
            AGAIN();
            fl[t][40 * 32 + 9] ^= 1;
            stops(1u << t);
            AGAIN();
            bad[t][40] = 1;
            stops(1u << t);
            /* the same in the other sector's log (a save cut there): read past, as the older build does */
            AGAIN();
            fl[o][v1_find(o, 5, true) * 32 + 9] ^= 1;
            passes(t);
            /* an erase of that sector cut part way (the older build's next start, or our move), the header's
             * half still there: what is left of it is the same as the other sector's; with two other channels
             * in it, it stops, as it does when the erase ended inside an entry (one that does not check) */
            AGAIN();
            const uint32_t part = v1_find(t, 200, false) * 32;
            memset(fl[t] + part, 0xFF, SEC - part);
            passes(t);
            AGAIN();
            memset(fl[t] + part, 0xFF, SEC - part);
            (void)v1_other(t, 9);
            passes(t);
            AGAIN();
            memset(fl[t] + part, 0xFF, SEC - part);
            (void)v1_other(t, 9);
            (void)v1_other(t, 10);
            stops(1u << t);
            AGAIN();
            memset(fl[t] + part + 64, 0xFF, SEC - part - 64);
            stops(1u << t);
            reset_whole(t);
            /* the move from this state cut at its erase, at some of its writes, then a whole start */
            for (long k = 0; k < 3600; k += k < 4 ? 1 : 397) {
                AGAIN();
                boot();
                ops = 0;
                cut_at = k;
                (void)chs2_migrate(&st, &SRC, true);
                CHECK(dead == 1);
                boot();
                CHECK(!chs2_damaged(&st) && chs2_migrate(&st, &SRC, true) == CHS_OK && matches(&st, &A));
            }
            /* the other sector blank: nothing to check the copy against, and it may hold the only channels */
            AGAIN();
            memset(fl[o], 0xFF, SEC);
            memset(bad[o], 0, NW);
            stops(3u);
            /* the other sector's header gone as well: which is newer isn't known, and neither is whole */
            AGAIN();
            bad[o][0] = 1;
            stops(3u);
            /* another layout in the other sector: as before */
            AGAIN();
            fl[o][14] = 0x55;
            const uint32_t c = chanstore_crc32(fl[o], 28);
            for (int k = 0; k < 4; k++) fl[o][28 + k] = (uint8_t)(c >> (8 * k));
            boot();
            CHECK(chs2_readonly(&st) && chs2_damaged(&st) && chs2_passed(&st) == 0);
            AGAIN();
        }
    }
    /* our own copy keeps its rule: its header gone beside an older build's copy it differs from in nothing,
     * in one channel, or in a setting only */
    for (int n = 0; n < 3; n++) {
        const uint16_t id = 1000, v = 0x1234;
        make_v1x(&A, 3);
        boot();
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
        const int a = st.active;
        rec_of(r, 9, 77);
        CHECK(chs2_put(&st, 9, n == 1 ? r : A.rec[9], true) == CHS_OK);
        if (n == 0) CHECK(chs2_put(&st, 9, r, true) == CHS_OK && chs2_put(&st, 9, A.rec[9], true) == CHS_OK);
        if (n == 2) CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        bad[a][0] = 1;
        stops(1u << a);
    }
    /* an older build's sector with its header gone beside our good copy: the one our copy was made from, so passed
     * over (store-next-4; it stopped here before, the review's M1) */
    make_v1x(&A, 3);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    const int a = st.active;
    bad[1 - a][0] = 1;
    boot();
    CHECK(!chs2_damaged(&st) && !chs2_readonly(&st) && st.active == a && matches(&st, &A));
    CHECK(chs2_passed(&st) == 12u + (unsigned)(1 - a));
    wipe();
#undef AGAIN
}

/* store-next-4 (review-store-next M1): each copy erases the other sector first. That erase cut, with any leftover,
 * beside our good copy: the start uses the good copy, all of it, and names a sector passed over with its header gone;
 * a newer copy whose own header fails still stops. The other sector: the older build's (n 0), then ours (n 1). */
static void t_erase_left(void)
{
    static const uint32_t part[] = { 1, 8, 40, NW / 4, NW / 2, 3700, NW - 40, NW - 1 };
    static uint8_t was[2][SEC], was_bad[2][NW];
    long n_cut = 0, n_stop = 0, n_wrong = 0, n_named = 0;
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    for (int n = 0; n < 2; n++) {
        for (uint16_t v = 1; v <= 200; v++) {            /* saves in the log of the copy in use */
            const uint16_t ids[2] = { 9, (uint16_t)(700u + v) }, vals[2] = { v, (uint16_t)(v * 3u + (unsigned)n) };
            CHECK(chs2_set_put(&st, ids, vals, 2, true) == CHS_OK);
            A.set[9] = v;
            A.set[ids[1]] = vals[1];
        }
        rec_of(A.rec[11], 11, 40u + (unsigned)n);
        CHECK(chs2_put(&st, 11, A.rec[11], true) == CHS_OK);
        const int a = st.active, o = 1 - a;
        memcpy(was, fl, sizeof fl);
        memcpy(was_bad, bad, sizeof bad);
        for (cut_kind = 0; cut_kind < E_KINDS; cut_kind++)
            for (unsigned p = 0; p < sizeof part / sizeof part[0]; p++) {
                memcpy(fl, was, sizeof fl);
                memcpy(bad, was_bad, sizeof bad);
                boot();
                cut_part = part[p];
                ops = 0;
                cut_at = 0;
                CHECK(chs2_turn(&st, true) != CHS_OK && dead == 1);
                boot();
                n_cut++;
                if (chs2_damaged(&st)) { n_stop++; continue; }
                n_wrong += st.active != a || !matches(&st, &A);
                n_named += chs2_passed(&st) == 12u + (unsigned)o;
                if (cut_kind == E_ZERO && part[p] == 40) CHECK(chs2_passed(&st) == 12u + (unsigned)o);
                if (cut_kind == E_NONE) CHECK(chs2_passed(&st) == 0);
                bool junk = false;                       /* no good header and not blank: this start's erase takes it */
                for (uint32_t i = 0; st.kind[o] == 0 && i < SEC && !junk; i++) junk = fl[o][i] != 0xFF || bad[o][i / 32] == 1;
                CHECK(st.dirty[o] == junk);
                (void)chs2_service(&st, true);
                CHECK(st.active == a && matches(&st, &A) && (!junk || (fl[o][0] == 0xFF && fl[o][SEC - 1] == 0xFF)));
                CHECK(chs2_turn(&st, true) == CHS_OK && st.active == o);   /* and the copy goes in at the next try */
                boot();
                n_wrong += st.active != o || !matches(&st, &A) || chs2_passed(&st) != 0;
            }
        memcpy(fl, was, sizeof fl);
        memcpy(bad, was_bad, sizeof bad);
        for (int f = 0; f < 3; f++) {                    /* a whole copy, a save after it, then its header fails */
            memcpy(fl, was, sizeof fl);
            memcpy(bad, was_bad, sizeof bad);
            boot();
            const uint16_t id = 9, v = 999;
            CHECK(chs2_turn(&st, true) == CHS_OK && st.active == o && chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
            if (f == 0) bad[o][0] = 1;                   /* unreadable, a bit off, its magic gone */
            else fl[o][f == 1 ? 28 : 0] ^= 1;
            boot();
            CHECK(chs2_damaged(&st) && !chs2_in_use(&st) && chs2_passed(&st) == 0 && chs2_reset_sectors(&st) == 1u << o);
        }
        memcpy(fl, was, sizeof fl);
        memcpy(bad, was_bad, sizeof bad);
        boot();
        CHECK(chs2_turn(&st, true) == CHS_OK && st.active == o);   /* our own older copy from here on */
    }
    cut_kind = E_FRONT;
    cut_part = NW / 2;
    /* Import channels makes a copy unlike what the older one would write. Its header failing later stops the start, as its
     * generation word says it is the newer one (store-next-5; before it, the start went back to before the import) */
    const int a = st.active;
    stock_n = 100;
    CHECK(chs2_rebuild(&st, stock_src, NULL, true) == CHS_OK && st.active == 1 - a);
    const uint16_t id = 9, v = 998;
    CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
    bad[1 - a][0] = 1;
    boot();
    CHECK(chs2_damaged(&st) && chs2_passed(&st) == 0 && chs2_reset_sectors(&st) == 1u << (1 - a));
    /* the rule's limit now: that word gone as well. The start goes back to before the import; the sector is named */
    bad[1 - a][1u + fl[1 - a][16] + 256u * fl[1 - a][17]] = 1;
    boot();
    CHECK(!chs2_damaged(&st) && st.active == a && matches(&st, &A) && chs2_passed(&st) == 12u + (unsigned)(1 - a));
    printf("cut erases beside a good copy: %ld, %ld stop, %ld wrong, %ld named\n", n_cut, n_stop, n_wrong, n_named);
    CHECK(n_cut == 2 * E_KINDS * 8 && n_stop == 0 && n_wrong == 0 && n_named >= 20);
    wipe();
}

/* store-next-5 (review-store-fixes F2, F4): a copy's own log word holds its generation, so with a header gone the newer
 * copy is known whatever else fails with it, but for that word itself */
static void t_gen_word(void)
{
    static uint8_t was[2][SEC];
    const uint16_t id = 9;
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && chs2_turn(&st, true) == CHS_OK);
    stock_n = 100;
    long n = 0, stop = 0;
    for (int im = 0; im < 2; im++) {
        boot();
        for (uint16_t v = 1; v <= 5; v++) CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        const int o = st.active, t = 1 - o;
        CHECK((im ? chs2_rebuild(&st, stock_src, NULL, true) : chs2_turn(&st, true)) == CHS_OK && st.active == t);
        for (uint16_t v = 11; v <= 15; v++) CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        const uint32_t gt = 1u + fl[t][16] + 256u * fl[t][17], go = 1u + fl[o][16] + 256u * fl[o][17];
        CHECK(fl[t][gt * 32u + 1u] == 8 && fl[o][go * 32u + 1u] == 8 && fl[t][gt * 32u + 4u] == fl[o][go * 32u + 4u] + 1);
        memcpy(was, fl, sizeof fl);
        for (int f = 0; f < 6; f++) {
            memcpy(fl, was, sizeof fl);
            memset(bad, 0, sizeof bad);
            bad[t][0] = 1;                               /* the newer copy's header alone, */
            if (f == 1) fl[t][40u * 32u] ^= 1;           /* and a word of its base, */
            if (f == 2) memset(bad[t], 1, 8);            /* its first 8 words, */
            if (f == 3) bad[t][gt + 3u] = 1;             /* a word of its log, */
            if (f == 4) bad[o][go + 3u] = 1;             /* a word of the older copy's log, */
            if (f == 5) { bad[t][gt] = 1; if (im) continue; }   /* its generation word: a turned copy's base still says so */
            boot();
            n++;
            stop += chs2_damaged(&st) && chs2_passed(&st) == 0 && chs2_reset_sectors(&st) == 1u << t;
        }
        memset(bad, 0, sizeof bad);
        memcpy(fl, was, sizeof fl);
    }
    printf("the newer copy's header and one more fault: %ld cases, %ld stop\n", n, stop);
    CHECK(n == 11 && stop == n);
    /* F4: the state the same as two copies ago (a setting there and back; the same import twice), only the older header gone */
    for (int im = 0; im < 2; im++) {
        const uint16_t v = 1, u = 2;
        boot();
        CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        for (int k = 0; k < 2; k++) {
            CHECK((im ? chs2_rebuild(&st, stock_src, NULL, true) : chs2_turn(&st, true)) == CHS_OK);
            CHECK(chs2_set_put(&st, &id, &u, 1, true) == CHS_OK && chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        }
        const int a = st.active;
        bad[1 - a][0] = 1;
        boot();
        CHECK(!chs2_damaged(&st) && st.active == a && chs2_passed(&st) == 12u + (unsigned)(1 - a));
        (void)chs2_service(&st, true);
    }
    /* the power cut in the generation word itself, a whole copy's last write: the copy is used, nothing is said lost */
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    save();
    ops = 0;
    CHECK(chs2_turn(&st, true) == CHS_OK);
    const int t = st.active;
    const long all = ops;
    for (long k = all - 1; k < all + 1; k++) {           /* the word torn: unreadable, or read as it is */
        restore();
        boot();
        ops = 0;
        cut_at = all - 1;
        CHECK(chs2_turn(&st, true) == CHS_OK && dead == 1);
        bad[t][1u + fl[t][16] + 256u * fl[t][17]] = (uint8_t)(k & 1 ? 1 : 2);
        boot();
        CHECK(!chs2_damaged(&st) && st.active == t && matches(&st, &A) && chs2_lost(&st) == 0);
        A.set[9] = (uint16_t)(500 + k);
        CHECK(chs2_set_put(&st, &id, &A.set[9], 1, true) == CHS_OK);
        boot();
        CHECK(!chs2_damaged(&st) && st.active == t && matches(&st, &A) && chs2_lost(&st) == 0);
        A.set[9] = 9u * 31u + 7u;
    }
    wipe();
}

/* store-next-5 (review-store-fixes F3): the move's header lands but reports a failure, and its second try goes into the other
 * sector (no older store there): the second copy has the next generation, so it is the one used from then on, also when
 * the first sector's erase never works, or is cut */
static void t_twice(void)
{
    const uint16_t id = 7, v = 200;
    uint16_t g = 0;
    uint8_t h[32];
    memset(pg_has, 0, sizeof pg_has);
    memset(pg_key, 0, sizeof pg_key);
    pg_has[7] = 1;
    pg_val[7] = 100;
    for (int e = -1; e < E_KINDS; e++) {
        wipe();
        boot();
        ops = 0;
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
        const long all = ops;
        const int a = st.active;
        memcpy(h, fl[a], sizeof h);
        wipe();
        boot();
        ops = 0;
        cut_at = all - 2;                                /* the header; the generation word is the last */
        CHECK(chs2_migrate(&st, &SRC, true) != CHS_OK && dead == 1);
        memcpy(fl[a], h, sizeof h);                      /* it landed */
        dead = bad[a][0] = 0;
        cut_at = -1;
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && st.active == 1 - a);
        CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        if (e >= 0) {
            cut_kind = e;
            ops = 0;
            cut_at = 0;
            (void)chs2_service(&st, true);
        }
        boot();
        CHECK(!chs2_damaged(&st) && st.active == 1 - a && chs2_set_get(&st, 7, &g) && g == v);
    }
    cut_kind = E_FRONT;
    wipe();
}

/* store-next-7 (review-store-next-6 B1): a copy's header lands and reports a failure. The old copy goes on taking saves, so
 * the landed one must be gone, or be the one used: after a battery pull (no power-off save) every save is there */
static int land;                                         /* 1: the next header lands and reports a failure; 2: the erase after it fails too, */
static int land_erase;                                   /* 3: that erase is cut */
static long land_seen;
static int l_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[32])
{
    const int r = f_prog(c, sec, off, w);
    if (!land || off != 0) return r;
    land_erase = land;
    land = 0;
    land_seen++;
    return -1;
}
static int l_erase(void *c, unsigned sec)
{
    const int k = land_erase;
    land_erase = 0;
    if (k == 2) return -1;
    if (k == 3) { ops = 0; cut_at = 0; }
    return f_erase(c, sec);
}
static void t_landed(void)
{
    const struct chanstore_flash L = { NULL, f_map, l_prog, l_erase, f_read };
    const uint16_t id = 9, i2 = 700, before = 5, v = 77, v2 = 78;
    uint16_t g = 0;
    long gone = 0, kept = 0, stops = 0;
    stock_n = 100;
    land_seen = 0;
    for (int how = 1; how <= 2; how++)                   /* the erase after it works, or fails */
        for (int by = 0; by < 3; by++) {                 /* a turn, an import, a full log */
            make_v1(&A);
            boot();
            CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && chs2_turn(&st, true) == CHS_OK);
            CHECK(chs2_set_put(&st, &id, &before, 1, true) == CHS_OK);
            const int o = st.active;
            uint16_t n = 100;                            /* (a value that doesn't change writes nothing) */
            for (; by == 2 && chs2_log_room(&st) > 0; n++) CHECK(chs2_set_put(&st, &id, &n, 1, true) == CHS_OK && st.active == o);
            st.fl = &L;
            land = how;
            const int r = by == 0 ? chs2_turn(&st, true) : by == 1 ? chs2_rebuild(&st, stock_src, NULL, true) : chs2_set_put(&st, &id, &n, 1, true);
            CHECK(!land && !land_erase && (r == CHS_OK) == (how == 2) && (st.active == o) == (how == 1));
            CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK && chs2_set_put(&st, &i2, &v2, 1, true) == CHS_OK);
            boot();                                      /* the battery pulled */
            const bool ok = !chs2_damaged(&st) && chs2_set_get(&st, id, &g) && g == v && chs2_set_get(&st, i2, &g) && g == v2;
            gone += !ok;
            kept += ok;
        }
    CHECK(kept == 6 && gone == 0);
    /* the power cut in that erase: nothing was saved since, so the state is whole, or the start stops and Reset store
     * erases only the landed copy, the old one kept whole */
    for (int k = 0; k < E_KINDS; k++) {
        make_v1(&A);
        boot();
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && chs2_turn(&st, true) == CHS_OK);
        const int o = st.active;
        st.fl = &L;
        land = 3;
        cut_kind = k;
        CHECK(chs2_turn(&st, true) != CHS_OK || k == E_NONE);
        CHECK(dead == 1);
        boot();
        if (chs2_damaged(&st)) {
            stops++;
            CHECK(chs2_keeps_ours(&st) && chs2_reset_sectors(&st) == 1u << (1 - o));
            memset(fl[1 - o], 0xFF, SEC);
            memset(bad[1 - o], 0, NW);
            boot();
        }
        CHECK(!chs2_damaged(&st) && matches(&st, &A));
    }
    cut_kind = E_FRONT;
    printf("a header landed, reported failed: %ld cases, %ld with every save; its erase cut: %d kinds, %ld stop with the old copy whole\n",
           kept + gone, kept, (int)E_KINDS, stops);
    CHECK(land_seen == 6 + E_KINDS);
    wipe();
}

/* store-next-7: the generation word: (a) one that fails its check says nothing of which copy is newer; (b) it is an entry, so an
 * import whose header fails before any save stops the store; and one that fails is no lost save (L1) */
static void t_gen_word_2(void)
{
    const uint16_t id = 9, v = 5, w = 6;
    for (int f = 0; f < 3; f++) {
        make_v1(&A);
        boot();
        CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
        const int o = st.active, t = 1 - o;
        stock_n = 100;
        CHECK((f == 1 ? chs2_rebuild(&st, stock_src, NULL, true) : chs2_turn(&st, true)) == CHS_OK && st.active == t);
        const uint32_t gt = 1u + fl[t][16] + 256u * fl[t][17], go = 1u + fl[o][16] + 256u * fl[o][17];
        CHECK(fl[t][gt * 32u + 1u] == 8 && fl[o][go * 32u + 1u] == 8);
        if (f == 0) {                                    /* (a) the older copy's header gone, its word reads as a later one */
            CHECK(chs2_set_put(&st, &id, &w, 1, true) == CHS_OK);
            bad[o][0] = 1;
            fl[o][go * 32u + 4u] ^= 0x40;
            boot();
            CHECK(!chs2_damaged(&st) && st.active == t && chs2_passed(&st) == 12u + (unsigned)o);
        } else if (f == 1) {                             /* (b) */
            bad[t][0] = 1;
            boot();
            CHECK(chs2_damaged(&st) && !chs2_in_use(&st) && chs2_reset_sectors(&st) == 1u << t && chs2_keeps_ours(&st));
        } else {                                         /* L1: it fails under saves made before, which don't mark it */
            CHECK(chs2_set_put(&st, &id, &w, 1, true) == CHS_OK && chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
            const uint32_t s1 = st.next - 2u;
            fl[t][gt * 32u + 4u] ^= 0x40;
            boot();
            CHECK(!chs2_damaged(&st) && chs2_lost(&st) == 0);
            fl[t][s1 * 32u + 6u] ^= 1;                   /* a save that fails is still told, */
            boot();
            CHECK(chs2_lost(&st) == 1);
            fl[t][s1 * 32u + 1u] = 8;                    /* also when it reads as that type: only the log's first word is one */
            boot();
            CHECK(chs2_lost(&st) == 1);
        }
    }
    wipe();
}

/* store-next-7 (M1): what the radio tells an update tool, from the sectors alone: false only for blank or CHS1 */
static void t_there(void)
{
    #define THERE chs2_there(&F, 12, 13)
    wipe();
    CHECK(!THERE);
    bad[1][0] = 1;                                       /* a first word that can't be read: not told, so asked */
    CHECK(THERE);
    make_v1(&A);
    boot();
    CHECK(!THERE && st.v1 >= 0 && !chs2_in_use(&st));
    const int o = st.v1, t = 1 - o;
    fl[o][5] ^= 1;                                       /* an older build's header that fails: not told */
    CHECK(THERE);
    fl[o][5] ^= 1;
    CHECK(relayout2() >= 0 && !THERE);
    make_v1(&A);
    boot();
    CHECK(st.v1 == o && chs2_migrate(&st, &SRC, true) == CHS_OK && st.active == t && THERE);
    save();
    fl[t][40u * 32u] ^= 1;                               /* our base fails its check: closed as damaged */
    boot();
    CHECK(chs2_damaged(&st) && THERE);
    restore();
    fl[t][5] ^= 1;                                       /* our header fails, the older build's store beside it: it would */
    CHECK(THERE);                                        /* erase ours */
    restore();
    memset(fl[t], 0, 32);
    CHECK(THERE);
    restore();
    bad[t][0] = 1;
    CHECK(THERE);
    restore();
    fl[t][14] = 0x84;                                    /* a later layout, its header good */
    const uint32_t c = chanstore_crc32(fl[t], 28);
    memcpy(fl[t] + 28, &c, 4);
    CHECK(THERE);
    restore();
    CHECK(chs2_turn(&st, true) != CHS_OK);               /* (st is the damaged one: nothing written) */
    boot();
    CHECK(chs2_turn(&st, true) == CHS_OK && THERE);      /* two of ours */
    wipe();
    #undef THERE
}

/* Aram's review of #414, L3: a flash whose programs keep failing costs CHS2_COPY_TRIES copies a start, not one (an erase
 * and its stall) at every save; then a save that needs a copy is refused, one that fits the log goes in, and the next start tries again */
static bool prog_off;
static int o_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[32]) { return prog_off ? -1 : f_prog(c, sec, off, w); }
static void t_copy_cap(void)
{
    const struct chanstore_flash O = { NULL, f_map, o_prog, f_erase, f_read };
    const uint16_t id = 9;
    uint16_t g = 0, v = 100;
    for (int moved = 0; moved < 2; moved++) {            /* the move itself, then a copy of ours */
        make_v1(&A);
        boot();
        if (moved) CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK && chs2_turn(&st, true) == CHS_OK);
        const int from = moved ? st.active : st.v1;
        st.fl = &O;
        prog_off = true;
        CHECK(chs2_erase_stuck(&st) == 0);
        for (unsigned k = 0; k < CHS2_COPY_TRIES; k++) {
            CHECK(chs2_erase_stuck(&st) == 0);
            CHECK((moved ? chs2_turn(&st, true) : chs2_migrate(&st, &SRC, true)) == CHS_ERR_FLASH);
        }
        CHECK(chs2_erase_stuck(&st) == 12u + (unsigned)(1 - from));
        const long was = n_erase;
        for (int k = 0; k < 10; k++)
            CHECK((moved ? chs2_turn(&st, true) : chs2_migrate(&st, &SRC, true)) == CHS_ERR_FLASH && !chs2_service(&st, true));
        CHECK(n_erase == was);
        prog_off = false;
        if (moved) {
            for (; chs2_log_room(&st) > 0; v++) CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK);
            const uint16_t more = 7;
            CHECK(chs2_set_put(&st, &id, &more, 1, true) == CHS_ERR_FLASH && n_erase == was && st.active == from);
        }
        boot();
        CHECK(chs2_erase_stuck(&st) == 0 && (moved ? st.active : st.v1) == from);
        if (moved) CHECK(chs2_set_get(&st, id, &g) && g == v - 1u);
        CHECK((moved ? chs2_turn(&st, true) : chs2_migrate(&st, &SRC, true)) == CHS_OK && st.active == 1 - from);
    }
    /* b11-fix (Aram, #421): a copy that worked clears the count: faults far apart never add up to the stop */
    make_v1(&A);
    boot();
    CHECK(chs2_migrate(&st, &SRC, true) == CHS_OK);
    for (unsigned k = 0; k < 3u * CHS2_COPY_TRIES; k++) {
        st.fl = &O;
        prog_off = true;
        CHECK(chs2_turn(&st, true) == CHS_ERR_FLASH);
        prog_off = false;
        CHECK(chs2_turn(&st, true) == CHS_OK && chs2_erase_stuck(&st) == 0);
    }
    wipe();
}

/* later-store: a store a later version wrote, read by this one (chs2.h, what every 1.x keeps). Its entries by hand */
static void lt_entry(uint8_t type, uint16_t a, const uint8_t *data, unsigned size, unsigned words)
{
    uint8_t e[5 * 32];
    memset(e, 0, sizeof e);
    e[0] = 0xA5; e[1] = type; e[2] = (uint8_t)a; e[3] = (uint8_t)(a >> 8);
    memcpy(e + 4, data, size);
    const uint32_t n = words * 32u, c = chanstore_crc32(e, n - 4u);
    for (unsigned k = 0; k < 4; k++) e[n - 4u + k] = (uint8_t)(c >> (8 * k));
    for (unsigned k = 0; k < words; k++) CHECK(f_prog(NULL, st.sector[st.active], (st.next + k) * 32u, e + 32u * k) == 0);
    st.next = (uint16_t)(st.next + words);
}
static void lt_sets(unsigned n, const uint16_t *pairs)
{
    uint8_t d[4u * CHS2_SET_PAIRS];
    for (unsigned i = 0; i < 2u * n; i++) { d[2 * i] = (uint8_t)pairs[i]; d[2 * i + 1] = (uint8_t)(pairs[i] >> 8); }
    lt_entry(4, (uint16_t)n, d, 4u * n, 1);
}
static void lt_head(int i, unsigned lay, unsigned ids, unsigned more)     /* that copy's header as a later version would write it */
{
    uint8_t *h = fl[i];
    if (lay) h[14] = (uint8_t)lay;
    if (ids) { h[22] = (uint8_t)ids; h[23] = (uint8_t)(ids >> 8); }
    h[16] = (uint8_t)(h[16] + more);
    const uint32_t c = chanstore_crc32(h, 28);
    for (unsigned k = 0; k < 4; k++) h[28 + k] = (uint8_t)(c >> (8 * k));
}
static uint16_t lt_val(uint16_t id) { return (uint16_t)(id * 31u + 7u); }
static void lt_fresh(int copies)          /* every id under CHS2_SETTINGS but the last saved, a key and two channels */
{
    uint8_t k[CHS2_KEY_SIZE], r[REC], x[CHANSTORE_EXT_SIZE];
    static const struct chs2_v1 none = { 0 };
    wipe();
    boot();
    CHECK(chs2_migrate(&st, &none, true) == CHS_OK);
    for (uint16_t id = 0; id < CHS2_SETTINGS - 1u; id++) { const uint16_t v = lt_val(id); CHECK(chs2_set_put(&st, &id, &v, 1, true) == CHS_OK); }
    key_of(k, 2, 1);
    CHECK(chs2_key_put(&st, 2, k, true) == CHS_OK);
    for (uint16_t c = 0; c < NCH; c += NCH - 1u) {
        rec_of(r, c, 1); ext_of(x, c, 1);
        CHECK(chs2_put(&st, c, r, true) == CHS_OK && chs2_put_ext(&st, c, x, true) == CHS_OK);
    }
    if (copies > 1) CHECK(chs2_turn(&st, true) == CHS_OK);
}
/* all of lt_fresh read back, id 5 as v5, and a save taken */
static void lt_whole(uint16_t v5, unsigned lost)
{
    uint8_t k[CHS2_KEY_SIZE], r[REC], x[CHANSTORE_EXT_SIZE], got[CHS2_KEY_SIZE];
    uint16_t v = 0;
    unsigned wrong = 0;
    for (int round = 0; round < 2; round++) {                             /* as opened, and again after this version's own copy */
        boot();
        CHECK(chs2_in_use(&st) && !chs2_readonly(&st) && !chs2_damaged(&st) && chs2_lost(&st) == (round ? 0u : lost));
        for (uint16_t id = 0; id < CHS2_SETTINGS - 1u; id++) wrong += !chs2_set_get(&st, id, &v) || v != (id == 5u ? v5 : lt_val(id));
        CHECK(wrong == 0 && !chs2_set_get(&st, CHS2_SETTINGS - 1u, &v) && !chs2_set_get(&st, CHS2_SETTINGS, &v));
        for (uint8_t s = 0; s < CHS2_KEYS; s++) CHECK(chs2_key_get(&st, s, got) == (s == 2));
        key_of(k, 2, 1);
        CHECK(chs2_key_get(&st, 2, got) == 1 && !memcmp(got, k, sizeof k));
        for (uint16_t c = 0; c < NCH; c++) {
            const uint8_t *p = chs2_get(&st, c);
            const bool want = c == 0 || c == NCH - 1u;
            rec_of(r, c, 1); ext_of(x, c, 1);
            wrong += (p != NULL) != want || chs2_get_ext(&st, c, got) != want || (want && (memcmp(p, r, REC) || memcmp(got, x, sizeof x)));
        }
        CHECK(wrong == 0);
        const uint16_t id = 5, v0 = 1234;
        CHECK(chs2_set_put(&st, &id, &v0, 1, true) == CHS_OK && chs2_set_put(&st, &id, &v5, 1, true) == CHS_OK);
        if (!round) CHECK(chs2_turn(&st, true) == CHS_OK);
    }
}
static void lt_closed(bool older)         /* read only: the older copy's settings, or none; a save refused, nothing written */
{
    static uint8_t was[2][SEC];
    uint16_t v = 0;
    const uint16_t id = 5, nv = 66;
    memcpy(was, fl, sizeof fl);
    boot();
    CHECK(chs2_readonly(&st) && !chs2_damaged(&st) && chs2_in_use(&st) == older);
    CHECK(chs2_set_get(&st, 5, &v) == older && (!older || v == lt_val(5)));
    CHECK(chs2_set_put(&st, &id, &nv, 1, true) != CHS_OK && !chs2_service(&st, true) && !memcmp(was, fl, sizeof fl));
}
static void t_later(void)
{
    static const uint16_t hi[] = { 1024, 1, 1500, 2, 5, 77 }, top[] = { 0xFFFF, 9 }, five[] = { 5, 77 };
    uint8_t k[CHS2_KEY_SIZE], r[REC + CHANSTORE_EXT_SIZE], x[CHANSTORE_EXT_SIZE];
    key_of(k, 1, 9); rec_of(r, 3, 9); ext_of(x, 3, 9);
    memcpy(r + REC, x, sizeof x);
    /* ids past this version's, beside one of its own and alone */
    lt_fresh(1); lt_sets(3, hi); lt_sets(1, top); lt_whole(77, 0);
    /* keys past slot 4: the first one past it, and one far off */
    lt_fresh(1); lt_entry(3, CHS2_KEYS, k, sizeof k, 2); lt_entry(3, 0x0109, k, sizeof k, 2); lt_sets(1, five); lt_whole(77, 0);
    /* channels past the model's: a record, an ext, both, both with an inline ext */
    for (int far = 0; far < 2; far++) {
        const uint16_t c = far ? CHANSTORE_MAX_CHANNELS + 3u : NCH;
        lt_fresh(1); lt_entry(1, c, r, REC, 4); lt_sets(1, five); lt_whole(77, 0);
        lt_fresh(1); lt_entry(2, c, x, sizeof x, 1); lt_sets(1, five); lt_whole(77, 0);
        lt_fresh(1); lt_entry(5, c, r, REC + sizeof x, 5); lt_sets(1, five); lt_whole(77, 0);
        lt_fresh(1); lt_entry(6, c, r, REC + CHANSTORE_EXT_INLINE, 4); lt_sets(1, five); lt_whole(77, 0);
    }
    /* an entry of an unknown type: no note while it is the last, a lost save once a good one follows */
    lt_fresh(1); lt_entry(9, 1, k, 4, 1); lt_whole(lt_val(5), 0);
    lt_fresh(1); lt_entry(9, 1, k, 4, 1); lt_sets(1, five); lt_whole(77, 1);
    /* another header: a count of ids, a layout */
    for (int only = 0; only < 2; only++)
        for (int lay = 0; lay < 2; lay++) {
            lt_fresh(only ? 1 : 2);
            if (only && fl[1 - st.active][0] != 0xFF) memset(fl[1 - st.active], 0xFF, SEC);
            lt_head(st.active, lay ? 0x84u : 0u, lay ? 0u : 2u * CHS2_SETTINGS, 0);
            lt_closed(!only);
        }
    lt_fresh(2); lt_head(0, 0x84, 0, 0); lt_head(1, 0x84, 0, 0); lt_closed(false);
    /* a base one word longer: damaged, TX off, nothing used and nothing written */
    lt_fresh(2); lt_head(st.active, 0, 0, 1);
    boot();
    CHECK(chs2_damaged(&st) && chs2_readonly(&st) && !chs2_in_use(&st));
    /* header byte 15, always 0 here, is not looked at */
    lt_fresh(2); fl[st.active][15] = 1; lt_head(st.active, 0, 0, 0); lt_whole(lt_val(5), 0);
    /* a later version's copy cut before its header, its pairs for higher ids already in: this one's own copy is used */
    lt_fresh(2); lt_sets(1, top); lt_sets(1, five);
    {
        const int a = st.active;
        const uint32_t g = 1u + fl[a][16] + 256u * fl[a][17];
        memset(fl[a], 0xFF, 32);                                          /* no header yet, */
        memmove(fl[a] + g * 32u, fl[a] + (g + 1u) * 32u, 2u * 32u);       /* and no generation word, which follows it */
        memset(fl[a] + (g + 2u) * 32u, 0xFF, 32);
        lt_whole(lt_val(5), 0);
    }
    /* cut inside the header's own word */
    lt_fresh(2); lt_sets(1, top);
    memset(fl[st.active] + 16, 0xFF, 16);
    boot();
    CHECK(chs2_damaged(&st) && !chs2_in_use(&st));
    wipe();
}

static void fix62(void)
{
    t_lost_name();
    t_lost_run();
    t_hdr_lost();
    t_mid_bad();
    t_batch_cut();
    t_wear();
    t_torn_blank();
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "damaged") == 0) {   /* fix-6-1: this case alone (the whole run takes minutes) */
        t_damaged();
        CHECK(outside == 0);
        printf("chs2 damaged: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (argc > 1 && strcmp(argv[1], "oldcut") == 0) {    /* store-next-3's case alone */
        t_old_cut();
        CHECK(outside == 0);
        printf("chs2 oldcut: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (argc > 1 && strcmp(argv[1], "eraseleft") == 0) { /* store-next-4's cases alone */
        t_cut_copy_erased();
        t_erase_left();
        t_gen_word();
        t_twice();
        t_copy_cap();
        t_landed();
        t_gen_word_2();
        t_there();
        CHECK(outside == 0);
        printf("chs2 eraseleft: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (argc > 1 && strcmp(argv[1], "next7") == 0) {     /* store-next-7's cases alone */
        t_landed();
        t_gen_word_2();
        t_there();
        CHECK(outside == 0);
        printf("chs2 next7: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (argc > 1 && strcmp(argv[1], "later") == 0) {     /* later-store's cases alone */
        t_later();
        CHECK(outside == 0);
        printf("chs2 later: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (argc > 1 && strcmp(argv[1], "fix62") == 0) {     /* fix-6-2's cases alone */
        fix62();
        CHECK(outside == 0);
        printf("chs2 fix62: %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    t_damaged();
    t_migrate();
    t_reserve();
    t_reserve_migrated();
    t_both();
    t_layouts();
    t_guard_fresh();
    t_fix();
    t_erase_cost();
    t_cut_copy_erased();
    t_full();
    t_migrate_cuts();
    t_copy_cuts();
    fix62();
    t_old_cut();
    t_erase_left();
    t_gen_word();
    t_twice();
    t_copy_cap();
    t_landed();
    t_gen_word_2();
    t_there();
    t_later();
    CHECK(outside == 0);                 /* fix-6-2 6: no write or erase outside 12-13 in any case */
    printf("chs2: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
