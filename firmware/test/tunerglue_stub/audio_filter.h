/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's audio_filter.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_AUDIO_FILTER_H
#define TUNG_STUB_AUDIO_FILTER_H
#include <stdint.h>
#include <stdbool.h>
#define AUDIO_FILTER_PATH_NUM 88
enum { PATH_ALL_APPLICABLE = 0 };
bool     AudioFilter_IsApplicableFilterPath(const uint16_t query, const uint16_t filter_mode, const uint8_t filter_path);
uint16_t AudioFilter_GetFilterModeFromDemodMode(uint8_t dmod_mode);
#endif
