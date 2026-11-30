/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub: the tune limits of every model row (rfp_tune.c), 100 kHz-2000 MHz. */
#include "rfp_tune.h"
static inline rfp_tune_limits_t Pmr171Tune_Limits(void)
{
    rfp_tune_limits_t l = { 100000u, 2000000000u };
    return l;
}
