/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: glue between the portable CAT and channel modules
 * (../../firmware/cat, ../../firmware/channel in the pmr171-open-source repo)
 * and UHSDR.  Built only with -DPMR171_CAT.  It provides the CatDriver_* exports
 * (cat_driver.h), so the main loop, the CW keyer and the menu need no changes, and
 * UHSDR's FT-817 driver is built beside it under the Ft817Cat_ prefix
 * (pmr171_ft817.c).
 *
 * The USB CDC interrupt hands each OUT packet to Pmr171Cat_UsbReceive, which sorts
 * it as the stock does: a packet starting A5 A5 goes to a ring that the main loop
 * (CatDriver_HandleProtocol) drains into cat_rx(..., CAT_IF_USB, ...); every other
 * packet goes to the FT-817 driver.  Both reply on the same CDC IN endpoint.
 */
#ifndef PMR171_CAT_GLUE_H
#define PMR171_CAT_GLUE_H

#include "cat_driver.h"

/* Sets up the channel manager and the CAT context.  Called on the first
 * CatDriver_HandleProtocol(); safe to call again. */
void Pmr171Cat_Init(void);

/* UHSDR's FT-817 driver (pmr171_ft817.c) is one instance for every link: its
 * replies go to the link that last gave it bytes (USB or RS-232), through
 * Pmr171Cat_Ft817Send, and pmr171_ft817_link stands in for the USB handle it
 * tests before each reply (configured while that link is RS-232). */
struct pmr171_ft817_link { uint8_t dev_state; };
extern struct pmr171_ft817_link pmr171_ft817_link;
uint8_t Pmr171Cat_Ft817Send(uint8_t *buf, uint16_t len);

/* The USB CDC receive interrupt (usbd_cdc_if.c): one OUT packet. */
void Pmr171Cat_UsbReceive(const uint8_t *buf, uint32_t len);
/* usb-rx-flow (usbd_cdc_if.c), the USB interrupt or masked: every ring a packet can go to has room
 * for a whole one; and: packets are asked for again after a wait. */
#define PMR171_USB_PKT 64u
int  Pmr171Cat_UsbRoom(void);
void Pmr171Cat_UsbResumed(uint32_t held_ms);   /* held_ms: when the wait began */
/* fix-376, the USB interrupt: the class's Init (a new configuration): nothing from before it is acted on. */
void Pmr171Cat_UsbNew(void);
/* fix-376, main loop: 1 when a CAT PTT on whose last byte came at at_ms is too late to key; the refusal
 * is noted then. fell: it came before a DTR fall; keyed: this driver keys already. */
int  Pmr171Cat_PttLate(uint8_t port, uint32_t at_ms, int fell, int keyed);
/* cat-unkey: each CDC SET_CONTROL_LINE_STATE request (USB interrupt): DTR falling ends a CAT
 * key-up asked for on USB before it. */
void Pmr171Cat_UsbLines(uint16_t wValue);
int  Pmr171Cat_UsbLinkMay(void);                              /* bye-simple: main loop, behind a BYE */
int  Pmr171Cat_UsbUnread(void);                               /* cat-kiss-model: stock frames the main loop hasn't read */
int  Pmr171Cat_UsbHandOff(const uint8_t *buf, uint32_t len, uint32_t at_ms, int behind);   /* a packet behind a BYE that isn't ours; 0: no room */
void Pmr171Cat_UsbFall(void);                                  /* usbq-fall: the drain reached a DTR fall */
void Pmr171Cat_UsbLost(void);                                  /* USB bytes behind a BYE were lost */
void Pmr171Cat_ServiceMid(void);   /* parity-fix-2: USB CAT bytes answered mid-pass (main loop only) */
/* The current display spectrum, `points` (1-512) bytes picked from UHSDR's
 * 512, low frequency first, the full span centred; any rate, never waits.
 * Returns points, or 0 before the first FFT.  CAT 0x39's and the open
 * protocol's source. */
uint16_t Pmr171Spectrum_Read(uint8_t *out, uint16_t points);

/* The receive panel settings with no UHSDR field (docs/reports/rx-panels.md),
 * defined in ui_configuration.c; ranges and steps from firmware/rxpanel. */
#define PMR171_RFG_DEFAULT  54u   /* the owner's best by ear (audio-stock, test 4); the stock's code default is 40 */
#define PMR171_RFG_MAX      100u  /* 48 with B */
#define PMR171_AB_A         0u
#define PMR171_AB_B         1u
#define PMR171_HVOL_DEFAULT 64u   /* dead-settings: the handset top spkvol measured (the stock's code: 73) */
#define PMR171_HVOL_MIN     50u
#define PMR171_HVOL_MAX     80u
extern uint8_t pmr171_rfg;   /* sent as the SPI4 gain word (pmr171_pll_glue) */
extern uint8_t pmr171_ab;    /* saved; narrows RFG; drives no pin yet */
extern uint8_t pmr171_cw_practice; /* the CW_SET panel's TRAINING: CW practice, the paddles sound the
                                    * sidetone in receive and TX is refused (dead-settings) */
extern uint8_t pmr171_hvol;  /* the AF panel's HVOL: the handset's level, codec register 3 at the
                              * top step (spkvol_map_hvol, Codec_VolumeLineOut; dead-settings) */

/* The TX backstop and the link's take-back: both CAT drivers' PTT flags clear, so
 * HandlePttOnOff's release runs and no CAT key-up outlives them. The program's next
 * PTT on keys again only through the TX check. */
int Pmr171Cat_RxEmpty(void);       /* page-roll: 1: nothing from USB or Bluetooth waits for the main loop */
uint32_t Pmr171Cat_QuietMs(void);  /* page-roll: since a program last sent CAT */
void CatDriver_DropPtt(void);
/* cat-modes: the mode rule CAT 0x0A and the link's STATE_SET share (cat_dispatch.h's cat_rsel) */
struct cat_rsel;
void Pmr171Cat_ModeNow(uint8_t dmod, struct cat_rsel *s);   /* UHSDR's demod mode, with ts's CW and DIGI sides */
uint8_t Pmr171Cat_ModeDemod(uint8_t rm);                    /* enum cat_rmode to UHSDR's demod mode */
/* cat-b9: link 0 the stock CAT, 1 the link, 2 the FT-817's CAT; b the VFO (0 A, 1 B). A program named CW by code (2 or 3;
 * any other only forgets a VFO no longer in CW), and the code that wire answers for a mode: code, or 3 for a CW told as
 * 3, and on the stock CAT for one no program named */
void Pmr171Cat_CwTold(int link, int b, uint8_t code);
uint8_t Pmr171Cat_CwCode(int link, int b, uint8_t code);
int Pmr171Cat_ModeTaken(const struct cat_rsel *want);   /* 0: refused, ModeApply would change nothing */
int Pmr171Cat_ModeApply(const struct cat_rsel *want, int digi_named);   /* in RX only: 1 when the mode moved */
/* The quick panels: a receive panel control (rxp_ctl_t) or CW panel control (cwp_ctl_t:
 * KEY, STF and SPEED only) read as CAT reads it and set as CAT sets it. */
int32_t Pmr171Cat_RxGet(int c);
void Pmr171Cat_RxSet(int c, int32_t v);
int32_t Pmr171Cat_CwGet(int c);
void Pmr171Cat_CwSet(int c, int32_t v);
/* cat-cal-ram: a save or the settings hash sees the stored calibration between
 * Pmr171Cat_CalSaveView(true) and (false); the user's own change (menu, Settings) is let go of the hold. */
void Pmr171Cat_CalSaveView(int saving);   /* int: UHSDR's bool is int, the glue's is _Bool */
void Pmr171Cat_CalDrop(const volatile void *cell);
uint16_t Pmr171Cat_VoltCalSaved(void);   /* the voltmeter calibration without CAT 0x63's: the TX protection's */
void Pmr171Cat_SetSplit(int on);   /* dead-keys: the SPLIT key, through glue_set_split */
/* ft817-ee-guard: UHSDR's FT-817 EEPROM write above 0x7FFF (cat_driver.c): 0 when a settings row's own set took
 * it, else nonzero (NACK) and nothing written (mw_ee_write). cat_ptt: the FT-817 driver's own PTT. */
int Pmr171Cat_EeWrite(uint16_t slot, uint16_t value, int cat_ptt);
#define FT817_PORT_MIXED 0xFFu   /* Ft817Cat_CmdPort: the command's five bytes came on more than one link */
#define PMR171_FT817_ROOM 511u   /* the FT-817 driver's buffer when empty (CAT_BUFFER_SIZE - 1) */
/* cat-unkey-3: a CAT program and a link session on one port (0 USB, 1 Bluetooth) */
uint32_t Pmr171Cat_LinkAt(const uint8_t *p, uint32_t n);   /* where in a CAT packet a frame of ours or KISS's begins; n: nowhere */
int  Pmr171Cat_KeyedOn(int bt, int rts_held);   /* a CAT program transmits over it */
void Pmr171Cat_UsbStop(void);                   /* its PTT off came inside the session on USB */
void Pmr171Cat_PortSilent(int bt);              /* the session ended with 5 s of silence */
#endif /* PMR171_CAT_GLUE_H */
