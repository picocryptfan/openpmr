/* SPDX-License-Identifier: GPL-3.0-or-later
 * The MODE key on the radio (firmware/uikeys uk_mode): the mode heard, and a mode set
 * through UHSDR's own mode change, with config id 523 for FT8 and JS8. decoders-mode: a decoder
 * mode (FT4 to WeFax) sets 523 or 540 itself, and every digital mode starts on its usual
 * frequency for the band (firmware/uimodes um_dial_*), or where the operator last left it. */
#ifndef PMR171_MODEKEY_GLUE_H
#define PMR171_MODEKEY_GLUE_H
#include <stdint.h>
#define PMR171_MODE_KEYS_DEF 0xFFFu   /* uikeys.h UK_MODE_KEYS_DEF: every mode */
#define PMR171_MODE_KEYS_ALL 0xFFFu   /* DIGI bit 11, WSPR bit 10, bit 9 was FreeDV; RTTY to JS8 keep bits 5 to 8 */
void Pmr171ModeKey_CwStart(void);   /* ts.cw_lsb cleared: CW's one side, the upper (sideband-free round 5) */
int Pmr171ModeKey_CwLsb(void);       /* CW's side after a band change: the user's last pick, USB until one */
void Pmr171ModeKey_SbLoad(void);      /* sb-poweroff: each mode's sideband pick back after the settings load */
void Pmr171ModeKey_DigiStart(void);   /* ts.digi_lsb: the codec's own pick (RTTY, PSK, plain DIGI), as ts.digital_mode (#72, sb-digi) */
uint16_t Pmr171ModeKey_BandDemod(uint16_t dm, uint32_t hz);   /* sideband-auto: a band change's demod, FT8 and the like on their side */
uint16_t Pmr171ModeKey_BandNew(uint16_t dm, uint32_t hz);   /* ssb-band-side: BandDemod into another band, voice SSB on its side */
uint16_t Pmr171ModeKey_BandSide(unsigned h, uint16_t dm, uint32_t hz);   /* ssb-band-side: SideAt, voice SSB on the band's side */
/* a decoder started past Set (the link's FT8_CTL and JS8_CTL, the FT8 and Decoder rows): was = Pmr171ModeKey_Now() before
 * it, then this: the new mode goes at once on the user's last pick for it, else the band's recommended side */
void Pmr171ModeKey_DecSide(unsigned was);
void Pmr171ModeKey_Poll(void);        /* the main loop: voice's side back when a decoder was stopped during the over that ended */
uint16_t Pmr171ModeKey_SideAt(unsigned h, uint16_t dm, uint32_t hz);   /* sideband-auto-2: as BandDemod, for mode h taken before */
uint32_t Pmr171ModeKey_SsbSide(uint32_t hz);   /* sideband-auto-2: UHSDR's auto LSB/USB, from uk_sb_rows */
void Pmr171ModeKey_DigiFlip(void);   /* sb-rtty: the DIGI side toggled, noted as the pick */
void Pmr171ModeKey_NotPick(uint16_t ch);   /* the side in use was set by a channel (ch, 0xFFFF none) or a scan: no pick */
void Pmr171ModeKey_OwnSave(void);    /* dec-chan: the VFO left for a channel or a scan, voice's side on it kept */
void Pmr171ModeKey_OwnBack(void);    /* and back: voice on it when the decoder it was left with is gone */
void Pmr171ModeKey_ProgSide(void);   /* sb-pick: after a program (CAT, the FT-817 set, the link) named a side, the one in use too */
void Pmr171ModeKey_ProgOther(uint16_t dm, int is_new);   /* side-lows: the other VFO's demod in a program's mode frame (stock CAT) */
uint16_t Pmr171ModeKey_SwapDemod(uint16_t dm, uint32_t hz);   /* side-lows: BandDemod for the A/B swap, a side a program named for that VFO first */
void Pmr171ModeKey_Hand(int on);     /* app-hand: 1 before what a person set in the app, 0 after: as the radio's own keys */
void Pmr171ModeKey_Prog(int on);     /* sb-pick: 1 before a program's band change or VFO swap, 0 after: its side stays */
int Pmr171ModeKey_InProg(void);      /* 1 between the two */
int Pmr171ModeKey_Back(unsigned mode);   /* Set for the end of a tile's mode: LSB and USB are voice, never a flip */
unsigned Pmr171ModeKey_Now(void);     /* the uk_mode heard, UK_MODES for one not in the list */
int Pmr171ModeKey_Set(unsigned mode); /* 0: refused (sending or tuning, as UHSDR's own MODE); 1 set;
                                        2 set, a digital mode with no usual frequency here: tuned as it was */
#endif
