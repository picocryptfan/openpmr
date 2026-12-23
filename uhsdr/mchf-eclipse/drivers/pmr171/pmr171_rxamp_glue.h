/* SPDX-License-Identifier: GPL-3.0-or-later
 * rx-amp-test, a test image's part, never for a release (firmware/rxamp/rxamp.h): the record, read and its req
 * word written over SWD by symbol, and its hooks. Main loop only. */
#ifndef PMR171_RXAMP_GLUE_H
#define PMR171_RXAMP_GLUE_H
void Pmr171RxAmp_Loop(void);    /* each main loop pass */
void Pmr171RxAmp_KeyUp(void);   /* the TX switch, before a key-up's first step */
#endif
