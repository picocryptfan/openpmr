/* crypt: see crypt.h. Monocypher (third_party/monocypher, CC0 or
 * BSD-2-Clause) does the primitives; PBKDF2 and HKDF are built here on
 * its HMAC-SHA-512. */
#include "crypt.h"

#include <string.h>

#include "monocypher.h"
#include "monocypher-ed25519.h"

static const char *const sub_labels[CRYPT_SUB_COUNT] = {
    "voice", "data", "link", "hop", "rendezvous", "id",
};

void crypt_wipe(void *buf, size_t n)
{
    crypto_wipe(buf, n);
}

void crypt_sha512(uint8_t out[64], const uint8_t *msg, size_t len)
{
    crypto_sha512(out, msg, len);
}

void crypt_hmac_sha512(uint8_t out[64], const uint8_t *key, size_t key_len,
                       const uint8_t *msg, size_t len)
{
    crypto_sha512_hmac(out, key, key_len, msg, len);
}

/* PBKDF2's HMAC with its inner and outer SHA-512 states hashed once from
 * the padded key, so each iteration costs 2 compressions, not the 3 of
 * Monocypher's HMAC (which hashes the outer pad again each time). */
struct pbkdf2_state {
    crypto_sha512_ctx inner, outer, c;
    uint8_t u[64], t[64];
    uint32_t left;
};
_Static_assert(sizeof(struct pbkdf2_state) <= sizeof(crypt_pbkdf2_ctx), "crypt_pbkdf2_ctx too small");
_Static_assert(_Alignof(struct pbkdf2_state) <= _Alignof(crypt_pbkdf2_ctx), "crypt_pbkdf2_ctx alignment");

static void pbkdf2_keys(struct pbkdf2_state *s, const uint8_t *pass, size_t pass_len)
{
    uint8_t key[128], pad[128];
    memset(key, 0, sizeof key);
    if (pass_len > sizeof key)
        crypto_sha512(key, pass, pass_len);
    else if (pass_len)
        memcpy(key, pass, pass_len);
    for (int i = 0; i < 128; i++)
        pad[i] = key[i] ^ 0x36;
    crypto_sha512_init(&s->inner);
    crypto_sha512_update(&s->inner, pad, sizeof pad);
    for (int i = 0; i < 128; i++)
        pad[i] = key[i] ^ 0x5c;
    crypto_sha512_init(&s->outer);
    crypto_sha512_update(&s->outer, pad, sizeof pad);
    crypto_wipe(key, sizeof key);
    crypto_wipe(pad, sizeof pad);
}

/* u = HMAC(key, a || b) from the two keyed states */
static void pbkdf2_mac(struct pbkdf2_state *s, const uint8_t *a, size_t a_len,
                       const uint8_t *b, size_t b_len)
{
    s->c = s->inner;
    if (a_len)
        crypto_sha512_update(&s->c, a, a_len);
    if (b_len)
        crypto_sha512_update(&s->c, b, b_len);
    crypto_sha512_final(&s->c, s->u);
    s->c = s->outer;
    crypto_sha512_update(&s->c, s->u, 64);
    crypto_sha512_final(&s->c, s->u);
}

/* U1 of a block, and its count of further iterations */
static void pbkdf2_block(struct pbkdf2_state *s, const uint8_t *salt, size_t salt_len,
                         uint32_t block, uint32_t iter)
{
    const uint8_t be[4] = { (uint8_t)(block >> 24), (uint8_t)(block >> 16),
                            (uint8_t)(block >> 8), (uint8_t)block };
    pbkdf2_mac(s, salt, salt_len, be, 4);
    memcpy(s->t, s->u, 64);
    s->left = iter - 1;
}

static uint32_t pbkdf2_run(struct pbkdf2_state *s, uint32_t n)
{
    for (; n > 0 && s->left > 0; n--, s->left--) {
        pbkdf2_mac(s, s->u, 64, NULL, 0);
        for (int j = 0; j < 64; j++)
            s->t[j] ^= s->u[j];
    }
    return s->left;
}

int crypt_pbkdf2_sha512(uint8_t *out, size_t out_len,
                        const uint8_t *pass, size_t pass_len,
                        const uint8_t *salt, size_t salt_len, uint32_t iter)
{
    if (iter == 0)
        return -1;
    struct pbkdf2_state s;
    pbkdf2_keys(&s, pass, pass_len);
    for (uint32_t block = 1; out_len > 0; block++) {
        pbkdf2_block(&s, salt, salt_len, block, iter);
        pbkdf2_run(&s, iter);
        size_t n = out_len < 64 ? out_len : 64;
        memcpy(out, s.t, n);
        out += n;
        out_len -= n;
    }
    crypto_wipe(&s, sizeof s);
    return 0;
}

int crypt_pbkdf2_init(crypt_pbkdf2_ctx *ctx, const uint8_t *pass, size_t pass_len,
                      const uint8_t *salt, size_t salt_len, uint32_t iter)
{
    struct pbkdf2_state *s = (struct pbkdf2_state *)ctx;
    crypto_wipe(ctx, sizeof *ctx);
    if (iter == 0)
        return -1;
    pbkdf2_keys(s, pass, pass_len);
    pbkdf2_block(s, salt, salt_len, 1, iter);
    return 0;
}

uint32_t crypt_pbkdf2_step(crypt_pbkdf2_ctx *ctx, uint32_t n)
{
    return pbkdf2_run((struct pbkdf2_state *)ctx, n);
}

int crypt_pbkdf2_finish(crypt_pbkdf2_ctx *ctx, uint8_t *out, size_t out_len)
{
    struct pbkdf2_state *s = (struct pbkdf2_state *)ctx;
    int r = -1;
    if (s->left == 0 && out_len > 0 && out_len <= 64) {
        memcpy(out, s->t, out_len);
        r = 0;
    } else if (out_len > 0) {
        crypto_wipe(out, out_len < 64 ? out_len : 64);
    }
    crypto_wipe(ctx, sizeof *ctx);
    return r;
}

int crypt_hkdf_sha512(uint8_t *out, size_t out_len,
                      const uint8_t *salt, size_t salt_len,
                      const uint8_t *ikm, size_t ikm_len,
                      const uint8_t *info, size_t info_len)
{
    if (out_len == 0 || out_len > 255u * 64u)
        return -1;
    static const uint8_t zeros[64];
    uint8_t prk[64], t[64];
    crypto_sha512_hmac_ctx ctx;
    if (salt_len == 0) {
        salt = zeros;
        salt_len = sizeof zeros;
    }
    crypto_sha512_hmac(prk, salt, salt_len, ikm, ikm_len);
    size_t t_len = 0;
    for (uint8_t i = 1; out_len > 0; i++) {
        crypto_sha512_hmac_init(&ctx, prk, sizeof prk);
        crypto_sha512_hmac_update(&ctx, t, t_len);
        crypto_sha512_hmac_update(&ctx, info, info_len);
        crypto_sha512_hmac_update(&ctx, &i, 1);
        crypto_sha512_hmac_final(&ctx, t);
        t_len = 64;
        size_t n = out_len < 64 ? out_len : 64;
        memcpy(out, t, n);
        out += n;
        out_len -= n;
    }
    crypto_wipe(prk, sizeof prk);
    crypto_wipe(t, sizeof t);
    crypto_wipe(&ctx, sizeof ctx);
    return 0;
}

uint32_t crypt_chacha20(uint8_t *out, const uint8_t *in, size_t len,
                        const uint8_t key[32], const uint8_t nonce[12],
                        uint32_t ctr)
{
    return crypto_chacha20_ietf(out, in, len, key, nonce, ctr);
}

void crypt_poly1305(uint8_t tag[16], const uint8_t *msg, size_t len,
                    const uint8_t key[32])
{
    crypto_poly1305(tag, msg, len, key);
}

/* A fresh context per message: Monocypher's first message on a context
 * set up by crypto_aead_init_ietf is RFC 8439's AEAD; it re-keys only
 * for a second one, which never happens here. */
void crypt_seal(uint8_t *ct, uint8_t tag[16],
                const uint8_t key[32], const uint8_t nonce[12],
                const uint8_t *ad, size_t ad_len,
                const uint8_t *pt, size_t len)
{
    crypto_aead_ctx ctx;
    crypto_aead_init_ietf(&ctx, key, nonce);
    crypto_aead_write(&ctx, ct, tag, ad, ad_len, pt, len);
    crypto_wipe(&ctx, sizeof ctx);
}

int crypt_open(uint8_t *pt, const uint8_t tag[16],
               const uint8_t key[32], const uint8_t nonce[12],
               const uint8_t *ad, size_t ad_len,
               const uint8_t *ct, size_t len)
{
    crypto_aead_ctx ctx;
    crypto_aead_init_ietf(&ctx, key, nonce);
    int bad = crypto_aead_read(&ctx, pt, tag, ad, ad_len, ct, len);
    crypto_wipe(&ctx, sizeof ctx);
    if (bad) {
        crypto_wipe(pt, len);
        return -1;
    }
    return 0;
}

int crypt_master_init(crypt_pbkdf2_ctx *ctx, const uint8_t *pass, size_t pass_len,
                      const uint8_t *net, size_t net_len)
{
    enum { PREFIX = sizeof CRYPT_SALT_PREFIX - 1 };
    uint8_t salt[PREFIX + CRYPT_NET_MAX];
    if (pass_len == 0 || net_len > CRYPT_NET_MAX) {
        crypto_wipe(ctx, sizeof *ctx);
        return -1;
    }
    memcpy(salt, CRYPT_SALT_PREFIX, PREFIX);
    if (net_len)
        memcpy(salt + PREFIX, net, net_len);
    return crypt_pbkdf2_init(ctx, pass, pass_len, salt, PREFIX + net_len, CRYPT_ITERATIONS);
}

int crypt_master(uint8_t master[32], const uint8_t *pass, size_t pass_len,
                 const uint8_t *net, size_t net_len)
{
    crypt_pbkdf2_ctx ctx;
    if (crypt_master_init(&ctx, pass, pass_len, net, net_len) != 0) {
        crypto_wipe(master, 32);
        return -1;
    }
    crypt_pbkdf2_step(&ctx, CRYPT_ITERATIONS);
    return crypt_pbkdf2_finish(&ctx, master, 32);
}

const char *crypt_sub_label(crypt_sub which)
{
    return (unsigned)which < CRYPT_SUB_COUNT ? sub_labels[which] : NULL;
}

int crypt_subkey(uint8_t out[32], const uint8_t master[32], crypt_sub which)
{
    const char *label = crypt_sub_label(which);
    if (label == NULL) {
        crypto_wipe(out, 32);
        return -1;
    }
    return crypt_hkdf_sha512(out, 32, NULL, 0, master, 32,
                             (const uint8_t *)label, strlen(label));
}

uint16_t crypt_key_id(const uint8_t master[32])
{
    uint8_t id[32];
    crypt_subkey(id, master, CRYPT_SUB_ID);
    uint16_t key_id = (uint16_t)((id[0] << 8) | id[1]);
    crypto_wipe(id, sizeof id);
    return key_id;
}
