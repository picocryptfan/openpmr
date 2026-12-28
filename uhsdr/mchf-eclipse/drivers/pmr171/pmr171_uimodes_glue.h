/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**  PMR-171: the mode's home screen (../../firmware/uimodes): CW, RTTY and PSK31 open
**  the text screen, FT8 its own. Nothing here transmits.
**  License:   GNU GPLv3
************************************************************************************/
#ifndef PMR171_UIMODES_GLUE_H
#define PMR171_UIMODES_GLUE_H
#include <stdint.h>
#include <stddef.h>
void Pmr171UiModes_Char(char c);              /* a decoder's character: any context, the audio interrupt too */
void Pmr171UiModes_AlertDraw(void);   /* chan-draw-2: the message line again: Pmr171UiKeys_AlertText, or its own */
_Bool Pmr171UiModes_ShowsTx(void);     /* the screen up shows its own TX mark now (WSPR, a JS8 send) */
_Bool Pmr171UiModes_TextOpen(void);           /* usb-kbd: a JS8 message is being written there: Pmr171UiModes_Key takes UK_CHAR */
_Bool Pmr171UiModes_Up(void);                 /* the text or FT8 screen covers the main view */
_Bool Pmr171UiModes_TakesTurn(void);          /* the knob picks a decode, never tunes */
_Bool Pmr171UiModes_Key(unsigned key, _Bool is_long, int arg);   /* true: the key does its main-screen job too */
const char *Pmr171UiModes_Side(void);         /* sb-mark: "-L" or "-U" after a mode screen's name, the side in use; "" for CW, AM, FM */
_Bool Pmr171UiModes_LegacyFree(void);         /* UHSDR's own text line and snap marks may draw */
int  Pmr171UiModes_StripRight(int end, uint16_t bg);   /* screens-fix: the volts and the tune's T, right to left from end; where items stop */
void Pmr171UiModes_StripSig(char *b, size_t n);        /* screens-fix: what StripRight shows and the keyed state, for a change test */
void Pmr171UiModes_Redraw(void);                        /* screens-fix: the screen again whole, when up (after a note over it) */
void Pmr171UiModes_Cover(void);              /* a list or panel opened over the screen: it closes until they do */
void Pmr171UiModes_Note(const char *msg);    /* owner-asks: a note the mode's screen shows when it opens (dropped for a mode with none) */
const char *Pmr171UiModes_Picked(void);      /* the FT8 screen's picked line, NULL with none: a full decode list keeps it */
const char *Pmr171UiModes_Msg(void);         /* the screen's message line now, NULL for none (panelsim) */
void Pmr171UiModes_Poll(_Bool home_free);     /* the main loop, from Pmr171UiKeys_Poll */
#endif
