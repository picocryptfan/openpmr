/* arq_crypt: see arq_crypt.h. */
#include "arq_crypt.h"

int arq_queue_sealed(struct arq *a, uint8_t kind, uint32_t id, const char *name, const struct cryptdata_key *k,
                     uint64_t session, const char *to, const uint8_t *pt, uint32_t len, uint8_t *work, size_t work_max)
{
    uint8_t hdr[CRYPTDATA_HDR];
    if (!k || !k->present || a->queued) return -1;
    long n = cryptdata_v3_seal(work, work_max, k, session, a->c.call, to, pt, len);
    if (n < 0) return -1;
    cryptdata_v3_header(hdr, k, session);
    return arq_queue_hdr(a, kind, id, name, hdr, work, (uint32_t)n);
}

long arq_open_sealed(struct arq *a, const struct cryptdata_keys *ks, uint8_t *out, size_t max, uint16_t *key_id)
{
    if (!a->rx_done || !a->rx_desc.sealed) return CD_ERR_ARG;
    long n = cryptdata_v3_open(out, max, ks, a->rx_desc.crypt, a->rx_from, a->c.call, a->c.rx_buf,
                               a->rx_desc.length, key_id);
    if (n == CD_ERR_KEY) a->s.sealed_nokey++;
    else if (n < 0) a->s.sealed_bad++;
    return n;
}
