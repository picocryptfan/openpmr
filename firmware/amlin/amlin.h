/* amlin: AM's envelope through the PA's measured curve (am-bench, issue #421; docs/reports/am-bench.md).
 *
 * The PA gives next to nothing under a drive of about 0.08 and rises steeply above it, so an envelope that is right at
 * its input leaves over-modulated and cut off. Here the envelope is what should leave the antenna, in volts, and the map
 * turns it into the drive that gives it, from the built-in power table (firmware/wattstab). The peak is the power
 * step's own, so the carrier, at half the peak's volts, is a quarter of the step's power, less what AMLIN_DEPTH leaves.
 * Where the table has no row the map is a plain one: with no audio half of the step's drive, as AM had up to test.14,
 * and the audio takes it 0.14 of the step's drive either way. Weak, and never measured on a PA without a table: more
 * would cut the envelope off at the bottom, by the readings of the PA that has one (test_ambench).
 *
 * amlin_map_* run in the main loop only (wattstab is in flash sectors 8-9). amlin_start and amlin_run are the audio
 * interrupt's. Portable C11, no hardware. */
#ifndef AMLIN_H
#define AMLIN_H

#include <stdint.h>
#include "wattstab.h"

#define AMLIN_BLOCK  32u       /* the most samples a call */
#define AMLIN_N      64u       /* the map's steps */
#define AMLIN_DEPTH  0.90f     /* the audio's limit, 1 being 100 % modulation: both sides, by gain, never cut. The table's error
                                * against the readings takes it to 0.94 at most (test_ambench) */
#define AMLIN_RAMP   240u      /* the carrier's rise at a key-up, samples: 5 ms at 48 kHz */

typedef struct { float f[AMLIN_N + 1u]; } amlin_map_t;   /* the drive, 1 the step's own, by volts, 1 the step's peak */

/* The map for a drive position (wattstab.h; over 25, the peak is held at 25's): 1 from the table, 0 the plain one. */
int  amlin_map_build(amlin_map_t *m, wattstab_key_t key, float volts, float pos);
void amlin_map_plain(amlin_map_t *m);
void amlin_map_volts(amlin_map_t *m);    /* the volts as they are, for a path that undoes its own curve afterwards */

typedef struct { float held[AMLIN_BLOCK], need, g; uint32_t up; } amlin_t;
void amlin_start(amlin_t *s);  /* at each key-up */
/* n samples of audio, 1 being 100 % modulation, to the drive, 0 to 1; out may be in. One block late: the limiter sees
 * a peak before it goes out. */
void amlin_run(amlin_t *s, const amlin_map_t *m, const float *in, float *out, unsigned n);

#endif
