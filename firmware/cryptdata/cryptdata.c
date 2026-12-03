/* cryptdata: the sealed data frame, its replay window, APRS-style and chat (see cryptdata.h). */
#include "cryptdata.h"
#include <string.h>
#include "ax25.h"
#include "aprs.h"

_Static_assert(CRYPTDATA_FRAME_MAX == AX25_INFO_MAX, "a sealed frame fills one info field");
_Static_assert(CRYPTDATA_CHUNKS_MAX <= 32u, "a window entry's chunk mask is 32 bits");

void cryptdata_key_set(struct cryptdata_key *k, uint8_t slot, const uint8_t master[32])
{
    k->present = 1;
    k->slot = slot;
    k->id = crypt_key_id(master);
    crypt_subkey(k->key, master, CRYPT_SUB_DATA);
}

int cryptdata_keys_load(struct cryptdata_keys *ks, const struct keyslot_io *io)
{
    uint8_t m[32];
    int n = 0;
    for (uint8_t i = 0; i < KEYSLOT_COUNT; i++) {
        struct keyslot_info inf;
        crypt_wipe(&ks->k[i], sizeof ks->k[i]);
        if (keyslot_info(io, i, &inf) == KEYSLOT_OK && inf.present &&
            keyslot_master(io, i, m) == KEYSLOT_OK) {
            cryptdata_key_set(&ks->k[i], i, m);
            n++;
        }
        crypt_wipe(m, sizeof m);
    }
    return n;
}

void cryptdata_keys_wipe(struct cryptdata_keys *ks)
{
    crypt_wipe(ks, sizeof *ks);
}

int cryptdata_session(struct cryptdata_tx *tx, uint64_t *session)
{
    return rng_session_new(&tx->rng, &tx->sess, session) == RNG_OK ? CD_OK : CD_ERR_RNG;
}

void cryptdata_aead(uint8_t *ct, uint8_t tag[16], const uint8_t key[32],
                    uint64_t session, uint32_t counter,
                    const uint8_t *ad, size_t ad_len, const uint8_t *pt, size_t len)
{
    uint8_t nonce[12];
    rng_nonce(nonce, session, counter);
    crypt_seal(ct, tag, key, nonce, ad, ad_len, pt, len);
}

int cryptdata_seal(uint8_t *out, size_t max, const struct cryptdata_key *k,
                   uint64_t session, uint32_t chunk, uint8_t chunks,
                   uint8_t own, uint8_t target, uint32_t sent_min,
                   const uint8_t *addr_ad, size_t addr_len,
                   const uint8_t *pt, size_t len)
{
    uint8_t ad[CRYPTDATA_HDR + CRYPTDATA_AD_ADDR];
    if (!k || !k->present)
        return CD_ERR_KEY;
    if (own == 0 || chunks == 0 || chunks > CRYPTDATA_CHUNKS_MAX || chunk >= chunks ||
        addr_len > CRYPTDATA_AD_ADDR || (addr_len && !addr_ad) || (len && !pt))
        return CD_ERR_ARG;
    if (len > CRYPTDATA_PT_MAX || CRYPTDATA_OVERHEAD + CRYPTDATA_PT_HDR + len > max)
        return CD_ERR_LEN;
    out[0] = (uint8_t)(CRYPTDATA_VERSION << 4 | (k->slot & 0x0Fu));
    out[1] = (uint8_t)(k->id >> 8);
    out[2] = (uint8_t)k->id;
    for (unsigned j = 0; j < 8; j++)
        out[3 + j] = (uint8_t)(session >> (56 - 8 * j));
    uint8_t *ct = out + CRYPTDATA_HDR;
    ct[0] = own;
    ct[1] = target;
    ct[2] = chunks;
    for (unsigned j = 0; j < 4; j++)
        ct[3 + j] = (uint8_t)(sent_min >> (24 - 8 * j));
    if (len)
        memmove(ct + CRYPTDATA_PT_HDR, pt, len);
    memcpy(ad, out, CRYPTDATA_HDR);
    if (addr_len)
        memcpy(ad + CRYPTDATA_HDR, addr_ad, addr_len);
    cryptdata_aead(ct, ct + CRYPTDATA_PT_HDR + len, k->key, session, chunk,
                   ad, CRYPTDATA_HDR + addr_len, ct, CRYPTDATA_PT_HDR + len);
    return (int)(CRYPTDATA_OVERHEAD + CRYPTDATA_PT_HDR + len);
}

void cryptdata_rx_init(struct cryptdata_rx *rx, uint8_t own_id, uint8_t sealed_only)
{
    memset(rx, 0, sizeof *rx);
    rx->own_id = own_id;
    rx->sealed_only = sealed_only ? 1 : 0;
}

int cryptdata_open(struct cryptdata_rx *rx, const struct cryptdata_keys *ks,
                   const uint8_t *frame, size_t len,
                   const uint8_t *addr_ad, size_t addr_len, struct cryptdata_out *out)
{
    uint8_t ad[CRYPTDATA_HDR + CRYPTDATA_AD_ADDR], pt[CRYPTDATA_FRAME_MAX], nonce[12];
    const struct cryptdata_key *k = NULL;
    int kind;
    memset(out, 0, sizeof *out);
    rx->last_own = 0;
    if (len < CRYPTDATA_OVERHEAD + CRYPTDATA_PT_HDR || len > CRYPTDATA_FRAME_MAX ||
        (frame[0] >> 4) != CRYPTDATA_VERSION || addr_len > CRYPTDATA_AD_ADDR) {
        kind = rx->sealed_only ? CD_RX_CLEAR_DROPPED : CD_RX_CLEAR;
        if (rx->sealed_only)
            rx->clear_dropped++;
        goto done;
    }
    uint16_t id = (uint16_t)(frame[1] << 8 | frame[2]);
    out->id = rx->last_id = id;
    for (unsigned i = 0; i < KEYSLOT_COUNT; i++)
        if (ks->k[i].present && ks->k[i].id == id) {
            k = &ks->k[i];
            break;
        }
    if (!k) {
        kind = CD_RX_UNKNOWN;
        rx->unknown++;
        goto done;
    }
    uint64_t s = 0;
    for (unsigned j = 3; j < CRYPTDATA_HDR; j++)
        s = s << 8 | frame[j];
    memcpy(ad, frame, CRYPTDATA_HDR);
    if (addr_len)
        memcpy(ad + CRYPTDATA_HDR, addr_ad, addr_len);
    size_t ctlen = len - CRYPTDATA_OVERHEAD;
    const uint8_t *tag = frame + len - CRYPTDATA_TAG;
    uint32_t c;
    int ok = -1;
    /* the chunk number is the nonce's counter: try each until the tag holds */
    for (c = 0; c < CRYPTDATA_CHUNKS_MAX && ok; c++) {
        rng_nonce(nonce, s, c);
        ok = crypt_open(pt, tag, k->key, nonce, ad, CRYPTDATA_HDR + addr_len,
                        frame + CRYPTDATA_HDR, ctlen);
    }
    c--;
    /* an authentic frame with a bad plaintext header only comes from a broken sender */
    if (ok || pt[0] == 0 || pt[2] == 0 || pt[2] > CRYPTDATA_CHUNKS_MAX || c >= pt[2]) {
        kind = CD_RX_BADTAG;
        rx->bad_tags++;
        goto wipe;
    }
    /* with a valid clock, a frame sent too long ago or too far ahead is old */
    uint32_t sent = (uint32_t)pt[3] << 24 | (uint32_t)pt[4] << 16 | (uint32_t)pt[5] << 8 | pt[6];
    if (rx->now_min && sent && ((uint64_t)sent + CRYPTDATA_OLD_MIN < rx->now_min ||
                                sent > (uint64_t)rx->now_min + CRYPTDATA_AHEAD_MIN)) {
        kind = CD_RX_REPLAY;
        rx->stale++;
        goto wipe;
    }
    struct cryptdata_window *w = &rx->win[k - ks->k];
    if (w->id != id) {
        memset(w, 0, sizeof *w);
        w->id = id;
    }
    unsigned i;
    for (i = 0; i < w->used && w->session[i] != s; i++)
        ;
    if (i < w->used && (w->chunks[i] >> c & 1u)) {
        kind = CD_RX_REPLAY;
        rx->replays++;
        goto wipe;
    }
    if (i < w->used) {
        w->chunks[i] |= 1u << c;
    } else {
        w->session[w->next] = s;
        w->chunks[w->next] = 1u << c;
        w->next = (uint8_t)((w->next + 1u) % CRYPTDATA_REPLAY);
        if (w->used < CRYPTDATA_REPLAY)
            w->used++;
    }
    kind = CD_RX_SEALED;
    out->slot = k->slot;
    out->own = rx->last_own = pt[0];
    out->target = pt[1];
    out->chunks = pt[2];
    out->chunk = (uint8_t)c;
    out->for_us = pt[1] == 0 || pt[1] == rx->own_id;
    out->session = s;
    out->len = (uint16_t)(ctlen - CRYPTDATA_PT_HDR);
    memcpy(out->pt, pt + CRYPTDATA_PT_HDR, out->len);
wipe:
    crypt_wipe(pt, sizeof pt);
done:
    out->kind = (uint8_t)kind;
    rx->last = (uint8_t)kind;
    return kind;
}

static void addr_ad(const struct ax25_addr *a, uint8_t *p)
{
    size_t n = strlen(a->call);
    for (size_t j = 0; j < 6; j++)
        p[j] = j < n ? (uint8_t)a->call[j] : (uint8_t)' ';
    p[6] = a->ssid & 0x0Fu;
}

void cryptdata_ax25_ad(const struct ax25_frame *f, uint8_t ad[CRYPTDATA_AD_ADDR])
{
    addr_ad(&f->dest, ad);
    addr_ad(&f->src, ad + 7);
    ad[14] = f->control;
    ad[15] = f->has_pid ? f->pid : 0;
}

int cryptdata_ax25_seal(struct ax25_frame *f, struct cryptdata_tx *tx, const struct cryptdata_key *k,
                        uint8_t own, uint8_t target, const uint8_t *pt, size_t len)
{
    uint8_t ad[CRYPTDATA_AD_ADDR];
    uint64_t s;
    if (!k || !k->present)
        return CD_ERR_KEY;
    if (own == 0)
        return CD_ERR_ARG;
    if (len > CRYPTDATA_PT_MAX)
        return CD_ERR_LEN;
    if (cryptdata_session(tx, &s) != CD_OK)
        return CD_ERR_RNG;
    cryptdata_ax25_ad(f, ad);
    int n = cryptdata_seal(f->info, sizeof f->info, k, s, 0, 1, own, target, tx->now_min, ad, sizeof ad, pt, len);
    if (n < 0)
        return n;
    f->info_len = (uint16_t)n;
    return CD_OK;
}

int cryptdata_aprs_seal(struct ax25_frame *f, const char *mycall, const char *path,
                        struct cryptdata_tx *tx, const struct cryptdata_key *k,
                        uint8_t own, uint8_t target, const uint8_t *pt, size_t len)
{
    uint8_t ad[CRYPTDATA_AD_ADDR], buf[CRYPTDATA_APRS_SEALED_MAX];
    const size_t pre = sizeof CRYPTDATA_APRS_PREFIX - 1;
    uint64_t s;
    if (!k || !k->present)
        return CD_ERR_KEY;
    if (own == 0)
        return CD_ERR_ARG;
    if (len > CRYPTDATA_APRS_PT_MAX)
        return CD_ERR_LEN;
    if (!ax25_ui(f, APRS_TOCALL, mycall, path, (const uint8_t *)"", 0))
        return CD_ERR_ARG;
    if (cryptdata_session(tx, &s) != CD_OK)
        return CD_ERR_RNG;
    cryptdata_ax25_ad(f, ad);
    int n = cryptdata_seal(buf, sizeof buf, k, s, 0, 1, own, target, tx->now_min, ad, sizeof ad, pt, len);
    if (n < 0)
        return n;
    memcpy(f->info, CRYPTDATA_APRS_PREFIX, pre);
    size_t m = cryptdata_b91_enc((char *)f->info + pre, sizeof f->info - pre, buf, (size_t)n);
    crypt_wipe(buf, sizeof buf);
    if (!m)
        return CD_ERR_LEN;
    f->info_len = (uint16_t)(pre + m);
    return CD_OK;
}

int cryptdata_chat_seal(struct ax25_frame *f, size_t nmax, const char *dest, const char *src,
                        const char *path, struct cryptdata_tx *tx, const struct cryptdata_key *k,
                        uint8_t own, uint8_t target, const char *text, size_t len)
{
    uint8_t ad[CRYPTDATA_AD_ADDR];
    uint64_t s;
    size_t chunks = len ? (len + CRYPTDATA_PT_MAX - 1) / CRYPTDATA_PT_MAX : 1;
    if (!k || !k->present)
        return CD_ERR_KEY;
    if (own == 0 || (len && !text))
        return CD_ERR_ARG;
    if (chunks > CRYPTDATA_CHUNKS_MAX || chunks > nmax)
        return CD_ERR_LEN;
    for (size_t i = 0; i < chunks; i++)
        if (!ax25_ui(&f[i], dest, src, path, (const uint8_t *)"", 0))
            return CD_ERR_ARG;
    if (cryptdata_session(tx, &s) != CD_OK)
        return CD_ERR_RNG;
    for (size_t i = 0; i < chunks; i++) {
        size_t off = i * CRYPTDATA_PT_MAX, n = len - off < CRYPTDATA_PT_MAX ? len - off : CRYPTDATA_PT_MAX;
        cryptdata_ax25_ad(&f[i], ad);
        int r = cryptdata_seal(f[i].info, sizeof f[i].info, k, s, (uint32_t)i, (uint8_t)chunks,
                               own, target, tx->now_min, ad, sizeof ad, (const uint8_t *)text + off, len ? n : 0);
        if (r < 0)
            return r;
        f[i].info_len = (uint16_t)r;
    }
    return (int)chunks;
}

int cryptdata_ax25_open(struct cryptdata_rx *rx, const struct cryptdata_keys *ks,
                        const struct ax25_frame *f, struct cryptdata_out *out)
{
    uint8_t ad[CRYPTDATA_AD_ADDR], buf[CRYPTDATA_FRAME_MAX];
    const size_t pre = sizeof CRYPTDATA_APRS_PREFIX - 1;
    cryptdata_ax25_ad(f, ad);
    if (f->info_len > pre && !memcmp(f->info, CRYPTDATA_APRS_PREFIX, pre)) {
        size_t n = cryptdata_b91_dec(buf, sizeof buf, (const char *)f->info + pre, f->info_len - pre);
        if (!n) {   /* our prefix with a broken body: as a failed tag */
            memset(out, 0, sizeof *out);
            rx->bad_tags++;
            rx->last = out->kind = CD_RX_BADTAG;
            return CD_RX_BADTAG;
        }
        return cryptdata_open(rx, ks, buf, n, ad, sizeof ad, out);
    }
    return cryptdata_open(rx, ks, f->info, f->info_len, ad, sizeof ad, out);
}

size_t cryptdata_msg_add(struct cryptdata_msg *m, const struct cryptdata_out *o, uint8_t *text, size_t max)
{
    if (o->kind != CD_RX_SEALED)
        return 0;
    if (!m->have || o->session != m->session || o->id != m->id) {
        crypt_wipe(m->buf, sizeof m->buf);   /* an unfinished message is dropped */
        m->session = o->session;
        m->id = o->id;
        m->own = o->own;
        m->target = o->target;
        m->chunks = o->chunks;
        m->have = 0;
    }
    if (o->chunks != m->chunks || o->chunk >= m->chunks || o->len > CRYPTDATA_PT_MAX)
        return 0;
    memcpy(m->buf[o->chunk], o->pt, o->len);
    m->len[o->chunk] = (uint8_t)o->len;
    m->have |= 1u << o->chunk;
    if (m->have != (1u << m->chunks) - 1u)
        return 0;
    size_t total = 0;
    for (unsigned i = 0; i < m->chunks; i++)
        total += m->len[i];
    if (total > max) {
        m->have = 0;
        crypt_wipe(m->buf, sizeof m->buf);
        return 0;
    }
    for (unsigned i = 0, off = 0; i < m->chunks; off += m->len[i], i++)
        memcpy(text + off, m->buf[i], m->len[i]);
    m->have = 0;
    crypt_wipe(m->buf, sizeof m->buf);
    return total;
}

size_t cryptdata_b91_enc(char *out, size_t max, const uint8_t *in, size_t len)
{
    size_t o = 0;
    for (size_t i = 0; i < len; i += 4) {
        size_t n = len - i < 4 ? len - i : 4, d = n == 4 ? 5 : n + 1;
        uint32_t v = 0;
        for (size_t j = 0; j < n; j++)
            v = v << 8 | in[i + j];
        if (o + d > max)
            return 0;
        for (size_t j = d; j-- > 0;) {
            out[o + j] = (char)(33 + v % 91u);
            v /= 91u;
        }
        o += d;
    }
    return o;
}

size_t cryptdata_b91_dec(uint8_t *out, size_t max, const char *in, size_t len)
{
    size_t o = 0;
    for (size_t i = 0; i < len;) {
        size_t d = len - i < 5 ? len - i : 5, n = d - 1;
        uint64_t v = 0;
        if (d < 2)
            return 0;
        for (size_t j = 0; j < d; j++) {
            unsigned c = (unsigned char)in[i + j];
            if (c < 33 || c > 123)
                return 0;
            v = v * 91u + (c - 33);
        }
        if (v >> (8 * n) || o + n > max)
            return 0;
        for (size_t j = n; j-- > 0;) {
            out[o + j] = (uint8_t)v;
            v >>= 8;
        }
        o += n;
        i += d;
    }
    return o;
}

/* ---- version 3: the ARQ's sealed messages ---- */

static void v3_ad(uint8_t ad[CRYPTDATA_V3_AD], const uint8_t hdr[CRYPTDATA_HDR], int last, const char *from, const char *to)
{
    memcpy(ad, hdr, CRYPTDATA_HDR);
    ad[CRYPTDATA_HDR] = last ? 1u : 0u;
    memset(ad + CRYPTDATA_HDR + 1, 0, 2u * CRYPTDATA_V3_CALL);
    for (unsigned w = 0; w < 2; w++) {
        const char *s = w ? to : from;
        for (unsigned i = 0; s && i < CRYPTDATA_V3_CALL && s[i]; i++)
            ad[CRYPTDATA_HDR + 1 + w * CRYPTDATA_V3_CALL + i] =
                (uint8_t)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    }
}

static uint64_t v3_session(const uint8_t hdr[CRYPTDATA_HDR])
{
    uint64_t s = 0;
    for (unsigned j = 3; j < CRYPTDATA_HDR; j++)
        s = s << 8 | hdr[j];
    return s;
}

void cryptdata_v3_header(uint8_t hdr[CRYPTDATA_HDR], const struct cryptdata_key *k, uint64_t session)
{
    hdr[0] = (uint8_t)(CRYPTDATA_V3 << 4 | (k->slot & 15u));
    hdr[1] = (uint8_t)(k->id >> 8);
    hdr[2] = (uint8_t)k->id;
    for (unsigned j = 0; j < 8; j++)
        hdr[3 + j] = (uint8_t)(session >> (56 - 8 * j));
}

int cryptdata_v3_seal_chunk(uint8_t *out, const struct cryptdata_key *k, const uint8_t hdr[CRYPTDATA_HDR],
                            uint32_t n, int last, const char *from, const char *to, const uint8_t *pt, size_t len)
{
    uint8_t ad[CRYPTDATA_V3_AD];
    if (!k || !k->present || (hdr[0] >> 4) != CRYPTDATA_V3)
        return CD_ERR_ARG;
    if (len > CRYPTDATA_V3_CHUNK || (!last && len != CRYPTDATA_V3_CHUNK))
        return CD_ERR_LEN;
    v3_ad(ad, hdr, last, from, to);
    cryptdata_aead(out, out + len, k->key, v3_session(hdr), n, ad, sizeof ad, pt, len);
    return (int)(len + CRYPTDATA_TAG);
}

int cryptdata_v3_open_chunk(uint8_t *out, const struct cryptdata_key *k, const uint8_t hdr[CRYPTDATA_HDR],
                            uint32_t n, int last, const char *from, const char *to, const uint8_t *in, size_t len)
{
    uint8_t ad[CRYPTDATA_V3_AD], nonce[12];
    if (len < CRYPTDATA_TAG || len - CRYPTDATA_TAG > CRYPTDATA_V3_CHUNK ||
        (!last && len - CRYPTDATA_TAG != CRYPTDATA_V3_CHUNK))
        return CD_ERR_LEN;
    v3_ad(ad, hdr, last, from, to);
    rng_nonce(nonce, v3_session(hdr), n);
    if (crypt_open(out, in + len - CRYPTDATA_TAG, k->key, nonce, ad, sizeof ad, in, len - CRYPTDATA_TAG)) {
        crypt_wipe(out, len - CRYPTDATA_TAG);
        return CD_ERR_AUTH;
    }
    return (int)(len - CRYPTDATA_TAG);
}

long cryptdata_v3_seal(uint8_t *out, size_t max, const struct cryptdata_key *k, uint64_t session,
                       const char *from, const char *to, const uint8_t *pt, size_t len)
{
    uint8_t hdr[CRYPTDATA_HDR];
    size_t o = 0, i = 0;
    uint32_t n = 0;
    if (!k || !k->present)
        return CD_ERR_KEY;
    if (max < CRYPTDATA_V3_SEALED(len))
        return CD_ERR_LEN;
    cryptdata_v3_header(hdr, k, session);
    do {
        size_t c = len - i > CRYPTDATA_V3_CHUNK ? CRYPTDATA_V3_CHUNK : len - i;
        int r = cryptdata_v3_seal_chunk(out + o, k, hdr, n++, i + c == len, from, to, pt + i, c);
        if (r < 0)
            return r;
        o += (size_t)r;
        i += c;
    } while (i < len);
    return (long)o;
}

long cryptdata_v3_open(uint8_t *out, size_t max, const struct cryptdata_keys *ks, const uint8_t hdr[CRYPTDATA_HDR],
                       const char *from, const char *to, const uint8_t *in, size_t len, uint16_t *id)
{
    const struct cryptdata_key *k = NULL;
    size_t o = 0, i = 0;
    uint32_t n = 0;
    uint16_t kid = (uint16_t)(hdr[1] << 8 | hdr[2]);
    if (id)
        *id = kid;
    if ((hdr[0] >> 4) != CRYPTDATA_V3)
        return CD_ERR_ARG;
    for (unsigned s = 0; s < KEYSLOT_COUNT; s++)
        if (ks->k[s].present && ks->k[s].id == kid) {
            k = &ks->k[s];
            break;
        }
    if (!k)
        return CD_ERR_KEY;
    do {
        size_t c = len - i > CRYPTDATA_V3_CHUNK + CRYPTDATA_TAG ? CRYPTDATA_V3_CHUNK + CRYPTDATA_TAG : len - i;
        if (c >= CRYPTDATA_TAG && o + c - CRYPTDATA_TAG > max) {
            crypt_wipe(out, o);             /* the chunks opened so far */
            return CD_ERR_LEN;
        }
        int r = cryptdata_v3_open_chunk(out + o, k, hdr, n++, i + c == len, from, to, in + i, c);
        if (r < 0) {
            crypt_wipe(out, o);
            return r;
        }
        o += (size_t)r;
        i += c;
    } while (i < len);
    return (long)o;
}
