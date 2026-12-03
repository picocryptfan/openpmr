/* arq_crypt: Crypt for the ARQ's messages, over cryptdata's version 3
 * (docs/arq-design.md §2 "Crypt and Hop"). The message is sealed whole before
 * it is queued, and opened once it is in whole; frames, calls and ACKs stay
 * clear. */
#ifndef ARQ_CRYPT_H
#define ARQ_CRYPT_H

#include "arq.h"
#include "cryptdata.h"

/* Seals pt into work (CRYPTDATA_V3_SEALED(len) bytes, the caller's until the
 * message is sent) and queues it. -1 with no valid key: never sent clear. */
int arq_queue_sealed(struct arq *a, uint8_t kind, uint32_t id, const char *name, const struct cryptdata_key *k,
                     uint64_t session, const char *to, const uint8_t *pt, uint32_t len, uint8_t *work, size_t work_max);
/* Opens the message received (rx_buf stays sealed): the plaintext length;
 * CD_ERR_KEY with *key_id ("sealed, key N", kept to open once the key is
 * loaded), counted in sealed_nokey; CD_ERR_AUTH, counted in sealed_bad. */
long arq_open_sealed(struct arq *a, const struct cryptdata_keys *ks, uint8_t *out, size_t max, uint16_t *key_id);

#endif
