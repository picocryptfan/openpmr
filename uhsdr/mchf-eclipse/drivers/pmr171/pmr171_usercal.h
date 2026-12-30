/* SPDX-License-Identifier: GPL-3.0-or-later
 * The user's own corrections, on top of the unit's factory values (ids 178 and 379 and the stock's 546, which nothing here
 * writes): 0 is the factory's. Stored in our settings (ui_configuration.c). Power, SWR and bias have none. */
#ifndef PMR171_USERCAL_H
#define PMR171_USERCAL_H
#include <stdint.h>
#include "spipll.h"    /* SPIPLL_USER_MAX: a frequency's, 0.1 ppm */
#define PMR171_USER_VOLT_MAX 30   /* METERS_USER_CAL_MAX, where the cut-offs still work: no meters.h here, its <stdbool.h> would change UHSDR's bool */
#define PMR171_USER_DBM_MAX 30
extern int32_t pmr171_user_rx_freq;   /* pmr171_pll_glue.c: 0.1 ppm of the dial, receive */
extern int32_t pmr171_user_tx_freq;   /* pmr171_txcarrier_glue.c: the same, transmit */
extern int32_t pmr171_user_volt;      /* pmr171_meters_glue.c: steps of the supply's factory value, about 0.1 % each */
extern int32_t pmr171_user_dbm;       /* pmr171_rfpath_glue.c: dB on the S-meter */
#endif
