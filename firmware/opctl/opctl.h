/* SPDX-License-Identifier: GPL-3.0-or-later
 * The open protocol's access, accept prompt and PTT on one link (docs/protocol.md
 * 2 and 6), as a state machine the glue feeds: link messages, the radio's state,
 * key presses, the port's openings and the time.  It answers through the link it
 * is given (ACCESS, PTT_STATE) and returns what TX should do; the glue makes the
 * request (RadioManagement_Request_TxOn or _TxOff), so every key-up still meets
 * the TX check in RadioManagement_SwitchTxRx.  Portable C11, no allocation. */
#ifndef OPCTL_H
#define OPCTL_H
#include <stdbool.h>
#include <stdint.h>
#include "oproto.h"
#include "oppair.h"     /* the paired devices and their roles */
#include "opctl_usb.h"   /* the "USB control" setting's values and default */

#define OPCTL_TX_WAIT_MS   500u    /* a key-up not seen in TX by then was refused by the TX check */
#define OPCTL_PROMPT_MS    60000u  /* an unanswered prompt refuses */
#define OPCTL_KEY_GUARD_MS 300u    /* a press must begin this long after the prompt was drawn */
#define OPCTL_REFUSE_MS    10000u  /* after a refusal, CONTROL is refused at once for this long */

enum opctl_tx { OPCTL_TX_KEEP = 0, OPCTL_TX_ON = 1, OPCTL_TX_OFF = 2 };
enum opctl_key { OPCTL_KEY_ALLOW = 1, OPCTL_KEY_REFUSE = 2, OPCTL_KEY_PTT = 3 };   /* RIGHT, LEFT, the radio's PTT */
enum opctl_prompt { OPCTL_PROMPT_NONE = 0, OPCTL_PROMPT_ASKED = 1, OPCTL_PROMPT_SHOWN = 2 };
/* ACCESS reasons (docs/protocol.md 3) */
enum { OPCTL_AR_ACCEPTED = 1, OPCTL_AR_REFUSED = 2, OPCTL_AR_GIVEN_BACK = 5, OPCTL_AR_TAKEN_BACK = 6,
       OPCTL_AR_NOT_PAIRED = 7, OPCTL_AR_PAIRED = 8 };

enum opctl_ask { OPCTL_ASK_CONTROL = 0, OPCTL_ASK_PAIR = 1 };   /* what the prompt asks */
/* PAIR_RESULT answers (docs/protocol.md 3) */
enum { OPCTL_PA_PAIRED = 0, OPCTL_PA_REFUSED = 1, OPCTL_PA_NO_ANSWER = 2, OPCTL_PA_BUSY = 3, OPCTL_PA_FULL = 4,
       OPCTL_PA_REVOKED = 5, OPCTL_PA_NOT_PAIRED = 6, OPCTL_PA_NOT_ALLOWED = 7 };

struct opctl {
    uint8_t  access;          /* OPA_*, as the link's own */
    uint8_t  prompt;          /* OPCTL_PROMPT_* */
    bool     ptt, saw_tx;     /* the link's key request, and TX seen since */
    bool     need_off;        /* an off the client didn't ask for: PTT on ignored until PTT off */
    bool     refused;
    uint8_t  drop_reason;     /* the PTT_STATE reason of that off */
    uint32_t ptt_ms, prompt_ms, shown_ms, refused_ms;
    uint32_t lines;           /* the port's line changes, as last seen */
    const struct opctl *const *ports;   /* every port's opctl, this one's too (opctl_share) */
    uint8_t  n_ports;
    bool     usb;             /* this port is the USB cable (opctl_usb_control) */
    uint8_t  usb_ctl;         /* the "USB control" setting, OPCTL_USB_* */
    uint8_t  ask;             /* OPCTL_ASK_*: what the prompt asks */
    uint8_t  pair_seq;        /* the PAIR the pair prompt answers */
    struct oppair_rec want;   /* the device the pair prompt would pair */
    struct oppair *pairs;     /* the paired list (opctl_pairs); NULL: pairing refused */
    uint8_t  dirty;           /* the slots changed here since the glue saved them, a bit each; the glue clears it */
    bool     remote;          /* the session is marked remote (REMOTE) */
    uint8_t  role, slot;      /* its device's role and slot, OPPAIR_NONE while not paired */
    uint32_t id_low, id_high; /* its device's id */
    uint32_t utc_s;           /* the radio's clock, Unix s, 0 not known (opctl_clock) */
    uint8_t  key_slot, key_role;      /* remote-key-3: the paired remote whose PTT keyed (OPPAIR_NONE: a local one) */
    uint32_t key_id_low, key_id_high; /* and its id: opctl_poll unkeys once its slot no longer holds it */
};

/* The radio as the glue reads it at the call. */
struct opctl_radio {
    bool tx;                  /* in TX */
    bool tx_req;              /* a key-up asked for, not yet done (ts.ptt_req) */
    bool tx_disabled;
    bool split;
    uint32_t rx_hz, tx_hz;
    uint8_t (*policy)(void *ctx, uint32_t hz);   /* the TX policy: 0 allowed, else its reason */
    uint8_t (*protect)(void *ctx);               /* the TX protection's key-up check: 0 allowed */
    void *ctx;
};

void    opctl_init(struct opctl *c);
/* The ports that share control (USB, Bluetooth): one at a time holds it, waits on the
 * prompt or keys; another's CONTROL gets ERROR 7 (busy).  Call it after opctl_init. */
void    opctl_share(struct opctl *c, const struct opctl *const *ports, uint8_t n);
/* The port's kind and the "USB control" setting: with usb and OPCTL_USB_ALLOW a CONTROL is granted
 * without the prompt (still one port at a time, still the refusal's hold-off).  Call it each pass. */
void    opctl_usb_control(struct opctl *c, bool usb, uint8_t setting);
/* Whether this port holds control, waits on the prompt or keys. */
bool    opctl_engaged(const struct opctl *c);
/* Whether this port holds control now: a SET_VALUE or SET_STEP in progress goes on only
 * while it does (a take-back cancels it, link-fixes D). */
bool    opctl_in_control(const struct opctl *c);
/* HELLO, BYE, CONTROL and PTT, after the link's gates; other types return OPCTL_TX_KEEP. */
uint8_t opctl_msg(struct opctl *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m,
                  const struct opctl_radio *r, uint32_t now);
/* The link dropped its PTT (the handlers' on_ptt_drop). */
uint8_t opctl_drop(struct opctl *c, uint8_t reason);
/* The count of DTR changes the line-state requests made; any change closes the link.
 * Call it before the received bytes are handed to the link. */
uint8_t opctl_lines(struct opctl *c, struct oproto_link *l, uint32_t count);
/* Once a main-loop pass: the keep-alive, a key-up the TX check refused or TX ended, the prompt's timeout. */
uint8_t opctl_poll(struct opctl *c, struct oproto_link *l, const struct opctl_radio *r, uint32_t now);
/* The prompt is on the screen (its first drawing). */
void    opctl_shown(struct opctl *c, uint32_t now);
/* A key: when its press began, and whether it was held.  *used: the key is spent here. */
uint8_t opctl_key(struct opctl *c, struct oproto_link *l, uint8_t key, uint32_t press_ms, bool hold,
                  uint32_t now, bool *used);
/* TX was ended by the TX check after the key-up (the frequency moved out of the bound). */
uint8_t opctl_refused(struct opctl *c, struct oproto_link *l, uint8_t txcheck, uint32_t now);
/* Whether the RX and TX frequencies may change now: not while keyed or asked to key. */
bool    opctl_may_retune(const struct opctl *c, const struct opctl_radio *r);
/* The paired list every port's PAIR, PAIR_LIST, PAIR_REVOKE and REMOTE use (one list, shared). */
void    opctl_pairs(struct opctl *c, struct oppair *pairs);
/* The radio's clock for the records' expiry: Unix s, 0 while not known.  Call it each pass. */
void    opctl_clock(struct opctl *c, uint32_t utc_s);
/* Whether this session may do what (OPPAIR_DO_*): OPPAIR_NO, _YES or _YES_SHOW (oppair_allows). */
uint8_t opctl_allows(const struct opctl *c, uint8_t what);
/* RELAY: the session as it was before one relayed message ran as a paired remote's, put back by opctl_relay_end. */
struct opctl_relay { bool remote; uint8_t role, slot; uint32_t id_low, id_high; };
/* RELAY: makes the session the paired remote of slot for one message, with that record's role: false, and nothing
   changed, when the radio's record of slot doesn't hold id (empty, revoked, expired or another device's), when
   pairing is off, or when the session is itself remote. */
bool    opctl_relay_begin(struct opctl *c, uint8_t slot, uint32_t id_low, uint32_t id_high, struct opctl_relay *was);
void    opctl_relay_end(struct opctl *c, const struct opctl_relay *was);
/* The settings rows the roles name, as the link's item ids (menuwalk.h: 0x4000 + store id, 0x1000 + key):
 * the TX-protection rows (TX lock, TX range, watt protection, SWR trip, TX timer, settings.c), and the rows
 * that can switch the radio off (low voltage cutoff and its voltage). */
#define OPCTL_TXPROT_ITEMS { 0x4000u + 169u, 0x4000u + 490u, 0x4000u + 673u, 0x4000u + 426u, 0x4000u + 437u }
#define OPCTL_OFF_ITEMS    { 0x1000u + 8u, 0x4000u + 387u }
/* What a link message would do, for the role check: OPPAIR_DO_*, or 0 for nothing the roles limit. */
uint8_t opctl_does(const struct oproto_msg *m);
/* The role check of a link message before it acts: OPPAIR_NO (the glue answers ERROR 16 and does nothing),
 * OPPAIR_YES, or OPPAIR_YES_SHOW (the radio's screen shows the change). */
uint8_t opctl_gate(const struct opctl *c, const struct oproto_msg *m);
/* pair-prompt-3: whether item (a link item id) is a row that can switch the radio off (OPCTL_OFF_ITEMS). */
bool    opctl_off_item(uint16_t item);
/* pair-prompt-3: whether the radio's page refuses a change of item made while the link's keys come from a session
 * that may not switch the radio off (keys_remote: opctl_allows(c, OPPAIR_DO_POWER_OFF) == OPPAIR_NO when it sent them). */
bool    opctl_page_refuses(bool keys_remote, uint16_t item);
/* The TX-protection row a SET_* message changes, by its name in the menu, or NULL. */
const char *opctl_txprot_row(const struct oproto_msg *m);
#endif
