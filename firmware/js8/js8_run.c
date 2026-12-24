/* SPDX-License-Identifier: GPL-3.0-or-later
 * The JS8 send controller (js8_run.h). */
#include <stdio.h>
#include <string.h>
#include "js8_run.h"

void js8_run_init(struct js8_run *r)
{
    memset(r, 0, sizeof *r);
    r->slot = r->slot_seen = INT64_MIN;
}

uint32_t js8_run_late_ms(uint8_t sub) { return sub < JS8_ULTRA ? js8_sub((enum js8_sub)sub)->period_ms / 10u : 0u; }

bool js8_run_call_ok(const char *c)
{
    const size_t n = strlen(c);
    bool digit = false;
    if (n < 3 || n > 11) return false;
    for (size_t i = 0; i < n; i++) {
        if (c[i] >= '0' && c[i] <= '9') digit = true;
        else if (!((c[i] >= 'A' && c[i] <= 'Z') || c[i] == '/')) return false;
    }
    return digit && c[0] != '/' && c[n - 1] != '/';
}

/* the message's frames: how many, 0 or less when it doesn't build */
static int build(uint8_t sub, uint8_t how, const char *call, const char *grid, const char *text, struct js8_air *air)
{
    if (how == JS8R_TEXT) return js8_build((enum js8_sub)sub, call, grid, text, air, (int)JS8R_FRAMES);
    return js8_pack_heartbeat(call, grid, how == JS8R_CQ, 0, JS8_I3_FIRST | JS8_I3_LAST, &air[0]) ? -1 : 1;
}

int js8_run_start(struct js8_run *r, uint8_t sub, uint8_t how, const char *mycall, const char *mygrid,
                  uint16_t hz, const char *text, uint8_t wd_min, uint32_t ms, bool tx_on)
{
    if (!mycall || !js8_run_call_ok(mycall)) return JS8R_E_CALL;
    if (!mygrid) mygrid = "";
    if (sub >= JS8_ULTRA || how < JS8R_TEXT || how > JS8R_CQ || hz < JS8R_HZ_MIN || hz > JS8R_HZ_MAX
        || wd_min < JS8R_WD_MIN || wd_min > JS8R_WD_MAX || strlen(mygrid) > 4) return JS8R_E_VALUE;
    struct js8_air air[JS8R_FRAMES];
    char t[JS8_TEXT_LEN];
    int n = 0;
    const uint8_t keyed = r->run >= JS8R_KEYING || r->unkey;
    if (how == JS8R_TEXT) {
        if (!text || !text[0] || strlen(text) >= JS8_TEXT_LEN) return JS8R_E_VALUE;
        snprintf(t, sizeof t, "%s", text);
        /* a character JS8 has no code for: refused here, keyed too, before what sends is touched. A look-up in 32
         * bytes, not a build */
        if (js8_text_check((enum js8_sub)sub, t)) return JS8R_E_VALUE;
    } else {
        snprintf(t, sizeof t, "%s%s%s", how == JS8R_CQ ? "CQ CQ CQ" : "HEARTBEAT", mygrid[0] ? " " : "", mygrid);
    }
    if (!keyed && !tx_on && (n = build(sub, how, mycall, mygrid, t, air)) <= 0) return JS8R_E_VALUE;
    js8_run_init(r);
    memcpy(r->air, air, (size_t)n * sizeof air[0]);
    memcpy(r->text, t, sizeof t);
    snprintf(r->call, sizeof r->call, "%s", mycall);
    snprintf(r->grid, sizeof r->grid, "%s", mygrid);
    r->n = (uint8_t)n;
    r->sub = sub;
    r->how = how;
    r->hz = hz;
    r->run = JS8R_WAIT;
    r->unkey = keyed;
    r->off_wait = 1;                      /* whatever TX is still on from before passes first */
    r->wd_ms = wd_min * 60000u;
    r->last_cmd = ms;
    return JS8R_OK;
}

void js8_run_stop(struct js8_run *r, uint8_t why)
{
    if (r->run == JS8R_IDLE) return;
    if (r->run >= JS8R_KEYING) r->unkey = 1;
    r->run = JS8R_IDLE;
    r->stop = why;
}

static enum js8r_act halt(struct js8_run *r, uint8_t why)
{
    js8_run_stop(r, why);
    if (!r->unkey) return JS8R_NONE;
    r->unkey = 0;
    return JS8R_UNKEY;
}

static enum js8r_act tick(struct js8_run *r, const struct js8_run_in *in, uint32_t *lead_ms)
{
    if (r->unkey) { r->unkey = 0; return JS8R_UNKEY; }
    if (r->run == JS8R_IDLE) return JS8R_NONE;
    if (!in->link_up) return halt(r, JS8R_S_LINK_LOST);
    if (in->ms - r->last_cmd >= r->wd_ms) return halt(r, JS8R_S_WATCHDOG);
    if (in->ptt) return halt(r, JS8R_S_PTT);
    if (in->other) return halt(r, JS8R_S_OTHER);
    const struct js8_sub_info *si = js8_sub((enum js8_sub)r->sub);
    const int64_t slot = js8_slot_of((enum js8_sub)r->sub, in->utc_ms);
    const uint32_t into = (uint32_t)(in->utc_ms - slot * (int64_t)si->period_ms), late = js8_run_late_ms(r->sub);
    if (in->wait && !in->tx_on && !in->pending && r->run != JS8R_SENDING) r->held = 1;
    switch (r->run) {
    case JS8R_WAIT:
        if (r->i > 0 && (slot > r->slot + 1 || (slot == r->slot + 1 && into > late))) {
            if (!r->held) return halt(r, JS8R_S_LATE);   /* the next frame missed its slot: the message would break */
            r->i = 0;                     /* for a flash erase: the message again from its first frame */
        }
        if (r->off_wait) {                /* our own unkey, or the one before a restart */
            if (in->tx_on || in->pending) return JS8R_NONE;
            r->off_wait = 0;
        }
        if (in->tx_on || in->pending) return halt(r, JS8R_S_OTHER);
        if (!r->n) {                      /* started while keyed: built here, TX off; its slot from the next pass */
            const int n = build(r->sub, r->how, r->call, r->grid, r->text, r->air);
            if (n <= 0) return halt(r, JS8R_S_REFUSED);
            r->n = (uint8_t)n;
            return JS8R_NONE;
        }
        if (r->i > 0) {
            if (slot != r->slot + 1) return JS8R_NONE;
        } else {
            if (slot == r->slot_seen) return JS8R_NONE;
            if (into > late) { r->slot_seen = slot; return JS8R_NONE; }   /* too late in this one: the next */
        }
        if (in->wait) return JS8R_NONE;   /* this slot if it still allows it after the stop, else the next */
        r->held = 0;
        r->slot_seen = slot;
        r->slot = slot;
        r->run = JS8R_KEYING;
        return JS8R_KEY;
    case JS8R_KEYING:
        if (slot != r->slot || into > late) {
            if (!r->held || in->tx_on) return halt(r, JS8R_S_LATE);
            r->i = 0;                     /* the stop took this slot: the message from its first frame in the next */
            r->run = JS8R_WAIT;
            return JS8R_NONE;
        }
        if (in->tx_on) {
            *lead_ms = into < si->start_ms ? si->start_ms - into : 0u;
            r->run = JS8R_SENDING;
            return JS8R_AUDIO;
        }
        if (r->held) {
            if (in->wait) return JS8R_NONE;
            r->held = 0;
            return JS8R_KEY;
        }
        if (!in->pending) return halt(r, JS8R_S_REFUSED);
        return JS8R_NONE;
    case JS8R_SENDING:
        if (!in->tx_on) return halt(r, JS8R_S_ENDED);
        if (in->pending) return halt(r, JS8R_S_OTHER);                 /* a PTT press over ours */
        if (in->audio_done) {
            if (++r->i >= r->n) { r->i = (uint8_t)(r->n - 1u); r->run = JS8R_IDLE; r->stop = JS8R_S_DONE; }
            else { r->run = JS8R_WAIT; r->off_wait = 1; }
            return JS8R_UNKEY;
        }
        if (slot != r->slot) return halt(r, JS8R_S_LATE);              /* never into the next slot */
        return JS8R_NONE;
    default:
        return JS8R_NONE;
    }
}

enum js8r_act js8_run_tick(struct js8_run *r, const struct js8_run_in *in, uint32_t *lead_ms)
{
    const enum js8r_act a = tick(r, in, lead_ms);
    r->unkeyed = a == JS8R_UNKEY;
    return a;
}

const struct js8_air *js8_run_frame(const struct js8_run *r) { return &r->air[r->i < r->n ? r->i : 0]; }

bool js8_run_keyed(const struct js8_run *r) { return r->run == JS8R_KEYING || r->run == JS8R_SENDING; }

bool js8_run_audio_free(const struct js8_run *r, const struct js8_run_in *in)
{
    return !js8_run_keyed(r) && !r->unkey && (!in->tx_on || in->other_tx || (in->pending && !r->unkeyed));
}

uint32_t js8_run_wd_left(const struct js8_run *r, uint32_t ms)
{
    if (r->run == JS8R_IDLE) return 0;
    const uint32_t gone = ms - r->last_cmd;
    return gone >= r->wd_ms ? 0 : (r->wd_ms - gone + 999u) / 1000u;
}
