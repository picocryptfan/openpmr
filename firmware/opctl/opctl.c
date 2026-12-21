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
    c->ask = OPCTL_ASK_CONTROL;
    c->access = OPA_LISTEN;
    c->need_off = false;
    c->remote = false;                          /* a new session says again that it is remote */
    c->role = c->slot = OPPAIR_NONE;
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
    c->role = c->slot = OPPAIR_NONE;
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

static uint8_t control(struct opctl *c, struct oproto_link *l, uint8_t seq, bool want, uint32_t now)
{
    if (!want) {
        c->prompt = OPCTL_PROMPT_NONE;
        return set_access(c, l, OPA_LISTEN, OPCTL_AR_GIVEN_BACK);
    }
    if (c->access != OPA_LISTEN)
        return set_access(c, l, c->access, 0);  /* already waiting or in control */
    if (held_elsewhere(c) || c->prompt != OPCTL_PROMPT_NONE) {   /* one port, one prompt at a time (docs/protocol.md 2) */
        struct oproto_msg e;
        memset(&e, 0, sizeof e);
        e.type = OP_ERROR;
        e.u.error.code = OPE_BUSY;
        e.u.error.about_type = OP_CONTROL;
        e.u.error.about_seq = seq;
        oproto_link_send(l, &e, seq);
        return OPCTL_TX_KEEP;
    }
    if (c->refused && now - c->refused_ms < OPCTL_REFUSE_MS)
        return set_access(c, l, OPA_LISTEN, OPCTL_AR_REFUSED);
    c->refused = false;
    if (c->remote) {                            /* a remote device: its pairing answers, never USB Allow or the prompt */
        c->prompt = OPCTL_PROMPT_NONE;
        if (c->role == OPPAIR_NONE)
            return set_access(c, l, OPA_LISTEN, OPCTL_AR_NOT_PAIRED);
        return set_access(c, l, OPA_CONTROL, OPCTL_AR_PAIRED);
    }
    if (c->usb && c->usb_ctl == OPCTL_USB_ALLOW) {   /* "USB control" Allow: the cable's client, no prompt */
        c->prompt = OPCTL_PROMPT_NONE;
        return set_access(c, l, OPA_CONTROL, OPCTL_AR_ACCEPTED);
    }
    c->ask = OPCTL_ASK_CONTROL;
    c->prompt = OPCTL_PROMPT_ASKED;
    c->prompt_ms = now;
    return set_access(c, l, OPA_WAITING, 0);
}

/* ---- pairing (docs/protocol.md 2 and 3, PAIR to REMOTE) ---- */
static void pair_result(struct oproto_link *l, int seq, uint8_t answer, uint8_t slot, uint8_t role)
{
    struct oproto_msg a;
    memset(&a, 0, sizeof a);
    a.type = OP_PAIR_RESULT;
    a.u.pair_result.answer = answer;
    a.u.pair_result.slot = slot;
    a.u.pair_result.role = role;
    oproto_link_send(l, &a, seq);
}

/* The pair prompt ends unpaired: as the control prompt's refusal, the 10 s hold-off follows. */
static void pair_end(struct opctl *c, struct oproto_link *l, uint8_t answer, uint32_t now)
{
    c->prompt = OPCTL_PROMPT_NONE;
    c->ask = OPCTL_ASK_CONTROL;
    c->refused = true;
    c->refused_ms = now;
    pair_result(l, c->pair_seq, answer, OPPAIR_NONE, OPPAIR_NONE);
}

static void pair_accept(struct opctl *c, struct oproto_link *l)
{
    c->prompt = OPCTL_PROMPT_NONE;
    c->ask = OPCTL_ASK_CONTROL;
    const uint8_t slot = oppair_add(c->pairs, &c->want);
    if (slot == OPPAIR_NONE) {
        pair_result(l, c->pair_seq, OPCTL_PA_FULL, OPPAIR_NONE, OPPAIR_NONE);
        return;
    }
    c->dirty |= (uint8_t)(1u << slot);
    pair_result(l, c->pair_seq, OPCTL_PA_PAIRED, slot, c->want.role);
}

/* PAIR: the prompt asks whatever "USB control" says (Allow skips only the control prompt). */
static void pair_ask(struct opctl *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m, uint32_t now)
{
    if (c->pairs == NULL || (c->refused && now - c->refused_ms < OPCTL_REFUSE_MS)) {
        pair_result(l, seq, OPCTL_PA_REFUSED, OPPAIR_NONE, OPPAIR_NONE);
        return;
    }
    if (c->prompt != OPCTL_PROMPT_NONE || held_elsewhere(c)) {
        pair_result(l, seq, OPCTL_PA_BUSY, OPPAIR_NONE, OPPAIR_NONE);
        return;
    }
    c->refused = false;
    memset(&c->want, 0, sizeof c->want);
    c->want.present = 1;
    c->want.role = m->u.pair.role;
    c->want.id_low = m->u.pair.id_low;
    c->want.id_high = m->u.pair.id_high;
    c->want.expiry_s = m->u.pair.expiry_s;
    c->want.name_len = m->u.pair.name_len;
    memcpy(c->want.name, m->u.pair.name, m->u.pair.name_len);
    c->ask = OPCTL_ASK_PAIR;
    c->pair_seq = seq;
    c->prompt = OPCTL_PROMPT_ASKED;
    c->prompt_ms = now;
}

/* PAIR_LIST: one slot; a remote session needs a pairing, and never gets the ids (it could claim one). */
static void pair_list(const struct opctl *c, struct oproto_link *l, uint8_t seq, uint8_t slot)
{
    if (c->pairs == NULL || (c->remote && c->role == OPPAIR_NONE)) {
        pair_result(l, seq, OPCTL_PA_NOT_ALLOWED, OPPAIR_NONE, OPPAIR_NONE);
        return;
    }
    const struct oppair_rec *r = &c->pairs->rec[slot];
    struct oproto_msg e;
    memset(&e, 0, sizeof e);
    e.type = OP_PAIR_ENTRY;
    e.u.pair_entry.slot = slot;
    e.u.pair_entry.slots = OPPAIR_SLOTS;
    e.u.pair_entry.name = r->name;
    if (r->present) {
        e.u.pair_entry.present = 1;
        e.u.pair_entry.role = r->role;
        e.u.pair_entry.expiry_s = r->expiry_s;
        e.u.pair_entry.name_len = r->name_len;
        if (!c->remote) {
            e.u.pair_entry.id_low = r->id_low;
            e.u.pair_entry.id_high = r->id_high;
        }
    }
    oproto_link_send(l, &e, seq);
}

/* PAIR_REVOKE (control; a remote session needs the full role, as for any settings write). */
static void pair_revoke(struct opctl *c, struct oproto_link *l, uint8_t seq, uint8_t slot)
{
    if (c->pairs == NULL || opctl_allows(c, OPPAIR_DO_SETTING) == OPPAIR_NO || oppair_revoke(c->pairs, slot) != 0) {
        pair_result(l, seq, OPCTL_PA_NOT_ALLOWED, OPPAIR_NONE, OPPAIR_NONE);
        return;
    }
    c->dirty |= slot == OPPAIR_ALL ? 0xFFu : (uint8_t)(1u << slot);
    pair_result(l, seq, OPCTL_PA_REVOKED, slot, OPPAIR_NONE);   /* its own pairing: opctl_poll ends its control */
}

/* REMOTE: once a session, listen-only and before any prompt; the app says so for a client it relays. */
static void remote(struct opctl *c, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    if (c->remote || c->access != OPA_LISTEN || c->prompt != OPCTL_PROMPT_NONE) {
        pair_result(l, seq, OPCTL_PA_NOT_ALLOWED, OPPAIR_NONE, OPPAIR_NONE);
        return;
    }
    c->remote = true;
    c->id_low = m->u.remote.id_low;
    c->id_high = m->u.remote.id_high;
    c->slot = c->pairs ? oppair_find(c->pairs, c->id_low, c->id_high, c->utc_s) : OPPAIR_NONE;
    c->role = c->slot == OPPAIR_NONE ? OPPAIR_NONE : c->pairs->rec[c->slot].role;
    pair_result(l, seq, c->slot == OPPAIR_NONE ? OPCTL_PA_NOT_PAIRED : OPCTL_PA_PAIRED, c->slot, c->role);
}

static bool still_paired(const struct opctl *c)
{
    return c->pairs != NULL && oppair_find(c->pairs, c->id_low, c->id_high, c->utc_s) == c->slot
           && c->pairs->rec[c->slot].role == c->role;
}

/* remote-key-3: the remote whose PTT keyed still holds its slot, with its role */
static bool keyer_paired(const struct opctl *c)
{
    return c->pairs != NULL && oppair_find(c->pairs, c->key_id_low, c->key_id_high, c->utc_s) == c->key_slot
           && c->pairs->rec[c->key_slot].role == c->key_role;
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
    c->key_slot = c->remote ? c->slot : OPPAIR_NONE;   /* remote-key-3: relayed or a remote session's */
    c->key_role = c->role;
    c->key_id_low = c->id_low;
    c->key_id_high = c->id_high;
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
    case OP_PAIR:
        pair_ask(c, l, seq, m, now);
        return OPCTL_TX_KEEP;
    case OP_PAIR_LIST:
        pair_list(c, l, seq, m->u.pair_list.slot);
        return OPCTL_TX_KEEP;
    case OP_PAIR_REVOKE:
        pair_revoke(c, l, seq, m->u.pair_revoke.slot);
        return OPCTL_TX_KEEP;
    case OP_REMOTE:
        remote(c, l, seq, m);
        return OPCTL_TX_KEEP;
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
        } else if (c->saw_tx || now - c->ptt_ms >= OPCTL_TX_WAIT_MS) {
            const uint8_t reason = c->saw_tx ? OPP_OPERATOR : OPP_TX_CHECK;
            tx = tx_or(tx, release(c));
            unasked(c, reason);
            oproto_link_ptt_result(l, -1, false, reason, 0, now);
        }
    }
    if (c->prompt != OPCTL_PROMPT_NONE && now - c->prompt_ms >= OPCTL_PROMPT_MS) {
        if (c->ask == OPCTL_ASK_PAIR)
            pair_end(c, l, OPCTL_PA_NO_ANSWER, now);
        else
            tx = tx_or(tx, refuse(c, l, now));
    }
    if (c->remote && c->slot != OPPAIR_NONE && !still_paired(c)) {   /* revoked, re-paired or expired: control ends */
        c->role = c->slot = OPPAIR_NONE;
        if (c->access != OPA_LISTEN)
            tx = tx_or(tx, set_access(c, l, OPA_LISTEN, OPCTL_AR_NOT_PAIRED));
    }
    if (c->ptt && c->key_slot != OPPAIR_NONE && !keyer_paired(c)) {   /* remote-key-3: the remote that keyed was
                                                    revoked, re-paired or expired, relayed or not: its key-up ends */
        tx = tx_or(tx, release(c));
        oproto_link_ptt_result(l, -1, false, OPP_NOT_PAIRED, 0, now);   /* remote-key-4: its own reason */
    }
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
        if (hold || (int32_t)(press_ms - c->shown_ms) < (int32_t)OPCTL_KEY_GUARD_MS)
            return OPCTL_TX_KEEP;               /* held, or pressed before the prompt could be read */
        if (c->ask == OPCTL_ASK_PAIR) {
            if (key == OPCTL_KEY_REFUSE)
                pair_end(c, l, OPCTL_PA_REFUSED, now);
            else
                pair_accept(c, l);
            return OPCTL_TX_KEEP;
        }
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

void opctl_pairs(struct opctl *c, struct oppair *pairs) { c->pairs = pairs; }

void opctl_clock(struct opctl *c, uint32_t utc_s) { c->utc_s = utc_s; }

uint8_t opctl_allows(const struct opctl *c, uint8_t what) { return oppair_allows(c->remote, c->role, what); }

bool opctl_relay_begin(struct opctl *c, uint8_t slot, uint32_t id_low, uint32_t id_high, struct opctl_relay *was)
{
    if (c->remote || c->pairs == NULL || slot >= OPPAIR_SLOTS
        || oppair_find(c->pairs, id_low, id_high, c->utc_s) != slot)
        return false;
    was->remote = c->remote; was->role = c->role; was->slot = c->slot;
    was->id_low = c->id_low; was->id_high = c->id_high;
    c->remote = true;
    c->slot = slot;
    c->id_low = id_low;                         /* remote-key-3: the key-up records whose */
    c->id_high = id_high;
    c->role = c->pairs->rec[slot].role;
    return true;
}

void opctl_relay_end(struct opctl *c, const struct opctl_relay *was)
{
    c->remote = was->remote; c->role = was->role; c->slot = was->slot;
    c->id_low = was->id_low; c->id_high = was->id_high;
}

bool opctl_may_retune(const struct opctl *c, const struct opctl_radio *r)
{
    return !c->ptt && !r->tx && !r->tx_req;
}

static const uint16_t txprot_items[] = OPCTL_TXPROT_ITEMS, off_items[] = OPCTL_OFF_ITEMS;
static const char *const txprot_names[] = { "TX lock", "TX range", "Watt protection", "SWR trip", "TX timer" };

static bool set_item(const struct oproto_msg *m, uint16_t *item)
{
    switch (m->type) {
    case OP_SET_VALUE: *item = m->u.set_value.item; return true;
    case OP_SET_STEP:  *item = m->u.set_step.item;  return true;
    case OP_SET_TEXT:  *item = m->u.set_text.item;  return true;
    default: return false;
    }
}

uint8_t opctl_does(const struct oproto_msg *m)
{
    uint16_t item;
    switch (m->type) {
    case OP_FW_UPDATE: case OP_UPDATE_BEGIN: case OP_UPDATE_CHUNK: case OP_UPDATE_END:
        return OPPAIR_DO_FLASH;
    case OP_TIME_SET:                           /* the clock the records' expiry reads: never a remote's (remote-key-3) */
        return OPPAIR_DO_CLOCK;
    case OP_MEM_SET: case OP_CHAN_SET: case OP_KEY_SET: case OP_KEY_CLEAR:
        return OPPAIR_DO_SETTING;
    case OP_KEY:
        return OPPAIR_DO_PANEL;
    default:
        break;
    }
    if (!set_item(m, &item))
        return 0;
    for (unsigned i = 0; i < sizeof txprot_items / sizeof txprot_items[0]; i++)
        if (item == txprot_items[i])
            return OPPAIR_DO_TXPROT;
    if (opctl_off_item(item))
        return OPPAIR_DO_POWER_OFF;
    return OPPAIR_DO_SETTING;
}

bool opctl_off_item(uint16_t item)
{
    for (unsigned i = 0; i < sizeof off_items / sizeof off_items[0]; i++)
        if (item == off_items[i])
            return true;
    return false;
}

bool opctl_page_refuses(bool keys_remote, uint16_t item)
{
    return keys_remote && opctl_off_item(item);
}

uint8_t opctl_gate(const struct opctl *c, const struct oproto_msg *m)
{
    const uint8_t what = opctl_does(m);
    return what ? opctl_allows(c, what) : OPPAIR_YES;
}

const char *opctl_txprot_row(const struct oproto_msg *m)
{
    uint16_t item;
    if (set_item(m, &item))
        for (unsigned i = 0; i < sizeof txprot_items / sizeof txprot_items[0]; i++)
            if (item == txprot_items[i])
                return txprot_names[i];
    return NULL;
}
