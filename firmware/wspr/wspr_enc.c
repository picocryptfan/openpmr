/* WSPR type 1 encoding: pack, the K=32 r=1/2 convolutional code, the bit-reversal
 * interleave and the sync vector; unpack; and the Fano sequential decoder.
 * Written for this project from the published WSPR protocol (K1JT). */
#include <string.h>
#include "wspr.h"

#define POLY1 0xf2d05351u
#define POLY2 0xe4613c47u

const uint8_t wspr_sync[WSPR_SYMS] = {
    1,1,0,0,0,0,0,0,1,0,0,0,1,1,1,0,0,0,1,0, 0,1,0,1,1,1,1,0,0,0,0,0,0,0,1,0,0,1,0,1,
    0,0,0,0,0,0,1,0,1,1,0,0,1,1,0,1,0,0,0,1, 1,0,1,0,0,0,0,1,1,0,1,0,1,0,1,0,1,0,0,1,
    0,0,1,0,1,1,0,0,0,1,1,0,1,0,1,0,0,0,1,0, 0,0,0,0,1,0,0,1,0,0,1,1,1,0,1,1,0,0,1,1,
    0,1,0,0,0,1,1,1,0,0,0,0,0,1,0,1,0,0,1,1, 0,0,0,0,0,0,0,1,1,0,1,0,1,1,0,0,0,1,1,0,
    0,0
};

static int parity32(uint32_t x) { x ^= x >> 16; x ^= x >> 8; x ^= x >> 4; x ^= x >> 2; x ^= x >> 1; return (int)(x & 1u); }
static uint8_t bitrev8(uint8_t i) { uint8_t j = 0; for (int b = 0; b < 8; b++) j = (uint8_t)((j << 1) | ((i >> b) & 1)); return j; }
static char up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }
static int ccode(char c) {                     /* 0-9, A-Z 10-35, space 36 */
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    if (c == ' ') return 36;
    return -1;
}
static int power_ok(int dbm) { int d = dbm % 10; return dbm >= 0 && dbm <= 60 && (d == 0 || d == 3 || d == 7); }

enum wspr_rc wspr_pack(const char *call, const char *grid, int dbm, uint8_t data[11])
{
    char c[6]; size_t len = call ? strlen(call) : 0;
    if (len < 1 || len > 6) return WSPR_BAD_CALL;
    int pad = (len >= 2 && call[1] >= '0' && call[1] <= '9') ? 1 : 0;
    if (len + (size_t)pad > 6) return WSPR_BAD_CALL;
    memset(c, ' ', sizeof c);
    for (size_t i = 0; i < len; i++) c[i + (size_t)pad] = up(call[i]);
    int v[6];
    for (int i = 0; i < 6; i++) v[i] = ccode(c[i]);
    if (v[0] < 0 || v[1] < 0 || v[1] == 36 || v[2] < 0 || v[2] > 9) return WSPR_BAD_CALL;
    for (int i = 3; i < 6; i++) if (v[i] < 10) return WSPR_BAD_CALL;      /* letters or space only */
    for (int i = 3; i < 5; i++) if (v[i] == 36 && v[i + 1] != 36) return WSPR_BAD_CALL;
    if (v[0] == 36 && !pad) return WSPR_BAD_CALL;
    if (!grid || strlen(grid) != 4) return WSPR_BAD_GRID;
    char g[4]; for (int i = 0; i < 4; i++) g[i] = up(grid[i]);
    if (g[0] < 'A' || g[0] > 'R' || g[1] < 'A' || g[1] > 'R' || g[2] < '0' || g[2] > '9' || g[3] < '0' || g[3] > '9')
        return WSPR_BAD_GRID;
    if (!power_ok(dbm)) return WSPR_BAD_POWER;
    uint32_t n = (uint32_t)v[0];
    n = n * 36 + (uint32_t)v[1];
    n = n * 10 + (uint32_t)v[2];
    for (int i = 3; i < 6; i++) n = n * 27 + (uint32_t)(v[i] - 10);
    uint32_t m = (uint32_t)((179 - 10 * (g[0] - 'A') - (g[2] - '0')) * 180 + 10 * (g[1] - 'A') + (g[3] - '0'));
    m = m * 128 + (uint32_t)(dbm + 64);
    memset(data, 0, 11);
    data[0] = (uint8_t)(n >> 20); data[1] = (uint8_t)(n >> 12); data[2] = (uint8_t)(n >> 4);
    data[3] = (uint8_t)(((n & 0x0f) << 4) | ((m >> 18) & 0x0f));
    data[4] = (uint8_t)(m >> 10); data[5] = (uint8_t)(m >> 2); data[6] = (uint8_t)((m & 3) << 6);
    return WSPR_OK;
}

void wspr_symbols(const uint8_t data[11], uint8_t sym[WSPR_SYMS])
{
    uint8_t cc[WSPR_SYMS]; uint32_t reg = 0; int k = 0;
    for (int i = 0; i < WSPR_NBITS; i++) {
        uint32_t bit = i < 50 ? (uint32_t)(data[i >> 3] >> (7 - (i & 7))) & 1u : 0u;
        reg = (reg << 1) | bit;
        cc[k++] = (uint8_t)parity32(reg & POLY1);
        cc[k++] = (uint8_t)parity32(reg & POLY2);
    }
    int p = 0;
    for (int i = 0; i < 256 && p < WSPR_SYMS; i++) {
        uint8_t j = bitrev8((uint8_t)i);
        if (j < WSPR_SYMS) sym[j] = cc[p++];
    }
    for (int i = 0; i < WSPR_SYMS; i++) sym[i] = (uint8_t)(wspr_sync[i] + 2 * sym[i]);
}

enum wspr_rc wspr_encode(const char *call, const char *grid, int dbm, uint8_t sym[WSPR_SYMS])
{
    uint8_t d[11];
    enum wspr_rc rc = wspr_pack(call, grid, dbm, d);
    if (rc == WSPR_OK) wspr_symbols(d, sym);
    return rc;
}

void wspr_tones(float audio_hz, float hz[4])
{
    for (int k = 0; k < 4; k++) hz[k] = audio_hz + ((float)k - 1.5f) * WSPR_TONE_HZ;
}

int wspr_unpack(const uint8_t d[7], char call[7], char grid[5], int *dbm)
{
    uint32_t n = ((uint32_t)d[0] << 20) | ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (uint32_t)(d[3] >> 4);
    uint32_t m = ((uint32_t)(d[3] & 0x0f) << 18) | ((uint32_t)d[4] << 10) | ((uint32_t)d[5] << 2) | (uint32_t)(d[6] >> 6);
    int p = (int)(m & 127) - 64; uint32_t ng = m >> 7;
    if (!power_ok(p) || ng >= 32400) return -1;            /* type 2 and 3: later */
    static const char al[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
    char c[7]; c[6] = 0;
    for (int i = 5; i >= 3; i--) { c[i] = al[n % 27 + 10]; n /= 27; }
    c[2] = al[n % 10]; n /= 10;
    c[1] = al[n % 36]; n /= 36;
    if (n > 36) return -1;
    c[0] = al[n];
    for (int i = 3; i < 5; i++) if (c[i] == ' ' && c[i + 1] != ' ') return -1;
    const char *s = c; while (*s == ' ') s++;
    size_t L = strlen(s); while (L && s[L - 1] == ' ') L--;
    if (L < 3) return -1;
    memcpy(call, s, L); call[L] = 0;
    uint32_t a = ng / 180, b = ng % 180;
    if ((179 - a) / 10 > 17 || b / 10 > 17) return -1;
    grid[0] = (char)('A' + (179 - a) / 10); grid[1] = (char)('A' + b / 10);
    grid[2] = (char)('0' + (179 - a) % 10); grid[3] = (char)('0' + b % 10); grid[4] = 0;
    *dbm = p;
    return 0;
}

/* Fano: after Phil Karn's description of the algorithm; the branch metrics come
 * from a table the caller's soft symbols index, built here for a Gaussian
 * channel at about Es/N0 0 dB, bias 0.45, scaled by 10. */
struct fnode { uint32_t enc; int32_t gamma; int16_t met[4]; int16_t tm[2]; int32_t i; int32_t pad[3]; };
_Static_assert(sizeof(struct fnode) <= 40, "fano node size");

static int16_t mettab[2][256];
static int met_ready;
#include <math.h>
static void met_init(void)
{
    const float A = 50.0f / 1.41421356f, s2 = A * A;     /* +-A, sigma = A: the symbols scaled to rms 50 */
    for (int i = 0; i < 256; i++) {
        float v = (float)(i - 128);
        float m1 = 1.0f - log2f(1.0f + expf(-2.0f * A * v / s2)) - 0.45f;
        float m0 = 1.0f - log2f(1.0f + expf(2.0f * A * v / s2)) - 0.45f;
        mettab[1][i] = (int16_t)lrintf(10.0f * m1);
        mettab[0][i] = (int16_t)lrintf(10.0f * m0);
    }
    met_ready = 1;
}
#define ENC(e) ((uint32_t)(parity32((e) & POLY1) << 1) | (uint32_t)parity32((e) & POLY2))

int wspr_fano(const uint8_t *soft, uint8_t data[11], void *work, uint32_t max_cycles, uint32_t *cycles)
{
    if (!met_ready) met_init();
    const int delta = 60;
    struct fnode *nodes = work, *np, *last = nodes + WSPR_NBITS - 1, *tail = nodes + WSPR_NBITS - 31;
    for (int k = 0; k < WSPR_NBITS; k++) {
        const uint8_t a = soft[2 * k], b = soft[2 * k + 1];
        nodes[k].met[0] = (int16_t)(mettab[0][a] + mettab[0][b]);
        nodes[k].met[1] = (int16_t)(mettab[0][a] + mettab[1][b]);
        nodes[k].met[2] = (int16_t)(mettab[1][a] + mettab[0][b]);
        nodes[k].met[3] = (int16_t)(mettab[1][a] + mettab[1][b]);
    }
    np = nodes; np->enc = 0;
    uint32_t ls = ENC(np->enc);
    int m0 = np->met[ls], m1 = np->met[ls ^ 3];
    if (m0 > m1) { np->tm[0] = (int16_t)m0; np->tm[1] = (int16_t)m1; }
    else { np->tm[0] = (int16_t)m1; np->tm[1] = (int16_t)m0; np->enc++; }
    np->i = 0; np->gamma = 0;
    int32_t t = 0; uint32_t i; int done = 0;
    for (i = 1; i <= max_cycles; i++) {
        int32_t ng = np->gamma + np->tm[np->i];
        if (ng >= t) {
            if (np->gamma < t + delta) while (ng >= t + delta) t += delta;   /* first visit: tighten */
            np[1].gamma = ng; np[1].enc = np->enc << 1;
            if (++np == last + 1) { done = 1; break; }
            ls = ENC(np->enc);
            if (np >= tail) { np->tm[0] = np->met[ls]; np->tm[1] = 0; }
            else {
                m0 = np->met[ls]; m1 = np->met[ls ^ 3];
                if (m0 > m1) { np->tm[0] = (int16_t)m0; np->tm[1] = (int16_t)m1; }
                else { np->tm[0] = (int16_t)m1; np->tm[1] = (int16_t)m0; np->enc++; }
            }
            np->i = 0;
            continue;
        }
        for (;;) {                                         /* can't go forward: look back */
            if (np == nodes || np[-1].gamma < t) {
                t -= delta;
                if (np->i != 0) { np->i = 0; np->enc ^= 1; }
                break;
            }
            if (--np < tail && np->i != 1) { np->i++; np->enc ^= 1; break; }
        }
    }
    if (cycles) *cycles = i;
    if (!done) return -1;
    memset(data, 0, 11);
    for (int k = 0; k < 11 && 8 * k + 7 < WSPR_NBITS; k++) data[k] = (uint8_t)nodes[8 * k + 7].enc;
    data[10] = 0;
    return 0;
}
