/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwwriter: the serial update's writer core. See fwwriter.h and docs/serial-update.md §1-§4. */
#include "fwwriter.h"
#include <string.h>


/* ---- the update guard: sectors 1-11 only (layout-11: the store is in 12-13) ---- */
int fw_guard_sector(uint32_t sector) { return sector >= 1 && sector <= 11; }

int fw_guard_range(uint32_t addr, uint32_t len)
{
    return len != 0 && addr >= FW_APP_BASE && addr < FW_APP_END && len <= FW_APP_END - addr;
}

/* ---- stock mode: the layout table, keyed by model id ---- */
/* PMR-171: its V3.7.7 file ends in sector 11 (docs/reports/stock-answers.md); OpenPMR's store is in
   12-13, the settings page from before it in 10-11. The TBR-119's and Q900's model ids are not known yet (pmr171_rfpath_glue.h), so
   they have no row and stock mode refuses them. */
static const fw_layout_t layouts[] = {
    { FW_MODEL_PMR171, 11u, 10u, 13u },
};

const fw_layout_t *fw_layout(uint8_t model)
{
    for (size_t i = 0; i < sizeof layouts / sizeof layouts[0]; i++)
        if (layouts[i].model == model) return &layouts[i];
    return NULL;
}

static uint32_t stock_last(const fw_layout_t *l)   /* 0: no row, or one outside 9 to FW_STOCK_CEIL: no reach */
{
    return l && l->stock_last >= 9u && l->stock_last <= FW_STOCK_CEIL ? l->stock_last : 0;
}

int fw_stock_sector(const fw_layout_t *l, uint32_t sector)
{
    uint32_t top = stock_last(l);
    return top && sector >= 1 && sector <= top;
}

int fw_stock_range(const fw_layout_t *l, uint32_t addr, uint32_t len)
{
    uint32_t top = stock_last(l), end = FW_FLASH_BASE + (top + 1u) * FW_SECTOR_SIZE;
    return top && len != 0 && addr >= FW_APP_BASE && addr < end && len <= end - addr;
}

/* ---- CRC-32 (IEEE, reflected, as zlib), a nibble at a time ---- */
uint32_t fw_crc32(uint32_t crc, const void *p, size_t n)
{
    static const uint32_t t[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu };
    const uint8_t *b = p;
    crc = ~crc;
    while (n--) {
        crc ^= *b++;
        crc = (crc >> 4) ^ t[crc & 15];
        crc = (crc >> 4) ^ t[crc & 15];
    }
    return ~crc;
}

/* ---- SHA-256 (FIPS 180-4) ---- */
static const uint32_t K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u };

static uint32_t ror(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha_block(fw_sha256_t *s, const uint8_t *p)
{
    uint32_t m[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++)
        m[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++)
        m[i] = (ror(m[i - 2], 17) ^ ror(m[i - 2], 19) ^ (m[i - 2] >> 10)) + m[i - 7]
             + (ror(m[i - 15], 7) ^ ror(m[i - 15], 18) ^ (m[i - 15] >> 3)) + m[i - 16];
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + m[i];
        uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

void fw_sha256_init(fw_sha256_t *s)
{
    static const uint32_t h0[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
    memcpy(s->h, h0, sizeof h0);
    s->len = 0;
    s->n = 0;
}

void fw_sha256_update(fw_sha256_t *s, const void *p, size_t n)
{
    const uint8_t *b = p;
    s->len += n;
    while (n) {
        if (s->n == 0 && n >= 64) { sha_block(s, b); b += 64; n -= 64; continue; }
        size_t k = 64 - s->n;
        if (k > n) k = n;
        memcpy(s->buf + s->n, b, k);
        s->n += (uint32_t)k; b += k; n -= k;
        if (s->n == 64) { sha_block(s, s->buf); s->n = 0; }
    }
}

void fw_sha256_final(fw_sha256_t *s, uint8_t out[32])
{
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80, z = 0, l[8];
    fw_sha256_update(s, &pad, 1);
    while (s->n != 56) fw_sha256_update(s, &z, 1);
    for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
    fw_sha256_update(s, l, 8);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (uint8_t)(s->h[i] >> 24); out[4 * i + 1] = (uint8_t)(s->h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(s->h[i] >> 8); out[4 * i + 3] = (uint8_t)s->h[i];
    }
}

/* ---- BEGIN's checks, as dfu.js checkImage ---- */
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint8_t check(const fw_begin_t *b, uint8_t model, uint8_t variant, uint32_t max)
{
    if ((b->model != FW_NOT_STATED && b->model != model) || (b->variant != FW_NOT_STATED && b->variant != variant))
        return FW_R_MODEL;
    const uint32_t mark = le32(b->first + FW_MARK_OFFSET);
    if ((mark & 0xFFFFFF00u) == FW_MARK_MAGIC && (model > 7u || !(mark >> model & 1u))) return FW_R_MODEL;
    if (b->size < 8 || b->size > max) return FW_R_IMAGE;                 /* past sector 11 (stock: the row's last) */
    if (b->chunk < FW_WORD || b->chunk > FW_CHUNK_MAX || b->chunk % FW_WORD) return FW_R_IMAGE;
    uint32_t sp = le32(b->first), rv = le32(b->first + 4);
    if (!(sp > FW_SP_LOW && sp < FW_SP_HIGH)) return FW_R_IMAGE;
    if (!(rv & 1u)) return FW_R_IMAGE;                                     /* not Thumb */
    rv &= ~1u;
    if (rv < FW_APP_BASE || rv - FW_APP_BASE >= b->size) return FW_R_IMAGE; /* outside the image */
    for (uint32_t i = b->size; i < FW_WORD; i++)
        if (b->first[i] != 0xFF) return FW_R_IMAGE;                        /* padding is 0xFF */
    return 0;
}

uint8_t fw_check_image(const fw_begin_t *b, uint8_t model, uint8_t variant)
{
    return check(b, model, variant, FW_IMAGE_MAX);
}

uint8_t fw_check_stock(const fw_begin_t *b, uint8_t model, uint8_t variant)
{
    uint32_t top = stock_last(fw_layout(model));
    if (!top || b->model != model) return FW_R_MODEL;                     /* stated, this radio's, in the table */
    return check(b, model, variant, FW_FLASH_BASE + (top + 1u) * FW_SECTOR_SIZE - FW_APP_BASE);
}

/* ---- the flash, only through the guard ---- */
static void kick(fw_t *w) { if (w->ops.kick) w->ops.kick(w->ops.ctx); }
static void changed(fw_t *w) { if (w->ops.changed) w->ops.changed(w->ops.ctx); }
static uint32_t now(fw_t *w) { return w->ops.now_ms ? w->ops.now_ms(w->ops.ctx) : 0; }
static void set_state(fw_t *w, uint8_t s) { w->state = s; changed(w); }
static uint32_t sector_of(uint32_t addr) { return (addr - FW_FLASH_BASE) / FW_SECTOR_SIZE; }
static int rd(fw_t *w, uint32_t a, uint8_t *d, uint32_t n) { return w->ops.read(w->ops.ctx, a, d, n) ? -1 : 0; }

/* 1: the mark is there; 0: not; -1: it can't be read, so it isn't known */
static int page_look(const fw_ops_t *ops, uint32_t sector)
{
    static const uint32_t mark[8] = {        /* uhsdr_flash.c's pmr171_mark_receive: flash word 0 of a page in use */
        0x31373150u, 0x726F7473u, 0x76636572u, 0x00000001u, 0xCEC8CEAFu, 0x8D908B8Cu, 0x899C9A8Du, 0xFFFFFFFEu };
    uint8_t b[FW_WORD];
    if (sector != 10u && sector != 11u) return 0;
    if (ops->read(ops->ctx, FW_FLASH_BASE + sector * FW_SECTOR_SIZE, b, FW_WORD)) return -1;
    for (unsigned i = 0; i < 8u; i++) if (le32(b + 4u * i) != mark[i]) return 0;
    return 1;
}

int fw_old_page(const fw_ops_t *ops, uint32_t sector) { return page_look(ops, sector) > 0; }

/* a good CHS2 header (firmware/chanstore/chs2.h) in sector 12 or 13. It says nothing of the copy behind it (a power cut
 * in an erase can leave one over a damaged copy), so it counts only with the firmware's word that the store is in use */
static int moved(const fw_ops_t *ops)
{
    for (uint32_t s = 12; s <= 13u; s++) {
        uint8_t b[FW_WORD];
        if (!ops->read(ops->ctx, FW_FLASH_BASE + s * FW_SECTOR_SIZE, b, FW_WORD) && le32(b) == 0x31534843u && b[14] == 0x83u
            && le32(b + 28) == fw_crc32(0, b, 28)) return 1;
    }
    return 0;
}

uint8_t fw_room_why(const fw_ops_t *ops, uint32_t size, int in_use)
{
    if (size <= FW_OLD_LO - FW_APP_BASE || (in_use && moved(ops))) return FW_R_NONE;
    return page_look(ops, 10) || page_look(ops, 11) ? FW_R_IMAGE : FW_R_NONE;   /* one that can't be read counts as there */
}

/* the image's bytes: sectors 10-11 read as blank until this writer has erased them, so nothing of an old settings page is
 * given out, its key slots neither, whole or half erased */
static int rd_image(fw_t *w, uint32_t a, uint8_t *d, uint32_t n)
{
    while (n) {
        uint32_t s = sector_of(a), m = FW_FLASH_BASE + (s + 1u) * FW_SECTOR_SIZE - a;
        if (m > n) m = n;
        if (s >= sector_of(FW_OLD_LO) && !(w->ours >> s & 1u)) memset(d, 0xFF, m);
        else if (rd(w, a, d, m)) return -1;
        a += m; d += m; n -= m;
    }
    return 0;
}

int fw_flash_erase(fw_t *w, uint32_t sector)
{
    if (w->stock ? !fw_stock_sector(w->stock, sector) : !fw_guard_sector(sector)) { w->guard_refused++; return -1; }
    kick(w);
    int rc = w->ops.erase(w->ops.ctx, sector);
    kick(w);
    return rc ? -1 : 0;
}

int fw_flash_program(fw_t *w, uint32_t addr, const uint8_t *word)
{
    if ((addr & (FW_WORD - 1)) || !(w->stock ? fw_stock_range(w->stock, addr, FW_WORD) : fw_guard_range(addr, FW_WORD))) {
        w->guard_refused++;
        return -1;
    }
    return w->ops.program(w->ops.ctx, addr, word) ? -1 : 0;
}

static int blank(fw_t *w, uint32_t sector)     /* 1: every byte 0xFF and readable */
{
    uint8_t b[256], ff[256];
    uint32_t a = FW_FLASH_BASE + sector * FW_SECTOR_SIZE;
    memset(ff, 0xFF, sizeof ff);
    for (uint32_t off = 0; off < FW_SECTOR_SIZE; off += sizeof b)
        if (rd(w, a + off, b, sizeof b) || memcmp(b, ff, sizeof b)) return 0;
    return 1;
}

/* one word: kept if it already holds the data (a resend after a rewind), programmed if blank, read back */
static int put_word(fw_t *w, uint32_t a, const uint8_t *d)
{
    uint8_t b[FW_WORD], acc = 0xFF;
    if (rd(w, a, b, FW_WORD)) return -1;
    if (!memcmp(b, d, FW_WORD)) return 0;
    for (unsigned i = 0; i < FW_WORD; i++) acc &= b[i];
    if (acc != 0xFF || fw_flash_program(w, a, d)) return -1;
    w->held |= (uint16_t)(1u << sector_of(a));
    if (rd(w, a, b, FW_WORD) || memcmp(b, d, FW_WORD)) return -1;
    return 0;
}

static int flash_error(fw_t *w, uint32_t s)    /* 1 when the sector has had its tries: failed */
{
    if (++w->flash_errs[s] < FW_FLASH_TRIES) return 0;
    w->reason = FW_R_FLASH;
    w->flash_sector = (uint8_t)s;
    set_state(w, FW_S_FAILED);
    return 1;
}

static int erase_checked(fw_t *w, uint32_t s)
{
    if (fw_flash_erase(w, s) || !blank(w, s)) return -1;
    w->held &= (uint16_t)~(1u << s);
    w->ours |= (uint16_t)(1u << s);
    return 0;
}

/* the erase list: sector 1 first, then up to the image's end, then every later sector of 1-11 (stock mode: up to the row's
 * stock_last) that isn't blank. An older build's settings page past the image's end stays: moved or not, it is the copy an
 * older build or Reset store reads. Anything else there goes: OpenPMR's own code is no store to keep under the stock.
 * With BEGIN's erase flag all of 10-11 goes, and a sector with a settings page in it before sector 1: OpenPMR is still
 * whole then, so a power cut there leaves a radio that starts, the page gone. Only such a sector: one with OpenPMR's own
 * code in it, erased while sector 1 still starts it, would leave half a firmware running */
static void plan_erase(fw_t *w)
{
    uint32_t last = sector_of(FW_APP_BASE + w->padded - 1), top = w->stock ? stock_last(w->stock) : 11u, early = 0;
    w->n_erase = w->n_erased = 0;
    w->held = 0;
    const int erase = w->stock && w->img.erase;
    for (uint32_t s = 10; erase && s <= top; s++)
        if (fw_old_page(&w->ops, s)) { early |= 1u << s; w->erase_list[w->n_erase++] = (uint8_t)s; }
    for (uint32_t s = 1; s <= top; s++) {
        const int asked = erase && s >= w->stock->store_first && s <= w->stock->store_last;
        const int b = blank(w, s) || (s > last && fw_old_page(&w->ops, s));
        if (!b) w->held |= (uint16_t)(1u << s);
        if (!(early >> s & 1u) && (s <= last || asked || !b)) w->erase_list[w->n_erase++] = (uint8_t)s;
    }
}

static void erase_step(fw_t *w)
{
    uint32_t s = w->erase_list[w->n_erased];
    if (erase_checked(w, s)) { flash_error(w, s); return; }      /* else the next step tries it again */
    if (++w->n_erased == w->n_erase) { w->state = FW_S_RECEIVING; w->last_ms = now(w); }
    changed(w);
}

/* a program or read-back failed in sector s: erase it again and ask for the chunks from its start */
static void rewind_sector(fw_t *w, uint32_t s)
{
    if (flash_error(w, s)) return;
    while (erase_checked(w, s))
        if (flash_error(w, s)) return;
    w->next = (s - 1) * FW_SECTOR_SIZE / w->img.chunk * w->img.chunk;
    if (w->next == 0) w->have0 = 0;
    w->bad_tries = 0;
    set_state(w, FW_S_RECEIVING);
}

static int hash_image(fw_t *w, uint8_t out[32], int use_held)
{
    fw_sha256_t s;
    uint8_t b[256];
    uint32_t off = 0, kicked;
    fw_sha256_init(&s);
    if (use_held) { fw_sha256_update(&s, w->chunk0, w->chunk0_len); off = w->chunk0_len; }
    kick(w);                                 /* the watchdog at the start and every 64 KB read, */
    kicked = off;                            /* whatever the held chunk's length (fwint) */
    while (off < w->padded) {
        uint32_t n = w->padded - off < sizeof b ? w->padded - off : (uint32_t)sizeof b;
        if (rd(w, FW_APP_BASE + off, b, n)) return -1;
        fw_sha256_update(&s, b, n);
        off += n;
        if (off - kicked >= 0x10000u) { kick(w); kicked = off; }
    }
    fw_sha256_final(&s, out);
    return 0;
}

/* ---- the state machine ----
 * link_up: 1 up; 0 down (link lost, or FW_BAD_TRIES at one offset): a HELLO resumes; 2 quiet past
 * idle_ms: the update's link resumes with its next chunk. Either of the last two shows as waiting. */
static int active(const fw_t *w) { return w->state == FW_S_ERASING || w->state == FW_S_RECEIVING; }

static int may_drive(const fw_t *w, uint8_t link)
{
    return w->state == FW_S_IDLE || link == w->owner || (link < 8 && (w->cfg.takeover_links >> link & 1u));
}

void fw_config_default(fw_config_t *c, uint8_t model, uint8_t variant)
{
    memset(c, 0, sizeof *c);
    c->model = model;
    c->variant = variant;
    c->floor_mv = 0;               /* not set: the app job sets it, every BEGIN refused until then */
    c->takeover_links = 0;         /* no resume from a link other than the one that began */
    c->idle_ms = 10000;
}

void fw_init(fw_t *w, const fw_ops_t *ops, const fw_config_t *cfg)
{
    memset(w, 0, sizeof *w);
    w->ops = *ops;
    w->cfg = *cfg;
    w->state = FW_S_IDLE;
    w->owner = 0xFF;
}

static int begin(fw_t *w, uint8_t link, const fw_begin_t *b, uint16_t battery_mv, int stock)
{
    if (!may_drive(w, link)) return FW_BUSY;
    if (!w->cfg.floor_mv || battery_mv < w->cfg.floor_mv) return FW_R_FLOOR;
    uint8_t r = stock ? fw_check_stock(b, w->cfg.model, w->cfg.variant) : fw_check_image(b, w->cfg.model, w->cfg.variant);
    if (!r && !stock) r = fw_room_why(&w->ops, b->size, w->cfg.store_in_use);   /* stock: the radio's yes covered 10-11 */
    if (r) return r;
    w->stock = stock ? fw_layout(w->cfg.model) : NULL;
    w->img = *b;
    w->padded = (b->size + FW_WORD - 1) & ~(FW_WORD - 1);
    w->owner = link;
    w->link_up = 1;
    w->reason = FW_R_NONE;
    w->next = w->chunk0_len = w->bad_at = 0;
    w->have0 = w->bad_tries = w->sha_tries = w->flash_sector = 0;
    memset(w->flash_errs, 0, sizeof w->flash_errs);
    plan_erase(w);
    set_state(w, FW_S_ERASING);
    return 0;
}

int fw_begin(fw_t *w, uint8_t link, const fw_begin_t *b, uint16_t battery_mv) { return begin(w, link, b, battery_mv, 0); }
int fw_begin_stock(fw_t *w, uint8_t link, const fw_begin_t *b, uint16_t battery_mv) { return begin(w, link, b, battery_mv, 1); }

int fw_chunk(fw_t *w, uint8_t link, uint32_t offset, uint32_t crc, const uint8_t *data, uint32_t len,
             fw_ack_t *ack)
{
    if (!active(w) || link != w->owner || w->link_up == 0) return FW_BUSY;
    w->last_ms = now(w);
    if (w->link_up == 2) { w->link_up = 1; changed(w); }
    for (int cap = 0; w->state == FW_S_ERASING && cap < (int)FW_ERASE_MAX * FW_FLASH_TRIES; cap++) erase_step(w);
    ack->next = w->next;
    if (w->state != FW_S_RECEIVING) { ack->status = FW_A_FLASH; return 0; }
    if (offset != w->next) { ack->status = FW_A_OFFSET; return 0; }
    uint32_t want = w->padded - offset < w->img.chunk ? w->padded - offset : w->img.chunk;
    if (len != want || fw_crc32(0, data, len) != crc || (offset == 0 && memcmp(data, w->img.first, FW_WORD))) {
        ack->status = FW_A_CRC;
        if (w->bad_at != offset) { w->bad_at = offset; w->bad_tries = 0; }
        if (++w->bad_tries >= FW_BAD_TRIES) { w->bad_tries = 0; w->link_up = 0; changed(w); }
        return 0;
    }
    if (offset == 0) {                                   /* held until the vectors */
        memcpy(w->chunk0, data, len);
        w->chunk0_len = len;
        w->have0 = 1;
    } else {
        for (uint32_t i = 0; i < len; i += FW_WORD) {
            uint32_t a = FW_APP_BASE + offset + i;
            if (put_word(w, a, data + i)) {
                rewind_sector(w, sector_of(a));
                ack->next = w->next;
                ack->status = FW_A_FLASH;
                return 0;
            }
        }
    }
    w->next = offset + len;
    w->bad_tries = 0;
    ack->next = w->next;
    ack->status = FW_A_OK;
    return 0;
}

int fw_end(fw_t *w, uint8_t link)
{
    uint8_t h[32];
    if (w->state != FW_S_RECEIVING || link != w->owner || w->link_up == 0) return FW_BUSY;
    w->link_up = 1;
    if (w->next < w->padded || !w->have0) return w->state;   /* UPDATE_STATE gives the next offset */
    set_state(w, FW_S_CHECKING);
    if (hash_image(w, h, 1) || memcmp(h, w->img.sha256, 32)) {
        w->reason = FW_R_SHA;
        if (++w->sha_tries >= 2) { set_state(w, FW_S_FAILED); return w->state; }  /* word 0 still blank */
        w->next = 0;                                     /* asks for the image again, once */
        w->have0 = 0;
        plan_erase(w);
        set_state(w, FW_S_ERASING);
        return w->state;
    }
    set_state(w, FW_S_VECTORS);
    for (uint32_t i = FW_WORD; i < w->chunk0_len; i += FW_WORD)
        if (put_word(w, FW_APP_BASE + i, w->chunk0 + i)) { rewind_sector(w, 1); return w->state; }
    if (put_word(w, FW_APP_BASE, w->chunk0)) { rewind_sector(w, 1); return w->state; }   /* word 0 last */
    set_state(w, FW_S_CHECKING);
    if (hash_image(w, h, 0) || memcmp(h, w->img.sha256, 32)) {
        for (int i = 0; i < FW_FLASH_TRIES && erase_checked(w, 1); i++) {}   /* never a reset into it */
        w->have0 = 0;
        w->reason = FW_R_SHA;
        set_state(w, FW_S_FAILED);
        return w->state;
    }
    w->reason = FW_R_NONE;
    set_state(w, FW_S_DONE);
    return w->state;
}

int fw_hello(fw_t *w, uint8_t link)
{
    if (!may_drive(w, link)) return FW_BUSY;
    if (active(w) || w->state == FW_S_FAILED) {
        w->owner = link;
        w->link_up = 1;
        w->bad_tries = 0;
        w->last_ms = now(w);
        changed(w);
    }
    return 0;
}

void fw_link_lost(fw_t *w, uint8_t link)
{
    if (link == w->owner && active(w) && w->link_up) { w->link_up = 0; changed(w); }
}

void fw_poll(fw_t *w)
{
    kick(w);
    if (w->state == FW_S_ERASING) erase_step(w);
    else if (w->state == FW_S_RECEIVING && w->link_up == 1 && w->cfg.idle_ms
             && now(w) - w->last_ms > w->cfg.idle_ms) { w->link_up = 2; changed(w); }
}

void fw_status(const fw_t *w, fw_status_t *st)
{
    memset(st, 0, sizeof *st);
    st->state = active(w) && w->link_up != 1 ? FW_S_WAITING : w->state;
    st->reason = w->reason;
    st->next = w->next;
    st->size = w->img.size;
    memcpy(st->sha256, w->img.sha256, 32);
    st->erased = w->n_erased;
    st->to_erase = w->n_erase;
    st->held = w->held;
    st->flash_sector = w->flash_sector;
}

int fw_read(fw_t *w, uint32_t offset, uint8_t *dst, uint32_t len)
{
    if (offset >= FW_IMAGE_MAX || !fw_guard_range(FW_APP_BASE + offset, len)) return -1;
    return rd_image(w, FW_APP_BASE + offset, dst, len);
}

int fw_hash(fw_t *w, uint32_t size, uint8_t out[32])
{
    fw_sha256_t s;
    uint8_t b[256];
    if (size > FW_IMAGE_MAX) return -1;
    fw_sha256_init(&s);
    for (uint32_t off = 0; off < size;) {
        uint32_t n = size - off < sizeof b ? size - off : (uint32_t)sizeof b;
        if (rd_image(w, FW_APP_BASE + off, b, n)) return -1;
        fw_sha256_update(&s, b, n);
        off += n;
        if (!(off & 0xFFF)) kick(w);
    }
    fw_sha256_final(&s, out);
    return 0;
}

/* ---- stock mode: the known files, and the writer program's own sector check ---- */
static const fw_known_t known[] = {
    { FW_MODEL_PMR171, 1134400u, { 0x6e, 0xc1, 0x0f, 0x71, 0xd1, 0x3e, 0x7a, 0xca, 0x1e, 0x2c, 0xf4, 0xc2, 0x43, 0x73, 0x63, 0x71,
          0xbb, 0x24, 0x47, 0xae, 0xe7, 0x10, 0x13, 0x44, 0x5a, 0xc9, 0xa5, 0x15, 0x6e, 0xaf, 0x92, 0x09 }, "PMR-171 V3.7.6" },   /* 1,134,380 bytes */
    { FW_MODEL_PMR171, 1127552u, { 0x28, 0xe8, 0xd6, 0x8c, 0xec, 0xb8, 0x57, 0x1a, 0xa7, 0x82, 0x43, 0xdf, 0xa5, 0x15, 0x54, 0xa9,
          0xa0, 0xe9, 0x58, 0xce, 0x9b, 0xe3, 0x0c, 0xe5, 0x0e, 0x19, 0x26, 0x9c, 0xb7, 0x40, 0xc1, 0x50 }, "PMR-171 V3.7.2" },
    { FW_MODEL_PMR171, 1369216u, { 0xe6, 0xe4, 0x85, 0x4f, 0x59, 0x39, 0x47, 0x39, 0x63, 0x22, 0x0f, 0xf7, 0x81, 0xbc, 0x40, 0x8e,
          0x25, 0x0f, 0x4a, 0xcd, 0x41, 0x8c, 0xa4, 0xf1, 0xf8, 0xda, 0x00, 0x9e, 0xb4, 0x43, 0x9b, 0x8a }, "PMR-171 V3.7.7" },   /* 1,369,200 bytes, to sector 11 */
};

const fw_known_t *fw_stock_listed(const fw_begin_t *b)
{
    if (!b || b->size == 0u || b->size > 0xFFFFFFE0u) return NULL;
    const uint32_t padded = (b->size + 31u) & ~31u;
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
        if (known[i].size == padded && !memcmp(known[i].sha256, b->sha256, 32)) return &known[i];
    return NULL;
}

const fw_known_t *fw_stock_known(const fw_begin_t *b, uint8_t model)
{
    const fw_known_t *k = fw_stock_listed(b);
    return k && k->model == model && b->model == model ? k : NULL;
}

#define HW_TOP (FW_FLASH_BASE + 12u * FW_SECTOR_SIZE)   /* sector 12: the channel store, then the unit's own 14-15 */
int fw_hw_sector_ok(const fw_t *w, uint32_t sector)
{
    if (sector == 0u || sector >= 12u) return 0;
    return (w && w->stock) ? fw_stock_sector(w->stock, sector) : fw_guard_sector(sector);
}

int fw_hw_range_ok(const fw_t *w, uint32_t addr, uint32_t len)
{
    if (len == 0u || addr < FW_APP_BASE || addr >= HW_TOP || len > HW_TOP - addr) return 0;
    return (w && w->stock) ? fw_stock_range(w->stock, addr, len) : fw_guard_range(addr, len);
}
