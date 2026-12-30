/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**  PMR-171: the screens behind the apps grid (../../firmware/uiapps): the grid, SET,
**  Links, VSWR, the linked view and the "not built" page, drawn as the screen mockup
**  (docs/screen-mockup.html) in P171 Mono. Nothing here transmits.
**  License:   GNU GPLv3
************************************************************************************/
#ifndef PMR171_UIAPPS_GLUE_H
#define PMR171_UIAPPS_GLUE_H

#include <stdint.h>   /* bool: UHSDR's own, from uhsdr_board.h before this header */

/* SET's new settings (ui_configuration.c, EEPROM_PMR171_KEY_LABELS to _CLOCK_SRC) */
extern uint8_t pmr171_key_labels, pmr171_linked_view, pmr171_clock_src, pmr171_meter;
extern uint8_t pmr171_model_ask;   /* owner-asks: the model question's answer, setting 671 */
extern int32_t pmr171_tz;   /* the time zone row, in quarter hours from UTC */
extern uint8_t pmr171_dst, pmr171_clock_secs;   /* small-fixes: daylight time (one hour more) and the clock's seconds */
/* settings-finish: the RTC's UTC hours and minutes to the time zone row's local time, for the clock shown */
extern uint16_t pmr171_first_tx;   /* ui_configuration.c: ABOUT's first transmission */
void Pmr171About_TxPoll(void);     /* the main loop: takes its day at the first key-up */
void Pmr171UiApps_LocalTime(uint8_t* h, uint8_t* m);
extern uint8_t pmr171_mv_disp;   /* pmr171_mainview_glue.c: the main view's layout, config id 561 */

/* A SET row's value (settings.h ST_R_*), read and set as the SET page does: the menu items use these. */
int32_t Pmr171UiApps_RowGet(unsigned row);
void Pmr171UiApps_RowSet(unsigned row, int32_t v);
int Pmr171UiApps_RowSetLink(unsigned row, int32_t v);
/* fix-66-4 (Q10): the last RowSetLink's reason, taken (cleared): 1 power in watts over the watt protection,
 * 2 the watt protection under the power, else 0; *note (may be NULL) its words. ERROR 3's detail on the link. */
uint8_t Pmr171UiApps_LinkWhy(const char **note);
unsigned Pmr171UiApps_AboutOffset(void);   /* panel simulator only: About's picked value, characters shifted left as drawn */
unsigned Pmr171UiApps_AboutHidden(void);   /* panel simulator only: its characters cut off at the start (0: fits) */
const char *Pmr171UiApps_SetSelLabel(void);   /* panel simulator only (PMR171_PANELSIM) */
/* The link's SET_TEXT on a text row: 0, 7 (busy) or 3 (refused). */
int Pmr171UiApps_TextSetLink(unsigned row, const char *t);
/* #66 round 7: Save point from a link, as the page runs it: 0 stored or nothing changed, 7 (busy: TX on or asked
 * for) or 3 (no table, watts not set); *msg its words. */
int Pmr171UiApps_PointSaveLink(const char **msg);
bool Pmr171UiApps_Note(const char *msg);   /* chan-draw: msg (kept by the caller) in the page's own line for its 5 s; false: this page has none */
void Pmr171UiApps_AlertDraw(void);   /* chan-draw-2: the page's bottom line again: Pmr171UiKeys_AlertText, or its own */
bool Pmr171UiApps_Up(void);      /* one of our screens covers the main view */
bool Pmr171UiApps_Linked(void);  /* the linked view alone is up: a knob turn closes it and tunes (encoder-fix) */
bool Pmr171UiApps_Question(void);             /* a question of its own page covers the screen */
bool Pmr171UiApps_TextOpen(void);             /* usb-kbd: a text entry is open: a Settings text row, an A-CALL slot, the Keys screen */
bool Pmr171UiApps_AcallKey(unsigned slot);    /* usb-kbd: ALT+F1-F5 (slot 1-5) with an apps screen up: true when it ends here */
void Pmr171UiApps_AcallSlot(unsigned slot);   /* dead-keys: long 1-4, A-CALL's slot 0-3 */
void Pmr171UiApps_Redraw(void);  /* screens-fix: the apps screen again whole (after a note over it); not the update or model question */
void Pmr171UiApps_Open(void);    /* hold MENU on the main screen */
/* A key while Up(): true when the linked view closed and the key does its main-screen job too. */
bool Pmr171UiApps_Key(unsigned key, bool is_long, int arg);
/* Each pass of the key glue: the links, the bottom line's timer, the linked view (home_free:
 * the main screen is up with no list, panel or typing over it). */
void Pmr171UiApps_Poll(bool home_free);

void Pmr171UiApps_UpdateAsk(void);   /* the firmware update's question, a page of its own */
void Pmr171UiApps_UpdateGo(void);    /* its Yes: the last screen before the restart */
void Pmr171UiApps_UpdateNotice(void);        /* a link's update: the notice, its 5 s and that a key cancels */
void Pmr171UiApps_UpdateNoticeSerial(void);  /* the serial update's notice: its own lines */
void Pmr171UiApps_UpdateSaving(void);   /* its save: a clear screen for the save's own text */
void Pmr171UiApps_UpdateSaved(int ok);  /* the save's result under the notice's title, a second, then the writer */
void Pmr171UiApps_UpdateAskSerial(void);   /* the serial update's question: the same page, its own lines */
void Pmr171UiApps_UpdateAskStock(int goes);   /* going back to the stock firmware: the question, with what of OpenPMR's goes (FU_GOES_*) */
void Pmr171UiApps_UpdateStockGo(void);     /* its Yes: the erase runs, don't remove the battery */
void Pmr171UiApps_Restore(void);
bool Pmr171UiApps_ModelAskUp(void);     /* the board question up (owner-asks): a USB keyboard's keys are dropped */
bool Pmr171UiApps_ResetStoreUp(void);   /* Reset store's question up: the key loop drops a link's keys */     /* the question gone: the screen under it again */

#endif
