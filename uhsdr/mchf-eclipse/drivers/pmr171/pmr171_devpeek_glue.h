/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: PEEK, development builds only (firmware/devpeek; docs/protocol.md, 0xD3). */
#ifndef PMR171_DEVPEEK_GLUE_H
#define PMR171_DEVPEEK_GLUE_H
#include "devpeek.h"
/* The places never read, each list in the file that owns its variables. A new variable that holds a key, a passphrase,
 * link bytes that may carry one, or the unit's calibration goes in its file's list. */
extern const dpk_no_t dpk_no_crypt[], dpk_no_hop[], dpk_no_keyscreen[], dpk_no_link[], dpk_no_usb[], dpk_no_bt[],
                      dpk_no_cal[], dpk_no_store[], dpk_no_config[];
/* A PEEK's spans answered into out (at most max bytes): 0 and *n, or ERROR 3's detail (devpeek.h). Main loop only. */
uint8_t Pmr171DevPeek_Answer(const uint8_t *req, uint16_t len, uint8_t *out, uint16_t max, uint16_t *n);
#endif
