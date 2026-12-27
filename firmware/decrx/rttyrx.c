/* RTTY receive: see textrx.h */
#include <math.h>
#include <string.h>
#include "textrx.h"
/* the squelch: averages over 0.7 s, open over the first ratio, shut under the second (noise alone: about 1.8) */
#define SQ_RATE 0.003f
#define SQ_OPEN 2.2f
#define SQ_SHUT 1.98f
/* what a character costs beside an idle mark, in clear bits. Under the 2 that a start bit read as mark loses, or a path
 * that leaves out the first character of an over is as good as the right one */
#define COST_CHAR 1.5f
/* the end of an over: the stronger tone against the weaker's average (or 1.5 times the weaker now, when that is less: a
 * fade of a clean signal is no end), summed as far as it runs under END_LEVEL; this many bits' worth, and the signal has gone */
#define END_BITS 3u                     /* a character that ends this many bits after the end was under way at it */
#define END_LEVEL 2.1f
#define END_RUN 4.0f
#define END_K 1.5f
#define END_NEAR 40u                    /* bits after the end in which a clear character is still printed: a signal that fades out */
#define END_AGAIN 1.4f                  /* the squelch then starts from this ratio, under noise's own */
/* or was it a fade? What is read after the end waits. The stronger tone against the weaker's average, summed as far as it
 * runs over BACK_LEVEL: this many bits' worth, and the signal is back, so it is printed; if it stays away it is dropped */
#define BACK_LEVEL 2.2f
#define BACK_RUN 6.0f
/* after a station this clear (the tones' averages), a ratio under GAP_LEVEL on average until it is back is the wait for the next one */
#define GAP_AFTER 5.0f
#define GAP_LEVEL 2.6f
#define BACK_WAIT 90u                   /* bits after the end: 2 s at 45 baud */
/* a character's own bits, the weaker tone over the stronger in 255ths: it needs the first with the squelch open, the
 * second where the squelch has only just opened or is about to shut */
#define REST_MAX 128u
#define REST_CLEAR 64u
/* is it RTTY at all? Two tones that something else keys open the squelch too: carriers, other modes, crashes. Only a station's
 * tones change where a character's bits do, so each character is laid beside what a clean one looks like all through, its edges
 * too: the mean square of what is left is about 0.03 clean, 0.25 at the weakest that is read, 0.45 of anything else. What it is
 * under PROOF_FIT (less for a clear signal, whose edges are clear too: morse and other keying are not that near) is summed, half for a character with one edge up and one down, which a slow tone makes too. Characters wait
 * until the sum is PROOF, and those since it was last nothing are printed then; back at nothing, it is no station */
#define PROOF_FIT 0.32f
#define PROOF_CLEAR 3.5f                /* from this ratio of the tones' averages on, */
#define PROOF_STEP 0.18f                /* so much less of it for each 1 more, */
#define PROOF_LEAST 0.38f               /* down to this share */
#define PROOF 0.25f                     /* one clean letter alone is through */
#define PROOF_MOST 1.5f
#define PROOF_GAP 250u                  /* bits without a character (5 s) after which it is asked again */
#define ATC_LEAST 0.3f                  /* a tone's level is taken as this share of the other's at the least */

/* ITA2 by code, the first bit sent lowest; figures as US teleprinters print them */
static const char LTRS[33] = "\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0";
static const char FIGS[33] = "\0" "3\n- \a87\r$4',!:(5\")2#6019?&\0./;\0";
enum { B_FIGS = 0x1B, B_LTRS = 0x1F, B_SPACE = 0x04 };

char rttyrx_baudot(uint8_t code, bool figs)
{
    code &= 0x1Fu;
    const char c = figs ? FIGS[code] : LTRS[code];
    return c == '\a' ? '\0' : c;
}

void rttyrx_init(struct rttyrx *d, const struct rttyrx_cfg *cfg, textrx_char_cb out, void *user)
{
    memset(d, 0, sizeof *d);
    d->out = out; d->user = user; d->cfg = *cfg;
    textrx_nco_set(&d->nco, cfg->mark_hz + 0.5f * cfg->shift, (float)TEXTRX_FS);
    textrx_nco_set(&d->tone, 0.5f * cfg->shift, (float)RTTYRX_RATE);
    const float spb = (float)RTTYRX_RATE / cfg->baud;             /* 1500 Hz samples a bit */
    d->dec = 1u;
    while (spb / (float)d->dec > (float)RTTYRX_TBIT + 0.4f) d->dec++;
    const float tb = spb / (float)d->dec;                         /* ticks a bit */
    d->tbit = (uint8_t)(tb + 0.5f);
    for (unsigned i = 0; i < 8u; i++) d->at[i] = (uint8_t)((float)i * tb + 0.5f);
}

static void character(struct rttyrx *d, uint8_t code)
{
    if (code == B_FIGS) { d->figs = true; return; }               /* key: figures */
    if (code == B_LTRS) { d->figs = false; return; }
    const char c = rttyrx_baudot(code, d->figs);
    if (code == B_SPACE && d->cfg.usos) d->figs = false;
    if (c) d->out(d->user, c);
}

#define HOW_CHAR 0x20u
/* Where the characters are. Every tick is the end of a character (a start bit, five bits, a stop bit) or of a stretch of
 * mark, and the path that explains the whole signal best is kept: its score at a tick is the better of the score a tick
 * ago with this tick as mark, and the score seven bits ago with a character since. So one bad start or stop bit does not
 * throw the characters after it, as it does when each start bit is hunted for alone.
 *
 * Which path is best is asked once a bit, of the character under way too: the paths that end on a tick of the last
 * character, each with what has come since as a character begun there. Asked only of the paths that end now, a path of
 * wrong starts that happens to end there wins over the right one in the middle of a character: often with two stop bits,
 * which make a character exactly eight bits long, so that a wrong start fits for longer. Characters come out once the
 * path is 2.5 characters old (0.4 s), when later ones hardly change it. */
#define V(back) d->v[(n - (back)) % RTTYRX_RING]
#define S(back) d->s[(n - (back)) % RTTYRX_RING]
/* the score of the path that ends k ticks before n, with what came since as a character under way */
static float under_way(const struct rttyrx *d, uint32_t n, unsigned k)
{
    const unsigned h = d->tbit / 2u;
    float c = 0.0f, size = 0.0f; unsigned a = 0;
    for (unsigned b = 1; a < k; b++) {                            /* its bits so far, the last one in part */
        const unsigned e = d->at[b], w = (e < k ? e : k) - a;
        const float x = V(k + h > e ? k + h - e : 0u);
        c += (float)w * (b == 1u ? -x : fabsf(x)); size += (float)w * fabsf(x);
        a += w;
    }
    return S(k) + c - (k ? COST_CHAR * (float)d->tbit * fminf(1.0f, size / (float)k) : 0.0f);
}
/* the tick the best path ends on */
static uint32_t best_end(const struct rttyrx *d, uint32_t n)
{
    float most = under_way(d, n, 0u); unsigned at = 0;
    for (unsigned k = 1; k < d->at[7]; k++) { const float s = under_way(d, n, k); if (s > most) { most = s; at = k; } }
    return n - at;
}
#define HOW_OPEN 0x40u                  /* the squelch was open */
#define HOW_CLEAR 0x80u                 /* its seven bits are clear by themselves: the weaker tone little beside the stronger */
#define HOW_WAITS 0x80u
/* the character that ends on tick p, asked that: true when it belongs to a station */
static bool station(struct rttyrx *d, uint32_t p, uint8_t code)
{
    const uint32_t from = p - d->tbit / 2u - d->at[7]; const float step = 1.0f / (float)d->tbit; float left = 0.0f;
    if (p - d->last > PROOF_GAP * d->tbit) { d->proof = 0.0f; d->proven = false; d->wn = 0; }
    d->last = p;
    if (d->n - from >= RTTYRX_TRACE) return d->proven;            /* too long ago to ask */
    float was = 1.0f;                                             /* the mark before it, then its start bit, its five bits and its stop bit */
    for (unsigned b = 0; b < 7u; b++) {
        const float is = b == 6u || (b && (code >> (b - 1u) & 1u)) ? 1.0f : -1.0f;
        for (unsigned j = 0; j < d->tbit; j++) {
            const float x = (1.0f / 127.0f) * (float)d->u[(from + b * d->tbit + j) % RTTYRX_TRACE] - (was + (is - was) * step * (float)j);
            left += x * x;
        }
        was = is;
    }
    const uint8_t low = (uint8_t)(~code & 0x1Fu);
    const float share = fmaxf(PROOF_LEAST, fminf(1.0f, 1.0f - PROOF_STEP * (d->hav / (d->lav + 1e-30f) - PROOF_CLEAR)));
    d->proof += (low & (low + 1u) ? 1.0f : 0.5f) * (PROOF_FIT - left * step * (1.0f / 7.0f) / share);   /* key: proof */
    if (d->proof <= 0.0f) { d->proof = 0.0f; d->proven = false; d->wn = 0; }
    else if (d->proof >= PROOF) d->proven = true;
    d->proof = fminf(d->proof, PROOF_MOST);
    return d->proven;
}
static void hold(struct rttyrx *d, uint8_t c)
{
    if (d->wn == RTTYRX_WAIT) { memmove(d->wait, d->wait + 1, RTTYRX_WAIT - 1u); d->wn--; }
    d->wait[d->wn++] = c;
}
static void release(struct rttyrx *d) { for (unsigned i = 0; i < d->wn; i++) character(d, d->wait[i]); d->wn = 0; }
/* back along the path that ends on tick p, and out with the characters up to tick old */
static void print(struct rttyrx *d, uint32_t p, uint32_t old)
{
    const uint32_t n = d->n; uint8_t out[8]; uint32_t at[8]; unsigned k = 0;
    while ((int32_t)(p - d->done) > 0 && n - p < RTTYRX_TRACE - 1u) {
        const uint8_t w = d->how[p % RTTYRX_TRACE];
        if (!(w & HOW_CHAR)) {              /* a mark: the longest run of the walk, so a loop of its own */
            for (p--; p != d->done && !(d->how[p % RTTYRX_TRACE] & HOW_CHAR); p--) ;
            continue;
        }
        /* the squelch then and now; at a signal's first characters it is open now only, and a clear one counts near its end */
        const bool then = (w & HOW_OPEN) != 0u;
        const int32_t past = (int32_t)(p - d->end);
        const bool near = d->over && past < (int32_t)(END_NEAR * d->tbit);
        if (p <= old && k < sizeof out && (int32_t)(p - d->at[7] + d->tbit - d->from) >= 0 && ((then && (d->sq || d->over)) || ((then || d->sq || near) && (w & HOW_CLEAR))))
            at[k] = p, out[k++] = (uint8_t)((w & 0x1Fu) | (d->over && past >= (int32_t)(END_BITS * d->tbit) && !(near && (w & HOW_CLEAR)) ? HOW_WAITS : 0u));
        p -= d->at[7];
    }
    /* one that may be noise's waits; a clear one brings out those before it, or it would come out of order */
    while (k) {
        const uint8_t c = out[--k];
        if (c & HOW_WAITS) { if (d->wn < RTTYRX_WAIT) d->wait[d->wn++] = c & 0x1Fu; }
        else if (station(d, at[k], c)) { release(d); character(d, c); }
        else if (d->proof > 0.0f) hold(d, c);
    }
    if ((int32_t)(old - d->done) > 0) d->done = old;              /* a flush has printed further than this already */
}
static void tick(struct rttyrx *d, float v, float u, float rest)
{
    const uint32_t n = d->n++;
    d->u[n % RTTYRX_TRACE] = (int8_t)(127.0f * u);
    d->v[n % RTTYRX_RING] = v; d->rest[n % RTTYRX_RING] = (uint8_t)(255.0f * rest);
    /* the bit in the middle of whose sum this tick lies ended half a bit ago: the score runs that far behind */
    const float mark = S(1) + V(0);
    const unsigned h = d->tbit / 2u;
    float c = V(h + d->at[0]) - V(h + d->at[6]);                  /* stop, start */
    float size = fabsf(V(h + d->at[0])) + fabsf(V(h + d->at[6]));
    uint8_t code = 0; unsigned r = 0;
    for (unsigned b = 0; b < 7u; b++) r += d->rest[(n - h - d->at[b]) % RTTYRX_RING];
    for (unsigned b = 1; b <= 5u; b++) {
        const float x = V(h + d->at[6u - b]);
        if (x > 0.0f) code |= (uint8_t)(1u << (b - 1u));
        c += fabsf(x); size += fabsf(x);
    }
    /* a character must gain on a mark all through, or an idle mark's noise makes some: a shift to letters has one space (the
     * start bit) to gain by, the others two at the least. In a fade the bits are small, and so is the cost */
    c -= (code == B_LTRS ? 0.5f : 1.0f) * COST_CHAR * fminf(1.0f, size * (1.0f / 7.0f));
    const float chr = S(d->at[7]) + (float)d->tbit * c;
    const bool is = chr > mark && n >= 9u * d->tbit;
    d->s[n % RTTYRX_RING] = is ? chr : mark;
    d->how[n % RTTYRX_TRACE] = (uint8_t)((is ? HOW_CHAR | code : 0u) | (d->sq && r < 7u * REST_MAX ? HOW_OPEN : 0u) | (r < 7u * REST_CLEAR ? HOW_CLEAR : 0u));
    if (n % RTTYRX_RING == 0u) { const float g = d->s[0]; for (unsigned i = 0; i < RTTYRX_RING; i++) d->s[i] -= g; }
    if (n % d->tbit == 0u && n >= 6u * d->at[7]) print(d, best_end(d, n), n - (5u * d->at[7] / 2u));   /* once a bit */
}

/* has the signal gone? The averages take seconds to say so, the longer the louder it was; this takes about a character, so
 * what the noise after it made is still waiting, and is not printed. The characters before it are */
static void ended(struct rttyrx *d, float hi, float lo)
{
    if (d->over && d->doubt) {
        const float r = fminf(hi / (d->lav + 1e-30f), 2.0f * BACK_LEVEL);
        d->seen = fmaxf(0.0f, d->seen + r - BACK_LEVEL); d->way += r;
        if (d->seen <= 0.0f) { d->back0 = d->n; d->way0 = d->way; }
        if (d->seen > BACK_RUN * (float)d->tbit) {
            if (d->r0 > GAP_AFTER && d->way0 < GAP_LEVEL * (float)(d->back0 - d->zone)) {
                print(d, best_end(d, d->n - 1u), d->end + END_BITS * d->tbit); d->wn = 0; d->from = d->back0;
            }
            if (d->proven) release(d);
            d->over = d->doubt = false; d->sq = true; d->gone = 0.0f; d->end = d->n; d->hav = fmaxf(d->hav, SQ_OPEN * d->lav); }
        else if (d->n - d->end > BACK_WAIT * d->tbit) { d->doubt = d->proven = false; d->proof = 0.0f; d->wn = 0; d->sq = false; d->hav = fminf(d->hav, END_AGAIN * d->lav);
            for (uint32_t p = d->n - RTTYRX_TRACE + 1u; p != d->n; p++) d->how[p % RTTYRX_TRACE] &= (uint8_t)~(HOW_OPEN | HOW_CLEAR); }
        return;
    }
    if (!d->sq) { d->gone = 0.0f; if (!d->over) d->end = d->n; return; }
    d->over = false;
    const float ref = fminf(d->lav, END_K * lo);
    d->gone += END_LEVEL - (hi < 2.0f * END_LEVEL * ref ? hi / ref : 2.0f * END_LEVEL);
    if (d->gone <= 0.0f) { d->gone = 0.0f; d->end = d->n; d->r0 = d->hav / (d->lav + 1e-30f); return; }
    if (d->gone < END_RUN * (float)d->tbit) return;
    d->over = d->doubt = true; d->seen = d->way = d->way0 = 0.0f; d->zone = d->back0 = d->n;
}

/* what still waits, printed at once: before a transmission */
void rttyrx_flush(struct rttyrx *d)
{
    if (d->n > 6u * d->at[7]) print(d, best_end(d, d->n - 1u), d->n - 1u);
    d->wn = 0;
}

/* what still waits is dropped: another frequency, or a pause */
void rttyrx_drop(struct rttyrx *d) { d->wn = 0; d->done = d->n; d->proof = 0.0f; d->proven = false; }

/* the dial has moved: what is in doubt is dropped; a station being read is read on */
void rttyrx_moved(struct rttyrx *d) { if (d->over) d->wn = 0; d->proof = fminf(d->proof, PROOF); }

void rttyrx_feed(struct rttyrx *d, const float *x, size_t n)
{
    for (size_t j = 0; j < n; j++) {
        const float a = textrx_sane(x[j]);
        d->ai += a * d->nco.c; d->aq -= a * d->nco.s;
        textrx_nco_step(&d->nco);
        if (++d->k < RTTYRX_DEC) continue;
        d->k = 0;
        const float i = d->ai, q = d->aq, c = d->tone.c, s = d->tone.s;
        d->ai = d->aq = 0.0f;
        textrx_nco_turn(&d->tone);
        d->t[0] += i * c - q * s; d->t[1] += i * s + q * c;       /* mark: up from -shift/2 */
        d->t[2] += i * c + q * s; d->t[3] += q * c - i * s;       /* space: down from +shift/2 */
        if (++d->dk < d->dec) continue;
        d->dk = 0;
        /* each tone over the last bit, the matched filter; the sum is taken fresh once a bit, so no rounding builds up */
        for (unsigned e = 0; e < 4u; e++) {
            d->sum[e] += d->t[e] - d->box[d->bp][e]; d->fresh[e] += d->t[e];
            d->box[d->bp][e] = d->t[e]; d->t[e] = 0.0f;
        }
        if (++d->bp >= d->tbit) { d->bp = 0; for (unsigned e = 0; e < 4u; e++) { d->sum[e] = d->fresh[e]; d->fresh[e] = 0.0f; } }
        float m = sqrtf(d->sum[0] * d->sum[0] + d->sum[1] * d->sum[1]), sp = sqrtf(d->sum[2] * d->sum[2] + d->sum[3] * d->sum[3]);
        if (d->cfg.reverse) { const float t = m; m = sp; sp = t; }   /* key: reverse */
        if (d->n < d->tbit) { tick(d, 0.0f, 0.0f, 1.0f); continue; }          /* the first bit: the sums are still filling */
        if (d->nf <= 0.0f) d->nf = fminf(m, sp) + 1e-30f;
        /* each tone's level: up at once, down over about two characters; the floor from the tone that is off */
        const float dk = 1.0f / (16.0f * (float)d->tbit);
        d->mpk += (m > d->mpk ? 0.25f : dk) * (m - d->mpk);
        d->spk += (sp > d->spk ? 0.25f : dk) * (sp - d->spk);
        if (d->n < 12u * d->tbit) d->nf += (fminf(m, sp) - d->nf) / (float)(d->n - d->tbit + 1u);   /* at first the plain mean */
        else d->nf += 0.006f * (fminf(fminf(m, sp), 2.0f * d->nf) - d->nf);
        /* squelch: the stronger tone well over the weaker, on average (noise alone: about 1.8 times) */
        d->hav += SQ_RATE * (fmaxf(m, sp) - d->hav);
        d->lav += SQ_RATE * (fminf(m, sp) - d->lav);
        d->sq = d->hav > (d->sq ? SQ_SHUT : SQ_OPEN) * d->lav;            /* key: squelch */
        ended(d, fmaxf(m, sp), fminf(m, sp));
        /* each tone against its own level, so a fade of one tone moves no threshold */
        const float f = 2.0f * d->nf + 1e-30f;                    /* a tone with nothing on it is not blown up to the other's level */
        const float mk = m / fmaxf(d->mpk, fmaxf(f, ATC_LEAST * d->spk)), sk = sp / fmaxf(d->spk, fmaxf(f, ATC_LEAST * d->mpk));   /* key: atc */
        tick(d, mk - sk, (mk - sk) / (mk + sk + 1e-30f), fminf(m, sp) / (fmaxf(m, sp) + 1e-30f));
    }
}

bool rttyrx_sideband_reverse(bool lsb) { return !lsb; }
bool rttytx_high(bool mark, bool lsb) { return mark == rttyrx_sideband_reverse(lsb); }
