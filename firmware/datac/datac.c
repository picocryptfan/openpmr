/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "datac.h"
#include <stdlib.h>
#include <string.h>
#include "freedv_api.h"

static const int c2_mode[DATAC_MODES] = {
    FREEDV_MODE_DATAC0, FREEDV_MODE_DATAC1, FREEDV_MODE_DATAC3, FREEDV_MODE_DATAC4, FREEDV_MODE_DATAC13,
};
static const char *const names[DATAC_MODES] = { "datac0", "datac1", "datac3", "datac4", "datac13" };

struct datac {
    struct freedv *fdv;
    size_t frame_bytes; /* payload and CRC */
    size_t n_pre, n_frame, n_post;
    uint8_t *buf;       /* one frame of bytes, TX and RX */
};

const char *datac_name(enum datac_mode m) { return (unsigned)m < DATAC_MODES ? names[m] : "?"; }

struct datac *datac_open(enum datac_mode m)
{
    if ((unsigned)m >= DATAC_MODES) return NULL;
    struct datac *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->fdv = freedv_open(c2_mode[m]);
    if (!d->fdv) { free(d); return NULL; }
    freedv_set_frames_per_burst(d->fdv, 1); /* burst mode, as freedv_data_raw_rx */
    d->frame_bytes = (size_t)freedv_get_bits_per_modem_frame(d->fdv) / 8;
    d->n_pre = (size_t)freedv_get_n_tx_preamble_modem_samples(d->fdv);
    d->n_frame = (size_t)freedv_get_n_tx_modem_samples(d->fdv);
    d->n_post = (size_t)freedv_get_n_tx_postamble_modem_samples(d->fdv);
    d->buf = malloc(d->frame_bytes);
    if (!d->buf) { datac_close(d); return NULL; }
    return d;
}

void datac_close(struct datac *d)
{
    if (!d) return;
    if (d->fdv) freedv_close(d->fdv);
    free(d->buf);
    free(d);
}

size_t datac_payload_bytes(const struct datac *d) { return d->frame_bytes - 2; }
size_t datac_burst_samples(const struct datac *d) { return d->n_pre + d->n_frame + d->n_post; }
size_t datac_rx_want(const struct datac *d) { return (size_t)freedv_nin(d->fdv); }
size_t datac_rx_max(const struct datac *d) { return (size_t)freedv_get_n_max_modem_samples(d->fdv); }

long datac_send(struct datac *d, const uint8_t *payload, size_t n, int16_t *out, size_t cap)
{
    if (!d || !payload || !out || n != datac_payload_bytes(d) || cap < datac_burst_samples(d)) return -1;
    memcpy(d->buf, payload, n);
    uint16_t crc = freedv_gen_crc16(d->buf, (int)n);
    d->buf[n] = (uint8_t)(crc >> 8);
    d->buf[n + 1] = (uint8_t)crc;
    size_t k = (size_t)freedv_rawdatapreambletx(d->fdv, out);
    freedv_rawdatatx(d->fdv, out + k, d->buf);
    k += d->n_frame;
    k += (size_t)freedv_rawdatapostambletx(d->fdv, out + k);
    return (long)k;
}

int datac_receive(struct datac *d, const int16_t *in, size_t n, struct datac_frame *f)
{
    if (!d || !in || !f || n != datac_rx_want(d)) return -1;
    int got = freedv_rawdatarx(d->fdv, d->buf, (short *)in);
    int st = freedv_get_rx_status(d->fdv);
    if (!got && !(st & FREEDV_RX_BIT_ERRORS)) return 0;
    int sync;
    float snr;
    freedv_get_modem_stats(d->fdv, &sync, &snr);
    f->snr_db = snr;
    f->crc_ok = got > 0;
    f->payload = got > 0 ? d->buf : NULL;
    f->len = got > 0 ? datac_payload_bytes(d) : 0;
    return 1;
}
