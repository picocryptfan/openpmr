/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the A-CALL app's store and run (firmware/acall). The texts, the mode, COUNT, DELAY and the
 * enables are the A-CALL settings rows (ids 675-813), the one store the screen, the Settings app and
 * the link (SET_VALUE, SET_TEXT) all read and set. Sends go through the TEXT screen's sender
 * (Pmr171CwText_Send) after the TX policy check, as a link's TEXT_SEND does. */
#ifndef PMR171_ACALL_GLUE_H
#define PMR171_ACALL_GLUE_H
#include <stdint.h>
#include <stddef.h>

#define PMR171_ACL_TEXT_IDS 16u   /* ids a slot's text takes, 2 characters an id, low byte first */
extern uint8_t  pmr171_acl_mode, pmr171_acl_count, pmr171_acl_delay, pmr171_acl_on[8];
extern uint16_t pmr171_acl_text[8][PMR171_ACL_TEXT_IDS];

/* The settings rows from ST_R_ACL_MODE: 0 mode, 1 count, 2 delay, 3-10 the enables. */
int32_t Pmr171Acall_Get(unsigned i);
void    Pmr171Acall_Set(unsigned i, int32_t v);
void    Pmr171Acall_Text(unsigned slot, char *buf, size_t n);
int     Pmr171Acall_SetText(unsigned slot, const char *t);   /* 0, or 1: a character the store can't hold */
/* apps-join: the settings table's slot rows. RowOn: the slot of an on row, or -1. RowText: 1 and the text for a
 * text row, else 0. RowSetText: -1 not a text row of A-CALL, 0 set, 1 a character the store can't hold */
int     Pmr171Acall_RowOn(unsigned row);
int     Pmr171Acall_RowText(unsigned row, char *buf, size_t n);
int     Pmr171Acall_RowSetText(unsigned row, const char *t);
/* The screen's keys (uiapps UA_ACL_*, row the field): a key while a run goes only ends it. */
int     Pmr171Acall_Ui(int code, unsigned row);   /* 1: a slot's text entry is open after it (acall-2) */
/* The main loop: on_screen false ends a run (the screen was left). True: the screen's lines changed. */
uint32_t Pmr171Acall_KeysHeld(void);   /* the panel keys down since the run's start: they don't end it */
int     Pmr171Acall_Poll(int on_screen);
int     Pmr171Acall_KeyPass(int on_screen);   /* every main-loop pass; as Poll, true when the screen changed */
/* The screen's lines: 0 mode, 1 count, 2 delay, 3-10 the slots, 11 the run's state. */
#define PMR171_ACL_LINES 12u
void    Pmr171Acall_Line(unsigned i, char *buf, size_t n);
/* js8-keypad: slot's text (0-7) with its fields filled, for a JS8 message; NULL, or why it can't go.
 * No t9.h here: it takes <stdbool.h>, and pmr171_uiapps_glue.c, which reads this, has UHSDR's bool */
const char *Pmr171Acall_Fill(unsigned slot, char *out, size_t n);
int     Pmr171Acall_Running(void);
void    Pmr171Acall_LinkGone(int port);   /* port's session or control ended: the calls its KEY started end */
#endif
