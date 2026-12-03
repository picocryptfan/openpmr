/* arq: frames and the session engine. See arq.h and docs/arq-design.md §2. */
#include "arq.h"

#include <string.h>

/* frame and burst air times: docs/arq-design.md §1 (codec2's figures) */
static const struct arq_mode_info modes[ARQ_MODES] = {
    [ARQ_M_DATAC0]  = { 14, 440, 220, 0 },
    [ARQ_M_DATAC1]  = { 510, 4180, 220, 5 },
    [ARQ_M_DATAC3]  = { 126, 3190, 220, 0 },
    [ARQ_M_DATAC4]  = { 54, 5170, 220, -4 },
    [ARQ_M_DATAC13] = { 14, 2000, 200, -4 },
};

const struct arq_mode_info *arq_mode_info(enum arq_mode m) { return m < ARQ_MODES ? &modes[m] : NULL; }
enum arq_mode arq_step_mode(unsigned s) { return s == 0 ? ARQ_M_DATAC4 : s == 1 ? ARQ_M_DATAC3 : ARQ_M_DATAC1; }
enum arq_mode arq_sig_mode(unsigned s) { return s >= 2 ? ARQ_M_DATAC0 : ARQ_M_DATAC13; }
unsigned arq_step_units(unsigned s) { return (modes[arq_step_mode(s)].payload - ARQ_DATA_HDR) / ARQ_UNIT; }
uint32_t arq_air_ms(enum arq_mode m, unsigned n) { return modes[m].preamble_ms + (uint32_t)n * modes[m].frame_ms; }

static int step_of_len(size_t len)
{
    for (unsigned s = 0; s < ARQ_STEPS; s++)
        if (len == modes[arq_step_mode(s)].payload) return (int)s;
    return -1;
}

/* ---- checks and packing ---- */

uint32_t arq_crc24(const char *call)
{
    uint32_t crc = 0xB704CEu;
    for (; *call; call++) {
        uint8_t ch = (uint8_t)*call;
        if (ch >= 'a' && ch <= 'z') ch = (uint8_t)(ch - 32);
        crc ^= (uint32_t)ch << 16;
        for (int i = 0; i < 8; i++) {
            crc <<= 1;
            if (crc & 0x1000000u) crc ^= 0x1864CFBu;
        }
    }
    return crc & 0xFFFFFFu;
}

uint32_t arq_crc32(uint32_t crc, const uint8_t *p, size_t n)
{
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static int ch_code(char c)
{
    if (c >= '0' && c <= '9') return 1 + (c - '0');
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return 11 + (c - 'A');
    if (c == '/') return 37;
    if (c == '-') return 38;
    return -1;
}
static char code_ch(unsigned v) { return v <= 10 ? (char)('0' + v - 1) : v <= 36 ? (char)('A' + v - 11) : v == 37 ? '/' : '-'; }

/* n characters at 6 bits into nbytes, top-aligned; empty allowed when may_empty */
static int pack6(uint8_t *out, size_t nbytes, unsigned n, const char *s, int may_empty)
{
    size_t len = strlen(s);
    if (len > n || (!len && !may_empty)) return -1;
    memset(out, 0, nbytes);
    for (unsigned i = 0; i < len; i++) {
        int v = ch_code(s[i]);
        if (v < 0) return -1;
        for (int b = 5; b >= 0; b--)
            if (v & (1 << b)) { unsigned bit = i * 6u + (5u - (unsigned)b); out[bit / 8] |= (uint8_t)(0x80u >> (bit % 8)); }
    }
    return 0;
}

static int unpack6(char *out, const uint8_t *in, size_t nbytes, unsigned n, int may_empty)
{
    unsigned i, end = 0;
    for (i = 0; i < n; i++) {
        unsigned v = 0;
        for (unsigned b = 0; b < 6; b++) { unsigned bit = i * 6u + b; v = (v << 1) | ((in[bit / 8] >> (7 - bit % 8)) & 1u); }
        if (v > 38) return -1;
        if (!v) { if (!end) end = 1; out[i] = 0; continue; }
        if (end) return -1;                     /* a hole */
        out[i] = code_ch(v);
    }
    out[n] = 0;
    for (unsigned bit = n * 6u; bit < nbytes * 8u; bit++)
        if ((in[bit / 8] >> (7 - bit % 8)) & 1u) return -1;
    if (!may_empty && !out[0]) return -1;
    return 0;
}

int arq_call_pack(uint8_t out[8], const char *call) { return pack6(out, 8, ARQ_CALL_MAX, call, 0); }
int arq_call_unpack(char out[ARQ_CALL_MAX + 1], const uint8_t in[8]) { return unpack6(out, in, 8, ARQ_CALL_MAX, 0); }

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put24(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 16); put16(p + 1, v); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }
static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t get24(const uint8_t *p) { return (uint32_t)p[0] << 16 | get16(p + 1); }
static uint32_t get32(const uint8_t *p) { return get16(p) << 16 | get16(p + 2); }
static int zeros(const uint8_t *p, size_t n) { while (n--) if (*p++) return 0; return 1; }

size_t arq_encode(uint8_t *out, size_t max, const struct arq_frame *f)
{
    unsigned t = f->type;
    if (t == ARQ_DATA) {
        int s = step_of_len((size_t)f->data_len + ARQ_DATA_HDR);
        if (s < 0 || f->flags > 3 || !f->session || max < (size_t)f->data_len + ARQ_DATA_HDR) return 0;
        out[0] = (uint8_t)(t << 4 | f->flags);
        out[1] = f->session;
        put16(out + 2, f->seq);
        memcpy(out + 4, f->data, f->data_len);
        return (size_t)f->data_len + ARQ_DATA_HDR;
    }
    if (max < ARQ_SIG_BYTES) return 0;
    memset(out, 0, ARQ_SIG_BYTES);
    out[0] = (uint8_t)(t << 4 | (f->flags & 15u));
    out[1] = f->session;
    switch (t) {
    case ARQ_OPEN:
    case ARQ_OPEN_ACK:
        if (!f->session || f->target > 0xFFFFFFu || arq_call_pack(out + 5, f->call)) return 0;
        if (t == ARQ_OPEN && (f->flags || !(f->steps & 1u) || f->steps > 7)) return 0;
        if (t == ARQ_OPEN_ACK && (!(f->flags & 1u) || f->flags > 7)) return 0;
        put24(out + 2, f->target);
        out[13] = t == ARQ_OPEN ? f->steps : (uint8_t)f->snr;
        return ARQ_SIG_BYTES;
    case ARQ_ACK:
        if (!f->session || f->flags > 1 || f->step >= ARQ_STEPS || f->burst < 1 || f->burst > ARQ_BURST_MAX) return 0;
        put16(out + 2, f->seq);
        put32(out + 4, f->bitmap);
        out[8] = (uint8_t)f->snr;
        out[9] = f->step;
        out[10] = f->burst;
        out[11] = f->result;            /* the step the bitmap counts frames of */
        out[12] = f->msg;
        if (f->result >= ARQ_STEPS) return 0;
        return ARQ_SIG_BYTES;
    case ARQ_CLOSE:
    case ARQ_CLOSE_ACK:
        if (!f->session || f->flags > (t == ARQ_CLOSE ? 1u : 0u) || f->result > (t == ARQ_CLOSE_ACK ? 3u : 2u) ||
            arq_call_pack(out + 2, f->call)) return 0;
        out[10] = f->result;
        return ARQ_SIG_BYTES;
    case ARQ_ID:
    case ARQ_BEACON:
        if (f->flags || (t == ARQ_BEACON && f->session) || arq_call_pack(out + 2, f->call) ||
            pack6(out + 10, 3, 4, f->grid, 1)) return 0;
        return ARQ_SIG_BYTES;
    default:
        return 0;
    }
}

int arq_decode(struct arq_frame *f, const uint8_t *in, size_t len)
{
    memset(f, 0, sizeof *f);
    if (!in || len < 2) return -1;
    f->type = in[0] >> 4;
    f->flags = in[0] & 15u;
    f->session = in[1];
    if (f->type == ARQ_DATA) {
        int s = step_of_len(len);
        if (s < 0 || f->flags > 3 || !f->session) return -1;
        size_t used = ARQ_DATA_HDR + (size_t)arq_step_units((unsigned)s) * ARQ_UNIT;
        if (!zeros(in + used, len - used)) return -1;
        f->seq = (uint16_t)get16(in + 2);
        f->step = (uint8_t)s;
        f->data = in + ARQ_DATA_HDR;
        f->data_len = (uint16_t)(len - ARQ_DATA_HDR);
        return 0;
    }
    if (len != ARQ_SIG_BYTES) return -1;
    switch (f->type) {
    case ARQ_OPEN:
    case ARQ_OPEN_ACK:
        if (!f->session || arq_call_unpack(f->call, in + 5)) return -1;
        f->target = get24(in + 2);
        if (f->type == ARQ_OPEN) {
            f->steps = in[13];
            if (f->flags || !(f->steps & 1u) || f->steps > 7) return -1;
        } else {
            f->snr = (int8_t)in[13];
            if (!(f->flags & 1u) || f->flags > 7) return -1;
        }
        return 0;
    case ARQ_ACK:
        f->seq = (uint16_t)get16(in + 2);
        f->bitmap = get32(in + 4);
        f->snr = (int8_t)in[8];
        f->step = in[9];
        f->burst = in[10];
        f->result = in[11];
        f->msg = in[12];
        if (!f->session || f->flags > 1 || f->step >= ARQ_STEPS || f->burst < 1 || f->burst > ARQ_BURST_MAX ||
            f->result >= ARQ_STEPS || in[13]) return -1;
        return 0;
    case ARQ_CLOSE:
    case ARQ_CLOSE_ACK:
        f->result = in[10];
        if (!f->session || f->flags > (f->type == ARQ_CLOSE ? 1u : 0u) || f->result > (f->type == ARQ_CLOSE_ACK ? 3u : 2u) ||
            arq_call_unpack(f->call, in + 2) || !zeros(in + 11, 3)) return -1;
        return 0;
    case ARQ_ID:
    case ARQ_BEACON:
        if (f->flags || (f->type == ARQ_BEACON && f->session) || arq_call_unpack(f->call, in + 2) ||
            unpack6(f->grid, in + 10, 3, 4, 1) || in[13]) return -1;
        return 0;
    default:
        return -1;                          /* 0, 9-14 unused, 15 held for adapters */
    }
}

int arq_desc_pack(uint8_t out[ARQ_DESC_BYTES], const struct arq_desc *d)
{
    size_t nl = strlen(d->name);
    if (d->kind < ARQ_CHAT || d->kind > ARQ_MAIL || d->sealed > 1 || nl > ARQ_NAME_MAX ||
        ((uint64_t)d->length + ARQ_UNIT - 1) / ARQ_UNIT + ARQ_DESC_UNITS > 65535u) return -1;
    for (size_t i = 0; i < nl; i++) if (d->name[i] < 0x20 || d->name[i] > 0x7e) return -1;
    if (d->sealed && (d->crypt[0] >> 4) != 3) return -1;
    memset(out, 0, ARQ_DESC_BYTES);
    out[0] = d->kind;
    out[1] = d->sealed;
    put32(out + 2, d->length);
    put32(out + 6, d->crc);
    put32(out + 10, d->id);
    out[14] = (uint8_t)nl;
    memcpy(out + 15, d->name, nl);
    if (d->sealed) memcpy(out + 37, d->crypt, ARQ_CRYPT_HDR);
    return 0;
}

int arq_desc_unpack(struct arq_desc *d, const uint8_t in[ARQ_DESC_BYTES])
{
    memset(d, 0, sizeof *d);
    d->kind = in[0];
    d->sealed = in[1];
    d->length = get32(in + 2);
    d->crc = get32(in + 6);
    d->id = get32(in + 10);
    uint8_t nl = in[14];
    if (d->kind < ARQ_CHAT || d->kind > ARQ_MAIL || d->sealed > 1 || nl > ARQ_NAME_MAX ||
        ((uint64_t)d->length + ARQ_UNIT - 1) / ARQ_UNIT + ARQ_DESC_UNITS > 65535u ||
        !zeros(in + 15 + nl, ARQ_NAME_MAX - nl)) return -1;
    for (unsigned i = 0; i < nl; i++) {
        if (in[15 + i] < 0x20 || in[15 + i] > 0x7e) return -1;
        d->name[i] = (char)in[15 + i];
    }
    if (d->sealed) {
        if ((in[37] >> 4) != 3) return -1;
        memcpy(d->crypt, in + 37, ARQ_CRYPT_HDR);
    } else if (!zeros(in + 37, ARQ_CRYPT_HDR)) return -1;
    return 0;
}

/* ---- the session ---- */

static int after(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }
static uint32_t rnd(struct arq *a) { a->rng ^= a->rng << 13; a->rng ^= a->rng >> 17; a->rng ^= a->rng << 5; return a->rng; }
static int bit(const uint8_t *m, uint32_t i) { return (m[i / 8] >> (i % 8)) & 1; }
static void set_bit(uint8_t *m, uint32_t i) { m[i / 8] |= (uint8_t)(1u << (i % 8)); }
static unsigned top_step(uint8_t steps) { return steps & 4u ? 2 : steps & 2u ? 1 : 0; }

void arq_cfg_default(struct arq_cfg *c, const char *call)
{
    memset(c, 0, sizeof *c);
    size_t n = strlen(call);
    memcpy(c->call, call, n > ARQ_CALL_MAX ? ARQ_CALL_MAX : n);
    c->steps = 7;
    c->tries = 5;
    c->idle_ms = 60000;
    c->turn_ms = 2000;
    c->gap_ms = 500;
    c->ldpc_ms = 3000;
    c->over_max_ms = 20000;
    c->up_db = 3;
    c->down_db = 1;
    c->id_ms = 600000;
    c->listen_ms = 3000;
    c->busy_tries = 10;
    c->seed = 0;                            /* none: the caller seeds from its RNG */
}

uint32_t arq_mem_bytes(uint32_t max_len) { return max_len + 2u * ARQ_MAP_BYTES(max_len); }

int arq_init(struct arq *a, const struct arq_cfg *cfg)
{
    const struct arq_cfg cc = *cfg, *c = &cc;  /* cfg may be a->c */
    memset(a, 0, sizeof *a);
    a->c = *c;
    a->rng = c->seed;                       /* 0: unseeded, never keys */
    a->busy_left = c->busy_tries;
    a->rx_buf = c->rx_buf;
    a->rx_map = c->rx_map;
    for (unsigned i = 0; i < c->store_n; i++) {
        struct arq_held *h = &c->store[i];
        h->used = h->units = h->base = 0;
        h->done = 0;
        h->from[0] = 0;
    }
    return a->rng ? 0 : -1;
}

uint32_t arq_events(struct arq *a) { uint32_t e = a->ev; a->ev = 0; return e; }

static void end(struct arq *a, enum arq_end why)
{
    a->st = ARQ_IDLE;
    a->end = why;
    a->ev |= ARQ_EV_ENDED;
    a->last_session = a->session;
    a->session = 0;
    a->ack_pending = a->id_due = 0;
}

int arq_queue(struct arq *a, uint8_t kind, uint32_t id, const char *name, const uint8_t *body, uint32_t len)
{
    return arq_queue_hdr(a, kind, id, name, NULL, body, len);
}

int arq_queue_hdr(struct arq *a, uint8_t kind, uint32_t id, const char *name, const uint8_t hdr[ARQ_CRYPT_HDR],
                  const uint8_t *body, uint32_t len)
{
    struct arq_desc d;
    if (a->queued || (!body && len) || !a->c.tx_map || len > a->c.tx_cap) return -1;
    memset(&d, 0, sizeof d);
    d.kind = kind;
    d.length = len;
    d.crc = arq_crc32(0, body, len);
    d.id = id;
    if (name) { if (strlen(name) > ARQ_NAME_MAX) return -1; strcpy(d.name, name); }
    if (hdr) { d.sealed = 1; memcpy(d.crypt, hdr, ARQ_CRYPT_HDR); }
    if (arq_desc_pack(a->tx_desc, &d)) return -1;
    a->tx_body = body;
    a->tx_len = len;
    a->tx_units = ARQ_DESC_UNITS + (len + ARQ_UNIT - 1) / ARQ_UNIT;
    memset(a->c.tx_map, 0, ARQ_MAP_BYTES(a->c.tx_cap));
    a->tx_base = 0;
    a->queued = 1;
    return 0;
}

static void busy_arm(struct arq *a) { a->busy_check = 1; a->busy_left = a->c.busy_tries; a->forced = 0; }

int arq_call(struct arq *a, const char *target, uint32_t now)
{
    uint8_t tmp[8];
    if (!a->rng || a->st != ARQ_IDLE || arq_call_pack(tmp, target)) return -1;
    do a->session = (uint8_t)rnd(a); while (!a->session || a->session == a->last_session);
    strcpy(a->peer, target);
    a->st = ARQ_CALLING;
    a->end = ARQ_END_NONE;
    a->sending = 1;
    a->misses = 0;
    a->step = 0;
    a->burst = 1;
    a->t_due = now;
    a->t_heard = a->t_sent = now;
    busy_arm(a);
    return 0;
}

void arq_busy(struct arq *a, uint32_t now, int busy)
{
    if (busy && !a->busy_now) a->busy_now = 1;
    else if (!busy && a->busy_now) { a->busy_now = 0; a->t_clear = now; }
}

void arq_send_anyway(struct arq *a, uint32_t now)
{
    if (a->busy_check) { a->forced = 1; a->t_due = now; }
}

/* the receiving side's state for a new turn */
static void rx_turn(struct arq *a)
{
    a->rx_sess_desc = 0;
    a->rx_want_burst = 1;
    a->rx_clean = 0;
    a->rx_burst_got = 0;
    a->rx_burst_end = 0;
    a->rx_snr = 127;
}

static void rx_reset_msg(struct arq *a)
{
    memset(a->rx_map, 0, ARQ_MAP_BYTES(a->c.rx_cap));
    a->rx_base = 0;
    a->rx_done = 0;
    a->rx_units = 0;
}

/* The store: the slot of this sender's message id, else a free one, one the
 * app has handed over, or the one least recently resumed (its message goes,
 * whole or partial: a whole one not handed over may be sealed, waiting for
 * its key). */
static void store_pick(struct arq *a, const struct arq_desc *d)
{
    struct arq_held *h = a->rx_slot, *v = NULL;
    if (h) {
        h->desc = a->rx_desc; strcpy(h->from, a->rx_from);
        h->units = a->rx_units; h->base = a->rx_base; h->done = a->rx_done;
    }
    h = NULL;
    for (unsigned i = 0; i < a->c.store_n && !h; i++) {
        struct arq_held *s = &a->c.store[i];
        if (s->used && s->desc.id == d->id && s->desc.crc == d->crc && s->desc.length == d->length && !strcmp(s->from, a->peer))
            h = s;
        else {
            unsigned rs = !s->used ? 0 : s->handed ? 1 : 2, rv = !v ? 3 : !v->used ? 0 : v->handed ? 1 : 2;
            if (rs < rv || (rs == rv && rs == 2 && s->used < v->used)) v = s;
        }
    }
    if (!h) {
        h = v;
        if (h->used && !h->handed) a->s.store_evicted++;
        memset(h->map, 0, ARQ_MAP_BYTES(a->c.rx_cap));
        h->desc = *d; strcpy(h->from, a->peer);
        h->units = h->base = 0; h->done = h->handed = 0;
    }
    h->used = ++a->store_clock;
    a->rx_slot = h; a->rx_buf = h->buf; a->rx_map = h->map;
    a->rx_desc = h->desc; strcpy(a->rx_from, h->from);
    a->rx_base = h->base; a->rx_done = h->done; a->rx_have_desc = 1;
}

static void got_data(struct arq *a, uint32_t now, const struct arq_frame *f)
{
    unsigned k = arq_step_units(f->step);
    a->rx_bstep = f->step;
    a->rx_burst_got++;
    if (2 * (int16_t)f->snr < 2 * a->rx_snr) a->rx_snr = f->snr;
    a->ack_pending = 1;
    a->t_ack_due = f->flags & ARQ_F_BURST_END ? now : now + arq_mode_info(arq_step_mode(f->step))->frame_ms + a->c.ldpc_ms;
    if (f->flags & ARQ_F_BURST_END) a->rx_burst_end = 1;
    if (f->seq == 0) {
        struct arq_desc d;
        if (arq_desc_unpack(&d, f->data)) { a->s.rx_bad++; return; }
        if (d.length > a->c.rx_cap) {               /* past our room: say so, and the sender drops it */
            a->close_result = 3;
            end(a, ARQ_END_REFUSED);
            a->reply = ARQ_CLOSE_ACK;
            return;
        }
        int same = a->rx_have_desc && d.id == a->rx_desc.id && d.crc == a->rx_desc.crc &&
                   d.length == a->rx_desc.length && !strcmp(a->rx_from, a->peer);
        if (a->c.store_n) store_pick(a, &d);
        else if (!same) {
            rx_reset_msg(a);
            a->rx_desc = d;
            strcpy(a->rx_from, a->peer);
            a->rx_have_desc = 1;
        }
        a->rx_units = ARQ_DESC_UNITS + (d.length + ARQ_UNIT - 1) / ARQ_UNIT;
        a->rx_sess_desc = 1;
    }
    if (!a->rx_sess_desc) return;           /* body before this session's descriptor: not kept */
    for (unsigned i = 0; i < k; i++) {
        uint32_t u = (uint32_t)f->seq + i;
        if (u >= a->rx_units) break;
        if (bit(a->rx_map, u)) { a->s.dup_units++; continue; }
        if (u >= ARQ_DESC_UNITS) {
            uint32_t off = (u - ARQ_DESC_UNITS) * ARQ_UNIT, n = a->rx_desc.length - off;
            memcpy(a->rx_buf + off, f->data + i * ARQ_UNIT, n < ARQ_UNIT ? n : ARQ_UNIT);
        }
        set_bit(a->rx_map, u);
    }
    while (a->rx_base < a->rx_units && bit(a->rx_map, a->rx_base)) a->rx_base++;
    if (!a->rx_done && a->rx_base >= a->rx_units) {
        a->rx_done = 1;
        int ok = arq_crc32(0, a->rx_buf, a->rx_desc.length) == a->rx_desc.crc;
        a->ev |= ok ? ARQ_EV_RECEIVED : ARQ_EV_BADCRC;
        a->close_result = ok ? 1 : 2;
    }
}

/* the ACK for the burst just heard, and the receiver's choice of step and burst */
static void make_ack(struct arq *a, struct arq_frame *f)
{
    unsigned bs = a->rx_bstep, k = arq_step_units(bs), want = bs, burst = a->rx_want_burst;
    uint32_t F = a->rx_sess_desc ? a->rx_base : 0, hi = F;
    memset(f, 0, sizeof *f);
    f->type = ARQ_ACK;
    f->session = a->session;
    f->seq = (uint16_t)(F > 65535u ? 65535u : F);
    f->result = (uint8_t)bs;
    f->msg = a->rx_sess_desc ? (uint8_t)a->rx_desc.crc : 0;   /* names the message: a late copy can't mark the next */
    if (a->rx_sess_desc)
        for (unsigned i = 0; i < ARQ_WINDOW; i++) {
            uint32_t lo = F + (i + 1) * k, h = lo + k, all = 1;
            if (lo >= a->rx_units) break;
            if (h > a->rx_units) h = a->rx_units;
            for (uint32_t u = lo; u < h; u++) if (!bit(a->rx_map, u)) { all = 0; break; }
            if (all) { f->bitmap |= 1u << i; hi = h; }
        }
    /* frames lost: gaps below the highest unit held, and a missing burst end */
    unsigned lost = 0;
    if (a->rx_sess_desc && F < a->rx_units)
        for (uint32_t u = F; u < hi; u += k) {
            int gap = 0;
            for (uint32_t v = u; v < u + k && v < hi; v++) if (!bit(a->rx_map, v)) gap = 1;
            lost += (unsigned)gap;
        }
    if (!a->rx_burst_end) lost++;
    if (!a->rx_sess_desc) lost = lost ? lost : 1;
    int floor2 = 2 * arq_mode_info(arq_step_mode(bs))->floor_db;
    if (3 * lost >= burst || a->rx_snr <= floor2 + 2 * a->c.down_db) {
        if (want > 0) { want--; a->s.step_downs++; }
        a->rx_clean = 0;
    } else if (!lost) {
        if (++a->rx_clean >= 2 && want + 1 < ARQ_STEPS && ((a->c.steps >> (want + 1)) & 1u) &&
            a->rx_snr >= 2 * (arq_mode_info(arq_step_mode(want + 1))->floor_db + a->c.up_db)) {
            want++;
            a->rx_clean = 0;
            a->s.step_ups++;
        }
    } else a->rx_clean = 0;
    if (lost || want != bs) burst = 1;
    else if (burst < ARQ_BURST_MAX && arq_air_ms(arq_step_mode(want), burst + 1) <= a->c.over_max_ms) burst++;
    while (burst > 1 && arq_air_ms(arq_step_mode(want), burst) > a->c.over_max_ms) burst--;
    f->step = (uint8_t)want;
    f->burst = (uint8_t)burst;
    f->snr = (int8_t)(a->rx_snr == 127 ? 0 : a->rx_snr);
    f->flags = a->queued ? ARQ_F_HAVE_DATA : 0;
    a->rx_want_step = (uint8_t)want;
    a->rx_want_burst = (uint8_t)burst;
    a->rx_burst_got = 0;
    a->rx_burst_end = 0;
    a->rx_snr = 127;
}

static void got_ack(struct arq *a, uint32_t now, const struct arq_frame *f)
{
    unsigned k = arq_step_units(f->result);
    uint32_t F = f->seq;
    /* the ACK names its message by its CRC's low byte: another's (a late copy) is
     * dropped; one with no marks (no descriptor heard yet) still answers */
    if (F > a->tx_units || (f->msg != a->tx_desc[9] && (F || f->bitmap))) return;
    while (a->tx_base < F) set_bit(a->c.tx_map, a->tx_base++);
    for (unsigned i = 0; i < ARQ_WINDOW; i++)
        if (f->bitmap & (1u << i))
            for (uint32_t u = F + (i + 1) * k; u < F + (i + 2) * k && u < a->tx_units; u++) set_bit(a->c.tx_map, u);
    while (a->tx_base < a->tx_units && bit(a->c.tx_map, a->tx_base)) a->tx_base++;
    a->peer_has_data = f->flags & ARQ_F_HAVE_DATA;
    if (!a->awaiting) return;               /* a late copy: its marks only */
    a->awaiting = 0;
    a->misses = 0;
    unsigned st = f->step, top = top_step(a->peer_steps);
    a->step = (uint8_t)(st > top ? top : st);
    a->burst = f->burst;
    a->t_due = now;
    if (a->queued && a->tx_base >= a->tx_units) { a->queued = 0; a->ev |= ARQ_EV_SENT; }
}

static void start_send(struct arq *a, uint32_t now)
{
    a->st = ARQ_SEND;
    a->sending = 1;
    a->awaiting = 0;
    a->tx_started = 0;
    a->misses = 0;
    a->t_due = now;
    if (a->queued) { memset(a->c.tx_map, 0, ARQ_MAP_BYTES(a->c.tx_cap)); a->tx_base = 0; }
}

static void start_recv(struct arq *a)
{
    a->st = ARQ_RECV;
    a->sending = 0;
    rx_turn(a);
}

void arq_rx(struct arq *a, uint32_t now, enum arq_mode m, const uint8_t *p, size_t n, int8_t snr)
{
    struct arq_frame f;
    (void)m;
    if (arq_decode(&f, p, n)) { a->s.rx_bad++; return; }
    f.snr = f.type == ARQ_OPEN_ACK ? f.snr : snr;
    a->s.rx_frames++;
    if (f.type == ARQ_ID || f.type == ARQ_BEACON) {
        a->s.ids_heard++;
        /* the peer's ID in the session: its reply follows as an over of its own */
        if (f.type == ARQ_ID && a->st != ARQ_IDLE && f.session == a->session && !strcmp(f.call, a->peer)) {
            a->t_heard = now;
            uint32_t t = now + arq_air_ms(arq_sig_mode(a->step), 1) + a->c.turn_ms + a->c.ldpc_ms;
            if (a->awaiting && after(t, a->t_due)) a->t_due = t;
        }
        return;
    }
    if (f.type == ARQ_OPEN) {
        if (a->st == ARQ_IDLE && f.target == arq_crc24(a->c.call)) {
            a->session = f.session;
            strcpy(a->peer, f.call);
            a->peer_steps = f.steps;
            a->open_snr = snr;
            a->end = ARQ_END_NONE;
            a->reply = ARQ_OPEN_ACK;
            a->t_heard = now;
            a->t_id = now;
            a->step = 0;
            start_recv(a);
            a->ev |= ARQ_EV_OPENED;
        } else if (a->st == ARQ_RECV && f.session == a->session && !a->rx_sess_desc && !strcmp(f.call, a->peer)) {
            a->reply = ARQ_OPEN_ACK;        /* our OPEN_ACK was lost */
            a->t_heard = now;
        }
        return;
    }
    if (f.type == ARQ_CLOSE && a->st == ARQ_IDLE && f.session == a->last_session && a->last_session) {
        a->reply = ARQ_CLOSE_ACK;           /* our CLOSE_ACK was lost */
        return;
    }
    if (f.type == ARQ_DATA && a->st == ARQ_IDLE && a->end == ARQ_END_REFUSED && f.session == a->last_session &&
        a->last_session && (f.flags & ARQ_F_BURST_END)) {
        a->reply = ARQ_CLOSE_ACK;           /* our refusal was lost: the sender repeats its DATA */
        a->t_heard = now;
        return;
    }
    if (a->st == ARQ_IDLE || f.session != a->session) return;
    switch (f.type) {
    case ARQ_OPEN_ACK:
        if (a->st != ARQ_CALLING || f.target != arq_crc24(a->c.call)) return;
        a->t_heard = now;
        strcpy(a->peer, f.call);
        a->peer_steps = f.flags;
        a->step = 0;
        for (unsigned s = top_step(a->peer_steps); s > 0; s--)
            if (((a->peer_steps >> s) & 1u) &&
                f.snr >= 2 * (arq_mode_info(arq_step_mode(s))->floor_db + a->c.up_db)) { a->step = (uint8_t)s; break; }
        a->burst = 1;
        a->ev |= ARQ_EV_OPENED;
        start_send(a, now);
        break;
    case ARQ_DATA:
        if (a->st == ARQ_CLOSING && a->close_turn) {   /* the CLOSE_ACK was lost: the peer sends */
            a->ev |= ARQ_EV_TURN;
            start_recv(a);
        }
        if (a->st != ARQ_RECV) return;
        a->t_heard = now;
        got_data(a, now, &f);
        break;
    case ARQ_ACK:
        if (a->st != ARQ_SEND) return;
        a->t_heard = now;
        got_ack(a, now, &f);
        break;
    case ARQ_CLOSE:
        a->t_heard = now;
        if (a->st == ARQ_RECV) {
            a->reply = ARQ_CLOSE_ACK;
            a->ack_pending = 0;
            if (f.flags & ARQ_F_YOUR_TURN) {
                a->ev |= ARQ_EV_TURN;
                a->step = a->rx_want_step > top_step(a->peer_steps) ? top_step(a->peer_steps) : a->rx_want_step;
                a->burst = 1;
                start_send(a, now);
                busy_arm(a);
            } else a->close_now = 1;
        } else if (a->st == ARQ_SEND && !a->tx_started) a->reply = ARQ_CLOSE_ACK;
        break;
    case ARQ_CLOSE_ACK:
        if (f.result == 3 && (a->st == ARQ_SEND || a->st == ARQ_CLOSING) && a->sending) {   /* refused */
            a->t_heard = now;
            a->queued = 0;
            end(a, ARQ_END_REFUSED);
            return;
        }
        if (a->st != ARQ_CLOSING) return;
        a->t_heard = now;
        if (a->close_turn) { a->ev |= ARQ_EV_TURN; start_recv(a); }
        else end(a, ARQ_END_DONE);
        break;
    default:
        break;
    }
}

static void sig_over(struct arq_over *o, enum arq_mode m, const struct arq_frame *f)
{
    o->mode = m;
    o->n = 1;
    o->len[0] = (uint16_t)arq_encode(o->frame[0], sizeof o->frame[0], f);
}

static uint32_t reply_wait(const struct arq *a, enum arq_mode m, unsigned n, enum arq_mode reply)
{
    return arq_air_ms(m, n) + arq_air_ms(reply, 1) + a->c.turn_ms + a->c.ldpc_ms;
}

static void fill_data(const struct arq *a, uint8_t *dst, uint32_t u, unsigned k)
{
    for (unsigned i = 0; i < k * ARQ_UNIT; i++) {
        uint32_t o = u * ARQ_UNIT + i;
        dst[i] = o < ARQ_DESC_BYTES ? a->tx_desc[o]
               : o - ARQ_DESC_BYTES < a->tx_len ? a->tx_body[o - ARQ_DESC_BYTES] : 0;
    }
}

/* the next burst: missing frames first, then new ones, inside the window */
static void build_burst(struct arq *a, struct arq_over *o)
{
    unsigned k = arq_step_units(a->step), pl = arq_mode_info(arq_step_mode(a->step))->payload - ARQ_DATA_HDR;
    uint32_t win = a->tx_base + (ARQ_WINDOW + 1) * k, u = a->tx_base;
    o->mode = arq_step_mode(a->step);
    o->n = 0;
    while (o->n < a->burst && u < a->tx_units && u < win) {
        if (bit(a->c.tx_map, u)) { u++; continue; }
        struct arq_frame f;
        uint8_t data[ARQ_FRAME_MAX];
        memset(&f, 0, sizeof f);
        memset(data, 0, sizeof data);
        fill_data(a, data, u, k);
        f.type = ARQ_DATA;
        f.session = a->session;
        f.seq = (uint16_t)u;
        f.flags = u + k >= a->tx_units ? ARQ_F_LAST : 0;
        f.data = data;
        f.data_len = (uint16_t)pl;
        o->len[o->n] = (uint16_t)arq_encode(o->frame[o->n], ARQ_FRAME_MAX, &f);
        o->n++;
        u += k;
    }
    if (o->n) o->frame[o->n - 1][0] |= ARQ_F_BURST_END;
}

static void sent(struct arq *a, uint32_t now, const struct arq_over *o)
{
    a->s.tx_overs++;
    a->s.tx_frames += o->n;
    a->s.tx_air_ms += arq_air_ms(o->mode, o->n);
    a->t_sent = now;
}

/* the longest the station's next over can be, for the ID timer */
static uint32_t next_over_ms(const struct arq *a)
{
    if (a->st == ARQ_RECV) return arq_air_ms(arq_sig_mode(a->rx_bstep), 1);
    uint32_t ms = arq_air_ms(arq_step_mode(a->step), a->burst ? a->burst : 1u);
    if (a->awaiting && a->step > 0 && arq_air_ms(arq_step_mode(a->step - 1u), 1) > ms)
        ms = arq_air_ms(arq_step_mode(a->step - 1u), 1);            /* a repeat may step down */
    return ms;
}

/* the busy check before OPEN, BEACON or a turn: 1 when clear to key */
static int busy_ok(struct arq *a, uint32_t now)
{
    if (!a->busy_check || a->forced) return 1;
    if (a->held) return 0;
    if (a->busy_now) {
        if (!a->busy_left) { a->held = 1; a->ev |= ARQ_EV_BUSY; return 0; }
        a->busy_left--;
        a->s.busy_waits++;
        a->t_due = now + 2000u + rnd(a) % 6001u;
        return 0;
    }
    if (!after(now, a->t_clear + a->c.listen_ms)) { a->t_due = a->t_clear + a->c.listen_ms; return 0; }
    return 1;
}

int arq_poll(struct arq *a, uint32_t now, struct arq_over *o, uint32_t *next)
{
    struct arq_frame f;
    *next = now + 1000u;
    if (!a->rng) return 0;                  /* unseeded (arq_init refused) */
    if (a->t_heard && !after(now, a->t_heard + a->c.gap_ms)) { *next = a->t_heard + a->c.gap_ms; return 0; }
    memset(&f, 0, sizeof f);
    if (a->st != ARQ_IDLE && !a->held) {
        uint32_t last = (int32_t)(a->t_sent - a->t_heard) > 0 ? a->t_sent : a->t_heard;
        if (after(now, last + a->c.idle_ms)) { end(a, ARQ_END_IDLE); return 0; }
    }
    if (a->reply) {
        f.session = a->reply == ARQ_CLOSE_ACK && a->st == ARQ_IDLE ? a->last_session : a->session;
        f.type = a->reply;
        strcpy(f.call, a->c.call);
        if (a->reply == ARQ_OPEN_ACK) { f.target = arq_crc24(a->peer); f.flags = a->c.steps; f.snr = a->open_snr; }
        if (a->reply == ARQ_CLOSE_ACK) f.result = a->close_result;
        sig_over(o, arq_sig_mode(a->reply == ARQ_OPEN_ACK ? 0 : a->rx_want_step), &f);
        a->reply = 0;
        a->t_id = now;                      /* OPEN_ACK and CLOSE_ACK carry the call */
        sent(a, now, o);
        if (a->close_now) { a->close_now = 0; end(a, ARQ_END_DONE); }
        else if (a->st == ARQ_SEND) a->t_due = now + arq_air_ms(o->mode, 1) + a->c.turn_ms;
        return 1;
    }
    if (a->st == ARQ_IDLE) return 0;
    /* an ACK whose burst's last frame went unheard waits while the channel is busy (the rest
     * of the burst), up to the longest burst after the last frame heard */
    int ack_clear = a->rx_burst_end || !a->busy_now ||
                    after(now, a->t_heard + arq_air_ms(arq_step_mode(a->rx_bstep), ARQ_BURST_MAX));
    int my_over = (a->st == ARQ_RECV && a->ack_pending && after(now, a->t_ack_due) && ack_clear) ||
                  (a->st == ARQ_SEND && after(now, a->t_due));      /* a repeat after a miss too */
    /* the ID goes before an over that would end past the interval since the call last went out */
    if (my_over && after(now + next_over_ms(a), a->t_id + a->c.id_ms) && (a->st != ARQ_SEND || busy_ok(a, now))) {
        f.type = ARQ_ID;
        f.session = a->session;
        strcpy(f.call, a->c.call);
        strcpy(f.grid, a->c.grid);
        sig_over(o, arq_sig_mode(a->sending ? a->step : a->rx_want_step), &f);
        a->t_id = now;
        a->s.ids++;
        sent(a, now, o);
        uint32_t t = now + arq_air_ms(o->mode, 1);
        if (a->st == ARQ_RECV) a->t_ack_due = t; else a->t_due = t;
        *next = t;
        return 1;
    }
    switch (a->st) {
    case ARQ_RECV:
        if (a->ack_pending) {
            if (!after(now, a->t_ack_due)) { *next = a->t_ack_due; return 0; }
            if (!ack_clear) return 0;       /* the rest of the burst is on air */
            make_ack(a, &f);
            sig_over(o, arq_sig_mode(a->rx_bstep), &f);
            a->ack_pending = 0;
            sent(a, now, o);
            return 1;
        }
        return 0;
    case ARQ_CALLING:
    case ARQ_SEND:
    case ARQ_CLOSING:
        if (a->awaiting) {
            if (!after(now, a->t_due)) { *next = a->t_due; return 0; }
            a->awaiting = 0;                /* no answer */
            a->misses++;
            a->s.retries++;
            if (a->st == ARQ_SEND && a->step > 0 && a->misses >= 2) {
                a->step--;
                a->misses = 0;
                a->s.step_downs++;
            }
            if (a->st == ARQ_SEND) a->burst = 1;
            if (a->misses >= a->c.tries) { end(a, a->st == ARQ_CLOSING ? ARQ_END_DONE : ARQ_END_LOST); return 0; }
            a->t_due = now;
        }
        if (!after(now, a->t_due)) { *next = a->t_due; return 0; }
        if (a->st != ARQ_CLOSING && !busy_ok(a, now)) { *next = a->t_due; return 0; }
        /* a CLOSE_ACK lost at a turn: the new sender's burst holds the repeat off */
        if (a->st == ARQ_CLOSING && a->close_turn && a->misses && a->busy_now) { *next = now + 250u; return 0; }
        a->busy_check = 0;
        a->held = 0;
        if (a->st == ARQ_CALLING) {
            f.type = ARQ_OPEN;
            f.session = a->session;
            f.target = arq_crc24(a->peer);
            f.steps = a->c.steps;
            strcpy(f.call, a->c.call);
            sig_over(o, arq_sig_mode(0), &f);
            a->t_id = now;
            a->t_due = now + reply_wait(a, o->mode, 1, o->mode);
        } else {
            if (a->st == ARQ_SEND && (!a->queued || a->tx_base >= a->tx_units)) {
                a->st = ARQ_CLOSING;
                a->close_turn = a->peer_has_data;
                a->misses = 0;
            }
            if (a->st == ARQ_CLOSING) {
                f.type = ARQ_CLOSE;
                f.session = a->session;
                f.flags = a->close_turn ? ARQ_F_YOUR_TURN : 0;
                strcpy(f.call, a->c.call);
                sig_over(o, arq_sig_mode(a->step), &f);
                a->t_id = now;
                a->t_due = now + reply_wait(a, o->mode, 1, o->mode);
            } else {
                build_burst(a, o);
                a->tx_started = 1;
                a->t_due = now + reply_wait(a, o->mode, o->n, arq_sig_mode(a->step));
            }
        }
        a->awaiting = 1;
        sent(a, now, o);
        *next = a->t_due;
        return 1;
    default:
        return 0;
    }
}
