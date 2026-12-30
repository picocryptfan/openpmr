/* the build's switches that the receive sound's path reads, as the PMR-171's */
#ifndef TEXTNR_STUB_CONFIG_H
#define TEXTNR_STUB_CONFIG_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "arm_math.h"
#define PMR171_BOARD
#define PMR171_CAT
#define USE_ALTERNATE_NR
#define USE_LEAKY_LMS
#define USE_LMS_AUTONOTCH
#define USE_TWO_CHANNEL_AUDIO
#define USE_RTTY_PROCESSOR
#define AUDIO_BLOCK_SIZE 32
#define IQ_BLOCK_SIZE 32
#define AUDIO_SAMPLE_RATE 48000
#define pow10f(x) powf(10.0f, (x))
#define __MCHF_SPECIALMEM
#define __IO volatile
#endif
