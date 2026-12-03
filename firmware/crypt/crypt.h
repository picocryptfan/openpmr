/* crypt: the cipher and key derivation for sealed voice and data
 * (docs/hop-crypt-design.md §2), a thin layer over Monocypher.
 * No allocation and no state: every key lives in the caller's buffers,
 * and every buffer this module fills on its own stack is wiped before
 * it returns. Callers wipe their own keys with crypt_wipe. */
#ifndef PMR171_CRYPT_H
#define PMR171_CRYPT_H

#include <stddef.h>
#include <stdint.h>

#define CRYPT_HASH_BYTES  64u   /* SHA-512 */
#define CRYPT_KEY_BYTES   32u   /* ChaCha20, master and sub-keys */
#define CRYPT_NONCE_BYTES 12u   /* RFC 8439: 64-bit session + 32-bit counter */
#define CRYPT_TAG_BYTES   16u   /* Poly1305 */
#define CRYPT_NET_MAX     12u   /* net name, bytes */
#define CRYPT_ITERATIONS  200000u
#define CRYPT_SALT_PREFIX "pmr171-hc1/"

typedef enum {
    CRYPT_SUB_VOICE = 0,
    CRYPT_SUB_DATA,
    CRYPT_SUB_LINK,
    CRYPT_SUB_HOP,
    CRYPT_SUB_RENDEZVOUS,
    CRYPT_SUB_ID,
    CRYPT_SUB_COUNT
} crypt_sub;

/* Overwrites n bytes with zeros in a way the compiler keeps. */
void crypt_wipe(void *buf, size_t n);

void crypt_sha512(uint8_t out[64], const uint8_t *msg, size_t len);
void crypt_hmac_sha512(uint8_t out[64], const uint8_t *key, size_t key_len,
                       const uint8_t *msg, size_t len);

/* RFC 8018 with HMAC-SHA-512. 0 on success, -1 if iter is 0. */
int crypt_pbkdf2_sha512(uint8_t *out, size_t out_len,
                        const uint8_t *pass, size_t pass_len,
                        const uint8_t *salt, size_t salt_len, uint32_t iter);

/* PBKDF2 in slices, so the radio can spread it over its main loop: init
 * (one output block, 64 bytes at most), step n iterations at a time (it
 * returns how many are left), finish (0 and out, or -1 and out zeroed when
 * iterations are left or out_len is 0 or over 64). Finish wipes the context;
 * a caller that gives up wipes it with crypt_wipe. */
typedef struct { uint64_t opaque[104]; } crypt_pbkdf2_ctx;
int crypt_pbkdf2_init(crypt_pbkdf2_ctx *ctx, const uint8_t *pass, size_t pass_len,
                      const uint8_t *salt, size_t salt_len, uint32_t iter);
uint32_t crypt_pbkdf2_step(crypt_pbkdf2_ctx *ctx, uint32_t n);
int crypt_pbkdf2_finish(crypt_pbkdf2_ctx *ctx, uint8_t *out, size_t out_len);

/* RFC 5869 with SHA-512; an empty salt means 64 zero bytes.
 * 0 on success, -1 if out_len is 0 or above 255 * 64. */
int crypt_hkdf_sha512(uint8_t *out, size_t out_len,
                      const uint8_t *salt, size_t salt_len,
                      const uint8_t *ikm, size_t ikm_len,
                      const uint8_t *info, size_t info_len);

/* RFC 8439 ChaCha20 from block ctr; in may be NULL for the bare keystream
 * and may equal out. Returns the next block counter. */
uint32_t crypt_chacha20(uint8_t *out, const uint8_t *in, size_t len,
                        const uint8_t key[32], const uint8_t nonce[12],
                        uint32_t ctr);

void crypt_poly1305(uint8_t tag[16], const uint8_t *msg, size_t len,
                    const uint8_t key[32]);

/* RFC 8439 AEAD ChaCha20-Poly1305. ct may equal pt. */
void crypt_seal(uint8_t *ct, uint8_t tag[16],
                const uint8_t key[32], const uint8_t nonce[12],
                const uint8_t *ad, size_t ad_len,
                const uint8_t *pt, size_t len);
/* 0 and the plaintext if the tag holds; -1 and len zero bytes in pt if not. */
int crypt_open(uint8_t *pt, const uint8_t tag[16],
               const uint8_t key[32], const uint8_t nonce[12],
               const uint8_t *ad, size_t ad_len,
               const uint8_t *ct, size_t len);

/* Master key: PBKDF2-HMAC-SHA-512 of the passphrase, salt
 * CRYPT_SALT_PREFIX + net name, CRYPT_ITERATIONS, 32 bytes.
 * -1 (master zeroed) for an empty passphrase or a net name over 12 bytes. */
/* crypt_master's init: -1 (ctx wiped) on the same bad input; then
 * crypt_pbkdf2_step and crypt_pbkdf2_finish(ctx, master, 32). */
int crypt_master_init(crypt_pbkdf2_ctx *ctx, const uint8_t *pass, size_t pass_len,
                      const uint8_t *net, size_t net_len);
int crypt_master(uint8_t master[32], const uint8_t *pass, size_t pass_len,
                 const uint8_t *net, size_t net_len);
/* Sub-key: HKDF-SHA-512, empty salt, IKM the master, info the label
 * ("voice", "data", "link", "hop", "rendezvous", "id"), 32 bytes.
 * -1 for an unknown sub-key. */
int crypt_subkey(uint8_t out[32], const uint8_t master[32], crypt_sub which);
const char *crypt_sub_label(crypt_sub which);
/* Key id: the first 2 bytes of the "id" sub-key, big-endian (3F2A). */
uint16_t crypt_key_id(const uint8_t master[32]);

#endif
