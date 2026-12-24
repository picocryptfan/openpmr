/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: FreeDV's state for its screen and its settings panel, from the fork's
 * freedv_uhsdr.c (panelsim: tools/panelsim/main/stubs.c). */
#ifndef PMR171_FDV_H
#define PMR171_FDV_H
#include <stdint.h>
#define PMR171_FDV_700D 1u   /* freedv_conf.mode, freedv_modes' order */
/* shut: why 700D can't open ("FT8 is on"), else NULL */
typedef struct { uint8_t sync, tx, sub; int8_t snr; uint16_t ber_x100; const char *shut; } pmr171_fdv_t;
enum { PMR171_FDV_SUB = 0, PMR171_FDV_SQL, PMR171_FDV_LVL };   /* uikeys.h's uk_fdv_ctl */
/* sub: freedv_conf.mode (0 1600, 1 700D); sync, snr and BER 0 while the modem is closed */
void Pmr171Fdv_Get(pmr171_fdv_t* f);
int32_t Pmr171Fdv_PanelGet(unsigned ctl);
void Pmr171Fdv_PanelSet(unsigned ctl, int32_t v);
/* pmr171_fdv700.c: 700D's codebooks in the mode arena while FreeDV is on with 700D picked */
struct arena;
void Pmr171Fdv700_Tick(struct arena *a);   /* the main loop, before another mode claims the arena */
int  Pmr171Fdv_Ready(void);                /* 1: the codec may run (1600, or 700D with its books); PendSV and the key-up ask */
const char *Pmr171Fdv700_Why(void);        /* why 700D can't open, else NULL */
const char *Pmr171Fdv700_TxText(void);     /* a key-up refused for it: "TX off: turn FT8 off for 700D"; NULL: no mode to name */
uint32_t Pmr171Fdv700_Gave(void);          /* counts the arena given back: a mode refused meanwhile tries again */
#endif
