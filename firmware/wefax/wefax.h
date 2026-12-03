/* SPDX-License-Identifier: GPL-3.0-or-later
 * Weather fax (HF radio-facsimile) receive: audio in, grey rows out.
 *
 * Feed audio blocks of any size at the decoder's rate (12 kHz on the radio);
 * each picture line comes back once, scaled to the width the caller picks
 * (1809 for the full IOC 576 line, 320 for the screen), through row_cb. Only
 * one line is ever held. The lines a minute (60, 90, 120 or 240) is set by the
 * caller, as on any fax receiver.
 *
 * The line start comes from the phasing lines (after a start tone, or alone
 * when tuned in mid-broadcast) or, when no phasing comes, from the picture's
 * own dead-sector bar at the line start. A least-squares line through the
 * measured line starts gives the line time, so a sender's clock off by up to
 * 0.2 % is taken out (slant). The start tone's mean frequency gives the
 * tuning offset; without one, the black of the phasing lines does.
 */
#ifndef WEFAX_H
#define WEFAX_H

#include "fmdisc.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef WEFAX_MAXW
#define WEFAX_MAXW 1809u        /* pi x 576: the full IOC 576 line */
#endif
#define WEFAX_TAPS FMDISC_TAPS           /* the 1 kHz low-pass after the 1900 Hz mix */
#define WEFAX_BINS 600          /* the line's profile, for finding its start */
#define WEFAX_BAR  30           /* 5 % of WEFAX_BINS: the phasing pulse */

enum { WEFAX_IDLE, WEFAX_PHASING, WEFAX_PICTURE };            /* state */
enum { WEFAX_LOCK_NONE, WEFAX_LOCK_PHASING, WEFAX_LOCK_EDGE }; /* lock */

/* grey: 0 black .. 255 white, width values */
typedef void (*wefax_row_cb)(void *user, uint16_t row, const uint8_t *grey, uint16_t width);

struct wefax_fit {                  /* line starts X = a + L j (+ d for the picture's bar) */
    uint32_t n, m;                  /* points; of them, picture bars under a phasing lock */
    int32_t lastj;
    double x0, sj, sx, sjj, sjx, mj, mx;
    double l1;                      /* the line time to hold for the first 8 points, 0 none */
};

struct wefax_rx {
    float fs;
    uint16_t lpm, width;
    wefax_row_cb cb;
    void *user;
    double l0;                      /* the nominal line, in samples */
    /* the discriminator */
    struct fmdisc d;                /* mixed at 1900 Hz, renormalised each sample */
    float hz_per_rad;
    uint64_t n;                     /* samples in */
    /* start (300, 675 Hz) and stop (450 Hz) tones, in 250 ms windows */
    float gco[3], g1[3], g2[3];
    double su, suu, toff;
    uint32_t wn, wlen;
    int8_t trun_tone;
    uint8_t trun, tcnt;
    float tlast;
    bool tone_off;                  /* offset_hz came from a start tone */
    /* the line's profile, and the line starts found so far */
    float prof[WEFAX_BINS];
    uint16_t cnt[WEFAX_BINS];
    double so;                      /* start of the chunk being profiled */
    struct wefax_fit fit;
    uint8_t misses, ph_run, lost;
    float ph_rest;
    /* the line being built */
    double ls, len;                 /* its start (sample index) and length */
    int32_t lj;
    uint16_t row, pc, pn;
    float pacc;
    bool emitting, refit;
    uint8_t line[WEFAX_MAXW];
    /* out */
    uint8_t state, lock;
    uint16_t ioc;                   /* 576 or 288 from the start tone, 0 unknown */
    float offset_hz;                /* tuning offset taken out */
    float rate_est;                 /* sender's clock against ours, +0.001 = 0.1 % fast */
    double line_start;              /* sample index where the row just sent began */
    uint32_t starts, stops, pictures;
};

bool wefax_rx_init(struct wefax_rx *r, float fs, uint16_t lpm, uint16_t width,
                   wefax_row_cb cb, void *user);
void wefax_rx_feed(struct wefax_rx *r, const float *x, size_t n);

#endif
