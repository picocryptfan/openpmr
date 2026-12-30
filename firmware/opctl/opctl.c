/* SPDX-License-Identifier: GPL-3.0-or-later
 * The link's access, accept prompt and PTT (opctl.h). */
#include "opctl.h"
#include <string.h>

static uint8_t tx_or(uint8_t a, uint8_t b)
{
    return a == OPCTL_TX_OFF || b == OPCTL_TX_OFF ? OPCTL_TX_OFF : a == OPCTL_TX_ON || b == OPCTL_TX_ON ? OPCTL_TX_ON : OPCTL_TX_KEEP;
}

static uint8_t release(struct opctl *c)
{
    if (!c->ptt)
        return OPCTL_TX_KEEP;
    c->ptt = false;
    return OPCTL_TX_OFF;
}

/* An off the client didn't ask for: its next PTT on keys nothing until it sends PTT off. */
static void unasked(struct opctl *c, uint8_t reason)
{
    c->need_off = true;
    c->drop_reason = reason;
}

/* The session starts over: listen-only, no prompt, no key-up. */
static uint8_t reset(struct opctl *c)
{
    c->prompt = OPCTL_PROMPT_NONE;
    c->access = OPA_LISTEN;
    c->need_off = false;
    return release(c);
}

static uint8_t set_access(struct opctl *c, struct oproto_link *l, uint8_t access, uint8_t reason)
{
    uint8_t tx = OPCTL_TX_KEEP;
    c->access = access;
    if (access != OPA_CONTROL)
        tx = release(c);
    oproto_link_set_access(l, access, reason);   /* drops the link's PTT too, PTT_STATE reason 6 */
    return tx;
}

static uint8_t refuse(struct opctl *c, struct oproto_link *l, uint32_t now)
{
    c->prompt = OPCTL_PROMPT_NONE;
    c->refused = true;
    c->refused_ms = now;
    return set_access(c, l, OPA_LISTEN, OPCTL_AR_REFUSED);
}

/* The operator takes control back on the radio: as a refusal, CONTROL is refused for
 * OPCTL_REFUSE_MS, so a page looping on it can't raise the prompt over the notice. */
static uint8_t take_back(struct opctl *c, struct oproto_link *l, uint32_t now)
{
    c->refused = true;
    c->refused_ms = now;
    const uint8_t tx = set_access(c, l, OPA_LISTEN, OPCTL_AR_TAKEN_BACK);
    unasked(c, OPP_OPERATOR);
    return tx;
}

void opctl_init(struct opctl *c)
{
    memset(c, 0, sizeof *c);
    c->access = OPA_LISTEN;
}

void opctl_share(struct opctl *c, const struct opctl *const *ports, uint8_t n)
{
    c->ports = ports;
    c->n_ports = n;
}

void opctl_usb_control(struct opctl *c, bool usb, uint8_t setting)
{
    c->usb = usb;
    c->usb_ctl = setting;
}

bool opctl_in_control(const struct opctl *c) { return c->access == OPA_CONTROL; }

bool opctl_engaged(const struct opctl *c)
{
    return c->access != OPA_LISTEN || c->prompt != OPCTL_PROMPT_NONE || c->ptt;
}

static bool held_elsewhere(const struct opctl *c)
{
    for (uint8_t i = 0; i < c->n_ports; i++)
        if (c->ports[i] != c && c->ports[i] != NULL && opctl_engaged(c->ports[i]))
            return true;
    return false;
}

static bool held_off(const struct opctl *c, uint32_t now) { return c->refused && !oproto_elapsed(now, c->refused_ms, OPCTL_REFUSE_MS); }   /* a CONTROL that came before the refusal and is read after it too */
static bool usb_allows(const struct opctl *c) { return c->usb && c->usb_ctl == OPCTL_USB_ALLOW; }

bool opctl_grant_now(const struct opctl *c, uint32_t now)
{
    if (c->access == OPA_CONTROL)
        return true;
    return !opctl_engaged(c) && !held_elsewhere(c) && !held_off(c, now) && usb_allows(c);
}

static uint8_t control(struct opctl *c, struct oproto_link *l, uint8_t seq, bool want, uint32_t now)
{
    if (!want) {
        c->prompt = OPCTL_PROMPT_NONE;
        return set_access(c, l, OPA_LISTEN, OPCTL_AR_GIVEN_BACK);
    }
    if (c->access != OPA_LISTEN)
        return set_access(c, l, c->access, 0);  /* already waiting or in control */
    if (held_elsewhere(c)) {                    /* one port at a time (docs/protocol.md 2) */
        struct oproto_msg e;
        memset(&e, 0, sizeof e);
        e.type = OP_ERROR;
        e.u.error.code = OPE_BUSY;
        e.u.error.about_type = OP_CONTROL;
        e.u.error.about_seq = seq;
        oproto_link_send(l, &e, seq);
        return OPCTL_TX_KEEP;
    }
    if (held_off(c, now))
        return set_access(c, l, OPA_LISTEN, OPCTL_AR_REFUSED);
    c->refused = false;
    if (usb_allows(c)) {   /* "USB control" Allow: the cable's client, no prompt */
        c->prompt = OPCTL_PROMPT_NONE;
        return set_access(c, l, OPA_CONTROL, OPCTL_AR_ACCEPTED);
    }
    c->prompt = OPCTL_PROMPT_ASKED;
    c->prompt_ms = now;
    return set_access(c, l, OPA_WAITING, 0);
}

static uint8_t ptt(struct opctl *c, struct oproto_link *l, int seq, bool on, const struct opctl_radio *r, uint32_t now)
{
    if (!on) {
        c->need_off = false;
        const uint8_t tx = release(c);
        oproto_link_ptt_result(l, seq, false, OPP_OK, 0, now);
        return tx;
    }
    if (c->access != OPA_CONTROL) {
        oproto_link_ptt_result(l, seq, false, OPP_LISTEN_ONLY, 0, now);
        return OPCTL_TX_KEEP;
    }
    if (c->need_off) {
        oproto_link_ptt_result(l, seq, false, c->drop_reason, 0, now);
        return OPCTL_TX_KEEP;
    }
    if (c->ptt) {                               /* already keyed: the link takes repeats itself */
        oproto_link_ptt_result(l, seq, true, OPP_OK, 0, now);
        return OPCTL_TX_KEEP;
    }
    if (r->tx || r->tx_req) {
        oproto_link_ptt_result(l, seq, false, OPP_OTHER_SOURCE, 0, now);
        return OPCTL_TX_KEEP;
    }
    const uint8_t txp = r->policy(r->ctx, r->split ? r->tx_hz : r->rx_hz);
    const uint8_t why = r->protect(r->ctx);
    if (r->tx_disabled || txp != 0 || why != 0) {
        oproto_link_ptt_result(l, seq, false, OPP_TX_CHECK, txp != 0 ? txp : why != 0 ? why : 0xFF, now);
        return OPCTL_TX_KEEP;
    }
    c->ptt = true;
    c->saw_tx = false;
    c->ptt_ms = now;
    oproto_link_ptt_result(l, seq, true, OPP_OK, 0, now);
    return OPCTL_TX_ON;
}

uint8_t opctl_msg(struct opctl *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m,
                  const struct opctl_radio *r, uint32_t now)
{
    switch (m->type) {
    case OP_HELLO:                              /* a new session on this port, listen-only */
    case OP_BYE:
        return reset(c);
    case OP_CONTROL:
        return control(c, l, seq, m->u.control.want != 0, now);
    case OP_PTT:
        return ptt(c, l, seq, m->u.ptt.on != 0, r, now);
    default:
        return OPCTL_TX_KEEP;
    }
}

uint8_t opctl_drop(struct opctl *c, uint8_t reason)
{
    if (reason == OPP_LAPSED && c->ptt)
        unasked(c, reason);
    return release(c);
}

uint8_t opctl_lines(struct opctl *c, struct oproto_link *l, uint32_t count)
{
    if (count == c->lines)
        return OPCTL_TX_KEEP;
    c->lines = count;
    const uint8_t tx = reset(c);
    oproto_link_close(l);                       /* a new HELLO is needed */
    return tx;
}

uint8_t opctl_poll(struct opctl *c, struct oproto_link *l, const struct opctl_radio *r, uint32_t now)
{
    uint8_t tx = OPCTL_TX_KEEP;
    const bool keyed = c->ptt;
    oproto_link_tick(l, now);                   /* the keep-alive: calls on_ptt_drop when it lapsed */
    if (keyed && !c->ptt)
        tx = OPCTL_TX_OFF;
    if (c->ptt) {
        if (r->tx) {
            c->saw_tx = true;
        } else if (c->saw_tx || oproto_elapsed(now, c->ptt_ms, OPCTL_TX_WAIT_MS)) {
            const uint8_t reason = c->saw_tx ? OPP_OPERATOR : OPP_TX_CHECK;
            tx = tx_or(tx, release(c));
            unasked(c, reason);
            oproto_link_ptt_result(l, -1, false, reason, 0, now);
        }
    }
    if (c->prompt != OPCTL_PROMPT_NONE && oproto_elapsed(now, c->prompt_ms, OPCTL_PROMPT_MS))
        tx = tx_or(tx, refuse(c, l, now));
    return tx;
}

void opctl_shown(struct opctl *c, uint32_t now)
{
    if (c->prompt == OPCTL_PROMPT_ASKED) {
        c->prompt = OPCTL_PROMPT_SHOWN;
        c->shown_ms = now;
    }
}

uint8_t opctl_key(struct opctl *c, struct oproto_link *l, uint8_t key, uint32_t press_ms, bool hold,
                  uint32_t now, bool *used)
{
    *used = false;
    if (key == OPCTL_KEY_PTT)                   /* the radio's PTT: not spent, it keys the radio as ever */
        return c->ptt ? take_back(c, l, now) : OPCTL_TX_KEEP;
    if (key != OPCTL_KEY_ALLOW && key != OPCTL_KEY_REFUSE)
        return OPCTL_TX_KEEP;
    if (c->prompt == OPCTL_PROMPT_SHOWN) {
        *used = true;                           /* the prompt is up: these two keys answer it or nothing */
        if (hold || !opctl_press_counts(press_ms, c->shown_ms))
            return OPCTL_TX_KEEP;               /* held, or pressed before the prompt could be read */
        if (key == OPCTL_KEY_REFUSE)
            return refuse(c, l, now);
        c->prompt = OPCTL_PROMPT_NONE;
        return set_access(c, l, OPA_CONTROL, OPCTL_AR_ACCEPTED);
    }
    if (key == OPCTL_KEY_REFUSE && c->access == OPA_CONTROL) {
        *used = true;
        return take_back(c, l, now);
    }
    return OPCTL_TX_KEEP;
}

uint8_t opctl_refused(struct opctl *c, struct oproto_link *l, uint8_t txcheck, uint32_t now)
{
    if (!c->ptt)
        return OPCTL_TX_KEEP;
    const uint8_t tx = release(c);
    unasked(c, OPP_TX_CHECK);
    oproto_link_ptt_result(l, -1, false, OPP_TX_CHECK, txcheck, now);
    return tx;
}

uint8_t opctl_stopped(struct opctl *c, struct oproto_link *l, uint32_t now)
{
    if (!c->ptt)
        return OPCTL_TX_KEEP;
    const uint8_t tx = release(c);
    unasked(c, OPP_OPERATOR);
    oproto_link_ptt_result(l, -1, false, OPP_OPERATOR, 0, now);
    return tx;
}

bool opctl_may_retune(const struct opctl *c, const struct opctl_radio *r)
{
    return !c->ptt && !r->tx && !r->tx_req && !r->on_air;
}
