/* arq_crypt: Crypt for the ARQ's messages, over cryptdata's version 3
 * (docs/arq-design.md §2 "Crypt and Hop"). The message is sealed whole before
 * it is queued, and opened once it is in whole; frames, calls and ACKs stay
 * clear. */
#ifndef ARQ_CRYPT_H
#define ARQ_CRYPT_H

#include "arq.h"
#include "cryptdata.h"

/* Seals pt into work (CRYPTDATA_V3_SEALED(len) bytes, the caller's until the
 * message is sent) and queues it, under a new session drawn from tx for each
 * message (cryptdata_session: the TRNG, refused on a fault or a repeat of the
 * last 8). -1 with no valid key or no session: never sent clear. */
int arq_queue_sealed(struct arq *a, uint8_t kind, uint32_t id, const char *name, const struct cryptdata_key *k,
                     struct cryptdata_tx *tx, const char *to, const uint8_t *pt, uint32_t len, uint8_t *work, size_t work_max);
/* Opens the message received (rx_buf stays sealed): the plaintext length;
 * CD_ERR_KEY with *key_id ("sealed, key N", kept to open once the key is
 * loaded), counted in sealed_nokey; CD_ERR_AUTH, counted in sealed_bad. */
/* Chunk by chunk as the app streams a message in (cryptdata_v3_seal_chunk):
 * at most one chunk of plaintext held here, the sealed message built in work
 * (CRYPTDATA_V3_SEALED(len) bytes, the caller's until the message is sent).
 * The same bytes as arq_queue_sealed for the same session, drawn from tx here.
 * -1 with no valid key, no session, a long call or work too short. */
struct arq_sealer {
    const struct cryptdata_key *k;
    uint8_t hdr[CRYPTDATA_HDR];
    char from[ARQ_CALL_MAX + 1], to[CRYPTDATA_V3_CALL + 1];
    uint8_t *work;
    size_t max, out;
    uint32_t n, len, fill;
    uint8_t pt[CRYPTDATA_V3_CHUNK];
};
int arq_seal_begin(struct arq_sealer *s, const struct arq *a, const struct cryptdata_key *k,
                   struct cryptdata_tx *tx, const char *to, uint8_t *work, size_t max);
int arq_seal_feed(struct arq_sealer *s, const uint8_t *p, size_t n);
/* Seals the last chunk and queues the message; the plaintext held is wiped. */
int arq_queue_streamed(struct arq *a, struct arq_sealer *s, uint8_t kind, uint32_t id, const char *name);

/* h: a held message's slot (cfg.store), or NULL for the message in rx_buf */
long arq_open_sealed(struct arq *a, const struct arq_held *h, const struct cryptdata_keys *ks, uint8_t *out, size_t max,
                     uint16_t *key_id);

#endif
