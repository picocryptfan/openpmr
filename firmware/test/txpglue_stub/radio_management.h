/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host stub of the fork's radio_management.h for the TX policy glue's tests. */
#ifndef TXPG_STUB_RADIO_MANAGEMENT_H
#define TXPG_STUB_RADIO_MANAGEMENT_H
void RadioManagement_Pmr171TxRecheck(void);   /* the test counts the calls */
typedef struct BandInfo BandInfo;              /* UHSDR's band-edge sets: the test gives five, as radio_management.c */
typedef const BandInfo BandInfo_c;
typedef struct { const BandInfo** bands; const char* name; } BandInfoSet;
extern const BandInfoSet bandInfos[];
extern uint8_t bandinfo_idx;
extern BandInfo_c **bandInfo;
#define BAND_INFO_SET_DEFAULT 0
#endif
