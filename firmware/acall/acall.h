/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the A-CALL app's run. A slot's text is sent COUNT times, with DELAY in
 * receive between sends, in CW, RTTY, PSK31 or Feld Hell. Portable C11, no allocation: it keys nothing itself.
 * The glue sends the text through the TEXT screen's send path (its TX checks and protections), says
 * when that send is over and the radio is back in receive, and ends the run on any key, PTT, a trip,
 * the TX timer, a mode or band change or leaving the screen.
 * The stock's values (docs/reports/settings-trace-2.md §2, from the image): four slots, each with its
 * own enable; COUNT stored 1 (0-99), DELAY stored 3 s (1-60). */
#ifndef ACALL_H
#define ACALL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cwtext.h"

#define ACL_SLOTS       8u    /* the stock's four first, keys 1-8 */
#define ACL_STOCK_SLOTS 4u
#define ACL_TEXT_MAX    32u   /* a slot's text, as a settings text row (ST_TEXT_MAX) */
#define ACL_SEND_MAX    128u  /* the text with its fields filled */
#define ACL_COUNT_MIN   1u
#define ACL_COUNT_MAX   99u   /* the stock's stored range, id 492 (the dialog's 1000 does not survive a restart) */
#define ACL_COUNT_DEF   1u
#define ACL_DELAY_MIN   1u    /* s */
#define ACL_DELAY_MAX   60u   /* the stock's stored range, id 493, and its encoder's */
#define ACL_DELAY_DEF   3u    /* the stock's stored default (its dialog shows 5 before it reads the store) */

enum acl_mode { ACL_CW = 0, ACL_RTTY, ACL_PSK31, ACL_HELL, ACL_MODES };
enum acl_phase { ACL_P_IDLE = 0, ACL_P_SEND, ACL_P_WAIT };
enum acl_act { ACL_A_NONE = 0, ACL_A_SEND, ACL_A_STOP };
/* Why a run ended or did not start. */
enum acl_end {
    ACL_E_NONE = 0, ACL_E_DONE, ACL_E_KEY, ACL_E_PTT, ACL_E_TRIP, ACL_E_TXTIMER, ACL_E_MODE, ACL_E_BAND,
    ACL_E_LEAVE, ACL_E_DROP, ACL_E_REFUSED, ACL_E_SLOT, ACL_E_OFF, ACL_E_EMPTY, ACL_E_NOCALL, ACL_E_NOGRID,
    ACL_E_LONG, ACL_E_LINK, ACL_E_COUNT_
};

struct acl_cfg {
    char text[ACL_SLOTS][ACL_TEXT_MAX + 1];
    uint8_t on;        /* bit n: slot n may be sent */
    uint8_t mode;      /* enum acl_mode */
    uint16_t count;    /* sends per run */
    uint16_t delay_s;  /* receive between sends */
};

struct acl_run {
    uint8_t phase, slot, end, reason;   /* reason: the TX check's (txrefuse) when end is ACL_E_REFUSED */
    uint16_t n, count;                  /* this send is n of count */
    uint32_t delay_ms, until;
    bool used_nr;
    char text[ACL_SEND_MAX + 1];        /* the send's text, fields filled */
};

void acl_defaults(struct acl_cfg *c);
void acl_clamp(struct acl_cfg *c);
/* Starts slot (0-7): ACL_E_NONE and r->text to send, or why not (nothing keyed). Fields are filled now. */
enum acl_end acl_start(struct acl_run *r, const struct acl_cfg *c, unsigned slot, const struct cwt_fields *f);
/* The glue's send of r->text: refused 0 sent, else the TX check's reason (ends the run). The serial
 * steps when a send with {NR} went. Returns ACL_A_STOP when it ended the run. */
enum acl_act acl_sent(struct acl_run *r, uint8_t refused, struct cwt_fields *f);
/* busy: the text is still going out, or TX is still on. ACL_A_SEND: send r->text now; ACL_A_STOP: ended. */
enum acl_act acl_poll(struct acl_run *r, const struct acl_cfg *c, bool busy, const struct cwt_fields *f, uint32_t now_ms);
/* Ends a running run (ACL_A_STOP: the glue cancels the send and unkeys), else ACL_A_NONE. */
enum acl_act acl_stop(struct acl_run *r, enum acl_end why);
bool acl_running(const struct acl_run *r);
uint32_t acl_wait_left_ms(const struct acl_run *r, uint32_t now_ms);
const char *acl_end_text(enum acl_end e);
/* The screen's lines: a slot's ("1 on  CQ DE {CALL}", "INPUT" when empty, as the stock) and the run's. */
void acl_slot_line(const struct acl_cfg *c, unsigned slot, char *buf, size_t n);
void acl_state_line(const struct acl_run *r, uint32_t now_ms, char *buf, size_t n);
extern const char *const acl_mode_name[ACL_MODES];

#endif
