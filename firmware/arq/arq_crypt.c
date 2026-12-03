/* arq_crypt: see arq_crypt.h. */
#include "arq_crypt.h"

#include <string.h>

#include "crypt.h"

int arq_queue_sealed(struct arq *a, uint8_t kind, uint32_t id, const char *name, const struct cryptdata_key *k,
                     struct cryptdata_tx *tx, const char *to, const uint8_t *pt, uint32_t len, uint8_t *work, size_t work_max)
{
    uint8_t hdr[CRYPTDATA_HDR];
    uint64_t session;
    if (!k || !k->present || !tx || a->queued) return -1;
    if (cryptdata_session(tx, &session) != CD_OK) return -1;    /* a new session for every seal */
    long n = cryptdata_v3_seal(work, work_max, k, session, a->c.call, to, pt, len);
    if (n < 0) return -1;
    cryptdata_v3_header(hdr, k, session);
    return arq_queue_hdr(a, kind, id, name, hdr, work, (uint32_t)n);
}

int arq_seal_begin(struct arq_sealer *s, const struct arq *a, const struct cryptdata_key *k,
                   struct cryptdata_tx *tx, const char *to, uint8_t *work, size_t max)
{
    uint64_t session;
    memset(s, 0, sizeof *s);
    if (!k || !k->present || !tx || a->queued || !to || strlen(to) > CRYPTDATA_V3_CALL) return -1;
    if (cryptdata_session(tx, &session) != CD_OK) return -1;
    s->k = k;
    cryptdata_v3_header(s->hdr, k, session);
    strcpy(s->from, a->c.call);
    strcpy(s->to, to);
    s->work = work;
    s->max = max;
    return 0;
}

static int seal_held(struct arq_sealer *s, int last)
{
    if (s->out + s->fill + CRYPTDATA_TAG > s->max) return -1;
    int n = cryptdata_v3_seal_chunk(s->work + s->out, s->k, s->hdr, s->n, last, s->from, s->to, s->pt, s->fill);
    if (n < 0) return -1;
    s->out += (size_t)n;
    s->n++;
    s->fill = 0;
    return 0;
}

int arq_seal_feed(struct arq_sealer *s, const uint8_t *p, size_t n)
{
    if (!s->k) return -1;
    while (n) {
        if (s->fill == CRYPTDATA_V3_CHUNK && seal_held(s, 0)) {            /* more follows: not the last */
            crypt_wipe(s->pt, sizeof s->pt);                            /* refused: nothing plain kept */
            s->k = NULL;
            return -1;
        }
        size_t k = CRYPTDATA_V3_CHUNK - s->fill;
        if (k > n) k = n;
        memcpy(s->pt + s->fill, p, k);
        s->fill += (uint32_t)k; s->len += (uint32_t)k;
        p += k; n -= k;
    }
    return 0;
}

int arq_queue_streamed(struct arq *a, struct arq_sealer *s, uint8_t kind, uint32_t id, const char *name)
{
    int r = !s->k || a->queued || seal_held(s, 1) ? -1 : arq_queue_hdr(a, kind, id, name, s->hdr, s->work, (uint32_t)s->out);
    memset(s->pt, 0, sizeof s->pt);
    s->k = NULL;
    return r;
}

long arq_open_sealed(struct arq *a, const struct arq_held *h, const struct cryptdata_keys *ks, uint8_t *out, size_t max,
                     uint16_t *key_id)
{
    if (h == a->rx_slot) h = NULL;              /* the slot being received: its live state is in a */
    const struct arq_desc *d = h ? &h->desc : &a->rx_desc;
    if (h ? !h->used || !h->done : !a->rx_done) return CD_ERR_ARG;
    if (!d->sealed) return CD_ERR_ARG;
    long n = cryptdata_v3_open(out, max, ks, d->crypt, h ? h->from : a->rx_from, a->c.call, h ? h->buf : a->rx_buf,
                               d->length, key_id);
    if (n == CD_ERR_KEY) a->s.sealed_nokey++;
    else if (n < 0) a->s.sealed_bad++;
    return n;
}
