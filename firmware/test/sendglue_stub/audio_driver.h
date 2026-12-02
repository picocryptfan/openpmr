/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub: the TX path's rate and sample type, and the FT8 glue's TX audio entry. */
#ifndef SENDGLUE_STUB_AUDIO_H
#define SENDGLUE_STUB_AUDIO_H
#include "uhsdr_board.h"
#define AUDIO_SAMPLE_RATE (48000)
typedef struct { int16_t l, r; } AudioSample_t;
void Pmr171Ft8_TxAudio(AudioSample_t *a, uint16_t n);
#endif
