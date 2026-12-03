/* test_crypt: hop-crypt test 1 (docs/hop-crypt-design.md §8). Every vector
 * in test/vectors/crypt.json (written by tools/crypt_vectors.py), AEAD
 * opens that fail on a flipped bit, and the wipes. */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "crypt.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { CAP = 512 };

/* "name": "hex" or "name": 123 in one JSON line; -1 if absent */
static int field(const char *line, const char *name, char *val, size_t cap)
{
    char pat[32];
    snprintf(pat, sizeof pat, "\"%s\": ", name);
    const char *p = strstr(line, pat);
    if (!p)
        return -1;
    p += strlen(pat);
    const char *end;
    if (*p == '"')
        end = strchr(++p, '"');
    else
        end = p + strspn(p, "0123456789");
    if (!end || (size_t)(end - p) >= cap)
        return -1;
    memcpy(val, p, (size_t)(end - p));
    val[end - p] = 0;
    return (int)(end - p);
}

static int hexfield(const char *line, const char *name, uint8_t *out)
{
    char s[2 * CAP + 1];
    int n = field(line, name, s, sizeof s);
    if (n < 0 || n % 2)
        return -1;
    for (int i = 0; i < n / 2; i++) {
        unsigned b;
        if (sscanf(s + 2 * i, "%2x", &b) != 1)
            return -1;
        out[i] = (uint8_t)b;
    }
    return n / 2;
}

static unsigned long numfield(const char *line, const char *name)
{
    char s[16];
    return field(line, name, s, sizeof s) > 0 ? strtoul(s, NULL, 10) : 0;
}

static int all_zero(const uint8_t *b, size_t n)
{
    uint8_t acc = 0;
    for (size_t i = 0; i < n; i++)
        acc |= b[i];
    return acc == 0;
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static void aead_vector(const char *line, int *count)
{
    uint8_t key[32], nonce[12], ad[CAP], pt[CAP], ct[CAP], tag[16];
    uint8_t got[CAP], gtag[16], back[CAP];
    int kn = hexfield(line, "key", key), nn = hexfield(line, "nonce", nonce);
    int an = hexfield(line, "ad", ad), pn = hexfield(line, "pt", pt);
    int cn = hexfield(line, "ct", ct), tn = hexfield(line, "tag", tag);
    CHECK(kn == 32 && nn == 12 && an >= 0 && pn >= 0 && cn == pn && tn == 16, "aead fields");
    size_t n = (size_t)pn, a = (size_t)an;
    crypt_seal(got, gtag, key, nonce, ad, a, pt, n);
    CHECK(memcmp(got, ct, n) == 0 && memcmp(gtag, tag, 16) == 0, "aead seal");
    memcpy(back, pt, n);                          /* in place */
    crypt_seal(back, gtag, key, nonce, ad, a, back, n);
    CHECK(memcmp(back, ct, n) == 0 && memcmp(gtag, tag, 16) == 0, "aead seal in place");
    CHECK(crypt_open(back, tag, key, nonce, ad, a, ct, n) == 0 &&
          memcmp(back, pt, n) == 0, "aead open");
    /* one flipped bit in the tag, the ciphertext or the associated data */
    for (int where = 0; where < 3; where++) {
        uint8_t t2[16], c2[CAP], a2[CAP];
        memcpy(t2, tag, 16); memcpy(c2, ct, n); memcpy(a2, ad, a);
        if (where == 0) t2[15] ^= 0x80;
        if (where == 1) c2[n / 2] ^= 0x01;
        if (where == 2) a2[0] ^= 0x10;
        memset(back, 0xA5, n);
        CHECK(crypt_open(back, t2, key, nonce, a2, a, c2, n) == -1, "flip %d opened", where);
        CHECK(all_zero(back, n), "flip %d left plaintext", where);
    }
    (*count)++;
}

static void master_vector(const char *line, int *count)
{
    uint8_t pass[CAP], net[CAP], want[32], master[32], sub[32];
    int pn = hexfield(line, "pass", pass), nn = hexfield(line, "net", net);
    CHECK(pn > 0 && nn >= 0 && hexfield(line, "master", want) == 32, "master fields");
    double t0 = now_ms();
    CHECK(crypt_master(master, pass, (size_t)pn, net, (size_t)nn) == 0, "master rc");
    printf("test_crypt: PBKDF2-HMAC-SHA-512, %u iterations: %.0f ms on the host\n",
           CRYPT_ITERATIONS, now_ms() - t0);
    CHECK(memcmp(master, want, 32) == 0, "master");
    for (int s = 0; s < CRYPT_SUB_COUNT; s++) {
        CHECK(hexfield(line, crypt_sub_label((crypt_sub)s), want) == 32, "sub field %d", s);
        CHECK(crypt_subkey(sub, master, (crypt_sub)s) == 0 &&
              memcmp(sub, want, 32) == 0, "sub-key %s", crypt_sub_label((crypt_sub)s));
    }
    char id[8], got[8];
    CHECK(field(line, "key_id", id, sizeof id) == 4, "key_id field");
    snprintf(got, sizeof got, "%04X", crypt_key_id(master));
    CHECK(strcmp(got, id) == 0, "key id %s, want %s", got, id);
    crypt_wipe(master, sizeof master);
    crypt_wipe(sub, sizeof sub);
    CHECK(all_zero(master, 32) && all_zero(sub, 32), "wipe left key bytes");
    (*count)++;
}

/* the sliced form gives the one-shot output at any slice size */
static void test_slices(void)
{
    static const uint8_t pass[] = "test passphrase", salt[] = "pmr171-hc1/test";
    uint8_t one[64], part[64], m1[32], m2[32];
    crypt_pbkdf2_ctx ctx;
    crypt_pbkdf2_sha512(one, 64, pass, sizeof pass - 1, salt, sizeof salt - 1, 5000);
    const uint32_t sizes[] = { 1, 7, 997, 4999, 5000, 100000 };
    for (unsigned k = 0; k < sizeof sizes / sizeof sizes[0]; k++) {
        CHECK(crypt_pbkdf2_init(&ctx, pass, sizeof pass - 1, salt, sizeof salt - 1, 5000) == 0, "slice init %u", k);
        uint32_t left = 4999, calls = 0;
        while (left > 0 && calls < 10000) { left = crypt_pbkdf2_step(&ctx, sizes[k]); calls++; }
        CHECK(crypt_pbkdf2_finish(&ctx, part, 64) == 0 && !memcmp(one, part, 64), "slices of %u", (unsigned)sizes[k]);
    }
    CHECK(crypt_pbkdf2_init(&ctx, pass, sizeof pass - 1, salt, sizeof salt - 1, 10) == 0 &&
          crypt_pbkdf2_step(&ctx, 3) == 6, "step returns what's left");
    memset(part, 0xAA, sizeof part);
    CHECK(crypt_pbkdf2_finish(&ctx, part, 64) == -1 && part[0] == 0 && part[63] == 0, "finish too early refused, zeroed");
    CHECK(crypt_pbkdf2_init(&ctx, pass, sizeof pass - 1, salt, sizeof salt - 1, 0) == -1, "0 iterations refused");
    crypt_master(m1, pass, sizeof pass - 1, (const uint8_t *)"test", 4);
    CHECK(crypt_master_init(&ctx, pass, sizeof pass - 1, (const uint8_t *)"test", 4) == 0, "master init");
    while (crypt_pbkdf2_step(&ctx, 20000) > 0) {}
    CHECK(crypt_pbkdf2_finish(&ctx, m2, 32) == 0 && !memcmp(m1, m2, 32), "master in slices of 20000");
    CHECK(crypt_master_init(&ctx, pass, 0, NULL, 0) == -1, "master init: empty passphrase refused");
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "test/vectors/crypt.json";
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("test_crypt: can't open %s\n", path);
        return 1;
    }
    int n_sha = 0, n_hmac = 0, n_pb = 0, n_hk = 0, n_cc = 0, n_poly = 0, n_aead = 0, n_m = 0;
    static char line[8192];
    while (fgets(line, sizeof line, f)) {
        char kind[16];
        if (field(line, "kind", kind, sizeof kind) < 0)
            continue;
        uint8_t a[CAP], b[CAP], c[CAP], want[CAP], got[CAP];
        if (!strcmp(kind, "sha512")) {
            int mn = hexfield(line, "msg", a);
            CHECK(mn >= 0 && hexfield(line, "out", want) == 64, "sha512 fields");
            crypt_sha512(got, a, (size_t)mn);
            CHECK(memcmp(got, want, 64) == 0, "sha512 vector %d", n_sha);
            n_sha++;
        } else if (!strcmp(kind, "hmac")) {
            int kn = hexfield(line, "key", a), mn = hexfield(line, "msg", b);
            int on = hexfield(line, "out", want);
            CHECK(kn > 0 && mn >= 0 && on > 0 && on <= 64, "hmac fields");
            crypt_hmac_sha512(got, a, (size_t)kn, b, (size_t)mn);
            CHECK(memcmp(got, want, (size_t)on) == 0, "hmac vector %d", n_hmac);
            n_hmac++;
        } else if (!strcmp(kind, "pbkdf2")) {
            int pn = hexfield(line, "pass", a), sn = hexfield(line, "salt", b);
            int on = hexfield(line, "out", want);
            CHECK(pn >= 0 && sn >= 0 && on > 0, "pbkdf2 fields");
            CHECK(crypt_pbkdf2_sha512(got, (size_t)on, a, (size_t)pn, b, (size_t)sn,
                                      (uint32_t)numfield(line, "iter")) == 0 &&
                  memcmp(got, want, (size_t)on) == 0, "pbkdf2 vector %d", n_pb);
            n_pb++;
        } else if (!strcmp(kind, "hkdf")) {
            int in = hexfield(line, "ikm", a), sn = hexfield(line, "salt", b);
            int fn = hexfield(line, "info", c), on = hexfield(line, "out", want);
            CHECK(in >= 0 && sn >= 0 && fn >= 0 && on > 0, "hkdf fields");
            CHECK(crypt_hkdf_sha512(got, (size_t)on, b, (size_t)sn, a, (size_t)in,
                                    c, (size_t)fn) == 0 &&
                  memcmp(got, want, (size_t)on) == 0, "hkdf vector %d", n_hk);
            n_hk++;
        } else if (!strcmp(kind, "chacha20")) {
            int kn = hexfield(line, "key", a), nn = hexfield(line, "nonce", b);
            int in = hexfield(line, "in", c), on = hexfield(line, "out", want);
            uint32_t ctr = (uint32_t)numfield(line, "ctr");
            CHECK(kn == 32 && nn == 12 && in == on && on > 0, "chacha20 fields");
            uint32_t next = crypt_chacha20(got, c, (size_t)in, a, b, ctr);
            CHECK(memcmp(got, want, (size_t)on) == 0, "chacha20 vector %d", n_cc);
            CHECK(next == ctr + (uint32_t)((in + 63) / 64), "chacha20 next counter %d", n_cc);
            if (all_zero(c, (size_t)in)) {
                crypt_chacha20(got, NULL, (size_t)in, a, b, ctr);
                CHECK(memcmp(got, want, (size_t)on) == 0, "chacha20 keystream %d", n_cc);
            }
            n_cc++;
        } else if (!strcmp(kind, "poly1305")) {
            int kn = hexfield(line, "key", a), mn = hexfield(line, "msg", b);
            CHECK(kn == 32 && mn >= 0 && hexfield(line, "tag", want) == 16, "poly fields");
            crypt_poly1305(got, b, (size_t)mn, a);
            CHECK(memcmp(got, want, 16) == 0, "poly1305 vector %d", n_poly);
            n_poly++;
        } else if (!strcmp(kind, "aead")) {
            aead_vector(line, &n_aead);
        } else if (!strcmp(kind, "master")) {
            master_vector(line, &n_m);
        } else {
            CHECK(0, "unknown kind %s", kind);
        }
    }
    fclose(f);
    /* a truncated or emptied file fails here */
    CHECK(n_sha == 3 && n_hmac == 7 && n_pb == 6 && n_hk == 4 && n_cc == 3 &&
          n_poly == 1 && n_aead == 1 && n_m == 2,
          "vector counts %d %d %d %d %d %d %d %d", n_sha, n_hmac, n_pb, n_hk, n_cc,
          n_poly, n_aead, n_m);

    /* voice's keystream by block: two calls from blocks 0 and 2 equal one */
    {
        uint8_t key[32], nonce[12] = {1, 2, 3}, one[200], two[200];
        for (int i = 0; i < 32; i++) key[i] = (uint8_t)(7 * i);
        crypt_chacha20(one, NULL, sizeof one, key, nonce, 0);
        uint32_t next = crypt_chacha20(two, NULL, 128, key, nonce, 0);
        crypt_chacha20(two + 128, NULL, sizeof two - 128, key, nonce, next);
        CHECK(next == 2 && memcmp(one, two, sizeof one) == 0, "keystream by block");
        /* the header's block 2^32-1 runs on its own */
        crypt_chacha20(one, NULL, 64, key, nonce, 0xFFFFFFFFu);
        CHECK(memcmp(one, two, 64) != 0, "block 2^32-1 differs from block 0");
    }
    /* the scheme's limits */
    {
        uint8_t m[32], sub[32];
        const uint8_t net13[] = "ABCDEFGHIJKLM", pw[] = "x";
        memset(m, 0xA5, sizeof m);
        CHECK(crypt_master(m, pw, 1, net13, 13) == -1 && all_zero(m, 32), "net name over 12");
        memset(m, 0xA5, sizeof m);
        CHECK(crypt_master(m, pw, 0, net13, 4) == -1 && all_zero(m, 32), "empty passphrase");
        memset(sub, 0xA5, sizeof sub);
        CHECK(crypt_subkey(sub, m, CRYPT_SUB_COUNT) == -1 && all_zero(sub, 32), "unknown sub-key");
        CHECK(crypt_pbkdf2_sha512(sub, 32, pw, 1, pw, 1, 0) == -1, "zero iterations");
        CHECK(crypt_hkdf_sha512(sub, 0, NULL, 0, m, 32, NULL, 0) == -1 &&
              crypt_hkdf_sha512(sub, 255 * 64 + 1, NULL, 0, m, 32, NULL, 0) == -1, "hkdf length");
        CHECK(crypt_sub_label(CRYPT_SUB_COUNT) == NULL, "label range");
    }
    test_slices();
    printf("test_crypt: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
