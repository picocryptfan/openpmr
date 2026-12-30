/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: our key map on the main screen (firmware/uikeys). Key events come from the
 * key scan (pmr171_keys_glue.c), are queued, and are acted on in the main loop
 * (UiDriver_KeyboardProcessOldClicks). UHSDR's own key path is gone (legacy-keys): its menu
 * gets our keys through uk_menu_key, and channel mode's MODE and BW go through Pmr171UiKeys_ChanKey.
 */
#ifndef PMR171_UIKEYS_GLUE_H
#define PMR171_UIKEYS_GLUE_H

#include <stddef.h>
#include <stdint.h>
#include "mainview.h"

/* UHSDR's own actions, run in ui_driver.c (its static UiAction functions). */
enum {
    P171_UA_MENU = 1, P171_UA_MODE, P171_UA_SIDEBAND, P171_UA_FILTER, P171_UA_SWAP,
    P171_UA_COPY, P171_UA_VFOMEM, P171_UA_DISPLAY, P171_UA_BURST
};
int UiDriver_Pmr171Action(int action);   /* 0: not one of UHSDR's */
void UiDriver_Pmr171FilterTurn(int32_t detents);   /* bw-cycle part 2: the knob on BW's open width */
bool Pmr171UiKeys_BwOpen(void);   /* BW has the width open: drawn in the amber */

/* Who has the keys (uikeys.h UK_S_*): the main screen, UHSDR's menu while its opening
 * key is down, or UHSDR's menu after. stable is the held keys. */
unsigned Pmr171UiKeys_Who(uint32_t stable);
/* A key event from the scan (stock code). */
void Pmr171UiKeys_Event(bool is_long, uint8_t code);
bool Pmr171UiKeys_TxStop(void);   /* a key ends a carrier or a panel FT8 run first: true when it was the stop */
/* Channel mode's MODE and BW (uikeys.h UK_R_CHAN_MAP): their row of uk_map(UK_SCR_CHAN). */
void Pmr171UiKeys_ChanKey(bool is_long, uint8_t code);
/* A double press (keys_double), for the codes Pmr171UiKeys_DoubleCodes gave: the main
 * screen's keys with a double action (uikeys.h uk_double_codes), none elsewhere. */
void Pmr171UiKeys_Double(uint8_t code);
uint32_t Pmr171UiKeys_DoubleCodes(void);
void Pmr171UiKeys_OpenPanel(unsigned panel);   /* SET's CW keyer row: a uk_panel over the home screen */
/* The knob's detents; true when ours took them (the band list is open). */
bool Pmr171UiKeys_TakeTurn(int32_t detents);
void Pmr171UiKeys_TuneDial(uint32_t hz);   /* app-hand: the app's dial, as the knob */
void Pmr171UiKeys_TuneBand(uint32_t hz);   /* dial-fix: the link's STATE_SET, with the band memory */
void Pmr171UiKeys_TuneBandKeep(uint32_t hz);   /* am-level: the same, the mode a program just set by CAT kept */
/* Main loop: act on the queued keys, the key line's 5 s. */
void Pmr171UiKeys_Poll(void);
/* True while the band list covers the spectrum (its redraw waits). */
void Pmr171UiKeys_Alert(const char *txt);      /* chan-draw-2: a trip or a refused key-up: in the open page's line at once, or the main screen's note */
int Pmr171UiKeys_MainAlert(const char **txt);  /* chan-draw-3: the main screen's part, each pass: UK_AM_DRAW *txt, UK_AM_GONE or UK_AM_NONE (alertline.h) */
int Pmr171UiKeys_TripUp(void);                 /* the text holds the spectrum's place: the spectrum and the pictures don't draw (int: UHSDR files) */
int Pmr171UiKeys_TripOn(void);                 /* a trip's or a refusal's text is up, on a page or the main screen */
void Pmr171UiKeys_SpectrumStarted(void);       /* UiSpectrum_Init cleared the window: the text again */
const char *Pmr171UiKeys_AlertText(void);      /* the text the open page's line shows in place of its own; NULL: none */
void Pmr171UiKeys_WordsUp(bool on);            /* a tune's end words are up or gone: TripUp says so, so the S-meter goes on under them */
bool Pmr171UiKeys_NoteKey(void);               /* a key went down since last asked: a tune's end words go */
void Pmr171UiKeys_AlertKey(void);              /* a key went down: the text goes */
bool Pmr171UiKeys_PageNote(const char *txt);   /* chan-draw: a list, panel or page is up: txt goes in its own line, or waits (under a trip on the main screen too); false: the main screen shows it */
const char *Pmr171UiKeys_HeldNote(void);       /* a note that waited, once the main screen is back; else NULL */
bool Pmr171UiKeys_Covers(void);
void Pmr171UiKeys_Redraw(void);   /* screens-fix: an open panel drawn again whole (after a note over it) */
void Pmr171UiKeys_SetStep(unsigned i);   /* SET's step row: uk_steps index */
void Pmr171UiKeys_Yield(void);           /* the update's question comes up: what draws by itself under it closes */
void Pmr171UiKeys_Uncover(void);         /* the main view drawn again whole, a part a main-loop pass (linked-off-2) */
void Pmr171UiKeys_UncoverClear(uint16_t x, uint16_t w);   /* the same after a clear of columns x..x+w, a band a pass; hidden till then */
int Pmr171UiKeys_Uncovering(void);       /* a staged uncover not yet done (int: ui_spectrum.c declares it so) */
/* The key line: a message, or NULL and the pairs. */
void Pmr171UiKeys_Stays(uint32_t hz);   /* fix-359-2: the note that a picked mode keeps the dial */
void Pmr171UiKeys_PowerNote(void);   /* watts-screen: the power just set is under the SWR trip's or an auto tune's limit */
int Pmr171UiKeys_PowerKey(void);     /* watts-screen: the POWER key in watts; 0 in steps, nothing done */
const char* Pmr171UiKeys_Message(void);
/* fix-364c: with a panel open, s (copied; a line break read as a space) is its note, on the key hints' line for 5 s or till
 * the next key: true. No panel: false, the caller shows it. */
bool Pmr171UiKeys_PanelNote(const char* s);
bool Pmr171UiKeys_PanelHold(const char* s);   /* another message than s is there: s waits till its time is out */
/* fix-364d: a note as a key's own, for its 5 s: on the alert line, or on the key line with a panel open. NULL: none */
void Pmr171UiKeys_Note(const char* s);
/* keys-ind: the main screen's lasting notice (TX off, muted: which key undoes it), or NULL */
const char* Pmr171UiKeys_Notice(void);
const mv_key_t* Pmr171UiKeys_Bar(size_t* n);
/* The hand mic's key as a panel code bit (ADC3 inputs 7 and 10), 0 for none or in TX. */
uint32_t Pmr171UiKeys_MicRaw(void);
/* The DEMOD_ mode a band memory loads when the store holds none for it (firmware/uikeys
 * uk_band_mode): LSB below 10 MHz, USB above, FM on 2 m and 70 cm, AM on the air band. */
uint8_t Pmr171UiKeys_BandMode(uint32_t hz);

/* The key scan's next events are a link's (true) or the radio's own; the queue keeps it, so a link's
 * key queued before the update's question came up is dropped there. */
void Pmr171UiKeys_FromLink(bool link);
void Pmr171UiKeys_LinkForget(void);   /* the app's keys and turns waiting for Pmr171UiKeys_Poll go */
/* usb-kbd: the next event is a USB keyboard's: the row its panel opens at, or its A-CALL slot (1-5), 0 for neither */
void Pmr171UiKeys_Kbd(bool key, uint8_t row, uint8_t slot);
/* The key a screen has now is a USB keyboard's: it stops a send, and starts none (FT8's CQ, the SWR sweep, the CW
 * beacon's row): on the keyboard only TAB and ALT+F1-F5 transmit (pmr171_usbkbd_glue.c). */
#define PMR171_KBD_NO_TX "Only the radio's own keys start this"
int Pmr171UiKeys_KeyLink(void);         /* the key a screen has is an app's KEY: what it starts ends with that app (Pmr171Oproto_KeyPort) */
int Pmr171UiKeys_KbdNoTx(void);   /* 1 or 0; not bool: UHSDR's is an int, <stdbool.h>'s (pmr171_js8_ui.c) is not */
bool Pmr171UiKeys_TextOpen(void);  /* an input screen that takes text is up: the typed frequency, a JS8 message, or an apps screen's entry */
void Pmr171UiKeys_Char(char c);    /* a USB keyboard's character into it; '\b' deletes */
bool Pmr171UiKeys_Queued(void);   /* review-fixes-2: a key or turn waits for Pmr171UiKeys_Poll */
int32_t Pmr171UiKeys_UnmuteVol(void);                /* the volume an unmute gives */
void Pmr171UiKeys_SetUnmuteVol(int32_t vol);         /* the same, set while muted: a channel's levels, or the VFO's back */
int32_t Pmr171UiKeys_XitHz(void);                    /* dead-keys: R/X's XIT in Hz, 0 unless picked */
uint32_t Pmr171UiKeys_KeyUpHz(void);                 /* fix-333-13: a pre-check's TX frequency (TX VFO, XIT) */
void Pmr171UiKeys_RxText(char* buf, size_t n);        /* dead-keys: "RIT +120", "XIT -200" or "" */
void Pmr171UiKeys_SetXit(int16_t steps);              /* cat-fill: CAT's XIT, 20 Hz steps */
const char* Pmr171UiKeys_PwrText(char* t, size_t n);  /* watts-screen: the power's words, the same on every screen; NULL in steps */
void Pmr171UiKeys_SetRit(int16_t steps);              /* dead-keys: CAT's RIT, 20 Hz steps */

#endif
