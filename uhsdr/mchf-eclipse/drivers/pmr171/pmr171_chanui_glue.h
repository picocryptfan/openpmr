/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: channel mode, the channel menu and the scans on the radio,
 * through firmware/chanui and firmware/scan (docs/reports/channels-ui.md).
 */
#ifndef PMR171_CHANUI_GLUE_H
#define PMR171_CHANUI_GLUE_H
/* No <stdbool.h>: ui_menu.c has its own bool. */
#include <stdint.h>

#define PMR171_SCAN_SLEVEL_DEFAULT 5u    /* S5 */
#define PMR171_SCAN_SLEVEL_MAX     15u
extern uint8_t pmr171_scan_slevel;      /* config id 491: SSB, CW and AM stop at this S level */
/* The scan settings (config ids 554-560, SET and the menu): range, its two channels, what a
 * signal does (scan_resume), the wait and the time in seconds, the priority channel (0 off). */
extern uint8_t pmr171_scan_range, pmr171_scan_on_sig, pmr171_scan_wait, pmr171_scan_time;
extern uint16_t pmr171_scan_from, pmr171_scan_to, pmr171_scan_prio;
/* Channel levels (config id 510, off by default): a recalled channel sets the volume, squelch, gains and tone saved with it,
 * and the radio's own come back after it. The stock's switch for it is called "Factory Reset". */
#define PMR171_CHAN_LEVELS_DEFAULT 0u
extern uint8_t pmr171_chan_levels;
void Pmr171ChanUi_LevelsSet(void);   /* pmr171_chan_levels was set by its row: followed now */
int  Pmr171ChanUi_OwnLevel(const volatile void *p, int32_t *v);   /* a save: 1: *v is the radio's own in place of the channel's at p */

/* From the key scan: each keys_step event (kind 1 short, 2 long; code the stock key). Queued. */
void Pmr171ChanUi_KeyEvent(uint8_t kind, uint8_t code);
/* Stock CAT 0x42: 0 VFO mode, 1 channel mode. Taken in the tick as BAND held, only from VFO or
 * channel mode, never in TX or a scan. */
void Pmr171ChanUi_CatMode(uint8_t chan);
/* From the encoder read, while channel mode has the encoder. Queued. */
void Pmr171ChanUi_Turn(int32_t detents);
/* 1 while MENU, LEFT, RIGHT and the encoder are channel mode's (or a scan runs). */
int  Pmr171ChanUi_OwnsKeys(void);
const char *const *Pmr171ChanUi_Bar(unsigned *n);   /* menus: channel mode's or a scan's key line (chanui_bar), NULL for the main screen's */
int  Pmr171ChanUi_KeysWaiting(void);   /* a key given and not yet taken by the tick (fix-359-2) */
void Pmr171ChanUi_Redraw(void);     /* chan-draw: a page over the open list closed: the list drawn again */
void Pmr171ChanUi_Note(const char *msg);   /* chan-draw: msg (kept by the caller) in the list's own line, until its next draw */
void Pmr171ChanUi_AlertDraw(void);  /* chan-draw-2: the list's line again: Pmr171UiKeys_AlertText, or its own */
int  Pmr171ChanUi_ListUp(void);     /* the channels list is up: only its keys act */
int  Pmr171ChanUi_Scanning(void);   /* a scan runs: every key and the knob stop or skip it */
/* recall-keyed-12 (review-260g 1, 2): what the autosave and the power-off save store as the VFO's in place of the live
 * frequency, mode, split, tones and power, while a channel is applied or a scan from the VFO runs */
struct pmr171_own { uint32_t rx, other, gen, det; uint8_t dmod, split, power, digital, band, ov, vb, iq; const uint16_t *fmem; uint16_t pwr; };   /* pwr: id 989's, with power */
int  Pmr171ChanUi_SaveOwn(struct pmr171_own *o);   /* 1: o filled, the saves store it; 0: the live values are the VFO's */
void Pmr171ChanUi_BandSlot(uint32_t *hz, uint8_t *dmod, uint8_t *digital);   /* a band key's old slot: the VFO's own */
int  Pmr171ChanUi_CopyAB(void);   /* recall-keyed-15: 1: A=B waits for channel mode's RESTORE, or is refused */
int  Pmr171ChanUi_AbBusy(void);   /* recall-keyed-17: 1: a swap or A=B would be refused now (CAT 0x1B: no reply) */
int  Pmr171ChanUi_SwapAB(void);   /* recall-keyed-14: 1: the A/B swap waits for channel mode's RESTORE, or is refused */
int  Pmr171ChanUi_Applied(void);   /* vu-watts-2: a channel is applied: a power set now is the channel's */
int  Pmr171ChanUi_Waiting(void);   /* fix-358-2: a request waiting for its apply, a scan alone not: RESTART's save would miss it */
int  Pmr171ChanUi_KeyUpWait(void);   /* recall-keyed-8: a scan, or a request waiting for its apply: the key-up waits */
#define PMR171_CHANUI_ALL 0xFFFFu    /* Pmr171ChanUi_ChanTouched: every channel (a region's set) */
void Pmr171ChanUi_ChanTouched(uint16_t idx);   /* a channel written or deleted over USB */
void Pmr171ChanUi_PowerOff(void);   /* before the power-off and restart saves: the VFO's own back */
/* chan-txoff: 1 while the channel in use has its TX row off: every key-up refused (TXR_CHAN_TX_OFF) */
int  Pmr171ChanUi_TxOff(void);
void Pmr171ChanUi_MoveTaken(uint32_t dial_hz, uint8_t taken, uint8_t back);   /* recall-follow-2: ChangeFrequency's word on a keyed move;
                                                                           back: refused and the dial goes back (recall-follow-4) */
void Pmr171ChanUi_FreqMoved(uint32_t from_hz, uint32_t to_hz);   /* chan-txoff: a CAT, link, dial, band, mode-key or app set,
                                                                     the frequency before and after: a real move names no channel */
/* scan-remote-stop: a set by the computer. RemoteSet before it, with the dial it asks for: a running scan ends; 1: the
 * other VFO's dial is, or was, a channel's TX frequency. RemoteApply after its frequency or band: a move off a channel
 * applied now, before the pass's next set. Both in the main loop */
#define PMR171_REMOTE_MODE 0u            /* a mode, no frequency */
#define PMR171_REMOTE_BAND 0xFFFFFFFFu   /* a band: always a move */
int  Pmr171ChanUi_RemoteSet(uint32_t to_hz);
void Pmr171ChanUi_RemoteApply(void);
/* fix-374-2: RemoteWill before a power (level), split or tone set by the computer; RemoteB sets the other VFO's frequency */
#define PMR171_RK_SPLIT 0x01u
#define PMR171_RK_B     0x02u
#define PMR171_RK_POWER 0x04u
#define PMR171_RK_GEN   0x08u            /* the TX tone */
#define PMR171_RK_DET   0x10u            /* the RX tone */
#define PMR171_RK_MODE  0x20u
void Pmr171ChanUi_RemoteWill(uint8_t what, uint8_t v);
void Pmr171ChanUi_RemoteB(uint32_t hz, uint8_t split);
int  Pmr171ChanUi_SplitSet(void);
int  Pmr171ChanUi_LinkScan(uint8_t action, uint8_t kind, uint8_t down);   /* ctl-scan: SCAN_CTL; -1 a start refused */
void Pmr171ChanUi_ScanInfo(uint8_t *state, uint8_t *kind, uint8_t *stop, uint8_t *flags, uint16_t *mem, uint32_t *hz);
uint32_t Pmr171ChanUi_RxHz(uint16_t n);   /* channel n's receive frequency, from 1 as shown; 0 empty */
/* The main loop, every 10 ms: the queued keys, the scan step and its retune, the screen. */
void Pmr171ChanUi_Tick(void);
#endif
