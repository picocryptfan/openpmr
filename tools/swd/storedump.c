/* SPDX-License-Identifier: GPL-3.0-or-later
 * storedump: the settings, key slots and channels a saved store image holds, read by the
 * firmware's own code, and a compare of the stores before and after the store-v2 migration.
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Built on the host from the fork's uhsdr_flash.c (the v1 settings page and key reader the
 * migration calls: Pmr171Flash_V1Setting, Pmr171Flash_V1Key), firmware/chanstore/chanstore.c
 * (the v1 build's CHS1 channel store) and chs2.c (the combined store), with the flash stubs
 * of test_flash_store: the image is mapped read only at sectors 10-13's real address
 * (0x08140000), where that code reads. Nothing is ever written: the stubs' erase and program
 * stop the tool, and the window is read only.
 *
 *   storedump show IMAGE           what the image holds (CHS2 when 12-13 hold a good CHS2
 *                                  header, else the old stores); keys: present or empty only
 *   storedump compare OLD NEW      OLD a sectors 10-13 image before the migration, NEW one
 *                                  after it (10-13, or 12-13 alone): every setting, key and
 *                                  channel of OLD must be in NEW with the same value
 * A key's bytes are never printed: a key is "same", "differs", "missing" or "added".
 * Exit: 0 all came over; 1 a setting, key or channel missing or different, or NEW holds no
 * CHS2 store; 2 usage or a file that can't be read; 3 nothing differs but OLD's channels are
 * not in the image (no CHS1 store: the migration took the stock import's, from sector 14).
 * make -C firmware build/storedump (needs the fork at uhsdr/). Tests: firmware/test/test_flash_store.c.
 */
#ifndef STOREDUMP_LIB
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "flash_hal_stub.h"
#include FLASH_SRC
#include "chs2.h"
#endif

#define SD_BASE   0x08140000u                  /* sector 10 */
#define SD_SECT   0x20000u
#define SD_SIZE   (4u * SD_SECT)               /* sectors 10-13 */
#define SD_CH     CHANSTORE_MAX_CHANNELS

struct sd_store {
    const char *what;                          /* "old stores" or "CHS2" */
    bool     store;                            /* NEW: a good CHS2 header; OLD: always */
    bool     chan_known;                       /* the channels are in the image */
    uint16_t rec_size;
    uint8_t  set_has[CHS2_SETTINGS];
    uint16_t set[CHS2_SETTINGS];
    int8_t   key[CHS2_KEYS];                   /* 1 present, 0 empty */
    uint8_t  keyrec[CHS2_KEYS][CHS2_KEY_SIZE];
    uint8_t  chan_has[SD_CH], ext_has[SD_CH];
    uint8_t  chan[SD_CH][CHANSTORE_MAX_REC];
    uint8_t  ext[SD_CH][CHANSTORE_EXT_SIZE];
};

static const uint8_t *sd_map(void *c, unsigned sec) { (void)c; return (const uint8_t *)(uintptr_t)(0x08000000u + sec * SD_SECT); }
static int sd_no_prog(void *c, unsigned sec, uint32_t off, const uint8_t w[32])
{
    (void)c; (void)sec; (void)off; (void)w;
    fprintf(stderr, "storedump: a program was asked for: stopped\n");
    exit(2);
}
static int sd_no_erase(void *c, unsigned sec)
{
    (void)c; (void)sec;
    fprintf(stderr, "storedump: an erase was asked for: stopped\n");
    exit(2);
}
static int sd_readable(void *c, unsigned sec, uint32_t off) { (void)c; return Pmr171Flash_ChanReadable(0x08000000u + sec * SD_SECT + off); }
static const struct chanstore_flash sd_ops = { NULL, sd_map, sd_no_prog, sd_no_erase, sd_readable };

static void sd_wipe(void *p, size_t n) { volatile uint8_t *v = p; while (n--) *v++ = 0; }

/* The old stores as they are in the window now: the v1 settings page (sectors 10-11) as the
 * migration reads it, and the v1 build's CHS1 channel store (12-13) read by chanstore.c. */
static void sd_read_old(struct sd_store *d)
{
    static struct chanstore cs;
    memset(d, 0, sizeof *d);
    d->what = "old stores";
    d->store = true;
    pmr171_tab_page = 0xFF;                    /* the page reader's table: built afresh */
    pmr171_tab_next = 0;
    pmr171_tab_stale = true;
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++)
        d->set_has[id] = Pmr171Flash_V1Setting(id, &d->set[id]) == 1;
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        d->key[k] = Pmr171Flash_V1Key(k, d->keyrec[k]) == 1 && d->keyrec[k][0] ? 1 : 0;
        if (!d->key[k])
            sd_wipe(d->keyrec[k], CHS2_KEY_SIZE);
    }
    const struct chanstore_model *m = chanstore_model_find(CHANSTORE_MODEL_PMR171);
    d->rec_size = m ? m->rec_size : 0;
    memset(&cs, 0, sizeof cs);
    if (!m || chanstore_open(&cs, &sd_ops, 12, 13, CHANSTORE_MODEL_PMR171) != CHS_OK || chanstore_import_ok(&cs))
        return;                                /* no CHS1 store: the migration imports sector 14's */
    d->chan_known = true;
    for (uint16_t ch = 0; ch < m->channels && ch < SD_CH; ch++) {
        const uint8_t *r = chanstore_get(&cs, ch), *e = chanstore_get_ext(&cs, ch);
        if ((d->chan_has[ch] = r != NULL))
            memcpy(d->chan[ch], r, d->rec_size);
        if ((d->ext_has[ch] = e != NULL))
            memcpy(d->ext[ch], e, CHANSTORE_EXT_SIZE);
    }
}

/* The combined store in sectors 12-13 as chs2.c reads it. False: no good CHS2 header. */
static bool sd_read_new(struct sd_store *d)
{
    static struct chs2 s;
    memset(d, 0, sizeof *d);
    memset(&s, 0, sizeof s);
    d->what = "CHS2";
    const struct chanstore_model *m = chanstore_model_find(CHANSTORE_MODEL_PMR171);
    d->rec_size = m ? m->rec_size : 0;
    if (!m || chs2_open(&s, &sd_ops, 12, 13, CHANSTORE_MODEL_PMR171) != CHS_OK || chs2_needs_migration(&s))
        return false;
    d->store = d->chan_known = true;
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++)
        d->set_has[id] = chs2_set_get(&s, id, &d->set[id]);
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        d->key[k] = chs2_key_get(&s, k, d->keyrec[k]) == 1 ? 1 : 0;
        if (!d->key[k])
            sd_wipe(d->keyrec[k], CHS2_KEY_SIZE);
    }
    for (uint16_t ch = 0; ch < m->channels && ch < SD_CH; ch++) {
        const uint8_t *r = chs2_get(&s, ch), *e = chs2_get_ext(&s, ch);
        if ((d->chan_has[ch] = r != NULL))
            memcpy(d->chan[ch], r, d->rec_size);
        if ((d->ext_has[ch] = e != NULL))
            memcpy(d->ext[ch], e, CHANSTORE_EXT_SIZE);
    }
    sd_wipe(&s, sizeof s);
    return true;
}

static __attribute__((unused)) void sd_show(FILE *o, const struct sd_store *d)
{
    unsigned ns = 0, nk = 0, nc = 0, ne = 0;
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++)
        if (d->set_has[id])
            fprintf(o, "setting %u %u\n", id, d->set[id]), ns++;
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        fprintf(o, "key %u %s\n", k, d->key[k] ? "present" : "empty");
        nk += d->key[k] ? 1u : 0u;
    }
    for (uint16_t ch = 0; ch < SD_CH; ch++) {
        if (d->chan_has[ch])
            fprintf(o, "channel %u crc32 %08x\n", ch, (unsigned)chanstore_crc32(d->chan[ch], d->rec_size)), nc++;
        if (d->ext_has[ch])
            fprintf(o, "ext %u crc32 %08x\n", ch, (unsigned)chanstore_crc32(d->ext[ch], CHANSTORE_EXT_SIZE)), ne++;
    }
    fprintf(o, "%s: settings %u, keys %u, channels %u, exts %u%s\n", d->what, ns, nk, nc, ne,
            d->chan_known ? "" : " (no CHS1 store: the channels are the stock import's, in sector 14)");
}

/* Every setting, key and channel of a in b: the missing and different ones by id, one a
 * line; what b adds is listed and not counted. Returns the exit code above. */
static int sd_compare(FILE *o, const struct sd_store *a, const struct sd_store *b)
{
    if (!b->store) {
        fprintf(o, "compare: the new image holds no CHS2 store: the migration did not land\n");
        return 1;
    }
    unsigned bad = 0, added = 0, ns = 0, nk = 0, nc = 0, ne = 0;
    for (uint16_t id = 0; id < CHS2_SETTINGS; id++) {
        if (a->set_has[id] && !b->set_has[id])
            fprintf(o, "setting %u: missing (old %u)\n", id, a->set[id]), bad++;
        else if (a->set_has[id] && a->set[id] != b->set[id])
            fprintf(o, "setting %u: differs (old %u, new %u)\n", id, a->set[id], b->set[id]), bad++;
        else if (!a->set_has[id] && b->set_has[id])
            fprintf(o, "setting %u: added (new %u)\n", id, b->set[id]), added++;
        ns += a->set_has[id] ? 1u : 0u;
    }
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        const char *w = a->key[k] && !b->key[k] ? "missing"
                      : !a->key[k] && b->key[k] ? "added"
                      : !a->key[k] ? NULL
                      : memcmp(a->keyrec[k], b->keyrec[k], CHS2_KEY_SIZE) ? "differs" : "same";
        if (w)
            fprintf(o, "key %u: %s\n", k, w);
        bad += w && (w[0] == 'm' || w[0] == 'd') ? 1u : 0u;
        added += w && w[0] == 'a' ? 1u : 0u;
        nk += a->key[k] ? 1u : 0u;
    }
    for (uint16_t ch = 0; a->chan_known && ch < SD_CH; ch++) {
        for (int x = 0; x < 2; x++) {
            const bool ha = x ? a->ext_has[ch] : a->chan_has[ch], hb = x ? b->ext_has[ch] : b->chan_has[ch];
            const uint8_t *ra = x ? a->ext[ch] : a->chan[ch], *rb = x ? b->ext[ch] : b->chan[ch];
            const size_t n = x ? CHANSTORE_EXT_SIZE : a->rec_size;
            const char *t = x ? "ext" : "channel";
            if (ha && !hb)
                fprintf(o, "%s %u: missing\n", t, ch), bad++;
            else if (ha && memcmp(ra, rb, n))
                fprintf(o, "%s %u: differs\n", t, ch), bad++;
            else if (!ha && hb)
                fprintf(o, "%s %u: added\n", t, ch), added++;
            if (ha && x)
                ne++;
            else if (ha)
                nc++;
        }
    }
    fprintf(o, "compare: settings %u, keys %u, channels %u, exts %u in the old stores; "
            "%u missing or different, %u added in the new store\n", ns, nk, nc, ne, bad, added);
    if (bad)
        return 1;
    if (!a->chan_known) {
        fprintf(o, "compare: settings and keys came over; the channels are not checked: the old image "
                "holds no CHS1 store (the migration took the stock import's, from sector 14)\n");
        return 3;
    }
    fprintf(o, "compare: every setting, key and channel came over\n");
    return 0;
}

#ifndef STOREDUMP_LIB
/* The stubs the fork's code calls: no ECC flags, no cache, no flash writes. */
stub_flash_regs_t stub_flash_regs;
stub_scb_t stub_scb;
int stub_faultmask;
uint32_t stub_sr2_read(void) { return 0; }
void stub_sync(void) { }
void stub_dcache_loads(uint32_t addr, uint32_t nfw) { (void)addr; (void)nfw; }
void SCB_InvalidateDCache_by_Addr(uint32_t *addr, int32_t dsize) { (void)addr; (void)dsize; }
static HAL_StatusTypeDef sd_refuse(const char *what)
{
    fprintf(stderr, "storedump: %s was asked for: stopped\n", what);
    exit(2);
}
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *se) { (void)e; (void)se; return sd_refuse("an erase"); }
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t t, uint32_t a, uint64_t d) { (void)t; (void)a; (void)d; return sd_refuse("a program"); }
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { return sd_refuse("a flash unlock"); }
HAL_StatusTypeDef HAL_FLASH_Lock(void) { return HAL_OK; }
/* the glue's store calls the fork's save path makes: never reached by the readers */
void Pmr171Fault_WdgKick(void) { }
int Pmr171Store_SetGet(uint16_t id, uint16_t *v) { (void)id; (void)v; return 0; }
int Pmr171Store_SetPut(uint16_t id, uint16_t v) { (void)id; (void)v; return sd_refuse("a settings save"); }
int Pmr171Store_SetPutN(const uint16_t *ids, const uint16_t *v, uint32_t n) { (void)ids; (void)v; (void)n; return sd_refuse("a settings save"); }
int Pmr171Store_KeyGet(uint8_t slot, uint8_t rec[48]) { (void)slot; memset(rec, 0, 48); return -1; }
int Pmr171Store_KeyPut(uint8_t slot, const uint8_t rec[48]) { (void)slot; (void)rec; return sd_refuse("a key save"); }
uint32_t Pmr171Store_SetRoom(void) { return 0; }
HAL_StatusTypeDef HAL_FLASHEx_Unlock_Bank2(void) { return sd_refuse("a flash unlock"); }

static uint8_t *sd_win;
static struct sd_store sd_a, sd_b;

/* IMAGE into the window: 0x80000 bytes (sectors 10-13) or 0x40000 (12-13; 10-11 erased). */
static int sd_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        printf("storedump: can't read %s\n", path);
        return 2;
    }
    mprotect(sd_win, SD_SIZE, PROT_READ | PROT_WRITE);
    memset(sd_win, 0xFF, SD_SIZE);
    size_t n = fread(sd_win, 1, SD_SIZE + 1, f);
    fclose(f);
    if (n == SD_SIZE / 2) {
        memmove(sd_win + SD_SIZE / 2, sd_win, SD_SIZE / 2);
        memset(sd_win, 0xFF, SD_SIZE / 2);
    }
    mprotect(sd_win, SD_SIZE, PROT_READ);
    if (n != SD_SIZE && n != SD_SIZE / 2) {
        printf("storedump: %s is %zu bytes, not 0x80000 (sectors 10-13) or 0x40000 (12-13)\n", path, n);
        return 2;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const bool show = argc == 3 && !strcmp(argv[1], "show"), cmp = argc == 4 && !strcmp(argv[1], "compare");
    if (!show && !cmp) {
        printf("usage: storedump show IMAGE | storedump compare OLD NEW\n");
        return 2;
    }
    sd_win = mmap((void *)(uintptr_t)SD_BASE, SD_SIZE, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (sd_win != (uint8_t *)(uintptr_t)SD_BASE) {
        printf("storedump: can't map sectors 10-13 at 0x%08x\n", SD_BASE);
        return 2;
    }
    int r = sd_load(argv[2]);
    if (r)
        return r;
    if (show) {
        if (!sd_read_new(&sd_a))
            sd_read_old(&sd_a);
        sd_show(stdout, &sd_a);
        r = 0;
    } else {
        sd_read_old(&sd_a);
        if ((r = sd_load(argv[3])) != 0)
            return r;
        (void)sd_read_new(&sd_b);
        r = sd_compare(stdout, &sd_a, &sd_b);
    }
    sd_wipe(&sd_a, sizeof sd_a);
    sd_wipe(&sd_b, sizeof sd_b);
    return r;
}
#endif
