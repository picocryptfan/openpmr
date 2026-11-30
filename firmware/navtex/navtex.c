/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the NavTex receiver (see navtex.h).
 */
#include <string.h>
#include "navtex.h"

/* A-Z, CR, LF, letters, figures, space, blank, alpha, beta, RQ: ITU-R M.476-5
 * Tables 1 and 2 (M.625-4 Table 1), B = 1, the element sent first (bit
 * position 1) in bit 6. Checked against the texts (decoders-verify). */
const uint8_t navtex_code[NTX_NSYM] = {
    0x71, 0x27, 0x5C, 0x65, 0x35, 0x6C, 0x56, 0x4B, 0x59, 0x74, 0x3C, 0x53, 0x4E,
    0x4D, 0x47, 0x5A, 0x3A, 0x55, 0x69, 0x17, 0x39, 0x1E, 0x72, 0x2E, 0x6A, 0x63,
    0x0F, 0x1B, 0x2D, 0x36, 0x1D, 0x2B, 0x78, 0x66, 0x33,
};
/* the figures case of A-Z (M.476 Table 1); 0 where none: D is "who are you",
 * F, G and H are unassigned, J is the bell */
static const char figs_of[26] = {
    '-', '?', ':', 0, '3', 0, 0, 0, '8', 0, '(', ')', '.',
    ',', '9', '0', '1', '4', '\'', '5', '7', '=', '2', '/', '6', '+',
};

/* phasing (M.476 2.2 and 3.2.1.2): phasing signal 2 (RQ) in the DX slots,
 * phasing signal 1 (alpha) in the RX slots */
#define DX_PHASE NTX_RQ
#define RX_PHASE NTX_ALPHA
enum { ST_IDLE, ST_HDR, ST_MSG };

int navtex_symbol(uint8_t word)
{
    for (int i = 0; i < NTX_NSYM; i++)
        if (navtex_code[i] == word) return i;
    return -1;
}

int navtex_text_words(char c, bool *figs, uint8_t out[2])
{
    int sym = -1, f = -1;
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') { sym = c - 'A'; f = 0; }
    else if (c == '\r') sym = NTX_CR;
    else if (c == '\n') sym = NTX_LF;
    else if (c == ' ') sym = NTX_SP;
    else for (int i = 0; i < 26; i++) if (figs_of[i] && figs_of[i] == c) { sym = i; f = 1; }
    if (sym < 0) return 0;
    int n = 0;
    if (f >= 0 && f != (int)*figs) { out[n++] = navtex_code[f ? NTX_FIGS : NTX_LTRS]; *figs = f; }
    out[n++] = navtex_code[sym];
    return n;
}

void navtex_cfg_default(struct navtex_cfg *c, float fs)
{
    c->fs = fs; c->centre_hz = 1000.0f; c->invert = false; c->timeout_s = 10.0f;
}

bool navtex_init(struct navtex_rx *r, const struct navtex_cfg *c, navtex_cb cb, void *user)
{
    if (!cb || c->fs < 4000.0f || c->centre_hz < 300.0f || c->centre_hz > 0.4f * c->fs || c->timeout_s <= 0.0f) return false;
    memset(r, 0, sizeof *r);
    float lo = c->centre_hz - 85.0f, hi = c->centre_hz + 85.0f;
    if (!fsk_rx_init(&r->dm, c->fs, 100.0f, c->invert ? lo : hi, c->invert ? hi : lo)) return false;
    r->cb = cb; r->user = user;
    r->timeout = (uint32_t)(c->timeout_s * c->fs);
    r->phase = -1;
    return true;
}

bool navtex_locked(const struct navtex_rx *r) { return r->phase >= 0; }

static void end_msg(struct navtex_rx *r, bool complete)
{
    r->msg.complete = complete;
    r->state = ST_IDLE;
    r->cb(r->user, NAVTEX_MSG_END, 0, &r->msg);
}

static int dig(char c) { return c >= '0' && c <= '9' ? c - '0' : -1; }

static void on_char(struct navtex_rx *r, char c)
{
    r->cb(r->user, NAVTEX_CHAR, c, NULL);
    memmove(r->win, r->win + 1, 3);
    r->win[3] = c;
    bool zczc = memcmp(r->win, "ZCZC", 4) == 0;
    if (r->state != ST_IDLE) r->idle = 0;
    if (zczc) {
        if (r->state == ST_MSG) end_msg(r, false);
        r->state = ST_HDR; r->hdr_n = 0; r->idle = 0;
        return;
    }
    if (r->state == ST_HDR) {
        if (c == ' ' && r->hdr_n == 0) return;
        r->hdr[r->hdr_n++] = c;
        if (r->hdr_n < 4) return;
        memset(&r->msg, 0, sizeof r->msg);
        r->msg.station = r->hdr[0]; r->msg.subject = r->hdr[1];
        int a = dig(r->hdr[2]), b = dig(r->hdr[3]);
        r->msg.number = a >= 0 && b >= 0 ? 10 * a + b : -1;
        r->state = ST_MSG;
        memset(r->win, 0, 4);
        r->cb(r->user, NAVTEX_MSG_START, 0, &r->msg);
    } else if (r->state == ST_MSG) {
        r->msg.chars++;
        if (c == '*') r->msg.errors++;
        if (memcmp(r->win, "NNNN", 4) == 0) {
            r->msg.chars -= 4;                 /* the NNNN is not text */
            end_msg(r, true);
        }
    }
}

static void on_slot(struct navtex_rx *r, uint8_t w)
{
    uint32_t s = r->slot++;
    r->ring[s & 7] = w;
    int sym = navtex_symbol(w);
    float odd = (s & 1) ? 1.0f : -1.0f;       /* evidence "odd slots are RX" is +odd */
    if (sym == DX_PHASE) r->par -= odd;
    if (sym == RX_PHASE) r->par += odd;
    int dsym = s >= 5 ? navtex_symbol(r->ring[(s - 5) & 7]) : -1;
    if (sym >= 0 && sym == dsym && sym != DX_PHASE && sym != RX_PHASE) r->par += 2.0f * odd;
    if (r->par > 20.0f) r->par = 20.0f;
    if (r->par < -20.0f) r->par = -20.0f;
    if (s < 5 || ((s & 1) != 0) != (r->par > 0.0f)) return;   /* not an RX slot */

    int v = dsym >= 0 ? dsym : sym;           /* the DX copy first, else the RX copy */
    if (v == NTX_ALPHA || v == NTX_BETA || v == NTX_RQ || v == NTX_BLANK) return;
    if (v == NTX_LTRS) { r->figs = 0; return; }
    if (v == NTX_FIGS) { r->figs = 1; return; }
    char c = v < 0 ? '*' : v == NTX_CR ? '\r' : v == NTX_LF ? '\n' : v == NTX_SP ? ' '
           : r->figs ? figs_of[v] : (char)('A' + v);
    if (c) on_char(r, c);
}

static void on_bit(struct navtex_rx *r, int b)
{
    r->sr = (uint8_t)(((r->sr << 1) | b) & 0x7F);
    uint8_t p = r->bitn;
    r->bitn = (uint8_t)((p + 1) % 7);
    r->score[p] += ((navtex_symbol(r->sr) >= 0 ? 1.0f : 0.0f) - r->score[p]) * 0.125f;
    /* a new phase only when it is clearly right and the old one clearly gone:
     * text gives a wrong phase up to about 0.75 at times */
    int best = 0;
    for (int i = 1; i < 7; i++) if (r->score[i] > r->score[best]) best = i;
    bool relock = r->phase < 0 ? r->score[best] > 0.8f
                : best != r->phase && r->score[best] > 0.9f && r->score[r->phase] < 0.5f;
    if (relock) { r->phase = (int8_t)best; r->slot = 0; r->par = 0.0f; }
    else if (r->phase >= 0 && r->score[r->phase] < 0.35f) r->phase = -1;
    if (r->phase == (int)p) on_slot(r, r->sr);
}

static void feed1(struct navtex_rx *r, float x)
{
    int b = fsk_rx_feed(&r->dm, x);
    if (b >= 0) on_bit(r, b);
    if (r->state != ST_IDLE && ++r->idle > r->timeout) {
        if (r->state == ST_MSG) end_msg(r, false);
        else r->state = ST_IDLE;
    }
}

void navtex_feed(struct navtex_rx *r, const float *x, size_t n)
{
    for (size_t i = 0; i < n; i++) feed1(r, x[i]);
}

void navtex_feed_s16(struct navtex_rx *r, const int16_t *x, size_t n)
{
    for (size_t i = 0; i < n; i++) feed1(r, (float)x[i] * (1.0f / 32768.0f));
}
