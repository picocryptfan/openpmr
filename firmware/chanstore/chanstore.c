/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the channel store in flash sectors 12 and 13.
 * Copyright (C) 2026  PMR-171 open-firmware project
 * Format and rules: chanstore.h.
 */
#include "chanstore.h"

#include <string.h>

enum { T_CHAN = 1, T_EXT = 2, T_CHANX = 3 };
#define TAG0 0xA5u

static const struct chanstore_model models[] = {
    { CHANSTORE_MODEL_PMR171, 1000u, 0x74u },  /* the stock's 116-byte record */
};

const struct chanstore_model *chanstore_model_find(uint8_t model)
{
    for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
        if (models[i].model == model)
            return &models[i];
    return NULL;
}

uint32_t chanstore_crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static bool sector_ok(unsigned sec) { return sec == CHANSTORE_SECTOR_A || sec == CHANSTORE_SECTOR_B; }

static const uint8_t *sec_map(const struct chanstore *s, int i) { return s->fl->map(s->fl->ctx, s->sector[i]); }
static bool readable(const struct chanstore *s, int i, uint32_t w)
{
    return !s->fl->readable || s->fl->readable(s->fl->ctx, s->sector[i], w * CHANSTORE_FW);
}

static int prog(struct chanstore *s, int i, uint32_t word, const uint8_t w[CHANSTORE_FW])
{
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (!sector_ok(s->sector[i]) || word >= CHANSTORE_WORDS)
        return CHS_ERR_SECTOR;
    return s->fl->program(s->fl->ctx, s->sector[i], word * CHANSTORE_FW, w) ? CHS_ERR_FLASH : CHS_OK;
}

static bool sector_blank(const struct chanstore *s, int i);

static int erase(struct chanstore *s, int i)
{
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (!sector_ok(s->sector[i]))
        return CHS_ERR_SECTOR;
    if (sector_blank(s, i)) {       /* a copy whose first program never landed: no erase (rx-readback) */
        s->dirty[i] = false;
        return CHS_OK;
    }
    if (s->erase_fails[i] >= CHANSTORE_ERASE_TRIES)
        return CHS_ERR_FLASH;       /* pf2-fix: given up until the next boot */
    if (s->fl->erase(s->fl->ctx, s->sector[i])) {
        s->erase_fails[i]++;
        return CHS_ERR_FLASH;
    }
    s->erase_fails[i] = 0;
    s->dirty[i] = false;
    return CHS_OK;
}

unsigned chanstore_erase_stuck(const struct chanstore *s)
{
    for (int i = 0; s && i < 2; i++)
        if (s->erase_fails[i] >= CHANSTORE_ERASE_TRIES)
            return s->sector[i];
    return 0;
}

static bool blank(const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (p[i] != 0xFF)
            return false;
    return true;
}

static uint16_t entry_words(uint8_t type) { return type == T_CHAN || type == T_CHANX ? 4u : 1u; }   /* unknown: 1 */

static bool entry_good(const uint8_t *e, uint16_t words)
{
    const size_t n = (size_t)words * CHANSTORE_FW - 4u;
    return rd32(e + n) == chanstore_crc32(e, n);
}

/* Every word of sector i reads, and reads blank. */
static bool sector_blank(const struct chanstore *s, int i)
{
    const uint8_t *b = sec_map(s, i);
    for (uint32_t w = 0; w < CHANSTORE_WORDS; w++)
        if (!readable(s, i, w) || !blank(b + w * CHANSTORE_FW, CHANSTORE_FW))
            return false;
    return true;
}

/* 0: not a header (blank, torn or unreadable); 1: ours, this layout; 2: ours (magic
 * and CRC good), another layout or model: never erased, opened read only. */
static int header_kind(struct chanstore *s, int i, uint32_t *gen, uint8_t *lay)
{
    if (!readable(s, i, 0))
        return 0;
    const uint8_t *h = sec_map(s, i);
    if (rd32(h) != CHANSTORE_MAGIC)
        return 0;
    s->magic[i] = true;
    if (rd32(h + 28) != chanstore_crc32(h, 28))
        return 0;
    if (rd16(h + 8) != s->model->channels || rd16(h + 10) != s->model->rec_size
        || h[12] != s->model->model || h[13] != CHANSTORE_EXT_SIZE
        || (h[14] != CHANSTORE_REC_LAYOUT && h[14] != CHANSTORE_REC_LAYOUT_2))
        return 2;
    *gen = rd32(h + 4);
    *lay = h[14];
    return 1;
}

/* Index the active sector; next = after the last word that isn't blank. */
static void scan_active(struct chanstore *s)
{
    memset(s->chan, 0, sizeof s->chan);
    memset(s->ext, 0, sizeof s->ext);
    s->next = 1;
    if (s->active < 0)
        return;
    const uint8_t *b = sec_map(s, s->active);
    uint32_t w = 1;
    while (w < CHANSTORE_WORDS) {
        const uint8_t *e = b + w * CHANSTORE_FW;
        if (!readable(s, s->active, w)) {       /* a faulting word: used, never read */
            s->next = (uint16_t)++w;
            continue;
        }
        if (blank(e, CHANSTORE_FW)) { w++; continue; }
        uint16_t n = e[0] == TAG0 ? entry_words(e[1]) : 1u;
        if (w + n > CHANSTORE_WORDS)
            n = (uint16_t)(CHANSTORE_WORDS - w);
        bool ok = true;
        for (uint16_t k = 1; k < n && ok; k++)
            ok = readable(s, s->active, w + k);
        const uint16_t ch = rd16(e + 2);
        const bool chanx = e[1] == T_CHANX && s->layout == CHANSTORE_REC_LAYOUT
                           && s->model->rec_size + CHANSTORE_EXT_INLINE <= CHANSTORE_MAX_REC;
        if (ok && e[0] == TAG0 && (e[1] == T_CHAN || e[1] == T_EXT || chanx) && ch < s->model->channels
            && n == entry_words(e[1]) && entry_good(e, n)) {
            if (e[1] != T_EXT)
                s->chan[ch] = (uint16_t)w;
            if (e[1] != T_CHAN)
                s->ext[ch] = (uint16_t)w;   /* a chan+ext entry is both */
        }
        w += n;
        s->next = (uint16_t)w;
    }
}

int chanstore_open(struct chanstore *s, const struct chanstore_flash *fl,
                   unsigned sector_a, unsigned sector_b, uint8_t model)
{
    if (!s || !fl || !fl->map || !fl->program || !fl->erase)
        return CHS_ERR_ARG;
    memset(s, 0, sizeof *s);
    if (!sector_ok(sector_a) || !sector_ok(sector_b) || sector_a == sector_b)
        return CHS_ERR_SECTOR;
    s->model = chanstore_model_find(model);
    if (!s->model || s->model->channels > CHANSTORE_MAX_CHANNELS || s->model->rec_size > CHANSTORE_MAX_REC)
        return CHS_ERR_ARG;
    s->fl = fl;
    s->sector[0] = (uint8_t)sector_a;
    s->sector[1] = (uint8_t)sector_b;
    s->active = -1;
    bool good[2];
    uint32_t gen[2] = { 0, 0 };
    uint8_t lay[2] = { 0, 0 };
    for (int i = 0; i < 2; i++) {
        const int k = header_kind(s, i, &gen[i], &lay[i]);
        good[i] = k == 1;
        if (k == 2)
            s->readonly = true;
    }
    if (good[0] && good[1])
        s->active = (int8_t)((int32_t)(gen[1] - gen[0]) > 0 ? 1 : 0);
    else if (good[0] || good[1])
        s->active = good[0] ? 0 : 1;
    if (s->active >= 0) {
        s->gen = gen[s->active];
        s->layout = lay[s->active];
    }
    for (int i = 0; i < 2; i++)
        s->dirty[i] = i != s->active && !sector_blank(s, i);
    scan_active(s);
    return CHS_OK;
}

bool chanstore_blank(const struct chanstore *s) { return s->active < 0; }
bool chanstore_import_ok(const struct chanstore *s) { return s->active < 0 && !s->magic[0] && !s->magic[1]; }
bool chanstore_readonly(const struct chanstore *s) { return s->readonly; }

const uint8_t *chanstore_get(const struct chanstore *s, uint16_t ch)
{
    if (s->active < 0 || ch >= s->model->channels || !s->chan[ch])
        return NULL;
    return sec_map(s, s->active) + (uint32_t)s->chan[ch] * CHANSTORE_FW + 4u;
}

/* chan-capacity: an inline ext's bytes 2-5 follow the record in a chan+ext entry. */
static bool inline_room(const struct chanstore *s) { return s->model->rec_size + CHANSTORE_EXT_INLINE <= CHANSTORE_MAX_REC; }

static bool ext_inline_form(const uint8_t *x)
{
    if (x[0] != 1u || x[1] != 0u)
        return false;
    for (unsigned i = 2u + CHANSTORE_EXT_INLINE; i < CHANSTORE_EXT_SIZE; i++)
        if (x[i])
            return false;
    return true;
}

bool chanstore_ext_inline(const struct chanstore *s, const uint8_t ext[CHANSTORE_EXT_SIZE])
{
    return s && s->model && ext && inline_room(s) && ext_inline_form(ext);
}

bool chanstore_get_ext(const struct chanstore *s, uint16_t ch, uint8_t ext[CHANSTORE_EXT_SIZE])
{
    if (!ext)
        return false;
    memset(ext, 0, CHANSTORE_EXT_SIZE);
    if (!s || s->active < 0 || ch >= s->model->channels || !s->ext[ch])
        return false;
    const uint8_t *e = sec_map(s, s->active) + (uint32_t)s->ext[ch] * CHANSTORE_FW;
    if (e[1] == T_CHANX) {
        ext[0] = 1u;
        memcpy(ext + 2, e + 4 + s->model->rec_size, CHANSTORE_EXT_INLINE);
    } else {
        memcpy(ext, e + 4, CHANSTORE_EXT_SIZE);
    }
    return true;
}

static int write_header(struct chanstore *s, int i, uint32_t gen)
{
    uint8_t h[CHANSTORE_FW];
    memset(h, 0, sizeof h);
    wr32(h, CHANSTORE_MAGIC);
    wr32(h + 4, gen);
    wr16(h + 8, s->model->channels);
    wr16(h + 10, s->model->rec_size);
    h[12] = s->model->model;
    h[13] = CHANSTORE_EXT_SIZE;
    h[14] = CHANSTORE_REC_LAYOUT;
    wr32(h + 28, chanstore_crc32(h, 28));
    return prog(s, i, 0, h);
}

/* Program one entry (already laid out, crc included) word by word. */
static int write_entry(struct chanstore *s, int i, uint32_t at, const uint8_t *e, uint16_t words)
{
    for (uint16_t k = 0; k < words; k++) {
        int r = prog(s, i, at + k, e + (uint32_t)k * CHANSTORE_FW);
        if (r)
            return r;
    }
    return CHS_OK;
}

static uint16_t make_entry(uint8_t *e, uint8_t type, uint16_t ch, const uint8_t *data, size_t n)
{
    const uint16_t words = entry_words(type);
    const size_t len = (size_t)words * CHANSTORE_FW;
    memset(e, 0, len);
    e[0] = TAG0;
    e[1] = type;
    wr16(e + 2, ch);
    memcpy(e + 4, data, n);
    wr32(e + len - 4, chanstore_crc32(e, len - 4));
    return words;
}

/* A channel entry, or a chan+ext entry when x (an inline ext) is given. */
static uint16_t make_chan(const struct chanstore *s, uint8_t *e, uint16_t ch, const uint8_t *rec, const uint8_t *x)
{
    if (!x)
        return make_entry(e, T_CHAN, ch, rec, s->model->rec_size);
    uint8_t d[CHANSTORE_MAX_REC];
    memcpy(d, rec, s->model->rec_size);
    memcpy(d + s->model->rec_size, x + 2, CHANSTORE_EXT_INLINE);
    return make_entry(e, T_CHANX, ch, d, (size_t)s->model->rec_size + CHANSTORE_EXT_INLINE);
}

/* Channel c's ext takes a word of its own after a copy (it has no record, or isn't inline). */
static bool ext_word(const struct chanstore *s, uint16_t c)
{
    uint8_t x[CHANSTORE_EXT_SIZE];
    return chanstore_get_ext(s, c, x) && !(s->chan[c] && chanstore_ext_inline(s, x));
}

uint32_t chanstore_live_words(const struct chanstore *s)
{
    uint32_t n = 1;
    for (uint16_t c = 0; c < s->model->channels; c++)
        n += (s->chan[c] ? 4u : 0u) + (ext_word(s, c) ? 1u : 0u);
    return n;
}

/* Get the target sector ready: blank, erased first if it must be. */
static int ready_other(struct chanstore *s, int t, bool may_erase)
{
    if (!s->dirty[t])
        return CHS_OK;
    if (!may_erase)
        return CHS_BUSY;
    return erase(s, t);
}

/* Finish a copy into t: header last, then t is active and the old one waits for an erase. */
static int commit(struct chanstore *s, int t, int r)
{
    if (r == CHS_OK)
        r = write_header(s, t, s->active >= 0 ? s->gen + 1u : 1u);
    if (r != CHS_OK) {
        s->dirty[t] = true;     /* a copy without a header: never read, erased before reuse */
        scan_active(s);
        return r;
    }
    if (s->active >= 0) {
        s->dirty[s->active] = true;
        s->gen++;
    } else {
        s->gen = 1;
    }
    s->active = (int8_t)t;
    s->dirty[t] = false;
    s->layout = CHANSTORE_REC_LAYOUT;
    scan_active(s);
    return CHS_OK;
}

/* The live entries into the other sector, as layout 3: a channel with an inline ext gets one
 * chan+ext entry, other exts a word each. Built from what get and get_ext read. */
static int compact(struct chanstore *s, bool may_erase)
{
    const int t = 1 - s->active;
    int r = ready_other(s, t, may_erase);
    if (r)
        return r;
    uint8_t e[4u * CHANSTORE_FW], x[CHANSTORE_EXT_SIZE];
    uint32_t at = 1;
    for (uint16_t c = 0; c < s->model->channels && r == CHS_OK; c++) {
        const uint8_t *rec = chanstore_get(s, c);
        const bool hx = chanstore_get_ext(s, c, x);
        const bool in = rec && hx && chanstore_ext_inline(s, x);
        if (rec) {
            const uint16_t n = make_chan(s, e, c, rec, in ? x : NULL);
            r = write_entry(s, t, at, e, n);
            at += n;
        }
        if (hx && !in && r == CHS_OK) {
            const uint16_t n = make_entry(e, T_EXT, c, x, CHANSTORE_EXT_SIZE);
            r = write_entry(s, t, at, e, n);
            at += n;
        }
    }
    s->dirty[t] = true;
    return commit(s, t, r);
}

static int check(const struct chanstore *s, uint16_t ch, const void *p)
{
    if (!s || !s->model || !p || ch >= s->model->channels)
        return CHS_ERR_ARG;
    return s->readonly ? CHS_ERR_LAYOUT : CHS_OK;
}

/* A blank store gets its header first. */
static int start(struct chanstore *s, bool may_erase)
{
    if (s->active >= 0)
        return CHS_OK;
    const int t = s->dirty[0] && !s->dirty[1] ? 1 : 0;
    int r = ready_other(s, t, may_erase);
    if (r)
        return r;
    s->dirty[t] = true;
    return commit(s, t, CHS_OK);
}

/* Room for words more in the active sector, copying first if it must. live: what a copy
 * keeps; the copy keeps the old entries until the new ones are written. */
static int room(struct chanstore *s, uint32_t live, uint16_t words, bool may_erase)
{
    if (s->next + words <= CHANSTORE_WORDS)
        return CHS_OK;
    if (live + words > CHANSTORE_WORDS)
        return CHS_ERR_FULL;
    if (!may_erase)
        return CHS_BUSY;                          /* a copy is thousands of programs: not in TX */
    return compact(s, may_erase);
}

static int put_at(struct chanstore *s, uint8_t type, uint16_t ch, const uint8_t *e, uint16_t words)
{
    const uint16_t at = s->next;
    s->next = (uint16_t)(at + words);            /* used even if the write fails */
    const int r = write_entry(s, s->active, at, e, words);
    if (r == CHS_OK) {
        if (type != T_EXT)
            s->chan[ch] = at;
        if (type != T_CHAN)
            s->ext[ch] = at;
    }
    return r;
}

static bool same_rec(const struct chanstore *s, uint16_t ch, const uint8_t *rec)
{
    const uint8_t *p = chanstore_get(s, ch);
    return p && !memcmp(p, rec, s->model->rec_size);
}

static bool same_ext(const struct chanstore *s, uint16_t ch, const uint8_t *x)
{
    uint8_t o[CHANSTORE_EXT_SIZE];
    return chanstore_get_ext(s, ch, o) && !memcmp(o, x, CHANSTORE_EXT_SIZE);
}

int chanstore_put(struct chanstore *s, uint16_t ch, const uint8_t *rec, bool may_erase)
{
    int r = check(s, ch, rec);
    if (r || same_rec(s, ch, rec))               /* the same as stored: nothing to write */
        return r;
    if ((r = start(s, may_erase)))
        return r;
    uint8_t e[4u * CHANSTORE_FW];
    const uint16_t n = make_chan(s, e, ch, rec, NULL);
    if ((r = room(s, chanstore_live_words(s), n, may_erase)))
        return r;
    return put_at(s, T_CHAN, ch, e, n);
}

/* An ext that needs a word of its own leaves room for channel edits; past that it is refused. */
static bool ext_refused(const struct chanstore *s, uint16_t ch, uint32_t live, uint32_t rec_words)
{
    return !ext_word(s, ch) && live + rec_words + 1u + CHANSTORE_EXT_RESERVE > CHANSTORE_WORDS;
}

int chanstore_put_ext(struct chanstore *s, uint16_t ch, const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase)
{
    int r = check(s, ch, ext);
    if (r || same_ext(s, ch, ext))
        return r;
    if ((r = start(s, may_erase)))
        return r;
    const uint32_t live = chanstore_live_words(s);
    if (!(s->chan[ch] && chanstore_ext_inline(s, ext)) && ext_refused(s, ch, live, 0u))
        return CHS_ERR_FULL;
    uint8_t e[CHANSTORE_FW];
    const uint16_t n = make_entry(e, T_EXT, ch, ext, CHANSTORE_EXT_SIZE);
    if ((r = room(s, live, n, may_erase)))
        return r;
    return put_at(s, T_EXT, ch, e, n);
}

int chanstore_put_both(struct chanstore *s, uint16_t ch, const uint8_t *rec,
                       const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase)
{
    int r = check(s, ch, rec);
    if (r || (r = check(s, ch, ext)))
        return r;
    const bool sr = same_rec(s, ch, rec), sx = same_ext(s, ch, ext);
    if (sr && sx)
        return CHS_OK;
    if (sr || sx)                                 /* one entry either way */
        return sr ? chanstore_put_ext(s, ch, ext, may_erase) : chanstore_put(s, ch, rec, may_erase);
    if ((r = start(s, may_erase)))
        return r;
    uint8_t e[5u * CHANSTORE_FW];
    if (chanstore_ext_inline(s, ext)) {
        if (s->layout != CHANSTORE_REC_LAYOUT) {  /* a layout 2 sector never holds chan+ext */
            if (!may_erase)
                return CHS_BUSY;
            if ((r = compact(s, may_erase)))
                return r;
        }
        const uint16_t n = make_chan(s, e, ch, rec, ext);
        if ((r = room(s, chanstore_live_words(s), n, may_erase)))
            return r;
        return put_at(s, T_CHANX, ch, e, n);
    }
    const uint32_t live = chanstore_live_words(s);
    if (ext_refused(s, ch, live, s->chan[ch] ? 0u : 4u))
        return CHS_ERR_FULL;
    const uint16_t n = make_chan(s, e, ch, rec, NULL);
    const uint16_t m = make_entry(e + (uint32_t)n * CHANSTORE_FW, T_EXT, ch, ext, CHANSTORE_EXT_SIZE);
    if ((r = room(s, live, (uint16_t)(n + m), may_erase)))   /* both fit without a copy between */
        return r;
    if ((r = put_at(s, T_CHAN, ch, e, n)))
        return r;
    return put_at(s, T_EXT, ch, e + (uint32_t)n * CHANSTORE_FW, m);
}

int chanstore_rebuild(struct chanstore *s, chanstore_src src, void *ctx, bool may_erase)
{
    if (!s || !s->model || !src)
        return CHS_ERR_ARG;
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (!may_erase)
        return CHS_BUSY;                          /* a copy, as in append */
    const int t = s->active < 0 ? (s->dirty[0] && !s->dirty[1] ? 1 : 0) : 1 - s->active;
    int r = ready_other(s, t, may_erase);
    if (r)
        return r;
    s->dirty[t] = true;
    uint8_t rec[CHANSTORE_MAX_REC];
    uint8_t e[4u * CHANSTORE_FW];
    uint32_t at = 1;
    for (uint16_t c = 0; c < s->model->channels && r == CHS_OK; c++) {
        memset(rec, 0, sizeof rec);
        if (!src(ctx, c, rec))
            continue;
        make_entry(e, T_CHAN, c, rec, s->model->rec_size);
        r = write_entry(s, t, at, e, 4);
        at += 4;
    }
    return commit(s, t, r);
}

bool chanstore_service(struct chanstore *s, bool may_erase)
{
    if (s->readonly)
        return false;                             /* nothing of another layout is erased */
    for (int i = 0; i < 2; i++)
        if (s->dirty[i] && i != s->active && may_erase)
            (void)erase(s, i);
    return s->dirty[0] || s->dirty[1];
}
