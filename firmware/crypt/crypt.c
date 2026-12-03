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

int crypt_pbkdf2_sha512(uint8_t *out, size_t out_len,
                        const uint8_t *pass, size_t pass_len,
                        const uint8_t *salt, size_t salt_len, uint32_t iter)
{
    if (iter == 0)
        return -1;
    /* The keyed context is set up once and copied for each HMAC, which
     * saves hashing the padded key 2 * iter times. */
    crypto_sha512_hmac_ctx keyed, ctx;
    uint8_t u[64], t[64], be[4];
    crypto_sha512_hmac_init(&keyed, pass, pass_len);
    for (uint32_t block = 1; out_len > 0; block++) {
        be[0] = (uint8_t)(block >> 24);
        be[1] = (uint8_t)(block >> 16);
        be[2] = (uint8_t)(block >> 8);
        be[3] = (uint8_t)block;
        ctx = keyed;
        crypto_sha512_hmac_update(&ctx, salt, salt_len);
        crypto_sha512_hmac_update(&ctx, be, 4);
        crypto_sha512_hmac_final(&ctx, u);
        memcpy(t, u, 64);
        for (uint32_t i = 1; i < iter; i++) {
            ctx = keyed;
            crypto_sha512_hmac_update(&ctx, u, 64);
            crypto_sha512_hmac_final(&ctx, u);
            for (int j = 0; j < 64; j++)
                t[j] ^= u[j];
        }
        size_t n = out_len < 64 ? out_len : 64;
        memcpy(out, t, n);
        out += n;
        out_len -= n;
    }
    crypto_wipe(&keyed, sizeof keyed);
    crypto_wipe(&ctx, sizeof ctx);
    crypto_wipe(u, sizeof u);
    crypto_wipe(t, sizeof t);
    return 0;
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

int crypt_master(uint8_t master[32], const uint8_t *pass, size_t pass_len,
                 const uint8_t *net, size_t net_len)
{
    enum { PREFIX = sizeof CRYPT_SALT_PREFIX - 1 };
    uint8_t salt[PREFIX + CRYPT_NET_MAX];
    if (pass_len == 0 || net_len > CRYPT_NET_MAX) {
        crypto_wipe(master, 32);
        return -1;
    }
    memcpy(salt, CRYPT_SALT_PREFIX, PREFIX);
    if (net_len)
        memcpy(salt + PREFIX, net, net_len);
    return crypt_pbkdf2_sha512(master, 32, pass, pass_len,
                               salt, PREFIX + net_len, CRYPT_ITERATIONS);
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
