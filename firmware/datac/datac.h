/* SPDX-License-Identifier: GPL-3.0-or-later
 * codec2's OFDM data modes (DATAC0, 1, 3, 4, 13) in burst mode, one frame a
 * burst: bytes to 8 kHz int16 samples with preamble and postamble, and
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
    float snr_db;           /* codec2's estimate, in 3 kHz */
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
/* a preamble found and a burst being received (sync trial or synced): the
 * busy check's "preamble heard" (docs/arq-design.md §2, datac/busy.h) */
bool datac_rx_synced(const struct datac *d);
#endif
