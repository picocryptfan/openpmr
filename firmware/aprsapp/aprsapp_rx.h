/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: an AX.25 frame heard (its FCS checked and cut) filed in the APRS app's store:
 * the station heard with its position and symbol (uncompressed or compressed), its status, its path;
 * a message to mycall or a bulletin kept. Mic-E, objects and the rest list the station with no position. */
#ifndef AA_APRSAPP_RX_H
#define AA_APRSAPP_RX_H
#include "aprsapp.h"
enum { AA_RX_NONE = 0, AA_RX_POSITION, AA_RX_STATUS, AA_RX_MESSAGE, AA_RX_OTHER };
int aa_rx(aa_store_t *a, const uint8_t *frame, size_t n, const char *mycall, uint32_t now);
#endif
