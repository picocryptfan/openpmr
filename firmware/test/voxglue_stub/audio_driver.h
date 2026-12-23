/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of UHSDR's audio_driver.h for test_vox_glue: the TX buffer's sample.
 */
#ifndef VOXGLUE_STUB_AUDIO_DRIVER_H
#define VOXGLUE_STUB_AUDIO_DRIVER_H
#include <stdint.h>
typedef struct { int32_t l, r; } AudioSample_t;
#define I2S_Int16_2_AudioSample(x) (x)
#endif
