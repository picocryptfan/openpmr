/* The spectrum's columns and its auto-level floor (PMR-171 builds).
 * Each screen column takes the strongest of the FFT bins it covers. The floor the
 * scope's AGC holds near the bottom is the lower quartile of those columns, not the
 * lowest raw bin: the bins past the codec's decimator edge sit far below the band,
 * and a floor taken from them lifts the whole band to the top colours. */
#ifndef SPECFLOOR_H
#define SPECFLOOR_H
#include <stdint.h>

#define SPECFLOOR_TOP   64.0f   /* values at or above count as above every bucket */
#define SPECFLOOR_STEP  0.25f   /* bucket width, in the values' own units */

/* In place: samples[0..to_len) become the columns, each the strongest of its bins
 * times from_len / to_len (the scale db_scale was set for). With from_len == to_len
 * the samples are left as they are. Returns the lower quartile of the columns before
 * that gain, in the units the AGC compares with its target. */
float specfloor_maxbins(float samples[], uint16_t from_len, uint16_t to_len);

#endif
