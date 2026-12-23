/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: PEEK, development builds only (firmware/devpeek; docs/protocol.md, 0xD3). */
#ifndef PMR171_DEVPEEK_GLUE_H
#define PMR171_DEVPEEK_GLUE_H
#include "devpeek.h"
#include "scrread.h"
/* ui_lcd_hy28.c: a checked window's pixels off the panel, and the draws counted on its rows. DPK_SCR_OK, or ERROR 7's
 * detail (scrread.h). Main loop only, with no draw open. */
uint8_t UiLcdHy28_Pmr171_ScreenRead(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t *out, uint16_t *draws);
bool Pmr171UiApps_KeysUp(void);   /* the Keys pages are up: a key's id, or the letter of a passphrase being typed */
/* The places never read, each list in the file that owns its variables. A new variable that holds a key, a passphrase,
 * link bytes that may carry one, or the unit's calibration gets a DPK_NO beside it and a line in tools/devpeek-secrets.txt. */
extern const dpk_no_t dpk_no_all[];   /* the linker script's: every DPK_NO of the image, then the end */
/* A PEEK's spans answered into out (at most max bytes): 0 and *n, or ERROR 3's detail (devpeek.h). Main loop only. */
uint8_t Pmr171DevPeek_Answer(const uint8_t *req, uint16_t len, uint8_t *out, uint16_t max, uint16_t *n);
#endif
