/* SPDX-License-Identifier: GPL-3.0-or-later
 * rxsql: the speaker's squelch outside FM (SSB, CW, AM and the data modes). Portable C11, no hardware.
 *
 * The stock compares its S-meter with a fixed level, so it opens on every noisy band and stays shut on a quiet one.
 * This one measures the filter's own output ahead of the AGC, learns the band's noise there, and opens on what
 * stands above it. Noise is told from the rest by three things, whatever the level: its power is steady (speech and
 * keying come and go, over 50 ms as much as over 10; noise evens out); in real sound its shape, E[x^4] / E[x^2]^2, is 3
 * and a tone's is 1.5; on the I/Q pair AM is measured on, noise is unlike itself 5 ms later and a carrier is not, however
 * it is modulated. So a noise that gets louder shuts it again within three seconds, and a steady carrier never does.
 * A signal made to be like noise (many tones at once) is taken for noise.
 *
 * The caller gives it each audio block of receive; it only measures and answers. Nothing is muted here but by
 * rxsql_cut, whose result the caller takes off the speaker's copy alone.
 */
#ifndef RXSQL_H
#define RXSQL_H
#include <stdbool.h>
#include <stdint.h>

#define RXSQL_MAX      20u   /* the setting: 0 off, 1-20: 3 to 22 dB over the noise */
#define RXSQL_BLOCKS   20u   /* the noise window: 20 blocks of 100 ms */
#define RXSQL_LAG      128u  /* I/Q samples kept: 5 ms at up to 25 kHz, what there is at more */
#define RXSQL_HANG_MS  800u  /* held open this long after the last sound: a pause between words */
#define RXSQL_HANG_AM_MS 250u /* AM's carrier has no pauses */

typedef struct {
    uint32_t key;                      /* what the noise was learnt on: another mode, filter or band learns again */
    float    fs;
    float    s2, s4; uint32_t sn;      /* the slice of 10 ms being summed */
    float    p[8]; uint8_t pi, pn;     /* the last slices: the level over 40 ms opens it, over 80 ms keeps it open */
    float    b2, b4, bv, bh, bg; uint8_t bn;   /* the block of ten slices being summed; the slices' squares, the halves' */
    float    ci, cq;                   /* the block's product with itself 5 ms before */
    float    li[RXSQL_LAG], lq[RXSQL_LAG]; uint16_t ln;
    float    blk2[RXSQL_BLOCKS], blk4[RXSQL_BLOCKS], blkv[RXSQL_BLOCKS], blkh[RXSQL_BLOCKS], blkc[RXSQL_BLOCKS];
    uint8_t  bi, count;
    float    floor;                    /* the noise's power */
    bool     known, open;
    uint32_t hang;                     /* slices left */
    uint8_t  setting; float open_x, shut_x;
    float    gain;                     /* of the speaker: 1 open, 0 shut, a ramp of 8 ms between */
} rxsql_t;

void rxsql_init(rxsql_t *s);

/* n samples of the filter's output at fs, ahead of the AGC. q NULL: real sound; else the I/Q pair. am: the short hang.
 * setting 0 opens it and forgets the noise. */
void rxsql_feed(rxsql_t *s, uint32_t key, uint8_t setting, bool am, float fs, const float *i, const float *q, uint32_t n);

bool rxsql_open(const rxsql_t *s);

/* What to take off the speaker's two channels, x - cut: false when it is nothing (open, no ramp under way), with
 * cut_l and cut_r left as they were. ramp_n: samples in 8 ms. */
bool rxsql_cut(rxsql_t *s, const float *l, const float *r, float *cut_l, float *cut_r, uint32_t n, uint32_t ramp_n);

#endif
