/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the combined store (CHS2) in flash sectors 12 and 13.
 * Copyright (C) 2026  PMR-171 open-firmware project
 * Format and rules: chs2.h.
 */
#include "chs2.h"
#include <string.h>

enum { T_CHAN = 1, T_EXT = 2, T_KEY = 3, T_SET = 4, T_CHANX = 5, T_CHANI = 6, T_GAP = 7, T_GEN = 8 };   /* fix-6-2 2: T_GAP marks the bad words before it as a cut's, not a fault;
                                             * store-next-5: T_GEN holds the copy's generation, for when its header is gone */
#define T_V1_CHANX 3u   /* a v1 layout 3 store's chan+ext entry (chanstore.c T_CHANX) */
enum { H_NONE, H_V1, H_V2, H_OTHER, H_DAMAGED, H_NOHDR };   /* fix-6-2 1: H_NOHDR, no good header over a log */
#define TAG0  0xA5u
#define FW    CHANSTORE_FW
#define WORDS CHANSTORE_WORDS
#define COPY_HEAD 2u                                         /* a copy's words beside its base: its header and T_GEN */
#define MAPB  128u                                           /* 1024 bits */
#define OFF_SETMAP 0u
#define OFF_SETVAL (OFF_SETMAP + CHS2_SETTINGS / 8u)
#define OFF_KEYS   (OFF_SETVAL + 2u * CHS2_SETTINGS)
#define OFF_CHMAP  (OFF_KEYS + CHS2_KEYS * CHS2_KEY_SIZE)
#define OFF_EXMAP  (OFF_CHMAP + MAPB)
#define OFF_INMAP  (OFF_EXMAP + MAPB)
#define OFF_RECS   (OFF_INMAP + MAPB)

_Static_assert(CHANSTORE_MAX_CHANNELS <= MAPB * 8u, "a channel map holds every channel");
_Static_assert(OFF_RECS % 4u == 0, "records start on 4 bytes");
_Static_assert(4u + 4u * CHS2_SET_PAIRS + 4u == FW, "a settings entry is one word");
_Static_assert(4u + CHS2_KEY_SIZE + 4u <= 2u * FW, "a key entry is two words");
_Static_assert(8u + CHANSTORE_MAX_REC + CHANSTORE_EXT_SIZE <= 5u * FW, "a chan+ext entry is at most five words");

static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static bool bit(const uint8_t *m, unsigned i) { return (m[i >> 3] >> (i & 7u)) & 1u; }
static void wipe(void *p, size_t n) { volatile uint8_t *v = p; while (n--) *v++ = 0; }

/* CRC32 (IEEE) kept running: chanstore_crc32(p, n) == ~crc_up(~0u, p, n) */
static uint32_t crc_up(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

static bool sector_ok(unsigned sec) { return sec == CHANSTORE_SECTOR_A || sec == CHANSTORE_SECTOR_B; }
static const uint8_t *smap(const struct chs2 *s, int i) { return s->fl->map(s->fl->ctx, s->sector[i]); }
static int cur(const struct chs2 *s) { return s->active >= 0 ? s->active : s->v1; }
static bool rdok(const struct chs2 *s, int i, uint32_t w)
{
    return !s->fl->readable || s->fl->readable(s->fl->ctx, s->sector[i], w * FW);
}
static bool blank(const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (p[i] != 0xFF)
            return false;
    return true;
}
static bool sector_blank(const struct chs2 *s, int i)
{
    const uint8_t *b = smap(s, i);
    for (uint32_t w = 0; w < WORDS; w++)
        if (!rdok(s, i, w) || !blank(b + w * FW, FW))
            return false;
    return true;
}

/* stock-back-4: the sector's first word reads, and is neither blank, nor an erase cut part way (zeros), nor ours or an
 * older build's: something else wrote there */
static bool foreign(const struct chs2 *s, int i)
{
    const uint8_t *h = smap(s, i);
    if (!rdok(s, i, 0) || blank(h, FW) || rd32(h) == CHANSTORE_MAGIC)
        return false;
    for (unsigned k = 0; k < FW; k++)
        if (h[k])
            return true;
    return false;
}
static int prog(struct chs2 *s, int i, uint32_t word, const uint8_t w[FW])
{
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (!sector_ok(s->sector[i]) || word >= WORDS)
        return CHS_ERR_SECTOR;
    /* an all-ones word (a full setting map, say) is left erased: programmed, it reads as erased
     * yet takes no second program, so a sector cut off after such words looks blank, goes
     * unerased, and every later copy into it fails */
    if (blank(w, FW))
        return CHS_OK;
    return s->fl->program(s->fl->ctx, s->sector[i], word * FW, w) ? CHS_ERR_FLASH : CHS_OK;
}
static int erase(struct chs2 *s, int i)
{
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (!sector_ok(s->sector[i]))
        return CHS_ERR_SECTOR;
    /* never skipped when it reads blank: a program cut with its landed half all ones reads as
     * erased yet may have changed ECC cells, and takes no program (RM0433 p161, store-v2-fix 4) */
    if (s->erase_fails[i] >= CHANSTORE_ERASE_TRIES)
        return CHS_ERR_FLASH;
    if (s->fl->erase(s->fl->ctx, s->sector[i])) {
        s->erase_fails[i]++;
        return CHS_ERR_FLASH;
    }
    s->erase_fails[i] = 0;
    s->dirty[i] = false;
    s->fresh[i] = true;
    return CHS_OK;
}

/* nin of the nx exts packed inline (4 bytes) */
static uint32_t base_bytes(const struct chs2 *s, uint32_t nch, uint32_t nx, uint32_t nin)
{
    return OFF_RECS + nch * s->model->rec_size + nin * CHANSTORE_EXT_INLINE + (nx - nin) * CHANSTORE_EXT_SIZE;
}
static uint32_t base_words(const struct chs2 *s, uint32_t nch, uint32_t nx, uint32_t nin)
{
    return (base_bytes(s, nch, nx, nin) + FW - 1u) / FW;
}
/* layout 3's inline form (chanstore.c ext_inline_form) */
static bool inline_form(const uint8_t *x)
{
    if (x[0] != 1u || x[1] != 0u)
        return false;
    for (unsigned i = 2u + CHANSTORE_EXT_INLINE; i < CHANSTORE_EXT_SIZE; i++)
        if (x[i])
            return false;
    return true;
}
static bool inline_room(const struct chs2 *s) { return s->model->rec_size + CHANSTORE_EXT_INLINE <= CHANSTORE_MAX_REC; }
static void set_ext(struct chs2 *s, uint16_t c, uint16_t at, bool in)
{
    s->ext[c] = at;
    if (in)
        s->ext_in[c >> 3] |= (uint8_t)(1u << (c & 7u));
    else
        s->ext_in[c >> 3] &= (uint8_t)~(1u << (c & 7u));
}
static uint32_t popcount(const uint8_t *m, unsigned n)
{
    uint32_t c = 0;
    for (unsigned i = 0; i < n; i++)
        c += bit(m, i);
    return c;
}
static uint16_t entry_words(const struct chs2 *s, uint8_t type, bool v1)
{
    if (type == T_CHAN || (v1 && type == T_V1_CHANX))
        return 4u;
    if (v1)
        return 1u;
    if (type == T_CHANI || type == T_CHANX)
        return (uint16_t)((8u + s->model->rec_size + (type == T_CHANI ? CHANSTORE_EXT_INLINE : CHANSTORE_EXT_SIZE) + FW - 1u) / FW);
    return type == T_KEY ? 2u : 1u;
}

/* fix-6-2 1: an entry of ours (CHS2 or CHS1 sizes) that checks, anywhere past word 0. The header goes
 * last and the log only after it, so a cut copy never holds one: a sector with one under a header
 * that doesn't check held our saves, and its header word failed. */
static bool has_entry(const struct chs2 *s, int i)
{
    const uint8_t *b = smap(s, i);
    for (uint32_t w = 1; w < WORDS; w++) {
        if (!rdok(s, i, w))
            continue;
        const uint8_t *e = b + w * FW;
        if (e[0] != TAG0)
            continue;
        for (int v1 = 0; v1 < 2; v1++) {
            const bool both = v1 ? e[1] == T_V1_CHANX : e[1] == T_CHANX || (e[1] == T_CHANI && inline_room(s));
            if (!both && !(e[1] >= T_CHAN && e[1] <= (v1 ? T_EXT : T_SET)) && (v1 || (e[1] != T_GAP && e[1] != T_GEN)))
                continue;
            const uint32_t n = entry_words(s, e[1], v1 != 0);
            bool ok = w + n <= WORDS;
            for (uint32_t k = 1; k < n && ok; k++)
                ok = rdok(s, i, w + k);
            if (ok && rd32(e + n * FW - 4u) == chanstore_crc32(e, n * FW - 4u))
                return true;
        }
    }
    return false;
}
/* store-next-5: the generation sector i's own log word gives, whatever became of its header */
static bool gen_word(const struct chs2 *s, int i, uint32_t *gen)
{
    const uint8_t *b = smap(s, i);
    for (uint32_t w = 1; w < WORDS; w++) {
        const uint8_t *e = b + w * FW;
        if (rdok(s, i, w) && e[0] == TAG0 && e[1] == T_GEN && rd32(e + FW - 4u) == chanstore_crc32(e, FW - 4u)) {
            *gen = rd32(e + 4);
            return true;
        }
    }
    return false;
}
static int no_header(struct chs2 *s, int i)
{
    if (!has_entry(s, i))
        return H_NONE;                            /* blank, a cut copy, or not ours */
    s->magic[i] = true;
    return H_NOHDR;
}

static int header_kind(struct chs2 *s, int i, uint32_t *gen)
{
    if (!rdok(s, i, 0))
        return no_header(s, i);
    const uint8_t *h = smap(s, i);
    if (rd32(h) != CHANSTORE_MAGIC)
        return blank(h, FW) ? H_NONE : no_header(s, i);   /* blank: an erase cut part way */
    s->magic[i] = true;
    if (rd32(h + 28) != chanstore_crc32(h, 28))
        return no_header(s, i);
    *gen = rd32(h + 4);
    const bool same = rd16(h + 8) == s->model->channels && rd16(h + 10) == s->model->rec_size
        && h[12] == s->model->model && h[13] == CHANSTORE_EXT_SIZE;
    if (same && (h[14] == CHANSTORE_REC_LAYOUT || h[14] == CHANSTORE_REC_LAYOUT_2)) {
        s->v1_layout[i] = h[14];   /* store-v3: layout 2 or 3, read as the v1 build reads it */
        return H_V1;
    }
    if (!same || h[14] != CHS2_LAYOUT || rd16(h + 22) != CHS2_SETTINGS)
        return H_OTHER;
    /* fix-6-1 2: a good header over a base that doesn't check: the header goes last, so never a cut
     * copy but a flash fault (chs2_open) */
    const uint32_t bw = rd16(h + 16), nch = rd16(h + 18), nx = rd16(h + 20);
    if (nch > s->model->channels || nx > s->model->channels || bw < base_words(s, 0, 0, 0) || 1u + bw > WORDS)
        return H_DAMAGED;
    for (uint32_t w = 1; w <= bw; w++)
        if (!rdok(s, i, w))
            return H_DAMAGED;
    const uint8_t *b = h + FW;
    const uint32_t nin = popcount(b + OFF_INMAP, s->model->channels);
    for (unsigned k = 0; k < MAPB; k++)
        if (b[OFF_INMAP + k] & (uint8_t)~b[OFF_EXMAP + k])
            return H_DAMAGED;                         /* an inline bit with no ext */
    if (nin > nx || bw != base_words(s, nch, nx, nin) || ~crc_up(~0u, b, base_bytes(s, nch, nx, nin)) != rd32(h + 24)
        || popcount(b + OFF_CHMAP, s->model->channels) != nch || popcount(b + OFF_EXMAP, s->model->channels) != nx)
        return H_DAMAGED;
    return H_V2;
}

/* Index the log of sector i from word w; v1 knows channel and ext entries only. */
static void scan_log(struct chs2 *s, int i, uint32_t w, bool v1)
{
    const uint8_t *b = smap(s, i);
    int32_t gap = -1;                     /* fix-6-2 2: the first word of a run that didn't check */
    int32_t gap_id = -1;                  /* store-asks 1: that run's setting id, when its first word reads as one */
    const uint32_t first = w;
    s->next = (uint16_t)w;
    while (w < WORDS) {
        const uint8_t *e = b + w * FW;
        if (!rdok(s, i, w)) {
            if (gap < 0)
                gap = (int32_t)w;
            gap_id = -1;                    /* unreadable: its name can't be read; fix-123-1 4: or a longer run */
            s->next = (uint16_t)++w;
            continue;
        }
        if (blank(e, FW)) { w++; continue; }
        uint32_t n = e[0] == TAG0 ? entry_words(s, e[1], v1) : 1u;
        if (w + n > WORDS)
            n = WORDS - w;
        /* store-v3: a v1 store of layout 3 also holds chan+ext entries (chanstore.c's rule) */
        const bool both = v1 ? e[1] == T_V1_CHANX && s->v1_layout[i] == CHANSTORE_REC_LAYOUT && inline_room(s)
                             : e[1] == T_CHANX || (e[1] == T_CHANI && inline_room(s));
        bool ok = e[0] == TAG0 && (both || (e[1] >= T_CHAN && e[1] <= (v1 ? T_EXT : T_SET)) || (!v1 && (e[1] == T_GAP || e[1] == T_GEN))) && n == entry_words(s, e[1], v1);
        for (uint32_t k = 1; k < n && ok; k++)
            ok = rdok(s, i, w + k);
        ok = ok && rd32(e + n * FW - 4u) == chanstore_crc32(e, n * FW - 4u);
        const uint16_t a = rd16(e + 2);
        const uint16_t at = (uint16_t)(w * (FW / 4u) + 1u);
        if (!ok && !v1 && w == first && e[0] == TAG0 && e[1] == T_GEN) {
            ;                             /* store-next-7: the generation word (put_gen) holds no save: none is lost with it */
        } else if (!ok && gap < 0) {
            gap = (int32_t)w;
            gap_id = e[0] == TAG0 && e[1] == T_SET && e[2] == 1u && e[3] == 0u && rd16(e + 4) < CHS2_SETTINGS
                     ? (int32_t)rd16(e + 4) : -1;
        } else if (!ok) {
            gap_id = -1;                  /* fix-123-1 4: a second bad entry in the run: none named */
        } else if (ok && gap >= 0) {      /* a cut tears only the last write, which the next save marks */
            if (!v1 && !(e[1] == T_GAP && w - (uint32_t)gap <= a))
                s->lost_set = (int16_t)(s->lost++ == 0u ? gap_id : -1);
            gap_id = -1;
            gap = -1;
        }
        if (ok && e[1] == T_CHAN && a < s->model->channels)
            s->chan[a] = at;
        else if (ok && e[1] == T_EXT && a < s->model->channels)
            set_ext(s, a, at, false);
        else if (ok && both && a < s->model->channels) {
            s->chan[a] = at;
            set_ext(s, a, (uint16_t)(at + s->model->rec_size / 4u), v1 || e[1] == T_CHANI);
        } else if (ok && both)
            ;                                      /* a channel past the model's */
        else if (ok && e[1] == T_KEY && a < CHS2_KEYS)
            s->key[a] = at;
        else if (ok && e[1] == T_SET && e[2] >= 1 && e[2] <= CHS2_SET_PAIRS && e[3] == 0)
            for (unsigned k = 0; k < e[2]; k++) {
                const uint16_t id = rd16(e + 4 + 4 * k);
                if (id < CHS2_SETTINGS) {
                    s->set[id] = rd16(e + 6 + 4 * k);
                    s->set_has[id >> 3] |= (uint8_t)(1u << (id & 7u));
                }
            }
        w += n;
        s->next = (uint16_t)w;
    }
    s->gap_from = (uint16_t)(!v1 && gap >= 0 ? gap : 0);
}

static void index_store(struct chs2 *s)
{
    memset(s->chan, 0, sizeof s->chan);
    memset(s->ext, 0, sizeof s->ext);
    memset(s->ext_in, 0, sizeof s->ext_in);
    memset(s->key, 0, sizeof s->key);
    if (!s->src) {                     /* the migration's settings stay until its copy lands */
        memset(s->set, 0, sizeof s->set);
        memset(s->set_has, 0, sizeof s->set_has);
    }
    s->next = 1;
    s->lost = 0;
    s->lost_set = -1;
    s->gap_from = 0;
    if (s->active < 0) {
        if (s->v1 >= 0)
            scan_log(s, s->v1, 1, true);
        return;
    }
    const uint8_t *h = smap(s, s->active), *b = h + FW;
    memcpy(s->set_has, b + OFF_SETMAP, sizeof s->set_has);
    for (unsigned id = 0; id < CHS2_SETTINGS; id++)
        s->set[id] = rd16(b + OFF_SETVAL + 2u * id);
    for (unsigned k = 0; k < CHS2_KEYS; k++)
        s->key[k] = (uint16_t)((FW + OFF_KEYS + k * CHS2_KEY_SIZE) / 4u);
    uint32_t off = FW + OFF_RECS;
    for (uint16_t c = 0; c < s->model->channels; c++)
        if (bit(b + OFF_CHMAP, c)) {
            s->chan[c] = (uint16_t)(off / 4u);
            off += s->model->rec_size;
        }
    for (uint16_t c = 0; c < s->model->channels; c++)
        if (bit(b + OFF_EXMAP, c)) {
            const bool in = bit(b + OFF_INMAP, c);
            set_ext(s, c, (uint16_t)(off / 4u), in);
            off += in ? CHANSTORE_EXT_INLINE : CHANSTORE_EXT_SIZE;
        }
    scan_log(s, s->active, 1u + rd16(h + 16), false);
}

/* store-next-3: where each channel's newest record (ext false) or ext is in CHS1 sector i, by the word its
 * entry starts at (0 none), read as chanstore.c reads it. Returns the words that hold something but no
 * entry that checks. */
static uint32_t v1_index(const struct chs2 *s, int i, uint8_t layout, bool ext, uint16_t at[CHANSTORE_MAX_CHANNELS])
{
    const uint8_t *b = smap(s, i);
    uint32_t bad = 0, w = 1;
    memset(at, 0, CHANSTORE_MAX_CHANNELS * sizeof at[0]);
    while (w < WORDS) {
        const uint8_t *e = b + w * FW;
        if (!rdok(s, i, w)) { bad++; w++; continue; }
        if (blank(e, FW)) { w++; continue; }
        uint32_t n = e[0] == TAG0 ? entry_words(s, e[1], true) : 1u;
        const bool both = e[1] == T_V1_CHANX && layout == CHANSTORE_REC_LAYOUT && inline_room(s);
        bool ok = e[0] == TAG0 && (both || e[1] == T_CHAN || e[1] == T_EXT) && w + n <= WORDS;
        for (uint32_t k = 1; k < n && ok; k++)
            ok = rdok(s, i, w + k);
        const uint16_t c = rd16(e + 2);
        if (!ok || rd32(e + n * FW - 4u) != chanstore_crc32(e, n * FW - 4u) || c >= s->model->channels)
            bad++;
        else if (both || (e[1] == T_EXT) == ext)
            at[c] = (uint16_t)w;
        w += n;
    }
    return bad;
}
static void v1_ext(const struct chs2 *s, const uint8_t *e, uint8_t x[CHANSTORE_EXT_SIZE])
{
    memset(x, 0, CHANSTORE_EXT_SIZE);
    if (e[1] == T_EXT) {
        memcpy(x, e + 4, CHANSTORE_EXT_SIZE);
    } else {
        x[0] = 1u;
        memcpy(x + 2, e + 4 + s->model->rec_size, CHANSTORE_EXT_INLINE);
    }
}
/* store-next-3: sector t holds entries under a header that doesn't check, the other sector a good CHS1 copy.
 * True: t is an older build's copy (every word of it that holds something is a CHS1 entry that checks; a sector
 * of ours never is, its base is no entry), and of what it holds the other sector has all the same but for one
 * channel at most, its record, its ext or both. A channel it lacks is no difference: no build takes a channel out
 * of a copy, so that sector's erase was cut part way, and only a sector out of use is erased. So a copy cut in the
 * middle of its header, which chanstore.c writes last: the other sector is used.
 * It writes that header before the save that asked for the copy, so a cut copy differs in nothing, and an old
 * sector whose erase was cut differs in the saves made since, as a rule that one. What is lost in the worst case: every
 * save to that one channel since the copy, not only the newest, when the sector passed over was the newer one after
 * all (its header failed later, by a flash fault, with the older copy still there). Uses s->chan and s->ext, which index_store fills after it.
 * Left as it is (Aram, #414 L1): an older t whose cut erase ended inside an entry, or two channels or more behind, stops
 * the start. Nothing tells it for certain from a newer t with flash faults: the generation was in the header that is gone,
 * and these builds wrote it nowhere else; and the other sector not being full, so never copied from for want of room,
 * proves nothing, as Import channels makes a newer copy at any time, unlike the other in any number of channels.
 * Reset store keeps the other sector, so an older t costs nothing. */
static bool v1_cut_copy(struct chs2 *s, int t)
{
    const int o = 1 - t;
    int one = -1;
    for (int ext = 0; ext < 2; ext++) {
        if (v1_index(s, t, CHANSTORE_REC_LAYOUT, ext != 0, s->chan) != 0)
            return false;
        (void)v1_index(s, o, s->v1_layout[o], ext != 0, s->ext);
        for (uint16_t c = 0; c < s->model->channels; c++) {
            const uint8_t *a = smap(s, t) + (uint32_t)s->chan[c] * FW, *b = smap(s, o) + (uint32_t)s->ext[c] * FW;
            bool same = !s->chan[c];              /* nothing there to lose */
            if (!same && s->ext[c] && ext) {
                uint8_t xa[CHANSTORE_EXT_SIZE], xb[CHANSTORE_EXT_SIZE];
                v1_ext(s, a, xa);
                v1_ext(s, b, xb);
                same = memcmp(xa, xb, sizeof xa) == 0;
            } else if (!same && s->ext[c]) {
                same = memcmp(a + 4, b + 4, s->model->rec_size) == 0;
            }
            if (!same && one >= 0 && one != c)
                return false;
            if (!same)
                one = c;
        }
    }
    return true;
}

static int base_out(struct chs2 *s, int t, chanstore_src src, void *ctx, bool cmp, uint32_t n[3], uint32_t *crc);
/* store-next-4: sector t holds entries under no good header, the other one, o, is a good copy of ours. store-next-5: t's
 * generation word says which is newer (chs2_open); this is for a t without a good one. Then t is the newer
 * of the two only when its base is, byte for byte, what o would write now: a copy is made from what o holds, and
 * nothing is saved into o once that copy has its header. Any other t is the older one, its erase cut part way.
 * The limit: with t's header and its generation word both gone (two flash faults), a copy made by Import channels is
 * unlike o, and so is one with a third fault in its base or a fault in o's log: t is taken for the older one, and the
 * import and the saves since are lost; chs2_passed names the sector.
 * Uses the index, which index_store fills again after it. */
static bool newer_copy(struct chs2 *s, int t)
{
    uint32_t n[3], crc;
    s->active = (int8_t)(1 - t);
    index_store(s);
    const bool same = base_out(s, t, NULL, NULL, true, n, &crc) == CHS_OK;
    s->active = -1;
    return same;
}

int chs2_open(struct chs2 *s, const struct chanstore_flash *fl, unsigned sector_a, unsigned sector_b, uint8_t model)
{
    if (!s || !fl || !fl->map || !fl->program || !fl->erase)
        return CHS_ERR_ARG;
    memset(s, 0, sizeof *s);
    if (!sector_ok(sector_a) || !sector_ok(sector_b) || sector_a == sector_b)
        return CHS_ERR_SECTOR;
    s->model = chanstore_model_find(model);
    if (!s->model || s->model->channels > CHANSTORE_MAX_CHANNELS || s->model->rec_size > CHANSTORE_MAX_REC
        || s->model->rec_size % 4u)
        return CHS_ERR_ARG;
    s->fl = fl;
    s->sector[0] = (uint8_t)sector_a;
    s->sector[1] = (uint8_t)sector_b;
    s->active = s->v1 = -1;
    int k[2];
    uint32_t gen[2] = { 0, 0 };
    for (int i = 0; i < 2; i++) {
        k[i] = header_kind(s, i, &gen[i]);
        if (k[i] == H_OTHER)
            s->readonly = true;
    }
    /* fix-6-1 2: a damaged copy newer than every good copy of ours (or with none) stops the store: no
     * copy is used, migrated, written or erased (read only, with no copy: no settings load, so TX
     * stays off) until the user picks Reset store. One older than a good copy is an old copy (an
     * erase cut part way, or a fault there) and is copied over as before. */
    for (int i = 0; i < 2; i++) {
        if (k[i] == H_NOHDR && k[1 - i] == H_V1 && v1_cut_copy(s, i)) {
            k[i] = H_NONE;                        /* store-next-3: an older build's cut copy, as one with no header */
            s->passed = s->sector[i];
        }
        if (k[i] == H_NOHDR && k[1 - i] == H_V2 && !(gen_word(s, i, &gen[i]) ? (int32_t)(gen[i] - gen[1 - i]) > 0 : newer_copy(s, i))) {
            k[i] = H_NONE;                        /* store-next-4: the older copy, its erase cut part way */
            s->passed = s->sector[i];
        }
        if (k[i] == H_NOHDR)
            s->damaged = true;                    /* fix-6-2 1: our newer copy, or its generation unknown */
        if (k[i] != H_DAMAGED)
            continue;
        if (k[1 - i] == H_V2 && (int32_t)(gen[1 - i] - gen[i]) > 0)
            k[i] = H_NONE;
        else
            s->damaged = true;
    }
    s->kind[0] = (uint8_t)k[0];
    s->kind[1] = (uint8_t)k[1];
    if (s->damaged) {
        s->readonly = true;
        index_store(s);
        return CHS_OK;
    }
    for (int want = H_V2; want >= H_V1 && s->active < 0 && s->v1 < 0; want--) {
        int pick = -1;
        if (k[0] == want && k[1] == want)
            pick = (int32_t)(gen[1] - gen[0]) > 0 ? 1 : 0;
        else if (k[0] == want || k[1] == want)
            pick = k[0] == want ? 0 : 1;
        if (pick >= 0 && want == H_V2) {
            s->active = (int8_t)pick;
            s->gen = gen[pick];
        } else if (pick >= 0) {
            s->v1 = (int8_t)pick;
        }
    }
    /* beside our active copy a good copy is kept as it is, until a copy erases it as its target: a good v1
     * sector for a downgrade (store-v2-fix 3), our previous copy (store-v2-fix-3 3). store-next-4: anything else there,
     * a cut copy or an older one whose erase was cut, is erased at this start (chs2_service), so its torn words aren't
     * read at every start until the next copy */
    for (int i = 0; i < 2; i++)
        s->dirty[i] = (s->active < 0 ? i != s->v1 : k[i] == H_NONE) && !sector_blank(s, i);
    const int in = cur(s), o = 1 - in;
    if (in >= 0 && k[o] != H_V2 && k[o] != H_V1) {
        const bool had = s->active >= 0 && s->gen >= 2u;   /* a second copy was made: there were two */
        s->alone = foreign(s, o) || (had && sector_blank(s, o)) ? 2u : had ? 1u : 0u;
    }
    index_store(s);
    return CHS_OK;
}

/* store-next-7: from each sector's first word alone, so it answers over a store that is closed or damaged too */
bool chs2_there(const struct chanstore_flash *fl, unsigned sector_a, unsigned sector_b)
{
    for (int i = 0; i < 2; i++) {
        const unsigned sec = i ? sector_b : sector_a;
        if (fl->readable && !fl->readable(fl->ctx, sec, 0))
            return true;                          /* can't be told */
        const uint8_t *h = fl->map(fl->ctx, sec);
        if (blank(h, FW))
            continue;                             /* no copy: a header goes last */
        if (rd32(h) != CHANSTORE_MAGIC || rd32(h + 28) != chanstore_crc32(h, 28)
            || (h[14] != CHANSTORE_REC_LAYOUT && h[14] != CHANSTORE_REC_LAYOUT_2))
            return true;                          /* ours, another new layout, or a header gone: can't be told */
    }
    return false;
}
unsigned chs2_newest_sector(const struct chanstore_flash *fl, unsigned sector_a, unsigned sector_b)
{
    unsigned best = 0;
    bool ours = false;
    uint32_t gen = 0;
    for (int i = 0; i < 2; i++) {
        const unsigned sec = i ? sector_b : sector_a;
        if (fl->readable && !fl->readable(fl->ctx, sec, 0))
            continue;
        const uint8_t *h = fl->map(fl->ctx, sec);
        if (rd32(h) != CHANSTORE_MAGIC || rd32(h + 28) != chanstore_crc32(h, 28))
            continue;
        const bool o = h[14] != CHANSTORE_REC_LAYOUT && h[14] != CHANSTORE_REC_LAYOUT_2;
        const uint32_t g = rd32(h + 4);
        if (!best || (o != ours ? o : (int32_t)(g - gen) > 0)) {
            best = 1u << i;
            ours = o;
            gen = g;
        }
    }
    return best;
}
bool chs2_needs_migration(const struct chs2 *s) { return s->active < 0 && !s->readonly; }
bool chs2_blank(const struct chs2 *s) { return cur(s) < 0; }
bool chs2_import_ok(const struct chs2 *s) { return cur(s) < 0 && !s->magic[0] && !s->magic[1]; }
bool chs2_readonly(const struct chs2 *s) { return s->readonly; }
bool chs2_damaged(const struct chs2 *s) { return s->damaged; }
unsigned chs2_alone(const struct chs2 *s) { return s ? s->alone : 0u; }
unsigned chs2_passed(const struct chs2 *s) { return s ? s->passed : 0u; }
bool chs2_in_use(const struct chs2 *s) { return s && s->active >= 0; }
unsigned chs2_lost(const struct chs2 *s) { return s ? s->lost : 0u; }
int chs2_lost_set(const struct chs2 *s) { return s && s->lost == 1u ? s->lost_set : -1; }
unsigned chs2_good_sectors(const struct chs2 *s)
{
    unsigned m = 0;
    for (int i = 0; s && i < 2; i++)
        if (s->kind[i] == H_V2 || s->kind[i] == H_V1)
            m |= 1u << i;
    return m;
}
bool chs2_keeps_ours(const struct chs2 *s) { return s && s->damaged && (s->kind[0] == H_V2 || s->kind[1] == H_V2); }
unsigned chs2_used_sector(const struct chs2 *s)
{
    const int i = s ? cur(s) : -1;
    return i >= 0 ? 1u << i : 0u;
}
unsigned chs2_reset_sectors(const struct chs2 *s)
{
    if (!s || !s->damaged)
        return 3u;
    unsigned m = 0;
    for (int i = 0; i < 2; i++)
        if (s->kind[i] != H_V2 && s->kind[i] != H_V1)
            m |= 1u << i;
    return m ? m : 3u;
}

static const uint8_t *at_ptr(const struct chs2 *s, uint16_t a) { return a ? smap(s, cur(s)) + (uint32_t)a * 4u : NULL; }
const uint8_t *chs2_get(const struct chs2 *s, uint16_t ch)
{
    return cur(s) < 0 || ch >= s->model->channels ? NULL : at_ptr(s, s->chan[ch]);
}
bool chs2_get_ext(const struct chs2 *s, uint16_t ch, uint8_t ext[CHANSTORE_EXT_SIZE])
{
    if (!ext)
        return false;
    memset(ext, 0, CHANSTORE_EXT_SIZE);
    const uint8_t *p = !s || !s->model || cur(s) < 0 || ch >= s->model->channels ? NULL : at_ptr(s, s->ext[ch]);
    if (!p)
        return false;
    if (bit(s->ext_in, ch)) {
        ext[0] = 1u;
        memcpy(ext + 2, p, CHANSTORE_EXT_INLINE);
    } else {
        memcpy(ext, p, CHANSTORE_EXT_SIZE);
    }
    return true;
}
bool chs2_set_get(const struct chs2 *s, uint16_t id, uint16_t *value)
{
    if (!s || !value || id >= CHS2_SETTINGS || !bit(s->set_has, id))
        return false;
    *value = s->set[id];
    return true;
}
int chs2_key_get(const struct chs2 *s, uint8_t slot, uint8_t rec[CHS2_KEY_SIZE])
{
    if (!rec)
        return -1;
    memset(rec, 0, CHS2_KEY_SIZE);
    if (!s || slot >= CHS2_KEYS)
        return -1;
    if (s->active < 0) {               /* before the migration's copy: the old page's */
        if (!s->src || !s->src->key)
            return s->migrating ? 0 : -1;
        const int r = s->src->key(s->src->ctx, slot, rec);
        if (r != 1)
            wipe(rec, CHS2_KEY_SIZE);
        return r == 1 && rec[0] ? 1 : 0;
    }
    const uint8_t *p = at_ptr(s, s->key[slot]);
    if (!p || !p[0])
        return 0;
    memcpy(rec, p, CHS2_KEY_SIZE);
    return 1;
}

/* the next base's channels, exts and inline exts */
static void counts(const struct chs2 *s, uint32_t *nch, uint32_t *nx, uint32_t *nin)
{
    uint8_t x[CHANSTORE_EXT_SIZE];
    *nch = *nx = *nin = 0;
    for (uint16_t c = 0; c < s->model->channels; c++) {
        *nch += s->chan[c] != 0;
        if (chs2_get_ext(s, c, x)) {
            (*nx)++;
            *nin += inline_form(x);
        }
    }
}
uint32_t chs2_live_words(const struct chs2 *s)
{
    uint32_t nch, nx, nin;
    counts(s, &nch, &nx, &nin);
    return COPY_HEAD + base_words(s, nch, nx, nin);
}
uint32_t chs2_free_words(const struct chs2 *s) { return s->active < 0 ? 0u : WORDS - s->next; }

uint32_t chs2_log_room(const struct chs2 *s)
{
    const uint32_t n = chs2_free_words(s);
    return n && s->gap_from ? n - 1u : n;
}
bool chs2_start_full(const struct chs2 *s)
{
    if (s->active < 0)
        return false;
    const uint32_t live = chs2_live_words(s), fresh = live < WORDS ? WORDS - live : 0u;
    return chs2_log_room(s) < (fresh / 2u < CHS2_START_FREE ? fresh / 2u : CHS2_START_FREE);
}

/* A base written word by word into sector t, its CRC kept as it goes. */
struct wr { struct chs2 *s; int t; uint32_t at, fill, crc; int r; uint8_t buf[FW]; bool cmp; };
static int wr_word(struct wr *w)
{
    if (!w->cmp)
        return prog(w->s, w->t, w->at++, w->buf);
    const uint32_t a = w->at++;
    return a < WORDS && rdok(w->s, w->t, a) && !memcmp(smap(w->s, w->t) + a * FW, w->buf, FW) ? CHS_OK : CHS_ERR_FLASH;
}
static void put_bytes(struct wr *w, const uint8_t *p, size_t n)
{
    w->crc = crc_up(w->crc, p, n);
    while (n && w->r == CHS_OK) {
        size_t k = FW - w->fill;
        if (k > n)
            k = n;
        memcpy(w->buf + w->fill, p, k);
        w->fill += (uint32_t)k;
        p += k;
        n -= k;
        if (w->fill == FW) {
            w->r = wr_word(w);
            w->fill = 0;
        }
    }
}

static int ready_other(struct chs2 *s, int t, bool may_erase)
{
    if (!s->dirty[t])
        return CHS_OK;
    if (!may_erase)
        return CHS_BUSY;
    return erase(s, t);
}

/* The live state written as a base into sector t, or, cmp, compared with the base there (CHS_OK: the same; nothing
 * written). With src, the channels come from src instead (the stock import) and no ext is kept. n: channels, exts,
 * inline exts. */
static int base_out(struct chs2 *s, int t, chanstore_src src, void *ctx, bool cmp, uint32_t n[3], uint32_t *crc)
{
    const uint16_t nc = s->model->channels;
    uint8_t chmap[MAPB], exmap[MAPB], inmap[MAPB], rec[CHANSTORE_MAX_REC], tmp[CHS2_KEY_SIZE], x[CHANSTORE_EXT_SIZE];
    memset(chmap, 0, sizeof chmap);
    memset(exmap, 0, sizeof exmap);
    memset(inmap, 0, sizeof inmap);
    for (uint16_t c = 0; c < nc; c++) {
        memset(rec, 0, sizeof rec);
        if (src ? src(ctx, c, rec) : s->chan[c] != 0)
            chmap[c >> 3] |= (uint8_t)(1u << (c & 7u));
        if (!src && chs2_get_ext(s, c, x)) {
            exmap[c >> 3] |= (uint8_t)(1u << (c & 7u));
            if (inline_form(x))                   /* store-v3: packed as layout 3 packs it */
                inmap[c >> 3] |= (uint8_t)(1u << (c & 7u));
        }
    }
    const uint32_t nch = popcount(chmap, nc), nx = popcount(exmap, nc), nin = popcount(inmap, nc);
    n[0] = nch; n[1] = nx; n[2] = nin;
    if (1u + base_words(s, nch, nx, nin) > WORDS)
        return CHS_ERR_FULL;
    struct wr w = { s, t, 1, 0, ~0u, CHS_OK, { 0 }, cmp };
    put_bytes(&w, s->set_has, sizeof s->set_has);
    for (unsigned id = 0; id < CHS2_SETTINGS; id++) {
        uint8_t v[2];
        wr16(v, bit(s->set_has, id) ? s->set[id] : 0u);
        put_bytes(&w, v, 2);
    }
    for (uint8_t k = 0; k < CHS2_KEYS; k++) {
        if (chs2_key_get(s, k, tmp) != 1)
            memset(tmp, 0, sizeof tmp);
        put_bytes(&w, tmp, sizeof tmp);
        wipe(tmp, sizeof tmp);
    }
    put_bytes(&w, chmap, sizeof chmap);
    put_bytes(&w, exmap, sizeof exmap);
    put_bytes(&w, inmap, sizeof inmap);
    for (uint16_t c = 0; c < nc && w.r == CHS_OK; c++) {
        if (!bit(chmap, c))
            continue;
        memset(rec, 0, sizeof rec);
        if (src)
            (void)src(ctx, c, rec);
        else
            memcpy(rec, chs2_get(s, c), s->model->rec_size);
        put_bytes(&w, rec, s->model->rec_size);
    }
    for (uint16_t c = 0; c < nc && w.r == CHS_OK; c++)
        if (bit(exmap, c)) {
            (void)chs2_get_ext(s, c, x);
            if (bit(inmap, c))
                put_bytes(&w, x + 2, CHANSTORE_EXT_INLINE);
            else
                put_bytes(&w, x, CHANSTORE_EXT_SIZE);
        }
    if (w.fill && w.r == CHS_OK) {
        memset(w.buf + w.fill, 0, FW - w.fill);
        w.r = wr_word(&w);
    }
    wipe(w.buf, sizeof w.buf);
    *crc = w.crc;
    return w.r;
}

static void make_entry(const struct chs2 *s, uint8_t *e, uint8_t type, uint16_t a, const uint8_t *data, size_t n);
/* store-next-5: a new copy's generation as its log's first word. After the header, so a cut copy never holds an entry
 * (has_entry). The copy stands without it: a word that fails is marked by the next save, and a base that leaves no
 * word free has none. */
static void put_gen(struct chs2 *s)
{
    uint8_t e[FW], d[4];
    if (s->next >= WORDS)
        return;
    wr32(d, s->gen);
    make_entry(s, e, T_GEN, 0, d, sizeof d);
    const uint32_t w = s->next++;
    if (prog(s, s->active, w, e) != CHS_OK)
        s->gap_from = (uint16_t)w;
}

/* Copy the live state into the other sector as a new base, header last. With
 * src, the channels come from src instead (the stock import) and no ext is kept. */
static int copy(struct chs2 *s, chanstore_src src, void *ctx, bool may_erase)
{
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (!may_erase)
        return CHS_BUSY;                          /* thousands of programs: never in TX */
    const int from = cur(s);
    const int t = from < 0 ? (s->dirty[0] && !s->dirty[1] ? 1 : 0) : 1 - from;
    if (s->copy_fails >= CHS2_COPY_TRIES)
        return CHS_ERR_FLASH;                     /* L3: no more tries, and no more erases, until the next start */
    if (!s->fresh[t])
        s->dirty[t] = true;                       /* not erased this boot: it may only read as erased (fix 4) */
    int r = ready_other(s, t, may_erase);
    if (r)
        return r;
    s->dirty[t] = true;
    s->fresh[t] = false;
    uint32_t n[3], crc = 0;
    r = base_out(s, t, src, ctx, false, n, &crc);
    if (r == CHS_OK && s->src && s->src->whole && !s->src->whole(s->src->ctx))
        r = CHS_ERR_FLASH;
    if (r == CHS_OK) {
        uint8_t h[FW];
        memset(h, 0, sizeof h);
        wr32(h, CHANSTORE_MAGIC);
        s->gen++;                                 /* 1 for the first. store-next-5: counted before the write: a header that
                                                   * reports a failure may have landed, so the next try's copy is newer */
        wr32(h + 4, s->gen);
        wr16(h + 8, s->model->channels);
        wr16(h + 10, s->model->rec_size);
        h[12] = s->model->model;
        h[13] = CHANSTORE_EXT_SIZE;
        h[14] = CHS2_LAYOUT;
        wr16(h + 16, (uint16_t)base_words(s, n[0], n[1], n[2]));
        wr16(h + 18, (uint16_t)n[0]);
        wr16(h + 20, (uint16_t)n[1]);
        wr16(h + 22, CHS2_SETTINGS);
        wr32(h + 24, ~crc);
        wr32(h + 28, chanstore_crc32(h, 28));
        r = prog(s, t, 0, h);
    }
    /* store-next-7: a header that reports a failure may have landed: t would then be the newer copy at the next start,
     * and what is saved into the old one from now on gone. So t is erased at once. That erase failing too, a t that
     * reads back whole is used from now on, as the next start would. What is left: a header that landed, reads
     * as bad now and as good later, on a t whose erase fails. The power cut in this erase: nothing was saved since the
     * copy, so the old one has everything; a t with its header left over a base partly gone stops the next start
     * (STORE DAMAGED), and Reset store keeps the old copy. */
    if (r != CHS_OK && erase(s, t) != CHS_OK) {
        uint32_t g;
        const bool m = s->magic[t];
        if (header_kind(s, t, &g) == H_V2)
            r = CHS_OK;
        s->magic[t] = m;                          /* as the open found it: the next try's import depends on it */
    }
    if (r != CHS_OK) {
        if (r == CHS_ERR_FLASH && ++s->copy_fails >= CHS2_COPY_TRIES)   /* a store too full isn't a fault */
            s->copy_stuck = s->sector[t];
        return r;                                 /* t erased, or still dirty and erased before reuse */
    }
    /* the old copy is kept unerased until it is the target (store-v2-fix-3 3): one erase a copy, and
     * none at a boot that copies nothing; the v1 store is kept the same way (fix 3) */
    s->active = (int8_t)t;
    s->copy_fails = 0;                            /* b11-fix: only tries in a row count (Aram, #421) */
    s->v1 = -1;
    s->dirty[t] = false;
    s->alone = 0;
    s->src = NULL;
    index_store(s);
    put_gen(s);
    return CHS_OK;
}

/* The first base, from the migration's sources: on a store that never held ours, the stock
 * import's channels. A save after a failed migration copy retries it the same way (store-v2-fix 2). */
static int first_copy(struct chs2 *s, bool may_erase)
{
    const struct chs2_v1 *src = s->src;
    const bool stock = s->v1 < 0 && src && src->chan && chs2_import_ok(s);
    return copy(s, stock ? src->chan : NULL, stock ? src->chan_ctx : NULL, may_erase);
}
int chs2_migrate(struct chs2 *s, const struct chs2_v1 *src, bool may_erase)
{
    if (!s || !s->model)
        return CHS_ERR_ARG;
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (s->active >= 0)
        return CHS_OK;
    if (!may_erase)
        return CHS_BUSY;
    s->migrating = true;
    s->src = src;
    memset(s->set, 0, sizeof s->set);
    memset(s->set_has, 0, sizeof s->set_has);
    for (uint16_t id = 0; src && src->setting && id < CHS2_SETTINGS; id++) {
        uint16_t v;
        if (src->setting(src->ctx, id, &v)) {
            s->set[id] = v;
            s->set_has[id >> 3] |= (uint8_t)(1u << (id & 7u));
        }
    }
    return first_copy(s, may_erase);
}

int chs2_turn(struct chs2 *s, bool may_erase)
{
    if (!s || !s->model || s->active < 0)
        return CHS_ERR_ARG;
    return copy(s, NULL, NULL, may_erase);
}

/* Append one entry to the log, a copy first when the log is full. *at: its word. dn, dx, din: the
 * change in channels, exts and inline exts the entry makes. An ext that grows the next base (new, or
 * no longer inline) is refused unless every channel, the exts and CHS2_EXT_FREE words still fit
 * (store-v3: so channel saves can't fill the store and settings saves always have room). A new
 * channel is refused when the next base and CHS2_EXT_FREE words don't fit (store-v3-fix-3: a
 * migrated store can be past the reserve; a copy can't help, the base is live data). Inside the
 * reserve, which counts every channel, a new channel always fits. */
static int append(struct chs2 *s, const uint8_t *e, uint16_t words, int dn, int dx, int din, uint32_t *at, bool may_erase)
{
    if (s->readonly)
        return CHS_ERR_LAYOUT;
    if (s->active < 0) {
        if (!s->migrating)
            return CHS_ERR_LAYOUT;                /* the old stores aren't read in yet */
        const int r = first_copy(s, may_erase);
        if (r)
            return r;
    }
    uint32_t nch, nx, nin;
    counts(s, &nch, &nx, &nin);
    if (COPY_HEAD + base_words(s, nch, nx, nin) + words > WORDS)
        return CHS_ERR_FULL;
    if ((dx > 0 || din < 0)
        && COPY_HEAD + base_words(s, s->model->channels, (uint32_t)((int)nx + dx), (uint32_t)((int)nin + din)) + CHS2_EXT_FREE > WORDS)
        return CHS_ERR_FULL;
    if (dn > 0
        && COPY_HEAD + base_words(s, nch + (uint32_t)dn, (uint32_t)((int)nx + dx), (uint32_t)((int)nin + din)) + CHS2_EXT_FREE > WORDS)
        return CHS_ERR_FULL;
    /* fix-6-3: a word torn by a cut can read all ones (taken as free) yet take no program; a failed
     * write is tried once more past it, behind a T_GAP, so the save isn't dropped */
    int first = CHS_OK;
    for (int tries = 0; tries < 2; tries++) {
        if (s->next + (s->gap_from ? 1u : 0u) + words > WORDS) {
            if (!may_erase)
                return tries ? first : CHS_BUSY;
            const int r = copy(s, NULL, NULL, may_erase);
            if (r)
                return r;
        }
        int r = CHS_OK;
        if (s->gap_from) {                        /* fix-6-2 2: the cut or failed write before is known */
            uint8_t g[FW];
            make_entry(s, g, T_GAP, (uint16_t)(s->next - s->gap_from), NULL, 0);
            const uint32_t gw = s->next++;
            r = prog(s, s->active, gw, g);        /* failed, the gap takes this word too */
            if (!r)
                s->gap_from = 0;
        }
        if (!r) {
            *at = s->next;
            s->next = (uint16_t)(*at + words);   /* used even if the write fails */
            for (uint16_t k = 0; k < words && !r; k++)
                if ((r = prog(s, s->active, *at + k, e + (uint32_t)k * FW)) != CHS_OK)
                    s->gap_from = (uint16_t)*at;
        }
        if (!r)
            return CHS_OK;
        if (!tries)
            first = r;
    }
    return first;                                 /* the next save marks the gap */
}

static void make_entry(const struct chs2 *s, uint8_t *e, uint8_t type, uint16_t a, const uint8_t *data, size_t n)
{
    const size_t len = (size_t)entry_words(s, type, false) * FW;
    memset(e, 0, len);
    e[0] = TAG0;
    e[1] = type;
    wr16(e + 2, a);
    if (data)
        memcpy(e + 4, data, n);
    wr32(e + len - 4, chanstore_crc32(e, len - 4));
}

int chs2_put(struct chs2 *s, uint16_t ch, const uint8_t *rec, bool may_erase)
{
    if (!s || !s->model || !rec || ch >= s->model->channels)
        return CHS_ERR_ARG;
    const uint8_t *old = chs2_get(s, ch);
    if (old && !memcmp(old, rec, s->model->rec_size))
        return CHS_OK;
    uint8_t e[4u * FW];
    uint32_t at;
    make_entry(s, e, T_CHAN, ch, rec, s->model->rec_size);
    const int r = append(s, e, 4, !old, 0, 0, &at, may_erase);
    if (r == CHS_OK)
        s->chan[ch] = (uint16_t)(at * (FW / 4u) + 1u);
    return r;
}

int chs2_put_ext(struct chs2 *s, uint16_t ch, const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase)
{
    if (!s || !s->model || !ext || ch >= s->model->channels)
        return CHS_ERR_ARG;
    uint8_t old[CHANSTORE_EXT_SIZE];
    const bool had = chs2_get_ext(s, ch, old);
    if (had && !memcmp(old, ext, CHANSTORE_EXT_SIZE))
        return CHS_OK;
    uint8_t e[FW];
    uint32_t at;
    make_entry(s, e, T_EXT, ch, ext, CHANSTORE_EXT_SIZE);
    const int r = append(s, e, 1, 0, !had, (int)inline_form(ext) - (int)(had && inline_form(old)), &at, may_erase);
    if (r == CHS_OK)
        set_ext(s, ch, (uint16_t)(at * (FW / 4u) + 1u), false);
    return r;
}

int chs2_put_both(struct chs2 *s, uint16_t ch, const uint8_t *rec, const uint8_t ext[CHANSTORE_EXT_SIZE], bool may_erase)
{
    if (!s || !s->model || !rec || !ext || ch >= s->model->channels)
        return CHS_ERR_ARG;
    const uint16_t rs = s->model->rec_size;
    uint8_t old[CHANSTORE_EXT_SIZE], d[CHANSTORE_MAX_REC + CHANSTORE_EXT_SIZE], e[5u * FW];
    const bool had = chs2_get_ext(s, ch, old);
    const uint8_t *r0 = chs2_get(s, ch);
    if (r0 && had && !memcmp(r0, rec, rs) && !memcmp(old, ext, CHANSTORE_EXT_SIZE))
        return CHS_OK;
    const bool in = inline_form(ext) && inline_room(s);   /* layout 3's 4-word entry, else 5 words */
    const uint8_t type = in ? T_CHANI : T_CHANX;
    memcpy(d, rec, rs);
    memcpy(d + rs, in ? ext + 2 : ext, in ? CHANSTORE_EXT_INLINE : CHANSTORE_EXT_SIZE);
    make_entry(s, e, type, ch, d, (size_t)rs + (in ? CHANSTORE_EXT_INLINE : CHANSTORE_EXT_SIZE));
    uint32_t at;
    const int r = append(s, e, entry_words(s, type, false), !r0, !had, (int)inline_form(ext) - (int)(had && inline_form(old)),
                         &at, may_erase);
    if (r == CHS_OK) {
        s->chan[ch] = (uint16_t)(at * (FW / 4u) + 1u);
        set_ext(s, ch, (uint16_t)(s->chan[ch] + rs / 4u), in);
    }
    return r;
}

int chs2_key_put(struct chs2 *s, uint8_t slot, const uint8_t *rec, bool may_erase)
{
    if (!s || !s->model || slot >= CHS2_KEYS)
        return CHS_ERR_ARG;
    uint8_t old[CHS2_KEY_SIZE], e[2u * FW];
    const int had = chs2_key_get(s, slot, old);
    const bool clear = !rec || !rec[0];
    const bool same = clear ? had == 0 : had == 1 && !memcmp(old, rec, CHS2_KEY_SIZE);
    wipe(old, sizeof old);
    if (same && s->active >= 0)
        return CHS_OK;
    uint32_t at;
    make_entry(s, e, T_KEY, slot, clear ? NULL : rec, CHS2_KEY_SIZE);
    const int r = append(s, e, 2, 0, 0, 0, &at, may_erase);
    wipe(e, sizeof e);
    if (r == CHS_OK)
        s->key[slot] = (uint16_t)(at * (FW / 4u) + 1u);
    return r;
}

int chs2_set_put(struct chs2 *s, const uint16_t *ids, const uint16_t *values, unsigned n, bool may_erase)
{
    if (!s || !s->model || (n && (!ids || !values)))
        return CHS_ERR_ARG;
    for (unsigned i = 0; i < n; i++)
        if (ids[i] >= CHS2_SETTINGS)
            return CHS_ERR_ARG;
    unsigned i = 0;
    while (i < n) {
        uint8_t e[FW], data[4u * CHS2_SET_PAIRS];
        unsigned k = 0, from = i;
        for (; i < n && k < CHS2_SET_PAIRS; i++) {
            uint16_t v;
            bool dup = false;
            for (unsigned j = from; j < i; j++)
                dup = dup || ids[j] == ids[i];
            if (!dup && chs2_set_get(s, ids[i], &v) && v == values[i])
                continue;                         /* unchanged: nothing to write */
            wr16(data + 4 * k, ids[i]);
            wr16(data + 4 * k + 2, values[i]);
            k++;
        }
        if (!k)
            continue;
        make_entry(s, e, T_SET, 0, data, 4u * k);
        e[2] = (uint8_t)k;
        e[3] = 0;
        wr32(e + FW - 4, chanstore_crc32(e, FW - 4));
        uint32_t at;
        const int r = append(s, e, 1, 0, 0, 0, &at, may_erase);
        if (r)
            return r;
        for (unsigned j = 0; j < k; j++) {
            const uint16_t id = rd16(data + 4 * j);
            s->set[id] = rd16(data + 4 * j + 2);
            s->set_has[id >> 3] |= (uint8_t)(1u << (id & 7u));
        }
    }
    return CHS_OK;
}

int chs2_rebuild(struct chs2 *s, chanstore_src src, void *ctx, bool may_erase)
{
    if (!s || !s->model || !src)
        return CHS_ERR_ARG;
    if (s->active < 0 && !s->migrating)
        return CHS_ERR_LAYOUT;
    return copy(s, src, ctx, may_erase);
}

bool chs2_service(struct chs2 *s, bool may_erase)
{
    if (s->readonly)
        return false;
    for (int i = 0; i < 2; i++)
        if (s->dirty[i] && i != s->active && i != s->v1 && may_erase)
            (void)erase(s, i);
    return s->dirty[0] || s->dirty[1];
}

unsigned chs2_erase_stuck(const struct chs2 *s)
{
    for (int i = 0; s && i < 2; i++)
        if (s->erase_fails[i] >= CHANSTORE_ERASE_TRIES)
            return s->sector[i];
    return s ? s->copy_stuck : 0u;
}
