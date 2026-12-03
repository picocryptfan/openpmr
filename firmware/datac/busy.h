/* SPDX-License-Identifier: GPL-3.0-or-later
 * The ARQ's busy check (docs/arq-design.md §2, "ID and the busy check"):
 * receive audio fed a block at a time says busy or clear. Busy when the
 * passband's energy (300-3000 Hz, 250 ms windows) is over the noise floor
 * plus a margin, or when the caller says a DATAC preamble is heard on the
 * block (datac_rx_synced, or the finder's). The floor is the least window
 * energy of the last minute, kept second by second, so it falls at once and
 * follows a slow rise (a band opening) a minute late. Busy holds hold_ms
 * after the last window over the margin or preamble, and until a second has
 * been heard. The state is the caller's (struct busy); no heap. */
#ifndef BUSY_H
#define BUSY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BUSY_HIST 60u      /* seconds of floor history */

struct busy_cfg {
    uint32_t fs;           /* 8 000 */
    float lo_hz, hi_hz;    /* the passband: 300, 3 000 */
    float margin_db;       /* 6 */
    uint32_t win_ms;       /* 250: an energy window */
    uint32_t hold_ms;      /* 500 */
};

struct busy {
    struct busy_cfg c;
    float bq[2][5], z[2][2];        /* high-pass and low-pass biquads */
    float acc, sec_min, level, floor, over;
    float hist[BUSY_HIST];          /* each second's least window energy */
    uint32_t win_n, in_win, wins_s, win_in_s, hold_n, hold_left;
    uint8_t hist_n, hist_at, settled, busy;
};

void busy_cfg_default(struct busy_cfg *c);
/* 0, or -1 for a setting out of range */
int busy_init(struct busy *b, const struct busy_cfg *c);
/* n samples of receive audio; preamble: a DATAC preamble heard on them.
 * Returns busy (1) or clear (0) after them. */
int busy_feed(struct busy *b, const int16_t *x, size_t n, bool preamble);
int busy_now(const struct busy *b);
/* the last window's energy and the floor, dB (full scale 0) */
float busy_level_db(const struct busy *b);
float busy_floor_db(const struct busy *b);
/* the last window was over the floor plus the margin (energy alone) */
int busy_energy_over(const struct busy *b);
#endif
