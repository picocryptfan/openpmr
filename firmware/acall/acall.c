/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the A-CALL app's run (acall.h). */
#include "acall.h"
#include <stdio.h>
#include <string.h>

const char *const acl_mode_name[ACL_MODES] = { "CW", "RTTY", "PSK31", "HELL" };

static const char *const end_text[ACL_E_COUNT_] = {
    "", "Done", "Stopped: a key", "Stopped: PTT", "Stopped: a protection tripped", "Stopped: the TX timer",
    "Stopped: the mode changed", "Stopped: the band changed", "Stopped: screen left", "Stopped: TX dropped",
    "TX refused", "No such slot", "Slot is off", "Slot is empty", "Set your callsign first", "Set your grid first",
    "Text too long", "Stopped: its app is gone",
};

void acl_defaults(struct acl_cfg *c)
{
    memset(c, 0, sizeof *c);
    c->on = (uint8_t)((1u << ACL_STOCK_SLOTS) - 1u);
    c->mode = ACL_CW;
    c->count = ACL_COUNT_DEF;
    c->delay_s = ACL_DELAY_DEF;
}

void acl_clamp(struct acl_cfg *c)
{
    if (c->mode >= ACL_MODES) c->mode = ACL_CW;
    if (c->count < ACL_COUNT_MIN) c->count = ACL_COUNT_MIN;
    if (c->count > ACL_COUNT_MAX) c->count = ACL_COUNT_MAX;
    if (c->delay_s < ACL_DELAY_MIN) c->delay_s = ACL_DELAY_MIN;
    if (c->delay_s > ACL_DELAY_MAX) c->delay_s = ACL_DELAY_MAX;
    for (unsigned i = 0; i < ACL_SLOTS; i++) c->text[i][ACL_TEXT_MAX] = 0;
}

static bool blank(const char *s) { while (*s == ' ') s++; return *s == 0; }

/* The slot's text with its fields filled into r->text: ACL_E_NONE, or why not. */
static enum acl_end fill(struct acl_run *r, const struct acl_cfg *c, const struct cwt_fields *f)
{
    const char *t = c->text[r->slot];
    if (strstr(t, "{CALL}") && (!f->call || blank(f->call))) return ACL_E_NOCALL;
    if (strstr(t, "{GRID}") && (!f->grid || blank(f->grid))) return ACL_E_NOGRID;
    if (cwt_expand(t, f, r->text, sizeof r->text, &r->used_nr) < 0) return ACL_E_LONG;
    return ACL_E_NONE;
}

static enum acl_act end(struct acl_run *r, enum acl_end why)
{
    r->phase = ACL_P_IDLE;
    r->end = (uint8_t)why;
    return ACL_A_STOP;
}

enum acl_end acl_start(struct acl_run *r, const struct acl_cfg *c, unsigned slot, const struct cwt_fields *f)
{
    memset(r, 0, sizeof *r);
    enum acl_end e = ACL_E_NONE;
    if (slot >= ACL_SLOTS) e = ACL_E_SLOT;
    else if (!(c->on & (1u << slot))) e = ACL_E_OFF;
    else if (blank(c->text[slot])) e = ACL_E_EMPTY;
    r->slot = (uint8_t)(slot < ACL_SLOTS ? slot : 0u);
    if (e == ACL_E_NONE) e = fill(r, c, f);
    if (e != ACL_E_NONE) {
        r->text[0] = 0;
        r->end = (uint8_t)e;
        return e;
    }
    r->count = c->count < ACL_COUNT_MIN ? ACL_COUNT_MIN : c->count > ACL_COUNT_MAX ? ACL_COUNT_MAX : c->count;
    const unsigned d = c->delay_s < ACL_DELAY_MIN ? ACL_DELAY_MIN : c->delay_s > ACL_DELAY_MAX ? ACL_DELAY_MAX : c->delay_s;
    r->delay_ms = d * 1000u;
    r->n = 1;
    r->phase = ACL_P_SEND;
    return ACL_E_NONE;
}

enum acl_act acl_sent(struct acl_run *r, uint8_t refused, struct cwt_fields *f)
{
    if (r->phase != ACL_P_SEND) return ACL_A_NONE;
    if (refused) {
        r->reason = refused;
        return end(r, ACL_E_REFUSED);
    }
    if (r->used_nr && f) f->serial++;
    return ACL_A_NONE;
}

enum acl_act acl_poll(struct acl_run *r, const struct acl_cfg *c, bool busy, const struct cwt_fields *f, uint32_t now_ms)
{
    if (r->phase == ACL_P_SEND) {
        if (busy) return ACL_A_NONE;
        if (r->n >= r->count) return end(r, ACL_E_DONE);
        r->phase = ACL_P_WAIT;          /* back in receive: DELAY before the next send */
        r->until = now_ms + r->delay_ms;
        return ACL_A_NONE;
    }
    if (r->phase != ACL_P_WAIT || (int32_t)(now_ms - r->until) < 0) return ACL_A_NONE;
    const enum acl_end e = fill(r, c, f);   /* the fields at this send's time */
    if (e != ACL_E_NONE) return end(r, e);
    r->n++;
    r->phase = ACL_P_SEND;
    return ACL_A_SEND;
}

enum acl_act acl_stop(struct acl_run *r, enum acl_end why)
{
    return r->phase == ACL_P_IDLE ? ACL_A_NONE : end(r, why);
}

bool acl_running(const struct acl_run *r) { return r->phase != ACL_P_IDLE; }

uint32_t acl_wait_left_ms(const struct acl_run *r, uint32_t now_ms)
{
    if (r->phase != ACL_P_WAIT || (int32_t)(r->until - now_ms) <= 0) return 0;
    return r->until - now_ms;
}

const char *acl_end_text(enum acl_end e) { return (unsigned)e < ACL_E_COUNT_ ? end_text[e] : ""; }

void acl_slot_line(const struct acl_cfg *c, unsigned slot, char *buf, size_t n)
{
    if (!n) return;
    if (slot >= ACL_SLOTS) { buf[0] = 0; return; }
    snprintf(buf, n, "%u %s %s", slot + 1u, (c->on & (1u << slot)) ? "on " : "off",
             blank(c->text[slot]) ? "INPUT" : c->text[slot]);
}

void acl_state_line(const struct acl_run *r, uint32_t now_ms, char *buf, size_t n)
{
    if (!n) return;
    if (r->phase == ACL_P_SEND)
        snprintf(buf, n, "Slot %u: sending %u of %u", r->slot + 1u, r->n, r->count);
    else if (r->phase == ACL_P_WAIT)
        snprintf(buf, n, "Slot %u: sent %u of %u, next in %lu s", r->slot + 1u, r->n, r->count,
                 (unsigned long)((acl_wait_left_ms(r, now_ms) + 999u) / 1000u));
    else
        snprintf(buf, n, "%s", r->end ? acl_end_text((enum acl_end)r->end) : "Ready: press 1-8 to send");
}
