/* SPDX-License-Identifier: GPL-3.0-or-later
 * The mode finder (datac.h) on the host: one datac receiver a mode, each fed
 * the same audio through its own buffer, since each takes its own block size.
 * One station keys at a time, so while a receiver is synced in a burst the
 * searching ones pause and drop what they hold; one that synced too (a wrong
 * mode on the same burst) runs on, so it can't pause the right one, and a good
 * frame sends every other receiver back to searching. */
#include "datac.h"
#include <stdlib.h>
#include <string.h>

#define PAY_MAX 512u

struct rxm { struct datac *d; int16_t *buf; size_t fill; enum datac_mode m; };
struct heard { enum datac_mode m; struct datac_frame f; uint8_t p[PAY_MAX]; };
struct datac_finder {
    struct rxm r[DATAC_MODES];
    unsigned n, qn, qat;
    struct heard q[DATAC_FIND_QUEUE];
};

void datac_find_close(struct datac_finder *f)
{
    if (!f) return;
    for (unsigned i = 0; i < f->n; i++) { datac_close(f->r[i].d); free(f->r[i].buf); }
    free(f);
}

struct datac_finder *datac_find_open(const enum datac_mode *modes, unsigned n)
{
    if (!modes || !n || n > DATAC_MODES) return NULL;
    for (unsigned i = 0; i < n; i++) {
        if ((unsigned)modes[i] >= DATAC_MODES) return NULL;
        for (unsigned j = 0; j < i; j++) if (modes[j] == modes[i]) return NULL;
    }
    struct datac_finder *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    for (unsigned i = 0; i < n; i++) {
        struct rxm *r = &f->r[f->n++];
        r->m = modes[i];
        r->d = datac_open(modes[i]);
        if (r->d && datac_payload_bytes(r->d) <= PAY_MAX)
            r->buf = malloc((datac_rx_max(r->d) + DATAC_FIND_BLOCK) * sizeof *r->buf);
        if (!r->buf) { datac_find_close(f); return NULL; }
    }
    return f;
}

int datac_find_feed(struct datac_finder *f, const int16_t *in, size_t n)
{
    if (!f || !in || n > DATAC_FIND_BLOCK) return -1;
    f->qn = f->qat = 0;
    unsigned lock = f->n;
    for (unsigned i = 0; i < f->n && lock == f->n; i++) if (datac_rx_state(f->r[i].d) == 2) lock = i;
    for (unsigned i = 0; i < f->n; i++) {
        struct rxm *r = &f->r[i];
        size_t k;
        if (lock < f->n && i != lock && datac_rx_state(r->d) == 0) { r->fill = 0; continue; }
        memcpy(r->buf + r->fill, in, n * sizeof *in);
        r->fill += n;
        while (r->fill >= (k = datac_rx_want(r->d))) {
            struct datac_frame fr;
            int got = datac_receive(r->d, r->buf, k, &fr);
            bool other = false;                                  /* another mode's receiver in a burst */
            for (unsigned j = 0; j < f->n; j++) if (j != i && datac_rx_state(f->r[j].d) == 2) other = true;
            if (got == 1 && !fr.crc_ok && other) got = 0;          /* this mode synced on that burst: no frame */
            if (got == 1 && f->qn < DATAC_FIND_QUEUE) {
                struct heard *h = &f->q[f->qn++];
                h->m = r->m;
                h->f = fr;
                if (fr.payload) { memcpy(h->p, fr.payload, fr.len); h->f.payload = h->p; }
                for (unsigned j = 0; fr.crc_ok && j < f->n; j++)      /* the burst was this mode's */
                    if (j != i && datac_rx_state(f->r[j].d)) { datac_rx_reset(f->r[j].d); f->r[j].fill = 0; }
            }
            r->fill -= k;
            memmove(r->buf, r->buf + k, r->fill * sizeof *r->buf);
        }
    }
    return (int)f->qn;
}

int datac_find_next(struct datac_finder *f, struct datac_frame *fr, enum datac_mode *m)
{
    if (!f || f->qat >= f->qn) return 0;
    *fr = f->q[f->qat].f;
    *m = f->q[f->qat++].m;
    return 1;
}

void datac_find_reset(struct datac_finder *f)
{
    for (unsigned i = 0; f && i < f->n; i++) { datac_rx_reset(f->r[i].d); f->r[i].fill = 0; }
}

bool datac_find_synced(const struct datac_finder *f)
{
    for (unsigned i = 0; f && i < f->n; i++) if (datac_rx_synced(f->r[i].d)) return true;
    return false;
}
