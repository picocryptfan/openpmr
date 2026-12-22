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
static int f_erase(void *c, unsigned sec)
{
    n_erase++;
    (void)c;
    const int i = si(sec);
    if (i < 0) { outside++; return -1; }
    if (dead) return -1;
    if (ops++ == cut_at) {               /* torn: the first half erased */
        memset(fl[i], 0xFF, SEC / 2);
        memset(bad[i], 0, NW / 2);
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
static const struct chs2_v1 SRC = { NULL, s_set, s_key, NULL, NULL };
static const struct chs2_v1 SRC_STOCK = { NULL, s_set, s_key, stock_src, NULL };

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
    CHECK(chs2_live_words(&st) == 3737u && chs2_free_words(&st) == 4096u - 3737u);   /* store-v3: +4 words, the inline map (these exts are not inline) */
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
    printf("migration cuts: %ld steps, %ld kept the old stores, %ld the new, %ld bad\n",
           n_old + n_new, n_old, n_new, n_bad);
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
        CHECK(chs2_live_words(&st) == (lay == 3 ? 3837u : 3737u));   /* 1000 inline exts: 4 bytes each */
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
    CHECK(nx == 640u);                           /* (4096 - 1 - 64) words: 1000 records and 640 exts of 16 bytes */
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
    CHECK(chs2_live_words(&st) == 3287u);        /* the review's CHS2 base of 3,286 words and the header word */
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
    t_full();
    t_migrate_cuts();
    t_copy_cuts();
    fix62();
    CHECK(outside == 0);                 /* fix-6-2 6: no write or erase outside 12-13 in any case */
    printf("chs2: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
