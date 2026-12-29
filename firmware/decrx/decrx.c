/* NavTex, DSC and Feld Hell receive on the radio: see decrx.h */
#include <string.h>
#include "decrx.h"
#include "pktrx.h"
#include "bank2.h"   /* BANK2_CODE: decrx_feed, called by Pmr171Dec_Tick in the main loop only */
#ifdef PMR171_DEV_PEEK
#include "devpeek.h"
#endif

void decrx_ring_init(struct decrx_ring *r) { r->head = r->tail = 0; r->overruns = 0; }

bool decrx_ring_push(struct decrx_ring *r, const float *x, uint32_t n)
{
    const uint32_t h = r->head, t = r->tail;
    if (n > DECRX_RING_N - (h - t)) { r->overruns++; return false; }
    for (uint32_t i = 0; i < n; i++) r->buf[(h + i) & (DECRX_RING_N - 1u)] = x[i];
    r->head = h + n;
    return true;
}

uint32_t decrx_ring_pop(struct decrx_ring *r, float *out, uint32_t max)
{
    const uint32_t h = r->head, t = r->tail;
    uint32_t n = h - t;
    if (n > max) n = max;
    for (uint32_t i = 0; i < n; i++) out[i] = r->buf[(t + i) & (DECRX_RING_N - 1u)];
    r->tail = t + n;
    return n;
}

/* 0.5 sinc(k/2) under a Hamming window, k -9..9, scaled to a DC gain of 1 (even k but 0 are zero):
 * flat to 0.5 % up to 0.15 fs, under -50 dB from 0.375 fs */
static const float HB0 = 0.498634f, HB1 = 0.308634f, HB3 = -0.081476f, HB5 = 0.029212f, HB7 = -0.008508f, HB9 = 0.002822f;

size_t decrx_half_run(struct decrx_half *h, const float *x, size_t n, float *out)
{
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        memmove(h->z + 1, h->z, 18u * sizeof h->z[0]);
        h->z[0] = x[i];
        h->ph ^= 1u;
        if (h->ph) continue;
        const float *z = h->z;
        out[k++] = HB0 * z[9] + HB1 * (z[8] + z[10]) + HB3 * (z[6] + z[12]) + HB5 * (z[4] + z[14]) + HB7 * (z[2] + z[16]) + HB9 * (z[0] + z[18]);
    }
    return k;
}

static void rec_put(struct decrx *d, const struct decrx_rec *r)
{
    if ((uint8_t)(d->qh - d->qt) >= DECRX_Q) { d->qlost++; return; }
    d->q[d->qh % DECRX_Q] = *r;
    d->qh++;
}

void decrx_flush(struct decrx *d)
{
    if (d->cur.len) rec_put(d, &d->cur);
    d->cur.len = 0;
}

const struct decrx_rec *decrx_peek(const struct decrx *d) { return d->qh == d->qt ? NULL : &d->q[d->qt % DECRX_Q]; }
void decrx_pop(struct decrx *d) { if (d->qh != d->qt) d->qt++; }

static void text_char(struct decrx *d, uint8_t decoder, char c)
{
    if (d->cur.len && (d->cur.decoder != decoder || d->cur.kind != DECRX_K_TEXT)) decrx_flush(d);
    d->cur.decoder = decoder; d->cur.kind = DECRX_K_TEXT;
    d->cur.b[d->cur.len++] = (uint8_t)c;
    if (d->cur.len >= DECRX_TEXT_MAX || c == '\n' || c == '\r') decrx_flush(d);
    if (d->text) d->text(d->user, c);
}

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

void decrx_navtex_ev(void *user, enum navtex_ev ev, char c, const struct navtex_msg *m)
{
    struct decrx *d = user;
    if (ev == NAVTEX_CHAR) { text_char(d, DECRX_DEC_NAVTEX, c); return; }
    decrx_flush(d);
    struct decrx_rec r = { .decoder = DECRX_DEC_NAVTEX };
    if (ev == NAVTEX_MSG_START) {
        r.kind = DECRX_K_MSG_START; r.len = 3;
        r.b[0] = (uint8_t)m->station; r.b[1] = (uint8_t)m->subject;
        r.b[2] = (uint8_t)(int8_t)(m->number < 0 || m->number > 99 ? -1 : m->number);
    } else {
        r.kind = DECRX_K_MSG_END; r.len = 5;
        r.b[0] = m->complete ? 1u : 0u; put16(r.b + 1, m->chars); put16(r.b + 3, m->errors);
    }
    rec_put(d, &r);
}

/* a text field up to its NUL, the rest left zero */
static void field(uint8_t *p, const char *s, size_t n) { for (size_t i = 0; i < n && s[i]; i++) p[i] = (uint8_t)s[i]; }

void decrx_dsc_call(void *user, const struct dsc_call *c)
{
    struct decrx *d = user;
    decrx_flush(d);
    struct decrx_rec r = { .decoder = DECRX_DEC_DSC, .kind = DECRX_K_DSC_CALL };
    char line[DECRX_DSC_TEXT + 1];
    size_t n = dsc_call_text(c, line, sizeof line);
    if (n > DECRX_DSC_TEXT) n = DECRX_DSC_TEXT;
    uint8_t *p = r.b;
    *p++ = (uint8_t)n;
    memcpy(p, line, n); p += n;
    const uint8_t f[8] = { c->fmt, c->category, c->tc1, c->tc2, c->eos, c->nature, c->subseq, c->vhf ? 1u : 0u };
    memcpy(p, f, 8); p += 8;
    memset(p, 0, 34);
    field(p, c->to, 10); p += 10;
    field(p, c->from, 10); p += 10;
    field(p, c->pos, 10); p += 10;
    field(p, c->utc, 4); p += 4;
    const uint8_t ni = c->ninfo > DSC_MAXINFO ? DSC_MAXINFO : c->ninfo;
    *p++ = ni;
    memcpy(p, c->info, ni); p += ni;
    r.len = (uint16_t)(p - r.b);
    rec_put(d, &r);
    if (d->text) {
        d->text(d->user, '\n');
        for (size_t i = 0; i < n; i++) d->text(d->user, line[i]);
        d->text(d->user, '\n');
    }
}

void decrx_hell_col(void *user, uint32_t col, const uint8_t px[HELL_ROWS])
{
    struct decrx *d = user;
    if (d->cur.len && (d->cur.kind != DECRX_K_HELL || d->cur.len >= DECRX_HELL_REC
                       || col != (d->cur.b[0] | (uint32_t)d->cur.b[1] << 8 | (uint32_t)d->cur.b[2] << 16 | (uint32_t)d->cur.b[3] << 24)
                                 + (d->cur.len - 4u) / HELL_ROWS))
        decrx_flush(d);
    if (!d->cur.len) {
        d->cur.decoder = DECRX_DEC_HELL; d->cur.kind = DECRX_K_HELL; d->cur.len = 4;
        d->cur.b[0] = (uint8_t)col; d->cur.b[1] = (uint8_t)(col >> 8); d->cur.b[2] = (uint8_t)(col >> 16); d->cur.b[3] = (uint8_t)(col >> 24);
    }
    memcpy(d->cur.b + d->cur.len, px, HELL_ROWS);
    d->cur.len += HELL_ROWS;
    if (d->cur.len >= DECRX_HELL_REC) decrx_flush(d);
}

uint32_t decrx_rate_ok(uint8_t mode, uint32_t tap_rate)
{
    if (mode == DECRX_DSC_VHF) return tap_rate == DECRX_FS_VHF ? 1u : 0u;
    if (mode < DECRX_NAVTEX || mode > DECRX_WEFAX) return 0;
    for (uint32_t s = 0, r = DECRX_FS_SSB; s <= 2u; s++, r *= 2u)
        if (tap_rate == r) return s + 1u;
    return 0;
}

bool decrx_open(struct decrx *d, uint8_t mode, uint32_t tap_rate, decrx_text_cb text, void *user)
{
    memset(d, 0, sizeof *d);
    const uint32_t ok = decrx_rate_ok(mode, tap_rate);
    if (!ok || mode == DECRX_SSTV || mode == DECRX_WEFAX) return false;   /* decrx_open_sstv, _wefax, with their RAM */
    d->mode = mode; d->rate = tap_rate; d->stages = (uint8_t)(ok - 1u);
    d->fs = mode == DECRX_DSC_VHF ? DECRX_FS_VHF : DECRX_FS_SSB;
    d->text = text; d->user = user;
    switch (mode) {
    case DECRX_NAVTEX: { struct navtex_cfg c; navtex_cfg_default(&c, (float)d->fs); return navtex_init(&d->u.nav, &c, decrx_navtex_ev, d); }
    case DECRX_DSC_HF: { struct dsc_cfg c; dsc_cfg_hf(&c, (float)d->fs); return dsc_init(&d->u.dsc, &c, decrx_dsc_call, d); }
    case DECRX_DSC_VHF: { struct dsc_cfg c; dsc_cfg_vhf(&c, (float)d->fs); return dsc_init(&d->u.dsc, &c, decrx_dsc_call, d); }
    case DECRX_APRS: { struct afsk_cfg c; afsk_cfg_bell202(&c, (float)d->fs);
        const unsigned k = afsk_demod_packet(&d->u.pkt.m, &d->u.pkt.f, &c);
        hdlc_multi_init(&d->u.pkt.h, k, (uint32_t)(HDLC_MULTI_BITS * c.fs / c.baud), decrx_packet_frame, d);
        return k > 0u; }
    default: { struct hell_cfg c; hell_cfg_default(&c, (float)d->fs); return hell_rx_init(&d->u.hell, &c, NULL, 0, decrx_hell_col, d); }
    }
}

bool decrx_open_sstv(struct decrx *d, uint32_t tap_rate, struct sstv_rx *rx, sstv_row_cb row, void *user)
{
    memset(d, 0, sizeof *d);
    const uint32_t ok = decrx_rate_ok(DECRX_SSTV, tap_rate);
    if (!ok || !rx) return false;
    d->mode = DECRX_SSTV; d->rate = tap_rate; d->stages = (uint8_t)(ok - 1u); d->fs = DECRX_FS_SSB;
    d->sstv = rx;
    return sstv_rx_init(rx, (float)d->fs, row, user);
}

bool decrx_open_wefax(struct decrx *d, uint32_t tap_rate, struct wefax_rx *rx, uint16_t lpm, uint16_t width,
                      wefax_row_cb row, void *user)
{
    memset(d, 0, sizeof *d);
    const uint32_t ok = decrx_rate_ok(DECRX_WEFAX, tap_rate);
    if (!ok || !rx) return false;
    d->mode = DECRX_WEFAX; d->rate = tap_rate; d->stages = (uint8_t)(ok - 1u); d->fs = DECRX_FS_SSB;
    d->wefax = rx;
    return wefax_rx_init(rx, (float)d->fs, lpm, width, row, user);
}

BANK2_CODE void decrx_feed(struct decrx *d, const float *x, size_t n)
{
    float a[128], b[64];
    while (n) {
        size_t k = n > 128u ? 128u : n, m = k;
        const float *y = x;
        if (d->stages >= 1u) { m = decrx_half_run(&d->h[0], x, k, a); y = a; }
        if (d->stages >= 2u) { m = decrx_half_run(&d->h[1], a, m, b); y = b; }
        x += k; n -= k;
        if (!m) continue;
        switch (d->mode) {
        case DECRX_NAVTEX: navtex_feed(&d->u.nav, y, m); break;
        case DECRX_DSC_HF: case DECRX_DSC_VHF: dsc_feed(&d->u.dsc, y, m); break;
        case DECRX_HELL: hell_rx_feed(&d->u.hell, y, m); break;
        case DECRX_SSTV: sstv_rx_feed(d->sstv, y, m); break;
        case DECRX_WEFAX: wefax_rx_feed(d->wefax, y, m); break;
        case DECRX_APRS:
            for (size_t i = 0; i < m; i++) {
                int bits[AFSK_SLICERS_MAX];
                afsk_demod_feed_n(&d->u.pkt.m, y[i], bits);
                hdlc_multi_feed(&d->u.pkt.h, bits);
            }
            break;
        default: return;
        }
    }
}

bool decrx_packet_locked(const struct decrx *d) { return d->mode == DECRX_APRS && afsk_demod_dcd(&d->u.pkt.m); }

static void put(char *out, size_t *n, size_t max, const char *s)
{
    for (; *s && *n + 1u < max; s++) out[(*n)++] = *s;
}

size_t decrx_aprs_line(const struct ax25_frame *f, char *out, size_t max)
{
    if (!max) return 0;
    char a[12], path[AX25_DIGI_MAX * 11u + 1u];
    size_t n = 0;
    ax25_addr_format(&f->src, a, sizeof a); put(out, &n, max, a);
    put(out, &n, max, ">");
    ax25_addr_format(&f->dest, a, sizeof a); put(out, &n, max, a);
    if (f->ndigi) { ax25_path_format(f, path, sizeof path); put(out, &n, max, ","); put(out, &n, max, path); }
    put(out, &n, max, ":");
    for (size_t i = 0; i < f->info_len && n + 1u < max; i++) {
        const uint8_t c = f->info[i];
        out[n++] = c >= 0x20u && c < 0x7Fu ? (char)c : '.';
    }
    out[n] = '\0';
    return n;
}

/* a good frame: one PACKET record, and its line to the screen (not a DECODE text record) */
void decrx_packet_frame(void *user, const uint8_t *frame, size_t len)
{
    decrx_packet_rx(user, frame, len, 0u);
}

void decrx_packet_rx(void *user, const uint8_t *frame, size_t len, unsigned flags)
{
    struct decrx *d = user;
    static struct ax25_frame f;         /* 352 bytes: off the main loop's stack */
#ifdef PMR171_DEV_PEEK
    DPK_NO(f);                          /* as every static ax25_frame, though this one is as heard */
#endif
    if (len > AX25_FRAME_MAX || !ax25_decode(frame, len, &f)) return;
    decrx_flush(d);
    d->cur.decoder = (uint8_t)DECRX_DEC_PACKET; d->cur.kind = 0;
    d->cur.b[0] = 0;                    /* port 0 (RF), heard */
    d->cur.b[1] = (flags & PK_RX_LOW_FEC) ? (uint8_t)DECRX_PKT_LOW_FEC : 0u;
    memcpy(d->cur.b + 2, frame, len);
    d->cur.len = (uint16_t)(2u + len);
    decrx_flush(d);
    if (!d->text) return;
    char line[DECRX_APRS_LINE + 1u];
    size_t n = 0;
    if (flags & PK_RX_LOW_FEC) put(line, &n, sizeof line, "[low FEC] ");   /* no CRC: may be wrong */
    n += decrx_aprs_line(&f, line + n, sizeof line - n);
    for (size_t i = 0; i < n; i++) d->text(d->user, line[i]);
    d->text(d->user, '\n');
}
