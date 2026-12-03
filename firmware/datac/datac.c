/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "datac.h"
#include <stdlib.h>
#include <string.h>
#include "freedv_api.h"
#include "freedv_api_internal.h"
#include "ofdm_internal.h"

/* The receive path. By default codec2's OFDM demodulator and our LDPC decoder
 * (ldpc16): freedv_rawdatarx's lower-level calls made here, so codec2's
 * decoder and its per-frame graph (730 KB for DATAC1) never run. Built with
 * DATAC_RX_CODEC2 it is freedv_rawdatarx, codec2's whole path, for
 * comparison. The send path is codec2's either way. */
#ifndef DATAC_RX_CODEC2
#include <complex.h>
#include "freedv_api_internal.h"
#include "ofdm_internal.h"
#include "gp_interleaver.h"
#include "mpdecode_core.h"
#include "ldpc16.h"
#endif

static const int c2_mode[DATAC_MODES] = {
    FREEDV_MODE_DATAC0, FREEDV_MODE_DATAC1, FREEDV_MODE_DATAC3, FREEDV_MODE_DATAC4, FREEDV_MODE_DATAC13,
};
static const char *const names[DATAC_MODES] = { "datac0", "datac1", "datac3", "datac4", "datac13" };
/* codec2's SNR estimate (mean of 8 bursts) at each true SNR in 3 kHz on AWGN,
 * test_datac --snr 8. The estimate flattens as the SNR rises, so the reading
 * goes between these points, along the first two below the first, and stops
 * at the last: the ceiling past which a mode's estimate no longer tells. */
#define SNR_PTS 11
static const struct { unsigned n; struct { float raw, db; } p[SNR_PTS]; } snr_fix[DATAC_MODES] = {
    [DATAC0]  = { 8,  { {-2.8f,-3}, {-0.5f,0}, {0.7f,2}, {1.8f,4}, {3.1f,6}, {4.8f,8}, {5.8f,10}, {7.2f,12} } },
    [DATAC1]  = { 8,  { {1.9f,2}, {3.0f,4}, {4.5f,6}, {5.9f,8}, {7.5f,10}, {8.7f,12}, {10.3f,15}, {11.9f,20} } },
    [DATAC3]  = { 9,  { {-2.9f,-3}, {-0.9f,0}, {0.5f,2}, {2.2f,4}, {3.6f,6}, {5.0f,8}, {5.9f,10}, {6.9f,12}, {7.9f,15} } },
    [DATAC4]  = { 10, { {-3.3f,-3}, {-0.4f,0}, {1.5f,2}, {3.6f,4}, {5.3f,6}, {7.1f,8}, {9.1f,10}, {10.6f,12}, {12.8f,15}, {15.4f,20} } },
    [DATAC13] = { 11, { {-3.5f,-3}, {-0.2f,0}, {1.7f,2}, {3.4f,4}, {5.5f,6}, {7.2f,8}, {9.0f,10}, {11.2f,12}, {13.8f,15}, {16.1f,20}, {17.5f,25} } },
};

static float snr_correct(enum datac_mode m, float raw)
{
    unsigned n = snr_fix[m].n, i = 1;
    if (raw >= snr_fix[m].p[n - 1].raw) return snr_fix[m].p[n - 1].db;
    while (i < n - 1 && raw > snr_fix[m].p[i].raw) i++;
    float r0 = snr_fix[m].p[i - 1].raw, d0 = snr_fix[m].p[i - 1].db;
    return d0 + (raw - r0) * (snr_fix[m].p[i].db - d0) / (snr_fix[m].p[i].raw - r0);
}

struct datac {
    struct freedv *fdv;
    enum datac_mode mode;
    size_t frame_bytes; /* payload and CRC */
    size_t n_pre, n_frame, n_post;
    uint8_t *buf;       /* one frame of bytes, TX and RX */
#ifndef DATAC_RX_CODEC2
    const struct ldpc16_mode *md;
    void *work;         /* ldpc16's messages */
#endif
};

const char *datac_name(enum datac_mode m) { return (unsigned)m < DATAC_MODES ? names[m] : "?"; }

struct datac *datac_open(enum datac_mode m)
{
    if ((unsigned)m >= DATAC_MODES) return NULL;
    struct datac *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->fdv = freedv_open(c2_mode[m]);
    if (!d->fdv) { free(d); return NULL; }
    d->mode = m;
#ifndef DATAC_RX_BURST
    freedv_set_frames_per_burst(d->fdv, 1); /* burst mode, as freedv_data_raw_rx */
#else
    /* burst mode, held for up to DATAC_BURST_MAX frames; rx_block ends a
     * burst early at a frame whose unique word fails */
    freedv_set_frames_per_burst(d->fdv, DATAC_BURST_MAX);
#endif
    d->frame_bytes = (size_t)freedv_get_bits_per_modem_frame(d->fdv) / 8;
    d->n_pre = (size_t)freedv_get_n_tx_preamble_modem_samples(d->fdv);
    d->n_frame = (size_t)freedv_get_n_tx_modem_samples(d->fdv);
    d->n_post = (size_t)freedv_get_n_tx_postamble_modem_samples(d->fdv);
    d->buf = malloc(d->frame_bytes);
    if (!d->buf) { datac_close(d); return NULL; }
#ifndef DATAC_RX_CODEC2
    struct OFDM *o = d->fdv->ofdm;
    d->md = ldpc16_datac((int)m);
    int coded = ofdm_get_bits_per_packet(o) - o->nuwbits - o->ntxtbits;
    if (!d->md || (size_t)coded != ldpc16_coded_bits(d->md) || d->frame_bytes * 8 != d->md->data_used) {
        datac_close(d);
        return NULL;
    }
    d->work = malloc(ldpc16_work_bytes(d->md));
    if (!d->work) { datac_close(d); return NULL; }
#endif
    return d;
}

void datac_close(struct datac *d)
{
    if (!d) return;
    if (d->fdv) freedv_close(d->fdv);
    free(d->buf);
#ifndef DATAC_RX_CODEC2
    free(d->work);
#endif
    free(d);
}

size_t datac_payload_bytes(const struct datac *d) { return d->frame_bytes - 2; }
size_t datac_burst_samples(const struct datac *d) { return d->n_pre + d->n_frame + d->n_post; }
size_t datac_burst_samples_n(const struct datac *d, unsigned frames) { return d->n_pre + frames * d->n_frame + d->n_post; }
size_t datac_rx_want(const struct datac *d) { return (size_t)freedv_nin(d->fdv); }
int datac_rx_state(const struct datac *d)
{
    if (!d) return 0;
    return d->fdv->ofdm->sync_state == synced ? 2 : d->fdv->ofdm->sync_state == search ? 0 : 1;
}
bool datac_rx_synced(const struct datac *d) { return datac_rx_state(d) != 0; }
void datac_rx_reset(struct datac *d)
{
    if (!d) return;
    ofdm_set_sync(d->fdv->ofdm, UN_SYNC);
    d->fdv->nin = ofdm_get_nin(d->fdv->ofdm);
}
size_t datac_rx_max(const struct datac *d) { return (size_t)freedv_get_n_max_modem_samples(d->fdv); }

long datac_send_burst(struct datac *d, const uint8_t *payload, unsigned frames, int16_t *out, size_t cap)
{
    if (!d || !payload || !out || frames < 1 || frames > DATAC_BURST_MAX || cap < datac_burst_samples_n(d, frames))
        return -1;
    size_t n = datac_payload_bytes(d);
    size_t k = (size_t)freedv_rawdatapreambletx(d->fdv, out);
    for (unsigned i = 0; i < frames; i++) {
        memcpy(d->buf, payload + i * n, n);
        uint16_t crc = freedv_gen_crc16(d->buf, (int)n);
        d->buf[n] = (uint8_t)(crc >> 8);
        d->buf[n + 1] = (uint8_t)crc;
        freedv_rawdatatx(d->fdv, out + k, d->buf);
        k += d->n_frame;
    }
    k += (size_t)freedv_rawdatapostambletx(d->fdv, out + k);
    return (long)k;
}
long datac_send(struct datac *d, const uint8_t *payload, size_t n, int16_t *out, size_t cap)
{
    if (!d || n != datac_payload_bytes(d) || cap < datac_burst_samples(d)) return -1;
    return datac_send_burst(d, payload, 1, out, cap);
}

#ifndef DATAC_RX_CODEC2
/* A packet's symbols, deinterleaved, to LLRs, through ldpc16, packed into
 * d->buf; 1 when its CRC16 holds. */
static int decode_packet(struct datac *d)
{
    struct freedv *fdv = d->fdv;
    struct OFDM *o = fdv->ofdm;
    int nsyms = (ofdm_get_bits_per_packet(o) - o->nuwbits - o->ntxtbits) / o->bps;
    int nbits = nsyms * o->bps, used = d->md->data_used, txt_at = 0;
    COMP syms[nsyms], syms_de[nsyms];
    float amps[nsyms], amps_de[nsyms], llr[nbits];
    short txt[o->ntxtbits + 1];
    uint8_t bits[used];
    ofdm_disassemble_qpsk_modem_packet_with_text_amps(o, (complex float *)fdv->rx_syms, fdv->rx_amps, syms, amps,
                                                      txt, &txt_at);
    gp_deinterleave_comp(syms_de, syms, nsyms);
    gp_deinterleave_float(amps_de, amps, nsyms);
    symbols_to_llrs(llr, syms_de, amps_de, 3.0f /* EsNo, codec2's fixed value */, o->mean_amp, nsyms);
    ldpc16_decode(d->md, llr, bits, d->work, LDPC16_ITER_CAP, NULL);
    for (size_t i = 0; i < d->frame_bytes; i++) {
        uint8_t b = 0;
        for (int j = 0; j < 8; j++) b = (uint8_t)(b << 1 | bits[8 * i + (size_t)j]);
        d->buf[i] = b;
    }
    size_t n = d->frame_bytes - 2;
    return freedv_gen_crc16(d->buf, (int)n) == (uint16_t)(d->buf[n] << 8 | d->buf[n + 1]);
}

#ifdef DATAC_RX_BURST
/* 1 when the modem frame just demodulated is the postamble: 3 in 4 of its
 * hard bits match the ones codec2 builds it from (ofdm_generate_preamble,
 * seed 3); a data frame matches about half. */
static int postamble_seen(struct OFDM *o)
{
    int nbits = ofdm_get_bits_per_frame(o), same = 0;
    if (o->bps != 2) return 0;
    uint16_t r[nbits];
    ofdm_rand_seed(r, nbits, 3);
    for (int i = 0; i < nbits / 2; i++) {
        int b[2];
        qpsk_demod(o->rx_np[i], b);
        same += (b[1] == (r[2 * i] > 16384)) + (b[0] == (r[2 * i + 1] > 16384)); /* qpsk_demod's order */
    }
    return 4 * same >= 3 * nbits;
}
#endif

/* One block of samples through the demodulator: 0 nothing, 1 a packet whose
 * CRC failed, 2 a good packet in d->buf. Keeps freedv's nin, sync and SNR. */
static int rx_block(struct datac *d, const int16_t *in, size_t n)
{
    struct freedv *fdv = d->fdv;
    struct OFDM *o = fdv->ofdm;
    int per_frame = ofdm_get_bits_per_frame(o) / o->bps, per_packet = ofdm_get_bits_per_packet(o) / o->bps;
    int keep = per_packet - per_frame, ret = 0;
    COMP x[n];
    int bits[ofdm_get_bits_per_frame(o)];
    uint8_t uw[o->nuwbits];
    complex float *syms = (complex float *)fdv->rx_syms;
    memset(uw, 0, sizeof uw);
    for (size_t i = 0; i < n; i++) { x[i].real = (float)in[i]; x[i].imag = 0.0f; }
    fdv->sync = 0;
    if (o->sync_state == search) {
        ofdm_sync_search(o, x);
        fdv->snr_est = -5.0f;
    }
    if (o->sync_state == synced || o->sync_state == trial) {
        ofdm_demod(o, bits, x);
        /* the packet buffer slides a modem frame */
        memmove(syms, syms + per_frame, (size_t)keep * sizeof *syms);
        memmove(fdv->rx_amps, fdv->rx_amps + per_frame, (size_t)keep * sizeof *fdv->rx_amps);
        memcpy(syms + keep, o->rx_np, (size_t)per_frame * sizeof *syms);
        memcpy(fdv->rx_amps + keep, o->rx_amp, (size_t)per_frame * sizeof *fdv->rx_amps);
        int uw_at = per_packet - o->nuwframes * per_frame;
        ofdm_extract_uw(o, syms + uw_at, fdv->rx_amps + uw_at, uw);
        fdv->sync = 1;
        if (o->modem_frame == o->np - 1) {
            ret = decode_packet(d) ? 2 : 1;
            ofdm_get_demod_stats(o, &fdv->stats, syms, per_packet);
            fdv->snr_est = fdv->stats.snr_est;
        }
    }
    fdv->nin = ofdm_get_nin(o);
    ofdm_sync_state_machine(o, uw);
#ifdef DATAC_RX_BURST
    /* A burst's end: the frame after a packet is the postamble, or, when that
     * is lost, the next packet's unique word fails once nuwframes are in. The
     * buffer is kept (ofdm_set_sync would clear it), so a burst sent right
     * after this one is found by its preamble. */
    if (o->sync_state == synced && o->packet_count > 0 &&
        ((o->modem_frame == 1 && postamble_seen(o)) ||
         (o->modem_frame == o->nuwframes && o->uw_errors >= o->bad_uw_errors))) {
        o->sync_state = search;
        o->modem_frame = 0; /* as codec2 leaves it at its count: no packet decoded in the next trial */
        fdv->nin = ofdm_get_nin(o);
    }
#endif
    return ret;
}
#endif

int datac_receive(struct datac *d, const int16_t *in, size_t n, struct datac_frame *f)
{
    if (!d || !in || !f || n != datac_rx_want(d)) return -1;
#ifdef DATAC_RX_CODEC2
    int got = freedv_rawdatarx(d->fdv, d->buf, (short *)in);
    int st = freedv_get_rx_status(d->fdv);
    if (!got && !(st & FREEDV_RX_BIT_ERRORS)) return 0;
#else
    int r = rx_block(d, in, n);
    if (!r) return 0;
    int got = r == 2;
#endif
    int sync;
    float snr;
    freedv_get_modem_stats(d->fdv, &sync, &snr);
    f->snr_raw_db = snr;
    f->snr_db = snr_correct(d->mode, snr);
    f->crc_ok = got > 0;
    f->payload = got > 0 ? d->buf : NULL;
    f->len = got > 0 ? datac_payload_bytes(d) : 0;
    return 1;
}
