/* SPDX-License-Identifier: GPL-3.0-or-later
 * codec2's OFDM data modes (DATAC0, 1, 3, 4, 13) in burst mode, 1 to 4 frames
 * a burst: bytes to 8 kHz int16 samples with preamble and postamble, and
 * samples in blocks to frames out. A thin layer over codec2's raw-data API
 * (the submodule in third_party/codec2, LGPL-2.1); no codec2 code here.
 * State: codec2 takes it with malloc; the host test counts that (datac_heap.h),
 * the radio routes it to the mode arena (ARQ design job 2). */
#ifndef DATAC_H
#define DATAC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum datac_mode { DATAC0 = 0, DATAC1, DATAC3, DATAC4, DATAC13, DATAC_MODES };

struct datac;

struct datac_frame {
    const uint8_t *payload; /* the frame's bytes, CRC removed; NULL when crc_ok is false */
    size_t len;             /* datac_payload_bytes when crc_ok, else 0 */
    float snr_db;           /* the SNR in 3 kHz: codec2's estimate corrected for the mode (datac.c) */
    float snr_raw_db;       /* codec2's estimate as it came */
    bool crc_ok;
};

const char *datac_name(enum datac_mode m);
/* NULL when the mode is out of range or memory runs out */
struct datac *datac_open(enum datac_mode m);
void datac_close(struct datac *d);
/* payload bytes a frame (the 16-bit CRC the frame also carries excluded) */
size_t datac_payload_bytes(const struct datac *d);
/* samples datac_send writes: preamble, one frame, postamble */
size_t datac_burst_samples(const struct datac *d);
/* the most frames a burst: the receiver stays in a burst for up to this many
 * and leaves it at the first frame whose unique word fails (the postamble;
 * built with DATAC_RX_BURST only, not yet by default), so it needs no count */
#define DATAC_BURST_MAX 4
/* samples datac_send_burst writes for frames frames on one preamble */
size_t datac_burst_samples_n(const struct datac *d, unsigned frames);
/* frames (1 to DATAC_BURST_MAX) payloads of datac_payload_bytes each, back to
 * back in payload, sent on one preamble and postamble; cap at least
 * datac_burst_samples_n; returns the samples written, or -1 refused */
long datac_send_burst(struct datac *d, const uint8_t *payload, unsigned frames, int16_t *out, size_t cap);
/* n must be datac_payload_bytes and cap at least datac_burst_samples;
 * returns the samples written, or -1 refused */
long datac_send(struct datac *d, const uint8_t *payload, size_t n, int16_t *out, size_t cap);
/* samples the next datac_receive takes (it varies with the sync state), and
 * the largest it can ask for */
size_t datac_rx_want(const struct datac *d);
size_t datac_rx_max(const struct datac *d);
/* n must be datac_rx_want: -1 refused, 0 nothing yet, 1 a frame decoded
 * (its CRC good or bad, in *f) */
int datac_receive(struct datac *d, const int16_t *in, size_t n, struct datac_frame *f);
/* 0 searching, 1 a preamble found and on trial, 2 in a burst (synced) */
int datac_rx_state(const struct datac *d);
/* datac_rx_state not 0: the busy check's "preamble heard" (docs/arq-design.md
 * §2, datac/busy.h) */
bool datac_rx_synced(const struct datac *d);
/* back to searching: what the receiver holds of a burst goes */
void datac_rx_reset(struct datac *d);

/* The mode finder: told a set of modes (the signalling mode and the data
 * modes), hears a burst in any of them on the same audio and says which, with
 * the frame. On the host one receiver a mode; the radio's shared receive
 * (ARQ design job 3) changes the inside, not this API. */
#define DATAC_FIND_BLOCK 2000u  /* the most samples a feed */
#define DATAC_FIND_QUEUE 8u     /* the most frames a feed */
struct datac_finder;
/* NULL when a mode is out of range or twice, or memory runs out */
struct datac_finder *datac_find_open(const enum datac_mode *modes, unsigned n);
void datac_find_close(struct datac_finder *f);
/* n samples, at most DATAC_FIND_BLOCK: the frames heard (CRC good or bad),
 * -1 refused; datac_find_next gives them */
int datac_find_feed(struct datac_finder *f, const int16_t *in, size_t n);
/* 1 and the next frame heard with its mode, 0 none; the payload holds until
 * the next feed */
int datac_find_next(struct datac_finder *f, struct datac_frame *fr, enum datac_mode *m);
/* a receiver in a burst: the busy check's "preamble heard" */
bool datac_find_synced(const struct datac_finder *f);
/* at each key-up (half duplex): a burst cut by our own TX can't finish, so
 * what the receivers hold of it goes rather than ending in a stale frame */
void datac_find_reset(struct datac_finder *f);
#endif
