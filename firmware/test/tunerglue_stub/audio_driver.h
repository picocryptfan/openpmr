/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's audio_driver.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_AUDIO_DRIVER_H
#define TUNG_STUB_AUDIO_DRIVER_H
#include <stdint.h>
#include <stdbool.h>
void AudioDriver_SetProcessingChain(uint8_t dmod_mode, bool reset_dsp_nr);
#endif
