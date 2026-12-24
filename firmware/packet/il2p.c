/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: IL2P framing. See il2p.h.
 *
 * Choices the draft leaves open (docs/reports/il2p.md lists them):
 * - payload blocks: the larger blocks (one byte longer) go first;
 * - "zero as its first root" is read as 2^0, with 2 the primitive element;
 * - header bit 7 of byte 0, reserved in the draft, is the FEC level in
 *   Dire Wolf 1.8.1 (#170): 1 for 16 parity bytes a block, the only level
 *   the draft describes. Sent as 1, always. A received header with it 0 is
 *   decoded at the lower level, by the rule Aram measured with Dire Wolf
 *   1.8.1 on #170 over payloads of 2 to 257 bytes: blocks of up to 247
 *   bytes, and 2 * (small / 62 + 1) parity bytes in every block of the
 *   frame. Not measured, so done as at the higher level: a 1-byte payload,
 *   payloads over 257 bytes (none fit a frame here past 328), which of two
 *   unequal blocks goes first (the larger here), and the blocks'
 *   scrambling and first root;
 * - IL2P PID 2 ("yy10yyyy or yy01yyyy") can't name one AX.25 PID, so the
 *   encoder sends those frames as type 0, and a received PID 2 gives 0x20;
 * - the S-frame control map has no P/F bit: an S frame with P/F set goes as
 *   type 0, and a received S-frame control with bit 6 set is refused;
 * - type 1 is used only for callsigns of A-Z and 0-9 (padded with spaces),
 *   and a received type 1 header with any other callsign is refused, which
 *   also catches some headers the 2 parity bytes miscorrect.
 */
#include "il2p.h"
#include "rs.h"

#include <string.h>

static struct rs_code rs_hdr, rs_blk;
static bool rs_ready;

static void codes(void)
{
    if (rs_ready) return;
    rs_init(&rs_hdr, IL2P_HDR_PARITY, 0u);
    rs_init(&rs_blk, IL2P_BLOCK_PARITY, 0u);
    rs_ready = true;
}

/* ---- scrambling, bit by bit, most significant bit first ---- */

static inline unsigned getbit(const uint8_t *p, size_t i)
{
    return (p[i >> 3] >> (7u - (i & 7u))) & 1u;
}

static inline void setbit(uint8_t *p, size_t i, unsigned v)
{
    uint8_t m = (uint8_t)(1u << (7u - (i & 7u)));
    if (v) p[i >> 3] |= m; else p[i >> 3] &= (uint8_t)~m;
}

/* the draft's transmit register: nine cells, data in at cell 1 with the
 * feedback from cell 9 added, the feedback added again between cells 5 and 6,
 * and the output taken there. Output starts 5 bits late, so 5 more bits are
 * clocked through at the end to empty it. */
void il2p_scramble(uint8_t *p, size_t n)
{
    uint8_t s[9] = { 0, 0, 0, 0, 0, 1, 1, 1, 1 };
    size_t total = n * 8u;
    for (size_t t = 0; t < total + 5u; t++) {
        unsigned in = t < total ? getbit(p, t) : 0u;
        unsigned fb = s[8];
        unsigned x = s[4] ^ fb;
        for (unsigned i = 8; i > 0; i--) s[i] = s[i - 1u];
        s[5] = (uint8_t)x;
        s[0] = (uint8_t)(in ^ fb);
        if (t >= 5u) setbit(p, t - 5u, x);
    }
}

/* the draft's receive register: data in at cell 1, added between cells 5 and
 * 6, and added to cell 9 for the output */
void il2p_descramble(uint8_t *p, size_t n)
{
    uint8_t r[9] = { 1, 1, 1, 1, 1, 0, 0, 0, 0 };
    size_t total = n * 8u;
    for (size_t t = 0; t < total; t++) {
        unsigned d = getbit(p, t);
        unsigned out = r[8] ^ d;
        unsigned x = r[4] ^ d;
        for (unsigned i = 8; i > 0; i--) r[i] = r[i - 1u];
        r[5] = (uint8_t)x;
        r[0] = (uint8_t)d;
        setbit(p, t, out);
    }
}

/* ---- the header ---- */

struct hdr {
    uint8_t dst[6], src[6];       /* 6-bit codes, the character less 0x20 */
    uint8_t dssid, sssid, ui, pid, ctl, type, max_fec;
    uint16_t count;
};

/* header byte 0 bit 7, both types: 1 = 16 parity bytes a payload block */
#define HDR_MAX_FEC 0x80u

static const uint8_t pid_ax[16] = { 0, 0, 0x20, 0x01, 0x06, 0x07, 0x08, 0, 0, 0, 0,
                                    0xCC, 0xCD, 0xCE, 0xCF, 0xF0 };
/* U-frame opcodes 0..7 as AX.25 control bytes (P/F clear); 1 command only,
 * 0 response only, 2 either */
static const uint8_t u_ax[8]  = { 0x2F, 0x43, 0x0F, 0x63, 0x87, 0x03, 0xAF, 0xE3 };
static const uint8_t u_cmd[8] = { 1, 1, 0, 0, 0, 2, 2, 2 };

static bool pid_future(unsigned c) { return c >= 7u && c <= 10u; }

static int pid_code(uint8_t pid)
{
    for (unsigned c = 3; c < 16u; c++)
        if (!pid_future(c) && pid_ax[c] == pid) return (int)c;
    return -1;
}

/* A-Z and 0-9, at least one, spaces only after the last */
static bool call_ok(const uint8_t *ch)
{
    bool end = false;
    for (unsigned i = 0; i < 6u; i++) {
        uint8_t c = ch[i];
        if (c == ' ') { if (i == 0) return false; end = true; continue; }
        if (end) return false;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
    }
    return true;
}

static void hdr_pack(const struct hdr *h, uint8_t *b)
{
    memset(b, 0, IL2P_HDR_BYTES);
    if (h->type) {
        for (unsigned i = 0; i < 6u; i++) { b[i] = h->dst[i] & 0x3Fu; b[6u + i] = h->src[i] & 0x3Fu; }
        b[12] = (uint8_t)((h->dssid << 4) | (h->sssid & 15u));
        if (h->ui) b[0] |= 0x40u;
        for (unsigned i = 0; i < 4u; i++) if ((h->pid >> (3u - i)) & 1u) b[1u + i] |= 0x40u;
        for (unsigned i = 0; i < 7u; i++) if ((h->ctl >> (6u - i)) & 1u) b[5u + i] |= 0x40u;
        b[1] |= 0x80u;
    }
    for (unsigned i = 0; i < 10u; i++) if ((h->count >> (9u - i)) & 1u) b[2u + i] |= 0x80u;
    b[0] |= HDR_MAX_FEC;                /* our blocks always carry 16 */
}

static void hdr_unpack(const uint8_t *b, struct hdr *h)
{
    memset(h, 0, sizeof *h);
    for (unsigned i = 0; i < 6u; i++) { h->dst[i] = b[i] & 0x3Fu; h->src[i] = b[6u + i] & 0x3Fu; }
    h->dssid = b[12] >> 4;
    h->sssid = b[12] & 15u;
    h->ui = (b[0] >> 6) & 1u;
    for (unsigned i = 0; i < 4u; i++) h->pid = (uint8_t)((h->pid << 1) | ((b[1u + i] >> 6) & 1u));
    for (unsigned i = 0; i < 7u; i++) h->ctl = (uint8_t)((h->ctl << 1) | ((b[5u + i] >> 6) & 1u));
    h->type = b[1] >> 7;
    h->max_fec = (b[0] & HDR_MAX_FEC) ? 1u : 0u;
    for (unsigned i = 0; i < 10u; i++) h->count = (uint16_t)((h->count << 1) | (b[2u + i] >> 7));
}

/* AX.25 header to type 1 fields; false when it doesn't fit type 1 */
static bool translate(const uint8_t *f, size_t len, struct hdr *h, size_t *off)
{
    memset(h, 0, sizeof *h);
    if (len < AX25_FRAME_MIN) return false;
    if ((f[6] & 1u) || !(f[13] & 1u)) return false;          /* digipeaters */
    for (unsigned a = 0; a < 2u; a++) {
        const uint8_t *p = f + 7u * a;
        uint8_t ch[6];
        for (unsigned i = 0; i < 6u; i++) {
            if (p[i] & 1u) return false;
            ch[i] = p[i] >> 1;
        }
        if (!call_ok(ch) || (p[6] & 0x60u) != 0x60u) return false;
        for (unsigned i = 0; i < 6u; i++) (a ? h->src : h->dst)[i] = (uint8_t)(ch[i] - 0x20u);
    }
    h->dssid = (f[6] >> 1) & 15u;
    h->sssid = (f[13] >> 1) & 15u;
    unsigned cd = f[6] >> 7, cs = f[13] >> 7;
    if (cd == cs) return false;                               /* AX.25 v1 style */
    unsigned c = cd, ctl = f[14], pf = (ctl >> 4) & 1u;
    if (!(ctl & 1u)) {                                        /* I frame */
        if (!c || len < 16u) return false;
        int pc = pid_code(f[15]);
        if (pc < 0) return false;
        h->pid = (uint8_t)pc;
        h->ctl = (uint8_t)((pf << 6) | (((ctl >> 5) & 7u) << 3) | ((ctl >> 1) & 7u));
        *off = 16u;
    } else if ((ctl & 3u) == 1u) {                            /* S frame */
        if (pf || len != 15u) return false;
        h->pid = 0;
        h->ctl = (uint8_t)((((ctl >> 5) & 7u) << 3) | (c << 2) | ((ctl >> 2) & 3u));
        *off = 15u;
    } else {                                                  /* U frame */
        int op = -1;
        for (unsigned k = 0; k < 8u; k++) if (u_ax[k] == (ctl & 0xEFu)) op = (int)k;
        if (op < 0) return false;                             /* SABME and others */
        if ((u_cmd[op] == 1u && !c) || (u_cmd[op] == 0u && c)) return false;
        h->ctl = (uint8_t)((pf << 6) | ((unsigned)op << 3) | (c << 2));
        if (op == 5) {
            if (len < 16u) return false;
            int pc = pid_code(f[15]);
            if (pc < 0) return false;
            h->ui = 1;
            h->pid = (uint8_t)pc;
            *off = 16u;
        } else {
            h->pid = 1;
            *off = 15u;
        }
    }
    h->type = 1;
    return true;
}

/* type 1 fields back to the AX.25 header: its length, 0 for type 0, -1 when
 * the fields make no sense */
static int rebuild_head(const struct hdr *h, uint8_t *out, size_t max)
{
    if (!h->type) return 0;
    uint8_t dc[6], sc[6];
    for (unsigned i = 0; i < 6u; i++) { dc[i] = (uint8_t)(h->dst[i] + 0x20u); sc[i] = (uint8_t)(h->src[i] + 0x20u); }
    if (!call_ok(dc) || !call_ok(sc) || pid_future(h->pid)) return -1;
    unsigned ctl = h->ctl, pf = (ctl >> 6) & 1u, c = (ctl >> 2) & 1u, op = (ctl >> 3) & 7u;
    uint8_t ax;
    int pidb = -1;
    if (h->ui) {
        if (h->pid < 2u || op != 5u || (ctl & 3u)) return -1;
        ax = (uint8_t)(0x03u | (pf << 4));
        pidb = pid_ax[h->pid];
    } else if (h->pid == 0u) {
        if ((ctl & 0x40u) || h->count) return -1;
        ax = (uint8_t)((op << 5) | ((ctl & 3u) << 2) | 1u);
    } else if (h->pid == 1u) {
        if (op == 5u || (ctl & 3u)) return -1;
        if ((u_cmd[op] == 1u && !c) || (u_cmd[op] == 0u && c)) return -1;
        ax = (uint8_t)(u_ax[op] | (pf << 4));
    } else {
        c = 1;
        ax = (uint8_t)((op << 5) | (pf << 4) | ((ctl & 7u) << 1));
        pidb = pid_ax[h->pid];
    }
    size_t head = pidb >= 0 ? 16u : 15u;
    if (max < head) return -1;
    for (unsigned i = 0; i < 6u; i++) { out[i] = (uint8_t)(dc[i] << 1); out[7u + i] = (uint8_t)(sc[i] << 1); }
    out[6] = (uint8_t)((c << 7) | 0x60u | (h->dssid << 1));
    out[13] = (uint8_t)(((c ^ 1u) << 7) | 0x60u | (h->sssid << 1) | 1u);
    out[14] = ax;
    if (pidb >= 0) out[15] = (uint8_t)pidb;
    return (int)head;
}

/* ---- payload blocks ---- */

/* the lower FEC level (header bit 7 = 0): most data bytes in a block */
#define LOW_BLOCK_DATA 247u

struct layout { size_t nb, small, nlarge, parity; };

/* payload blocks for a count at a FEC level (true = the higher, 16 parity
 * bytes): the coded bytes. The larger blocks are one byte longer. */
static size_t lay_out(size_t count, bool max_fec, struct layout *l)
{
    size_t data = max_fec ? IL2P_BLOCK_DATA : LOW_BLOCK_DATA;
    l->nb = (count + data - 1u) / data;
    l->small = l->nb ? count / l->nb : 0u;
    l->nlarge = l->nb ? count - l->nb * l->small : 0u;
    l->parity = max_fec ? IL2P_BLOCK_PARITY : 2u * (l->small / 62u + 1u);
    return count + l->nb * l->parity;
}

size_t il2p_payload_coded(size_t count)
{
    struct layout l;
    return lay_out(count, true, &l);
}

size_t il2p_encode(const uint8_t *frame, size_t len, bool type1, uint8_t *out, size_t max)
{
    codes();
    if (len < AX25_FRAME_MIN || len > IL2P_PAYLOAD_MAX) return 0;
    struct hdr h;
    size_t off = 0;
    bool t1 = type1 && translate(frame, len, &h, &off);
    if (t1) {                                   /* only when nothing is lost */
        uint8_t chk[16];
        h.count = (uint16_t)(len - off);
        int head = rebuild_head(&h, chk, sizeof chk);
        t1 = head == (int)off && memcmp(chk, frame, off) == 0;
    }
    if (!t1) { memset(&h, 0, sizeof h); off = 0; }
    h.count = (uint16_t)(len - off);
    const uint8_t *pl = frame + off;
    size_t need = IL2P_HDR_CODED + il2p_payload_coded(h.count);
    if (need > max) return 0;
    hdr_pack(&h, out);
    il2p_scramble(out, IL2P_HDR_BYTES);
    rs_encode(&rs_hdr, out, IL2P_HDR_BYTES, out + IL2P_HDR_BYTES);
    struct layout l;
    size_t o = IL2P_HDR_CODED;
    lay_out(h.count, true, &l);
    for (size_t b = 0; b < l.nb; b++) {
        size_t sz = l.small + (b < l.nlarge ? 1u : 0u);
        memcpy(out + o, pl, sz);
        il2p_scramble(out + o, sz);
        rs_encode(&rs_blk, out + o, sz, out + o + sz);
        o += sz + IL2P_BLOCK_PARITY;
        pl += sz;
    }
    return o;
}

/* header bytes (coded) to fields and the AX.25 head in frame: the head's
 * length, or -1. fixed gets the bytes corrected. */
static int hdr_decode(const uint8_t *in, struct hdr *h, int *fixed, uint8_t *frame, size_t max)
{
    uint8_t c[IL2P_HDR_CODED];
    memcpy(c, in, sizeof c);
    int f = rs_decode(&rs_hdr, c, sizeof c);
    if (f < 0) return -1;
    il2p_descramble(c, IL2P_HDR_BYTES);
    hdr_unpack(c, h);
    *fixed = f;
    if (h->count > IL2P_PAYLOAD_MAX) return -1;
    if (!h->type && h->count < AX25_FRAME_MIN) return -1;
    int head = rebuild_head(h, frame, max);
    if (head < 0 || (size_t)head + h->count > max) return -1;
    return head;
}

/* a lower-level frame's AX.25 head: a well-formed address field, a control
 * byte of a known type (I; S: RR, RNR, REJ, SREJ; a U type IL2P's header
 * carries, or SABME) and, for UI, a PID IL2P's header carries. Dire Wolf
 * 1.8.1 passed a frame with control 0x0B and PID 0x74 and its addresses
 * intact (Aram, #179): the address field alone isn't enough. */
static bool low_frame_ok(const uint8_t *f, size_t w)
{
    size_t k = ax25_addr_len(f, w);
    if (!k) return false;
    uint8_t c = f[k];
    if (!(c & 1u) || (c & 3u) == 1u) return true;
    uint8_t u = (uint8_t)(c & 0xEFu);                   /* U, P/F cleared */
    if (u == 0x03u) return k + 1u < w && pid_code(f[k + 1u]) >= 0;   /* UI */
    if (u == 0x6Fu) return true;                        /* SABME */
    for (unsigned i = 0; i < 8u; i++) if (u_ax[i] == u) return true;
    return false;
}

/* il2p_decode; *refused is set when a lower-level frame's blocks decoded
 * but its AX.25 head failed low_frame_ok */
static size_t decode(const uint8_t *in, size_t n, uint8_t *frame, size_t max, int *fixed, size_t *used,
                     bool *refused)
{
    codes();
    if (n < IL2P_HDR_CODED) return 0;
    struct hdr h;
    int fx = 0;
    int head = hdr_decode(in, &h, &fx, frame, max);
    if (head < 0) return 0;
    struct layout l;
    size_t coded = lay_out(h.count, h.max_fec, &l);
    if (IL2P_HDR_CODED + coded > n) return 0;
    /* the lower level's codes: 2 parity bytes is the header's code; 4, 6
     * and 8 are made here, once a frame, so they hold no RAM between frames */
    struct rs_code low;
    const struct rs_code *rc = &rs_blk;
    if (!h.max_fec) {
        if (l.parity == IL2P_HDR_PARITY) rc = &rs_hdr;
        else { rs_init(&low, (unsigned)l.parity, 0u); rc = &low; }
    }
    size_t o = IL2P_HDR_CODED, w = (size_t)head;
    for (size_t b = 0; b < l.nb; b++) {
        size_t sz = l.small + (b < l.nlarge ? 1u : 0u);
        uint8_t blk[RS_NN];
        memcpy(blk, in + o, sz + l.parity);
        int f = rs_decode(rc, blk, sz + l.parity);
        if (f < 0) return 0;
        fx += f;
        il2p_descramble(blk, sz);
        memcpy(frame + w, blk, sz);
        w += sz;
        o += sz + l.parity;
    }
    /* with 2 to 8 parity bytes a block and no CRC, random bytes behind a
     * sound header pass as a lower-level frame too often (one 60-byte block
     * with 2 parity bytes in test_il2p's random run): those frames are taken
     * only with a sound AX.25 head. Type 1 rebuilt its addresses from the
     * header, whose callsigns call_ok has checked already. */
    if (!h.max_fec && !low_frame_ok(frame, w)) {
        if (refused) *refused = true;
        return 0;
    }
    if (fixed) *fixed = fx;
    if (used) *used = o;
    return w;
}

size_t il2p_decode(const uint8_t *in, size_t n, uint8_t *frame, size_t max, int *fixed, size_t *used)
{
    return decode(in, n, frame, max, fixed, used, NULL);
}

int il2p_header_type(const uint8_t *in, size_t n)
{
    codes();
    if (n < IL2P_HDR_CODED) return -1;
    uint8_t c[IL2P_HDR_CODED];
    memcpy(c, in, sizeof c);
    if (rs_decode(&rs_hdr, c, sizeof c) < 0) return -1;
    il2p_descramble(c, IL2P_HDR_BYTES);
    return c[1] >> 7;
}

/* ---- line levels ---- */

struct lw { uint8_t *p; size_t max, n; };

static bool put_byte(struct lw *w, uint8_t b)
{
    if (w->n + 8u > w->max) return false;
    for (int i = 7; i >= 0; i--) {
        uint8_t m = (uint8_t)(1u << (w->n & 7u));
        if ((b >> i) & 1u) w->p[w->n >> 3] |= m; else w->p[w->n >> 3] &= (uint8_t)~m;
        w->n++;
    }
    return true;
}

size_t il2p_tx_build(const uint8_t *frame, size_t len, unsigned pre, unsigned tail,
                     uint8_t *levels, size_t max_bits)
{
    uint8_t coded[IL2P_CODED_MAX];
    size_t n = il2p_encode(frame, len, true, coded, sizeof coded);
    if (!n) return 0;
    struct lw w = { levels, max_bits, 0 };
    bool ok = true;
    for (unsigned i = 0; i < pre; i++) ok &= put_byte(&w, 0x55u);
    ok &= put_byte(&w, (uint8_t)(IL2P_SYNC >> 16));
    ok &= put_byte(&w, (uint8_t)(IL2P_SYNC >> 8));
    ok &= put_byte(&w, (uint8_t)IL2P_SYNC);
    for (size_t i = 0; i < n; i++) ok &= put_byte(&w, coded[i]);
    for (unsigned i = 0; i < tail; i++) ok &= put_byte(&w, 0x55u);
    return ok ? w.n : 0u;
}

/* ---- receive ---- */

enum { RX_HUNT, RX_HEADER, RX_PAYLOAD, RX_PAYLOAD_LOW };

void il2p_rx_init(struct il2p_rx *r)
{
    memset(r, 0, sizeof *r);
    codes();
}

static void rx_hunt(struct il2p_rx *r)
{
    r->state = RX_HUNT;
    r->sr = 0;
}

void il2p_rx_level(struct il2p_rx *r, int level, hdlc_frame_cb cb, void *ctx)
{
    unsigned bit = level ? 1u : 0u;
    if (r->state == RX_HUNT) {
        r->sr = ((r->sr << 1) | bit) & 0xFFFFFFu;
        unsigned d = 0;
        for (uint32_t x = r->sr ^ IL2P_SYNC; x; x &= x - 1u) d++;
        if (d > 1u && d < 23u) return;
        r->invert = d >= 23u;
        r->state = RX_HEADER;
        r->need = IL2P_HDR_CODED;
        r->got = 0;
        r->nbits = 0;
        return;
    }
    r->byte = (uint8_t)((r->byte << 1) | (bit ^ r->invert));
    if (++r->nbits < 8u) return;
    r->nbits = 0;
    r->buf[r->got++] = r->byte;
    if (r->got < r->need) return;
    if (r->state == RX_HEADER) {
        struct hdr h;
        int fx;
        int hd = hdr_decode(r->buf, &h, &fx, r->frame, sizeof r->frame);
        if (hd < 0) {
            r->bad_header++;
            rx_hunt(r);
            return;
        }
        struct layout l;    /* at most IL2P_CODED_MAX at either level */
        r->need = (uint16_t)(IL2P_HDR_CODED + lay_out(h.count, h.max_fec, &l));
        r->state = h.max_fec ? RX_PAYLOAD : RX_PAYLOAD_LOW;
        if (r->got < r->need) return;
    }
    int fx = 0;
    bool refused = false;
    size_t len = decode(r->buf, r->got, r->frame, sizeof r->frame, &fx, NULL, &refused);
    if (len) {
        r->frames++;
        r->low = r->state == RX_PAYLOAD_LOW;
        r->low_fec += r->low;
        r->fixed += (uint32_t)fx;
        cb(ctx, r->frame, len);
    } else if (refused) {
        r->bad_ax25++;
    } else {
        r->bad_payload++;
    }
    rx_hunt(r);
}
