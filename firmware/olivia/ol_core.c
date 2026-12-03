/* olivia: the stages (geometry, Gray, Walsh, scrambler, characters, block) */
#include "olivia.h"
#include <math.h>

static int ilog2(unsigned v) { int n = 0; while (v > 1u) { if (v & 1u) return -1; v >>= 1; n++; } return n; }

int ol_geom(struct ol_geom *g, uint8_t kind, uint16_t tones, uint16_t bw, float centre_hz)
{
    if (kind > OL_CONTESTIA || tones < 4u || tones > 256u || bw < 125u || bw > 2000u || bw % 125u) return -1;
    int bps = ilog2(tones), bwl = ilog2(bw / 125u);
    if (bps < 0 || bwl < 0 || bps + 7 - bwl < 1) return -1;
    unsigned symlen = 1u << (bps + 7 - bwl);
    if (symlen > OL_SYMLEN_MAX || symlen < 64u) return -1;
    g->kind = kind; g->bps = (uint8_t)bps; g->tones = tones; g->bw = bw;
    g->spb = kind == OL_CONTESTIA ? 32u : 64u;
    g->symlen = (uint16_t)symlen; g->symsep = (uint16_t)(symlen / 2u);
    double fc_off = bw * (1.0 - 0.5 / tones) / 2.0;
    float fcm = (float)((centre_hz - fc_off) / 500.0);
    if (fcm <= 0.0f) return -1;
    float fb = (float)(symlen / 16u) * fcm;
    unsigned first = (unsigned)fb + 1u;
    if (first + 2u * (tones - 1u) >= symlen / 2u) return -1;
    g->first = (uint16_t)first;
    g->bin_hz = (float)OL_RATE / (float)symlen;
    g->tone_hz = 2.0f * g->bin_hz;
    g->baud = (float)OL_RATE / (float)g->symsep;
    g->cps = (float)bps * g->baud / (float)g->spb;
    return 0;
}

uint8_t ol_ungray(uint8_t g)
{
    g ^= (uint8_t)(g >> 4); g ^= (uint8_t)(g >> 2); g ^= (uint8_t)(g >> 1);
    return g;
}

void ol_fht(float *d, unsigned n)
{
    for (unsigned s = 1; s < n; s *= 2u)
        for (unsigned p = 0; p < n; p += 2u * s)
            for (unsigned q = p; q < p + s; q++) {
                float a = d[q], b = d[q + s];
                d[q] = a + b; d[q + s] = b - a;
            }
}

void ol_ifht(int16_t *d, unsigned n)
{
    for (unsigned s = n / 2u; s; s /= 2u)
        for (unsigned p = 0; p < n; p += 2u * s)
            for (unsigned q = p; q < p + s; q++) {
                int16_t a = d[q], b = d[q + s];
                d[q] = (int16_t)(a - b); d[q + s] = (int16_t)(a + b);
            }
}

int ol_scr_bit(uint8_t kind, unsigned i)
{
    unsigned spb = kind == OL_CONTESTIA ? 32u : 64u;
    uint64_t w = kind == OL_CONTESTIA ? OL_SCR_CONTESTIA : OL_SCR_OLIVIA;
    return (int)((w >> (i & (spb - 1u))) & 1u);
}

uint8_t ol_char_code(uint8_t kind, uint8_t c)
{
    if (kind != OL_CONTESTIA) return (uint8_t)(c & 127u);
    if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 'a' + 'A');
    if (c == ' ') return 59;
    if (c == '\r') return 60;
    if (c == '\n' || c == 0) return 0;
    if (c >= 33 && c <= 90) return (uint8_t)(c - 32);
    if (c == 8) return 61;
    return '?' - 32;
}

int ol_code_char(uint8_t kind, uint8_t code)
{
    if (code == 0) return -1;
    if (kind != OL_CONTESTIA) return code & 127;
    if (code == 59) return ' ';
    if (code == 60) return '\r';
    if (code == 61) return 8;
    return code + 32;
}

void ol_encode_block(uint8_t kind, uint8_t bps, const uint8_t *chars, uint8_t *sym)
{
    unsigned spb = kind == OL_CONTESTIA ? 32u : 64u, shift = kind == OL_CONTESTIA ? 5u : 13u;
    int16_t w[OL_SPB_MAX];
    for (unsigned t = 0; t < spb; t++) sym[t] = 0;
    for (unsigned i = 0; i < bps; i++) {
        uint8_t c = ol_char_code(kind, chars[i]);
        for (unsigned t = 0; t < spb; t++) w[t] = 0;
        if (c < spb) w[c] = 1; else w[c - spb] = -1;
        ol_ifht(w, spb);
        unsigned rot = 0;
        for (unsigned t = 0; t < spb; t++) {
            int neg = w[t] < 0;
            if (ol_scr_bit(kind, i * shift + t)) neg = !neg;
            if (neg) { unsigned b = i + rot; if (b >= bps) b -= bps; sym[t] |= (uint8_t)(1u << b); }
            if (++rot >= bps) rot = 0;
        }
    }
}
