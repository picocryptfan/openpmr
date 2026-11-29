/* SPDX-License-Identifier: GPL-3.0-or-later
 * The open protocol's codec (docs/protocol.md). See oproto.h.
 */
#include <string.h>
#include "oproto.h"

uint16_t oproto_crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFu;
    while (n--) {
        crc ^= (uint16_t)(*p++ << 8);
        for (int i = 0; i < 8; i++)
            crc = (uint16_t)((crc & 0x8000u) ? (((unsigned)crc << 1) ^ 0x1021u) : ((unsigned)crc << 1));
    }
    return crc;
}

/* ---- payloads ---- */

struct wr { uint8_t *p; size_t cap, n; int bad; };
static void w8(struct wr *w, uint32_t v) { if (w->n + 1 > w->cap) { w->bad = 1; return; } w->p[w->n++] = (uint8_t)v; }
static void w16(struct wr *w, uint32_t v) { w8(w, v & 0xFFu); w8(w, (v >> 8) & 0xFFu); }
static void w32(struct wr *w, uint32_t v) { w16(w, v & 0xFFFFu); w16(w, v >> 16); }
static void wbytes(struct wr *w, const uint8_t *b, size_t n)
{
    if (n && !b) { w->bad = 1; return; }
    if (w->n + n > w->cap) { w->bad = 1; return; }
    if (n) memcpy(w->p + w->n, b, n);
    w->n += n;
}

struct rd { const uint8_t *p; size_t n, i; int bad; };
static uint8_t r8(struct rd *r) { if (r->i + 1 > r->n) { r->bad = 1; return 0; } return r->p[r->i++]; }
static uint16_t r16(struct rd *r) { uint16_t a = r8(r); uint16_t b = r8(r); return (uint16_t)(a | (b << 8)); }
static uint32_t r32(struct rd *r) { uint32_t a = r16(r); uint32_t b = r16(r); return a | (b << 16); }
static const uint8_t *rbytes(struct rd *r, size_t n)
{
    if (r->i + n > r->n) { r->bad = 1; return NULL; }
    const uint8_t *q = r->p + r->i;
    r->i += n;
    return q;
}
static const uint8_t *rrest(struct rd *r, uint16_t *len)
{
    *len = (uint16_t)(r->n - r->i);
    return rbytes(r, *len);
}

int oproto_msg_encode(const struct oproto_msg *m, uint8_t *p, size_t cap)
{
    struct wr w = { p, cap, 0, 0 };
    switch (m->type) {
    case OP_HELLO:
        if (m->u.hello.name_len > OPROTO_NAME_MAX) return -1;
        w8(&w, m->u.hello.major); w8(&w, m->u.hello.minor); w16(&w, m->u.hello.max_payload);
        w8(&w, m->u.hello.name_len); wbytes(&w, m->u.hello.name, m->u.hello.name_len);
        break;
    case OP_HELLO_ACK:
        w8(&w, m->u.hello_ack.major); w8(&w, m->u.hello_ack.minor); w16(&w, m->u.hello_ack.max_payload);
        w8(&w, m->u.hello_ack.model); w8(&w, m->u.hello_ack.variant); w32(&w, m->u.hello_ack.caps);
        w8(&w, m->u.hello_ack.access);
        break;
    case OP_BYE: case OP_STATE_GET:
        break;
    case OP_PING: case OP_PONG:
        w32(&w, m->u.ping.token);
        break;
    case OP_ERROR:
        w8(&w, m->u.error.code); w8(&w, m->u.error.about_type); w8(&w, m->u.error.about_seq); w8(&w, m->u.error.detail);
        break;
    case OP_CONTROL:
        w8(&w, m->u.control.want);
        break;
    case OP_ACCESS:
        w8(&w, m->u.access.access); w8(&w, m->u.access.reason);
        break;
    case OP_STATE:
        w32(&w, m->u.state.rx_hz); w32(&w, m->u.state.tx_hz); w8(&w, m->u.state.mode); w8(&w, m->u.state.flags);
        w16(&w, m->u.state.filter_hz); w16(&w, m->u.state.power_dw);
        break;
    case OP_STATE_SET: {
        uint8_t k = m->u.state_set.mask;
        const struct oproto_state *v = &m->u.state_set.v;
        if (k & ~OPROTO_SET_ALL) return -1;
        w8(&w, k);
        if (k & OPROTO_SET_RX) w32(&w, v->rx_hz);
        if (k & OPROTO_SET_TX) w32(&w, v->tx_hz);
        if (k & OPROTO_SET_MODE) w8(&w, v->mode);
        if (k & OPROTO_SET_FILTER) w16(&w, v->filter_hz);
        if (k & OPROTO_SET_POWER) w16(&w, v->power_dw);
        break;
    }
    case OP_METERS:
        w16(&w, (uint16_t)m->u.meters.signal_dbm_x10); w16(&w, m->u.meters.fwd_dw); w16(&w, m->u.meters.swr_x100);
        w16(&w, m->u.meters.battery_mv); w16(&w, (uint16_t)m->u.meters.pa_temp_x10);
        break;
    case OP_SUBSCRIBE: case OP_SUBSCRIBED:
        w8(&w, m->u.sub.stream); w8(&w, m->u.sub.rate); w16(&w, m->u.sub.points);
        break;
    case OP_PTT:
        w8(&w, m->u.ptt.on);
        break;
    case OP_PTT_STATE:
        w8(&w, m->u.ptt_state.on); w8(&w, m->u.ptt_state.reason); w8(&w, m->u.ptt_state.txcheck);
        break;
    case OP_SPECTRUM:
        if (m->u.spectrum.count > OPROTO_SRC_POINTS) return -1;
        w16(&w, m->u.spectrum.frame); w32(&w, m->u.spectrum.centre_hz); w32(&w, m->u.spectrum.span_hz);
        w16(&w, (uint16_t)m->u.spectrum.floor_dbm_x10); w8(&w, m->u.spectrum.step_x10);
        w16(&w, m->u.spectrum.count); wbytes(&w, m->u.spectrum.points, m->u.spectrum.count);
        break;
    case OP_TEXT: case OP_TEXT_SEND:
        w8(&w, m->u.text.source); w8(&w, m->u.text.flags); wbytes(&w, m->u.text.text, m->u.text.len);
        break;
    case OP_MEM_GET:
        w16(&w, m->u.mem_get.index);
        break;
    case OP_MEM: case OP_MEM_SET:
        if (m->u.mem.name_len > OPROTO_MEM_NAME_MAX) return -1;
        w16(&w, m->u.mem.index); w8(&w, m->u.mem.flags); w32(&w, m->u.mem.rx_hz); w32(&w, m->u.mem.tx_hz);
        w8(&w, m->u.mem.mode); w16(&w, m->u.mem.tone_dhz); w8(&w, m->u.mem.name_len);
        wbytes(&w, m->u.mem.name, m->u.mem.name_len);
        break;
    case OP_LOG_GET:
        w32(&w, m->u.log_get.first); w16(&w, m->u.log_get.count);
        break;
    case OP_LOG_REC:
        w32(&w, m->u.log_rec.number); wbytes(&w, m->u.log_rec.adif, m->u.log_rec.len);
        break;
    case OP_LOG_END:
        w32(&w, m->u.log_end.next);
        break;
    case OP_LOG_ADD:
        wbytes(&w, m->u.log_rec.adif, m->u.log_rec.len);
        break;
    case OP_AUDIO:
        w16(&w, m->u.audio.counter); w8(&w, m->u.audio.format); wbytes(&w, m->u.audio.samples, m->u.audio.len);
        break;
    default:
        return -1;
    }
    return w.bad ? -1 : (int)w.n;
}

#define FIXED_OK() do { if (r.bad) return OPE_BAD_LENGTH; } while (0)

/* Value checks only on what a client sends: what a radio sends may grow in a minor version. */
int oproto_msg_decode(uint8_t type, const uint8_t *p, size_t n, struct oproto_msg *m)
{
    struct rd r = { p, n, 0, 0 };
    memset(m, 0, sizeof *m);
    m->type = type;
    switch (type) {
    case OP_HELLO:
        m->u.hello.major = r8(&r); m->u.hello.minor = r8(&r); m->u.hello.max_payload = r16(&r);
        m->u.hello.name_len = r8(&r);
        FIXED_OK();
        if (m->u.hello.name_len > OPROTO_NAME_MAX || m->u.hello.max_payload < OPROTO_CLIENT_MIN) return OPE_BAD_VALUE;
        m->u.hello.name = rbytes(&r, m->u.hello.name_len);
        break;
    case OP_HELLO_ACK:
        m->u.hello_ack.major = r8(&r); m->u.hello_ack.minor = r8(&r); m->u.hello_ack.max_payload = r16(&r);
        m->u.hello_ack.model = r8(&r); m->u.hello_ack.variant = r8(&r); m->u.hello_ack.caps = r32(&r);
        m->u.hello_ack.access = r8(&r);
        break;
    case OP_BYE: case OP_STATE_GET:
        break;
    case OP_PING: case OP_PONG:
        m->u.ping.token = r32(&r);
        break;
    case OP_ERROR:
        m->u.error.code = r8(&r); m->u.error.about_type = r8(&r); m->u.error.about_seq = r8(&r); m->u.error.detail = r8(&r);
        break;
    case OP_CONTROL:
        m->u.control.want = r8(&r);
        FIXED_OK();
        if (m->u.control.want > 1) return OPE_BAD_VALUE;
        break;
    case OP_ACCESS:
        m->u.access.access = r8(&r); m->u.access.reason = r8(&r);
        break;
    case OP_STATE:
        m->u.state.rx_hz = r32(&r); m->u.state.tx_hz = r32(&r); m->u.state.mode = r8(&r); m->u.state.flags = r8(&r);
        m->u.state.filter_hz = r16(&r); m->u.state.power_dw = r16(&r);
        break;
    case OP_STATE_SET: {
        struct oproto_state *v = &m->u.state_set.v;
        uint8_t k = m->u.state_set.mask = r8(&r);
        FIXED_OK();
        if (k & ~OPROTO_SET_ALL) return OPE_BAD_VALUE;
        if (k & OPROTO_SET_RX) v->rx_hz = r32(&r);
        if (k & OPROTO_SET_TX) v->tx_hz = r32(&r);
        if (k & OPROTO_SET_MODE) v->mode = r8(&r);
        if (k & OPROTO_SET_FILTER) v->filter_hz = r16(&r);
        if (k & OPROTO_SET_POWER) v->power_dw = r16(&r);
        FIXED_OK();
        if ((k & OPROTO_SET_MODE) && v->mode > OPROTO_MODE_MAX) return OPE_BAD_VALUE;
        break;
    }
    case OP_METERS:
        m->u.meters.signal_dbm_x10 = (int16_t)r16(&r); m->u.meters.fwd_dw = r16(&r); m->u.meters.swr_x100 = r16(&r);
        m->u.meters.battery_mv = r16(&r); m->u.meters.pa_temp_x10 = (int16_t)r16(&r);
        break;
    case OP_SUBSCRIBE: case OP_SUBSCRIBED:
        m->u.sub.stream = r8(&r); m->u.sub.rate = r8(&r); m->u.sub.points = r16(&r);
        FIXED_OK();
        if (type == OP_SUBSCRIBE && (m->u.sub.stream < OPS_STATE || m->u.sub.stream > OPS_AUDIO)) return OPE_BAD_VALUE;
        break;
    case OP_PTT:
        m->u.ptt.on = r8(&r);
        FIXED_OK();
        if (m->u.ptt.on > 1) return OPE_BAD_VALUE;
        break;
    case OP_PTT_STATE:
        m->u.ptt_state.on = r8(&r); m->u.ptt_state.reason = r8(&r); m->u.ptt_state.txcheck = r8(&r);
        break;
    case OP_SPECTRUM:
        m->u.spectrum.frame = r16(&r); m->u.spectrum.centre_hz = r32(&r); m->u.spectrum.span_hz = r32(&r);
        m->u.spectrum.floor_dbm_x10 = (int16_t)r16(&r); m->u.spectrum.step_x10 = r8(&r); m->u.spectrum.count = r16(&r);
        FIXED_OK();
        if (m->u.spectrum.count > OPROTO_SRC_POINTS) return OPE_BAD_VALUE;
        m->u.spectrum.points = rbytes(&r, m->u.spectrum.count);
        break;
    case OP_TEXT: case OP_TEXT_SEND:
        m->u.text.source = r8(&r); m->u.text.flags = r8(&r);
        FIXED_OK();
        if (type == OP_TEXT_SEND && (m->u.text.source < 1 || m->u.text.source > 3)) return OPE_BAD_VALUE;
        m->u.text.text = rrest(&r, &m->u.text.len);
        break;
    case OP_MEM_GET:
        m->u.mem_get.index = r16(&r);
        break;
    case OP_MEM: case OP_MEM_SET:
        m->u.mem.index = r16(&r); m->u.mem.flags = r8(&r); m->u.mem.rx_hz = r32(&r); m->u.mem.tx_hz = r32(&r);
        m->u.mem.mode = r8(&r); m->u.mem.tone_dhz = r16(&r); m->u.mem.name_len = r8(&r);
        FIXED_OK();
        if (m->u.mem.name_len > OPROTO_MEM_NAME_MAX) return OPE_BAD_VALUE;
        if (type == OP_MEM_SET && m->u.mem.mode > OPROTO_MODE_MAX) return OPE_BAD_VALUE;
        m->u.mem.name = rbytes(&r, m->u.mem.name_len);
        break;
    case OP_LOG_GET:
        m->u.log_get.first = r32(&r); m->u.log_get.count = r16(&r);
        break;
    case OP_LOG_REC:
        m->u.log_rec.number = r32(&r);
        FIXED_OK();
        m->u.log_rec.adif = rrest(&r, &m->u.log_rec.len);
        break;
    case OP_LOG_END:
        m->u.log_end.next = r32(&r);
        break;
    case OP_LOG_ADD:
        m->u.log_rec.adif = rrest(&r, &m->u.log_rec.len);
        break;
    case OP_AUDIO:
        m->u.audio.counter = r16(&r); m->u.audio.format = r8(&r);
        FIXED_OK();
        if (m->u.audio.format != 1) return OPE_BAD_VALUE;
        m->u.audio.samples = rrest(&r, &m->u.audio.len);
        break;
    default:
        return OPE_UNKNOWN_TYPE;
    }
    return r.bad ? OPE_BAD_LENGTH : OPE_OK;
}

size_t oproto_frame_msg(const struct oproto_msg *m, uint8_t seq, uint8_t *out, size_t cap)
{
    if (cap < OPROTO_HEADER + 2u) return 0;
    size_t room = cap - OPROTO_HEADER - 2u;
    if (room > OPROTO_PAYLOAD_MAX) room = OPROTO_PAYLOAD_MAX;
    int n = oproto_msg_encode(m, out + OPROTO_HEADER, room);
    if (n < 0) return 0;
    out[0] = OPROTO_SYNC0; out[1] = OPROTO_SYNC1;
    out[2] = (uint8_t)n; out[3] = (uint8_t)(n >> 8);
    out[4] = m->type; out[5] = seq;
    uint16_t c = oproto_crc16(out + 2, (size_t)n + 4u);
    out[OPROTO_HEADER + n] = (uint8_t)c; out[OPROTO_HEADER + n + 1] = (uint8_t)(c >> 8);
    return (size_t)n + OPROTO_HEADER + 2u;
}

uint8_t oproto_type_from(uint8_t type)
{
    switch (type) {
    case OP_HELLO: case OP_BYE: case OP_CONTROL: case OP_STATE_GET: case OP_STATE_SET: case OP_SUBSCRIBE:
    case OP_PTT: case OP_TEXT_SEND: case OP_MEM_GET: case OP_MEM_SET: case OP_LOG_GET: case OP_LOG_ADD:
        return 1;
    case OP_HELLO_ACK: case OP_ACCESS: case OP_STATE: case OP_METERS: case OP_SUBSCRIBED: case OP_PTT_STATE:
    case OP_SPECTRUM: case OP_TEXT: case OP_MEM: case OP_LOG_REC: case OP_LOG_END:
        return 2;
    case OP_PING: case OP_PONG: case OP_ERROR: case OP_AUDIO:
        return 3;
    default:
        return 0;
    }
}

bool oproto_needs_control(const struct oproto_msg *m)
{
    switch (m->type) {
    case OP_STATE_SET: case OP_TEXT_SEND: case OP_MEM_SET: case OP_LOG_ADD: case OP_AUDIO:
        return true;
    case OP_PTT:
        return m->u.ptt.on != 0;
    default:
        return false;
    }
}

/* ---- decoder ---- */

enum { D_NEED, D_FRAME, D_SYNC, D_LEN, D_CRC };

void oproto_dec_init(struct oproto_dec *d) { memset(d, 0, sizeof *d); }

static int dec_check(const struct oproto_dec *d, uint16_t *total)
{
    if (d->n == 0) return D_NEED;
    if (d->buf[0] != OPROTO_SYNC0) return D_SYNC;
    if (d->n < 2) return D_NEED;
    if (d->buf[1] != OPROTO_SYNC1) return D_SYNC;
    if (d->n < 4) return D_NEED;
    uint16_t len = (uint16_t)(d->buf[2] | (d->buf[3] << 8));
    if (len > OPROTO_PAYLOAD_MAX) return D_LEN;
    uint16_t t = (uint16_t)(len + OPROTO_HEADER + 2u);
    if (d->n < t) return D_NEED;
    uint16_t got = (uint16_t)(d->buf[OPROTO_HEADER + len] | (d->buf[OPROTO_HEADER + len + 1] << 8));
    if (oproto_crc16(d->buf + 2, (size_t)len + 4u) != got) return D_CRC;
    *total = t;
    return D_FRAME;
}

static void dec_drop(struct oproto_dec *d, uint16_t k)
{
    if (k >= d->n) { d->n = 0; return; }
    memmove(d->buf, d->buf + k, (size_t)(d->n - k));
    d->n = (uint16_t)(d->n - k);
}

unsigned oproto_dec_feed(struct oproto_dec *d, uint8_t b, uint32_t now_ms, oproto_frame_fn fn, void *ctx)
{
    unsigned got = 0;
    if (d->n && (uint32_t)(now_ms - d->last_ms) >= OPROTO_IDLE_MS) { d->n = 0; d->idle_drops++; }
    d->last_ms = now_ms;
    if (d->n == 0 && b != OPROTO_SYNC0) { d->skipped++; return 0; }
    d->buf[d->n++] = b;
    for (;;) {
        uint16_t t = 0;
        int r = dec_check(d, &t);
        if (r == D_NEED) break;
        if (r == D_FRAME) {
            d->frames++;
            got++;
            if (fn) fn(ctx, d->buf[4], d->buf[5], d->buf + OPROTO_HEADER, (uint16_t)(t - OPROTO_HEADER - 2u));
            dec_drop(d, t);
            continue;
        }
        if (r == D_LEN) d->bad_len++;
        else if (r == D_CRC) d->bad_crc++;
        uint16_t i = 1;                       /* drop the first byte, then up to the next sync */
        while (i < d->n && d->buf[i] != OPROTO_SYNC0) i++;
        d->skipped += i;
        dec_drop(d, i);
    }
    return got;
}

bool oproto_dec_busy(const struct oproto_dec *d, uint32_t now_ms)
{
    return d->n > 0 && (uint32_t)(now_ms - d->last_ms) < OPROTO_IDLE_MS;
}

/* ---- keep-alive, reducer, budget ---- */

void oproto_ka_set(struct oproto_ka *k, bool on, uint32_t now_ms) { k->keyed = on; k->last_ms = now_ms; }

bool oproto_ka_expired(const struct oproto_ka *k, uint32_t now_ms)
{
    return k->keyed && (uint32_t)(now_ms - k->last_ms) >= OPROTO_PTT_TIMEOUT_MS;
}

size_t oproto_reduce(const uint8_t *in, size_t n_in, uint8_t *out, size_t n_out)
{
    if (n_out < OPROTO_POINTS_MIN || n_out > n_in || n_out > OPROTO_SRC_POINTS) return 0;
    for (size_t i = 0; i < n_out; i++) {
        size_t a = i * n_in / n_out, b = (i + 1) * n_in / n_out;
        uint8_t m = in[a];
        for (size_t j = a + 1; j < b; j++)
            if (in[j] > m) m = in[j];
        out[i] = m;
    }
    return n_out;
}

void oproto_stream_clamp(uint8_t kind, uint8_t stream, uint8_t *rate, uint16_t *points)
{
    if (*rate > OPROTO_RATE_MAX) *rate = OPROTO_RATE_MAX;
    if (stream != OPS_SPECTRUM) { *points = 0; return; }
    if (*points < OPROTO_POINTS_MIN) *points = OPROTO_POINTS_MIN;
    if (*points > OPROTO_SRC_POINTS) *points = OPROTO_SRC_POINTS;
    if (kind == OPL_BT) {
        uint32_t most = OPROTO_BT_STREAM_BPS / (*points + OPROTO_SPECTRUM_HEAD + OPROTO_HEADER + 2u);
        if (*rate > most) *rate = (uint8_t)most;
    }
}

/* ---- the radio's side of a link ---- */

void oproto_link_init(struct oproto_link *l, uint8_t kind, uint8_t model, uint8_t variant, uint32_t caps,
                      const struct oproto_handlers *h, void *ctx)
{
    memset(l, 0, sizeof *l);
    l->kind = kind; l->model = model; l->variant = variant; l->caps = caps;
    l->h = h; l->ctx = ctx;
}

bool oproto_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq)
{
    uint8_t s = seq < 0 ? l->push_seq++ : (uint8_t)seq;
    size_t cap = l->client_max ? (size_t)l->client_max + OPROTO_HEADER + 2u : sizeof l->out;
    size_t n = oproto_frame_msg(m, s, l->out, cap);
    if (!n) return false;
    l->h->send(l->ctx, l->out, n);
    return true;
}

static void link_error(struct oproto_link *l, uint8_t code, uint8_t type, uint8_t seq, uint8_t detail)
{
    if (type == OP_ERROR) return;             /* never an error about an error */
    struct oproto_msg e = { .type = OP_ERROR };
    e.u.error.code = code; e.u.error.about_type = type; e.u.error.about_seq = seq; e.u.error.detail = detail;
    oproto_link_send(l, &e, seq);
}

static void link_ack(struct oproto_link *l, uint8_t seq)
{
    struct oproto_msg a = { .type = OP_HELLO_ACK };
    a.u.hello_ack.major = OPROTO_MAJOR; a.u.hello_ack.minor = OPROTO_MINOR;
    a.u.hello_ack.max_payload = OPROTO_PAYLOAD_MAX; a.u.hello_ack.model = l->model;
    a.u.hello_ack.variant = l->variant; a.u.hello_ack.caps = l->caps; a.u.hello_ack.access = l->access;
    oproto_link_send(l, &a, seq);
}

static void link_ptt_state(struct oproto_link *l, int seq, uint8_t on, uint8_t reason, uint8_t txcheck)
{
    struct oproto_msg p = { .type = OP_PTT_STATE };
    p.u.ptt_state.on = on; p.u.ptt_state.reason = reason; p.u.ptt_state.txcheck = txcheck;
    oproto_link_send(l, &p, seq);
}

/* drops a keyed link's PTT: the app unkeys, and the client hears why when it can */
static void link_drop_ptt(struct oproto_link *l, uint8_t reason, bool tell)
{
    if (!l->ka.keyed) return;
    oproto_ka_set(&l->ka, false, l->now_ms);
    if (l->h->on_ptt_drop) l->h->on_ptt_drop(l->ctx, l, reason);
    if (tell) link_ptt_state(l, -1, 0, reason, 0);
}

static void link_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    struct oproto_link *l = ctx;
    struct oproto_msg m;
    uint8_t from = oproto_type_from(type);
    if (!from) { link_error(l, OPE_UNKNOWN_TYPE, type, seq, 0); return; }
    if (!(from & 1)) { link_error(l, OPE_WRONG_SIDE, type, seq, 0); return; }
    if (type == OP_HELLO && n >= 2 && p[0] != OPROTO_MAJOR) {   /* another major: its HELLO may differ past byte 1 */
        l->hello = 0;
        link_ack(l, seq);
        link_error(l, OPE_VERSION, type, seq, p[0]);
        return;
    }
    int r = oproto_msg_decode(type, p, n, &m);
    if (r != OPE_OK) { link_error(l, (uint8_t)r, type, seq, 0); return; }
    if (!l->hello && type != OP_HELLO && type != OP_PING && type != OP_BYE) {
        link_error(l, OPE_HELLO_FIRST, type, seq, 0);
        return;
    }
    switch (type) {
    case OP_HELLO:                  /* a new session: nothing carries over from the last one */
        link_drop_ptt(l, OPP_LINK_CLOSED, false);
        l->access = OPA_LISTEN;
        l->hello = 1;
        l->client_minor = m.u.hello.minor;
        l->client_max = m.u.hello.max_payload > OPROTO_PAYLOAD_MAX ? OPROTO_PAYLOAD_MAX : m.u.hello.max_payload;
        link_ack(l, seq);
        break;
    case OP_PING: {
        struct oproto_msg q = { .type = OP_PONG };
        q.u.ping.token = m.u.ping.token;
        oproto_link_send(l, &q, seq);
        return;
    }
    case OP_BYE:
        link_drop_ptt(l, OPP_LINK_CLOSED, false);
        l->access = OPA_LISTEN;
        l->hello = 0;
        break;
    default:
        break;
    }
    if (oproto_needs_control(&m) && l->access != OPA_CONTROL) {
        if (type == OP_PTT) link_ptt_state(l, seq, 0, OPP_LISTEN_ONLY, 0);
        else link_error(l, OPE_LISTEN_ONLY, type, seq, 0);
        return;
    }
    if (type == OP_PTT) {
        if (m.u.ptt.on && l->ka.keyed) { oproto_ka_set(&l->ka, true, l->now_ms); return; }  /* the keep-alive */
        if (!m.u.ptt.on) oproto_ka_set(&l->ka, false, l->now_ms);
    }
    if (l->h->on_msg) l->h->on_msg(l->ctx, l, seq, &m);
}

void oproto_link_rx(struct oproto_link *l, const uint8_t *p, size_t n, uint32_t now_ms)
{
    l->now_ms = now_ms;
    for (size_t i = 0; i < n; i++)
        oproto_dec_feed(&l->dec, p[i], now_ms, link_frame, l);
}

bool oproto_link_wants(const struct oproto_link *l, const uint8_t *p, size_t n, uint32_t now_ms)
{
    if (oproto_dec_busy(&l->dec, now_ms)) return true;
    if (n == 0 || p[0] != OPROTO_SYNC0) return false;
    return n == 1 || p[1] == OPROTO_SYNC1;
}

void oproto_link_tick(struct oproto_link *l, uint32_t now_ms)
{
    l->now_ms = now_ms;
    if (oproto_ka_expired(&l->ka, now_ms)) link_drop_ptt(l, OPP_LAPSED, true);
}

void oproto_link_set_access(struct oproto_link *l, uint8_t access, uint8_t reason)
{
    l->access = access;
    if (access != OPA_CONTROL) link_drop_ptt(l, OPP_OPERATOR, true);
    struct oproto_msg a = { .type = OP_ACCESS };
    a.u.access.access = access; a.u.access.reason = reason;
    oproto_link_send(l, &a, -1);
}

void oproto_link_ptt_result(struct oproto_link *l, int seq, bool on, uint8_t reason, uint8_t txcheck, uint32_t now_ms)
{
    l->now_ms = now_ms;
    oproto_ka_set(&l->ka, on, now_ms);
    link_ptt_state(l, seq, on ? 1 : 0, reason, txcheck);
}

void oproto_link_close(struct oproto_link *l)
{
    link_drop_ptt(l, OPP_LINK_CLOSED, false);
    l->access = OPA_LISTEN;
    l->hello = 0;
    l->client_max = 0;
    oproto_dec_init(&l->dec);
}
