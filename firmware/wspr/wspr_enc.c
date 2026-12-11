/* WSPR types 1, 2 and 3: pack, the K=32 r=1/2 convolutional code, the bit-reversal
 * interleave and the sync vector; unpack; and the Fano sequential decoder.
 * Written for this project from the published WSPR protocol (K1JT). */
#include <string.h>
#include "wspr.h"

#define POLY1 0xf2d05351u
#define POLY2 0xe4613c47u

/* On the radio in flash sectors 8-9 (.bank2_ro, layout check 5): read only by the decoder (dtrial,
 * wspr_rx_step) in the main loop. */
const uint8_t wspr_sync[WSPR_SYMS]
#if defined(PMR171_BOARD) && defined(__arm__)
    __attribute__((section(".bank2_ro.wspr")))
#endif
    = {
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

static int grid_up(const char *grid, char g[6])   /* 4 or 6 characters upper-cased: the length, 0 if bad */
{
    size_t L = grid ? strlen(grid) : 0;
    if (L != 4 && L != 6) return 0;
    for (size_t i = 0; i < L; i++) g[i] = up(grid[i]);
    if (g[0] < 'A' || g[0] > 'R' || g[1] < 'A' || g[1] > 'R' || g[2] < '0' || g[2] > '9' || g[3] < '0' || g[3] > '9') return 0;
    if (L == 6 && (g[4] < 'A' || g[4] > 'X' || g[5] < 'A' || g[5] > 'X')) return 0;
    return (int)L;
}

/* a type 1 call's 28 bits, or -1 */
static int32_t pack_call(const char *call, size_t len)
{
    char c[6];
    if (!call || len < 1 || len > 6) return -1;
    int pad = (len >= 2 && call[1] >= '0' && call[1] <= '9') ? 1 : 0;
    if (len + (size_t)pad > 6) return -1;
    memset(c, ' ', sizeof c);
    for (size_t i = 0; i < len; i++) c[i + (size_t)pad] = up(call[i]);
    int v[6];
    for (int i = 0; i < 6; i++) v[i] = ccode(c[i]);
    if (v[0] < 0 || v[1] < 0 || v[1] == 36 || v[2] < 0 || v[2] > 9) return -1;
    for (int i = 3; i < 6; i++) if (v[i] < 10) return -1;      /* letters or space only */
    for (int i = 3; i < 5; i++) if (v[i] == 36 && v[i + 1] != 36) return -1;
    if (v[0] == 36 && !pad) return -1;
    uint32_t n = (uint32_t)v[0];
    n = n * 36 + (uint32_t)v[1];
    n = n * 10 + (uint32_t)v[2];
    for (int i = 3; i < 6; i++) n = n * 27 + (uint32_t)(v[i] - 10);
    return (int32_t)n;
}

static void put50(uint32_t n, uint32_t m, uint8_t data[11])
{
    memset(data, 0, 11);
    data[0] = (uint8_t)(n >> 20); data[1] = (uint8_t)(n >> 12); data[2] = (uint8_t)(n >> 4);
    data[3] = (uint8_t)(((n & 0x0f) << 4) | ((m >> 18) & 0x0f));
    data[4] = (uint8_t)(m >> 10); data[5] = (uint8_t)(m >> 2); data[6] = (uint8_t)((m & 3) << 6);
}

enum wspr_rc wspr_pack(const char *call, const char *grid, int dbm, uint8_t data[11])
{
    int32_t n = pack_call(call, call ? strlen(call) : 0);
    if (n < 0) return WSPR_BAD_CALL;
    char g[6];
    if (grid_up(grid, g) != 4) return WSPR_BAD_GRID;
    if (!power_ok(dbm)) return WSPR_BAD_POWER;
    uint32_t m = (uint32_t)((179 - 10 * (g[0] - 'A') - (g[2] - '0')) * 180 + 10 * (g[1] - 'A') + (g[3] - '0'));
    put50((uint32_t)n, m * 128 + (uint32_t)(dbm + 64), data);
    return WSPR_OK;
}

/* a compound call: the base call's 28 bits in *n, and in *v the prefix or suffix
 * as WSJT-X numbers it: 0-50652 a prefix of 1-3 characters (base 37, leading
 * spaces), 60000-60035 a one-character suffix, 60036-60125 two digits 10-99 */
static int pack_affix(const char *call, int32_t *n, uint32_t *v)
{
    size_t len = call ? strlen(call) : 0;
    const char *sl = call ? strchr(call, '/') : NULL;
    if (!sl || len > WSPR_CALL_MAX || strchr(sl + 1, '/')) return -1;
    size_t a = (size_t)(sl - call), b = len - a - 1;
    if (b == 1 || b == 2) {
        *n = pack_call(call, a);
        int c1 = ccode(up(sl[1])), c2 = b == 2 ? ccode(sl[2]) : 0;
        if (b == 1) { if (c1 < 0 || c1 > 35) return -1; *v = 60000u + (uint32_t)c1; }
        else { if (c1 < 1 || c1 > 9 || c2 < 0 || c2 > 9) return -1; *v = 60026u + (uint32_t)(10 * c1 + c2); }
    } else if (a >= 1 && a <= 3) {
        *n = pack_call(sl + 1, b);
        *v = 0;
        for (size_t i = a; i < 3; i++) *v = *v * 37 + 36;
        for (size_t i = 0; i < a; i++) { int c = ccode(up(call[i])); if (c < 0 || c > 35) return -1; *v = *v * 37 + (uint32_t)c; }
    } else return -1;
    return *n < 0 ? -1 : 0;
}

enum wspr_rc wspr_pack2(const char *call, int dbm, uint8_t data[11])
{
    int32_t n; uint32_t v;
    if (pack_affix(call, &n, &v)) return WSPR_BAD_CALL;
    if (!power_ok(dbm)) return WSPR_BAD_POWER;
    uint32_t add = v >= 32768u ? 1u : 0u;             /* the 16th bit rides in the power field */
    put50((uint32_t)n, (v - 32768u * add) * 128 + (uint32_t)dbm + 1 + add + 64, data);
    return WSPR_OK;
}

/* the call upper-cased into out: 1 a plain call, 2 a compound one, 0 neither */
static int call_up(const char *call, char out[WSPR_CALL_MAX + 1])
{
    size_t L = call ? strlen(call) : 0;
    if (L < 3 || L > WSPR_CALL_MAX) return 0;
    for (size_t i = 0; i <= L; i++) out[i] = up(call[i]);
    int32_t n; uint32_t v;
    if (strchr(out, '/')) return pack_affix(out, &n, &v) ? 0 : 2;
    return pack_call(out, L) < 0 ? 0 : 1;
}

enum wspr_rc wspr_pack3(const char *call, const char *grid, int dbm, uint8_t data[11])
{
    char c[WSPR_CALL_MAX + 1], g[6];
    if (!call_up(call, c)) return WSPR_BAD_CALL;
    int gl = grid_up(grid, g);
    if (!gl) return WSPR_BAD_GRID;
    if (!power_ok(dbm)) return WSPR_BAD_POWER;
    if (gl == 4) g[4] = g[5] = ' ';
    /* the grid rotated one place and packed as a call: letter 2, the digits, the subsquare, letter 1 */
    const char s[6] = { g[1], g[2], g[3], g[4], g[5], g[0] };
    uint32_t n = (uint32_t)ccode(s[0]);
    n = n * 36 + (uint32_t)ccode(s[1]);
    n = n * 10 + (uint32_t)ccode(s[2]);
    for (int i = 3; i < 6; i++) n = n * 27 + (uint32_t)(ccode(s[i]) - 10);
    put50(n, (uint32_t)wspr_hash(c) * 128 + (uint32_t)(64 - (dbm + 1)), data);
    return WSPR_OK;
}

#define ROT(x, k) (((x) << (k)) | ((x) >> (32 - (k))))
uint32_t wspr_lookup3(const void *key, size_t len, uint32_t init)
{
    const uint8_t *k = key;
    uint32_t a, b, c;
    a = b = c = 0xdeadbeefu + (uint32_t)len + init;
    while (len > 12) {
        a += k[0] | (uint32_t)k[1] << 8 | (uint32_t)k[2] << 16 | (uint32_t)k[3] << 24;
        b += k[4] | (uint32_t)k[5] << 8 | (uint32_t)k[6] << 16 | (uint32_t)k[7] << 24;
        c += k[8] | (uint32_t)k[9] << 8 | (uint32_t)k[10] << 16 | (uint32_t)k[11] << 24;
        a -= c; a ^= ROT(c, 4);  c += b;
        b -= a; b ^= ROT(a, 6);  a += c;
        c -= b; c ^= ROT(b, 8);  b += a;
        a -= c; a ^= ROT(c, 16); c += b;
        b -= a; b ^= ROT(a, 19); a += c;
        c -= b; c ^= ROT(b, 4);  b += a;
        len -= 12; k += 12;
    }
    if (len == 0) return c;
    uint32_t w[3] = { 0, 0, 0 };
    for (size_t i = 0; i < len; i++) w[i / 4] |= (uint32_t)k[i] << (8 * (i % 4));
    a += w[0]; b += w[1]; c += w[2];
    c ^= b; c -= ROT(b, 14);
    a ^= c; a -= ROT(c, 11);
    b ^= a; b -= ROT(a, 25);
    c ^= b; c -= ROT(b, 16);
    a ^= c; a -= ROT(c, 4);
    b ^= a; b -= ROT(a, 14);
    c ^= b; c -= ROT(b, 24);
    return c;
}

uint16_t wspr_hash(const char *call)
{
    char c[WSPR_CALL_MAX + 1]; size_t L = 0;
    while (call && call[L] && L < WSPR_CALL_MAX) { c[L] = up(call[L]); L++; }
    return (uint16_t)(wspr_lookup3(c, L, 146) & 32767u);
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

static const char al[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ ";

static int unpack_call(uint32_t n, char call[7])
{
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
    return 0;
}

int wspr_unpack_msg(const uint8_t d[7], struct wspr_msg *o)
{
    uint32_t n = ((uint32_t)d[0] << 20) | ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (uint32_t)(d[3] >> 4);
    uint32_t m = ((uint32_t)(d[3] & 0x0f) << 18) | ((uint32_t)d[4] << 10) | ((uint32_t)d[5] << 2) | (uint32_t)(d[6] >> 6);
    int nt = (int)(m & 127) - 64; uint32_t ng = m >> 7;
    memset(o, 0, sizeof *o);
    if (nt < 0) {                                          /* type 3: the hash and a grid */
        int p = -(nt + 1);
        if (!power_ok(p)) return -1;
        uint32_t c[6];
        c[5] = n % 27; n /= 27; c[4] = n % 27; n /= 27; c[3] = n % 27; n /= 27;
        c[2] = n % 10; n /= 10; c[1] = n % 36; n /= 36; c[0] = n;
        if (c[0] > 36) return -1;
        char g[7] = { al[c[5] + 10], al[c[0]], al[c[1]], al[c[2]], al[c[3] + 10], al[c[4] + 10], 0 }, t[6];
        if (g[4] == ' ' && g[5] == ' ') g[4] = 0;
        if (!grid_up(g, t)) return -1;
        memcpy(o->grid, g, sizeof o->grid);
        o->type = 3; o->dbm = (int8_t)p; o->hash = (uint16_t)ng;
        return 3;
    }
    int nu = nt % 10;
    if (nu == 0 || nu == 3 || nu == 7) {                   /* type 1 */
        if (!power_ok(nt) || ng >= 32400 || unpack_call(n, o->call)) return -1;
        uint32_t a = ng / 180, b = ng % 180;
        if ((179 - a) / 10 > 17 || b / 10 > 17) return -1;
        o->grid[0] = (char)('A' + (179 - a) / 10); o->grid[1] = (char)('A' + b / 10);
        o->grid[2] = (char)('0' + (179 - a) % 10); o->grid[3] = (char)('0' + b % 10);
        o->type = 1; o->dbm = (int8_t)nt; o->hash = wspr_hash(o->call);
        return 1;
    }
    int add = nu > 7 ? nu - 7 : nu > 3 ? nu - 3 : nu;     /* type 2: 1 or 2 */
    int p = nt - add;
    char base[7], x[3]; size_t xl = 0;
    if (!power_ok(p) || unpack_call(n, base)) return -1;
    uint32_t v = ng + 32768u * (uint32_t)(add - 1);
    size_t bl = strlen(base);
    if (v >= 60000) {
        uint32_t s = v - 60000;
        if (s <= 35) x[xl++] = al[s];
        else if (s <= 125) { x[xl++] = al[(s - 26) / 10]; x[xl++] = al[(s - 26) % 10]; }
        else return -1;
        memcpy(o->call, base, bl); o->call[bl] = '/'; memcpy(o->call + bl + 1, x, xl); o->call[bl + 1 + xl] = 0;
    } else {
        uint32_t c[3] = { v / 1369, v / 37 % 37, v % 37 };
        if (c[0] > 36) return -1;
        size_t i = 0; while (i < 3 && c[i] == 36) i++;
        if (i == 3) return -1;
        for (; i < 3; i++) { if (c[i] == 36) return -1; x[xl++] = al[c[i]]; }
        memcpy(o->call, x, xl); o->call[xl] = '/'; memcpy(o->call + xl + 1, base, bl + 1);
    }
    o->type = 2; o->dbm = (int8_t)p; o->hash = wspr_hash(o->call);
    return 2;
}

int wspr_unpack(const uint8_t d[7], char call[7], char grid[5], int *dbm)
{
    struct wspr_msg m;
    if (wspr_unpack_msg(d, &m) != 1) return -1;
    memcpy(call, m.call, 7); memcpy(grid, m.grid, 5); *dbm = m.dbm;
    return 0;
}

void wspr_calls_add(struct wspr_calls *t, const char *call)
{
    uint16_t h = wspr_hash(call); int at = -1;
    for (int i = 0; i < WSPR_CALLS_N; i++) if (t->call[i][0] && t->hash[i] == h) at = i;
    if (at < 0) { at = t->next % WSPR_CALLS_N; t->next = (uint8_t)((at + 1) % WSPR_CALLS_N); }
    size_t L = strlen(call); if (L > WSPR_CALL_MAX) L = WSPR_CALL_MAX;
    for (size_t i = 0; i < L; i++) t->call[at][i] = up(call[i]);
    t->call[at][L] = 0; t->hash[at] = h;
}

const char *wspr_calls_find(const struct wspr_calls *t, uint16_t hash)
{
    for (int i = 0; i < WSPR_CALLS_N; i++) if (t->call[i][0] && t->hash[i] == hash) return t->call[i];
    return NULL;
}

enum wspr_rc wspr_bmsg_set(struct wspr_bmsg *b, const char *call, const char *grid, int dbm)
{
    char c[WSPR_CALL_MAX + 1], g[6]; enum wspr_rc rc;
    int k = call_up(call, c);
    if (!k) return WSPR_BAD_CALL;
    int gl = grid_up(grid, g);
    if (!gl) return WSPR_BAD_GRID;
    if (!power_ok(dbm)) return WSPR_BAD_POWER;
    struct wspr_bmsg t; memset(&t, 0, sizeof t);
    if (k == 2) rc = wspr_pack2(c, dbm, t.data[0]);
    else { char g4[5]; memcpy(g4, g, 4); g4[4] = 0; rc = wspr_pack(c, g4, dbm, t.data[0]); }
    t.n = 1;
    if (rc == WSPR_OK && (k == 2 || gl == 6)) { rc = wspr_pack3(c, grid, dbm, t.data[1]); t.n = 2; }
    if (rc != WSPR_OK) return rc;
    *b = t;
    return WSPR_OK;
}

const uint8_t *wspr_bmsg_next(struct wspr_bmsg *b)
{
    if (!b->n) return NULL;
    const uint8_t *d = b->data[b->next % b->n];
    b->next = (uint8_t)((b->next + 1) % b->n);
    return d;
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

void wspr_fano_start(const uint8_t *soft, void *work, struct wspr_fano_st *s)
{
    if (!met_ready) met_init();
    struct fnode *nodes = work, *np;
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
    s->np = 0; s->t = 0; s->i = 1;
}

int wspr_fano_run(void *work, struct wspr_fano_st *s, uint32_t n, uint32_t max_cycles)
{
    const int delta = 60;
    struct fnode *nodes = work, *np = nodes + s->np, *last = nodes + WSPR_NBITS - 1, *tail = nodes + WSPR_NBITS - 31;
    int32_t t = s->t; uint32_t i, ls, end = max_cycles - s->i + 1 < n ? max_cycles + 1 : s->i + n;
    int m0, m1, done = 0;
    if (s->i > max_cycles) return -1;
    for (i = s->i; i < end; i++) {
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
    s->np = (int32_t)(np - nodes); s->t = t; s->i = i;
    return done ? 1 : i > max_cycles ? -1 : 0;
}

void wspr_fano_bits(const void *work, uint8_t data[11])
{
    const struct fnode *nodes = work;
    memset(data, 0, 11);
    for (int k = 0; k < 11 && 8 * k + 7 < WSPR_NBITS; k++) data[k] = (uint8_t)nodes[8 * k + 7].enc;
    data[10] = 0;
}

int wspr_fano(const uint8_t *soft, uint8_t data[11], void *work, uint32_t max_cycles, uint32_t *cycles)
{
    struct wspr_fano_st s;
    wspr_fano_start(soft, work, &s);
    int rc = wspr_fano_run(work, &s, max_cycles, max_cycles);
    if (cycles) *cycles = s.i;
    if (rc <= 0) return -1;
    wspr_fano_bits(work, data);
    return 0;
}
