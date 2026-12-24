/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: HDLC and AX.25 (ax25.h).
 */
#include <string.h>
#include "ax25.h"

uint16_t ax25_crc(const uint8_t *p, size_t n)
{
    uint16_t c = 0xFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int b = 0; b < 8; b++) c = (c & 1u) ? (uint16_t)((c >> 1) ^ 0x8408u) : (uint16_t)(c >> 1);
    }
    return (uint16_t)(c ^ 0xFFFFu);
}

void hdlc_rx_init(struct hdlc_rx *h)
{
    memset(h, 0, sizeof *h);
}

static void rx_end(struct hdlc_rx *h, hdlc_frame_cb cb, void *ctx)
{
    /* the flag's leading 0 and six 1s went in as data: 7 spare bits when aligned */
    if (!h->in_frame || h->nbits != 7u || h->len < AX25_FRAME_MIN + 2u) return;
    size_t n = h->len - 2u;
    uint16_t fcs = (uint16_t)(h->buf[n] | (h->buf[n + 1] << 8));
    if (ax25_crc(h->buf, n) != fcs) { h->bad_fcs++; return; }
    h->frames++;
    if (cb) cb(ctx, h->buf, n);
}

static void rx_push(struct hdlc_rx *h, unsigned b)
{
    if (!h->in_frame) return;
    h->byte = (uint8_t)((h->byte >> 1) | (b << 7));
    if (++h->nbits == 8u) {
        if (h->len < HDLC_RX_MAX) h->buf[h->len++] = h->byte;
        else h->in_frame = false;                       /* too long: wait for a flag */
        h->nbits = 0;
    }
}

void hdlc_rx_bit(struct hdlc_rx *h, int bit, hdlc_frame_cb cb, void *ctx)
{
    if (bit) {
        if (++h->ones >= 7u) { h->in_frame = false; h->ones = 7u; return; }   /* abort or idle */
        rx_push(h, 1u);
        return;
    }
    if (h->ones == 6u) {                                /* a flag ends one frame and opens the next */
        rx_end(h, cb, ctx);
        h->in_frame = true; h->len = 0; h->nbits = 0; h->ones = 0;
        return;
    }
    if (h->ones == 5u) { h->ones = 0; return; }        /* a stuffed 0 */
    h->ones = 0;
    rx_push(h, 0u);
}

struct bitw { uint8_t *p; size_t max, n; uint8_t level; unsigned ones; bool ok; };

static void put_level(struct bitw *w, unsigned bit)
{
    if (!bit) w->level ^= 1u;                           /* NRZI: a 0 is a change */
    if (w->n >= w->max) { w->ok = false; return; }
    uint8_t m = (uint8_t)(1u << (w->n & 7u));
    if (w->level) w->p[w->n >> 3] |= m; else w->p[w->n >> 3] &= (uint8_t)~m;
    w->n++;
}

static void put_flag(struct bitw *w)
{
    for (unsigned i = 0; i < 8u; i++) put_level(w, (0x7Eu >> i) & 1u);
    w->ones = 0;
}

static void put_byte(struct bitw *w, uint8_t b)
{
    for (unsigned i = 0; i < 8u; i++) {
        unsigned bit = (b >> i) & 1u;
        put_level(w, bit);
        if (!bit) { w->ones = 0; continue; }
        if (++w->ones == 5u) { put_level(w, 0u); w->ones = 0; }
    }
}

size_t hdlc_tx_build(const uint8_t *frame, size_t len, unsigned pre, unsigned tail,
                     uint8_t *levels, size_t max_bits)
{
    struct bitw w = { levels, max_bits, 0, 0, 0, true };
    uint16_t fcs = ax25_crc(frame, len);
    if (pre < 1u) pre = 1u;
    if (tail < 1u) tail = 1u;
    for (unsigned i = 0; i < pre; i++) put_flag(&w);
    for (size_t i = 0; i < len; i++) put_byte(&w, frame[i]);
    put_byte(&w, (uint8_t)(fcs & 0xFFu));
    put_byte(&w, (uint8_t)(fcs >> 8));
    for (unsigned i = 0; i < tail; i++) put_flag(&w);
    return w.ok ? w.n : 0;
}

static bool call_char(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool ax25_addr_parse(const char *s, size_t n, struct ax25_addr *a)
{
    memset(a, 0, sizeof *a);
    if (n && s[n - 1] == '*') { a->bit7 = true; n--; }
    size_t i = 0;
    while (i < n && s[i] != '-') {
        if (i >= AX25_CALL_MAX || !call_char(s[i])) return false;
        a->call[i] = s[i];
        i++;
    }
    if (i == 0) return false;
    if (i == n) return true;
    i++;                                                /* the '-' */
    if (i == n || n - i > 2u) return false;
    unsigned v = 0;
    for (; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10u + (unsigned)(s[i] - '0');
    }
    if (v > 15u) return false;
    a->ssid = (uint8_t)v;
    return true;
}

size_t ax25_addr_format(const struct ax25_addr *a, char *out, size_t max)
{
    size_t n = strlen(a->call), need = n + (a->ssid ? (a->ssid > 9 ? 3u : 2u) : 0u);
    if (need + 1u > max) { if (max) out[0] = 0; return 0; }
    memcpy(out, a->call, n);
    if (a->ssid) {
        out[n++] = '-';
        if (a->ssid > 9) out[n++] = '1';
        out[n++] = (char)('0' + a->ssid % 10u);
    }
    out[n] = 0;
    return n;
}

size_t ax25_path_format(const struct ax25_frame *f, char *out, size_t max)
{
    size_t k = 0;
    if (max) out[0] = 0;
    for (unsigned i = 0; i < f->ndigi; i++) {
        char t[12];
        size_t n = ax25_addr_format(&f->digi[i], t, sizeof t);
        if (f->digi[i].bit7) t[n++] = '*';
        if (k + n + (i ? 1u : 0u) + 1u > max) break;
        if (i) out[k++] = ',';
        memcpy(out + k, t, n);
        k += n;
        out[k] = 0;
    }
    return k;
}

bool ax25_ui(struct ax25_frame *f, const char *dest, const char *src, const char *path,
             const uint8_t *info, size_t info_len)
{
    memset(f, 0, sizeof *f);
    if (info_len > AX25_INFO_MAX) return false;
    if (!ax25_addr_parse(dest, strlen(dest), &f->dest) || !ax25_addr_parse(src, strlen(src), &f->src))
        return false;
    f->dest.bit7 = true;                                /* a command (AX.25 2.x) */
    f->src.bit7 = false;
    while (path && *path) {
        const char *e = strchr(path, ',');
        size_t n = e ? (size_t)(e - path) : strlen(path);
        if (f->ndigi >= AX25_DIGI_MAX || !ax25_addr_parse(path, n, &f->digi[f->ndigi])) return false;
        f->ndigi++;
        path = e ? e + 1 : NULL;
    }
    f->control = AX25_CTL_UI;
    f->pid = AX25_PID_NONE;
    f->has_pid = true;
    f->info_len = (uint16_t)info_len;
    if (info_len) memcpy(f->info, info, info_len);
    return true;
}

static void put_addr(uint8_t *o, const struct ax25_addr *a, bool last)
{
    size_t i = 0;
    for (; i < AX25_CALL_MAX && a->call[i]; i++) o[i] = (uint8_t)(a->call[i] << 1);
    for (; i < AX25_CALL_MAX; i++) o[i] = (uint8_t)(' ' << 1);
    o[6] = (uint8_t)(0x60u | ((a->ssid & 15u) << 1) | (a->bit7 ? 0x80u : 0u) | (last ? 1u : 0u));
}

static bool addr_ok(const struct ax25_addr *a)
{
    size_t n = strlen(a->call);
    if (n == 0 || n > AX25_CALL_MAX || a->ssid > 15u) return false;
    for (size_t i = 0; i < n; i++) if (!call_char(a->call[i])) return false;
    return true;
}

size_t ax25_encode(const struct ax25_frame *f, uint8_t *out, size_t max)
{
    if (f->ndigi > AX25_DIGI_MAX || f->info_len > AX25_INFO_MAX) return 0;
    size_t need = 7u * (2u + f->ndigi) + 1u + (f->has_pid ? 1u : 0u) + f->info_len;
    if (need > max || !addr_ok(&f->dest) || !addr_ok(&f->src)) return 0;
    for (unsigned i = 0; i < f->ndigi; i++) if (!addr_ok(&f->digi[i])) return 0;
    put_addr(out, &f->dest, false);
    put_addr(out + 7, &f->src, f->ndigi == 0);
    for (unsigned i = 0; i < f->ndigi; i++) put_addr(out + 14 + 7 * i, &f->digi[i], i + 1u == f->ndigi);
    size_t k = 7u * (2u + f->ndigi);
    out[k++] = f->control;
    if (f->has_pid) out[k++] = f->pid;
    memcpy(out + k, f->info, f->info_len);
    return k + f->info_len;
}

static bool get_addr(const uint8_t *p, struct ax25_addr *a)
{
    memset(a, 0, sizeof *a);
    size_t i = 0;
    for (; i < AX25_CALL_MAX; i++) {
        if (p[i] & 1u) return false;                    /* the extension bit belongs on byte 7 */
        char c = (char)(p[i] >> 1);
        if (c == ' ') break;
        if (!call_char(c)) return false;
        a->call[i] = c;
    }
    if (i == 0) return false;
    for (; i < AX25_CALL_MAX; i++) if (p[i] != (uint8_t)(' ' << 1)) return false;   /* spaces pad the end */
    a->ssid = (uint8_t)((p[6] >> 1) & 15u);
    a->bit7 = (p[6] & 0x80u) != 0;
    return true;
}

size_t ax25_addr_len(const uint8_t *p, size_t n)
{
    size_t na = 0;
    while (1) {                                         /* address groups until the extension bit */
        if (7u * (na + 1u) > n || na >= 2u + AX25_DIGI_MAX) return 0;
        if (p[7u * na + 6u] & 1u) { na++; break; }
        na++;
    }
    if (na < 2u || 7u * na + 1u > n) return 0;
    struct ax25_addr a;
    for (size_t i = 0; i < na; i++) if (!get_addr(p + 7u * i, &a)) return 0;
    return 7u * na;
}

bool ax25_decode(const uint8_t *p, size_t n, struct ax25_frame *f)
{
    memset(f, 0, sizeof *f);
    size_t na = ax25_addr_len(p, n) / 7u;
    if (!na) return false;
    if (!get_addr(p, &f->dest) || !get_addr(p + 7, &f->src)) return false;
    for (size_t i = 2; i < na; i++) if (!get_addr(p + 7u * i, &f->digi[i - 2u])) return false;
    f->ndigi = (uint8_t)(na - 2u);
    size_t k = 7u * na;
    f->control = p[k++];
    f->has_pid = (f->control & 1u) == 0 || (f->control & 0xEFu) == AX25_CTL_UI;   /* I or UI */
    if (f->has_pid) {
        if (k >= n) return false;
        f->pid = p[k++];
    }
    if (n - k > AX25_INFO_MAX) return false;
    f->info_len = (uint16_t)(n - k);
    memcpy(f->info, p + k, f->info_len);
    return true;
}

static void multi_frame(void *ctx, const uint8_t *p, size_t n)
{
    struct hdlc_multi *m = ctx;
    uint16_t c = ax25_crc(p, n);
    if (m->seen && c == m->last_crc && n == m->last_len && m->now - m->last_at <= m->window) {
        m->dups++;
        return;
    }
    m->seen = true; m->last_crc = c; m->last_len = (uint16_t)n; m->last_at = m->now;
    m->cb(m->ctx, p, n);
}

void hdlc_multi_init(struct hdlc_multi *m, unsigned n, uint32_t window, hdlc_frame_cb cb, void *ctx)
{
    memset(m, 0, sizeof *m);
    m->n = (uint8_t)(n < 1u ? 1u : n > HDLC_MULTI_MAX ? HDLC_MULTI_MAX : n);
    for (unsigned k = 0; k < HDLC_MULTI_MAX; k++) hdlc_rx_init(&m->h[k]);
    m->window = window; m->cb = cb; m->ctx = ctx;
}

void hdlc_multi_feed(struct hdlc_multi *m, const int *bits)
{
    m->now++;
    for (unsigned k = 0; k < m->n; k++)
        if (bits[k] >= 0) hdlc_rx_bit(&m->h[k], bits[k], multi_frame, m);
}
