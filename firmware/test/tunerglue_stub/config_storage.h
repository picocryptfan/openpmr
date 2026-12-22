/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's config_storage.h for test_tuner_glue: what the tuner glue uses, nothing else. */
#ifndef TUNG_STUB_CONFIG_STORAGE_H
#define TUNG_STUB_CONFIG_STORAGE_H
#include <stdint.h>
uint16_t ConfigStorage_ReadVariable(uint16_t addr, uint16_t *value);
uint16_t ConfigStorage_WriteVariable(uint16_t addr, uint16_t value);
#endif
