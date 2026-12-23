/* SPDX-License-Identifier: GPL-3.0-or-later
 * The FT8/FT4 send controller (fx_run.h). */
#include "fx_run.h"
#include <stdio.h>
#include <string.h>
#include "ft8/message.h"
#include "fx_msg.h"

void fx_run_init(struct fx_run *r)
{
    memset(r, 0, sizeof *r);
    r->slot_seen = -1;
}

uint32_t fx_run_late_ms(uint8_t mode) { return fx_period_ms((enum fx_mode)mode) / 10u; }

bool fx_run_call_ok(const char *c)
{
    size_t n = strlen(c);
    bool digit = false;
    if (n < 3 || n > 11) return false;
    for (size_t i = 0; i < n; i++) {
        if (c[i] >= '0' && c[i] <= '9') digit = true;
        else if (!((c[i] >= 'A' && c[i] <= 'Z') || c[i] == '/')) return false;
    }
    return digit && c[0] != '/' && c[n - 1] != '/';
}

bool fx_run_grid_ok(const char *g)
{
    if (!g[0]) return true;
    return strlen(g) == 4 && g[0] >= 'A' && g[0] <= 'R' && g[1] >= 'A' && g[1] <= 'R'
        && g[2] >= '0' && g[2] <= '9' && g[3] >= '0' && g[3] <= '9';
}

int fx_run_start(struct fx_run *r, const struct fx_seq_cfg *c, uint8_t mode, uint8_t how, uint8_t parity,
                 uint16_t hz, const char *text, uint8_t wd_min, uint32_t ms)
{
    if (!fx_run_call_ok(c->mycall) || !fx_run_grid_ok(c->mygrid)) return FXR_E_CALL;
    if (mode > FX_FT4 || how < FXR_CQ || how > FXR_TEXT || parity > 1 || hz < FXR_HZ_MIN || hz > FXR_HZ_MAX
        || wd_min < FXR_WD_MIN || wd_min > FXR_WD_MAX) return FXR_E_VALUE;
    struct fx_decode d;
    if (how != FXR_CQ && (!text || !text[0] || strlen(text) >= FX_TEXT_LEN)) return FXR_E_VALUE;
    if (how == FXR_ANSWER && fx_parse(text, &d) != 0) return FXR_E_VALUE;
    if (how == FXR_TEXT) {                /* as fx_tx_prepare will encode it: standard and
                                             nonstandard messages, free text of 13 characters */
        ftx_message_t m;
        if (fx_msg_encode(&m, NULL, text) != FTX_MESSAGE_RC_OK) return FXR_E_VALUE;
    }
    struct fx_seq s;
    fx_seq_init(&s, c);
    if (how == FXR_CQ) fx_seq_cq(&s, parity);
    else if (how == FXR_ANSWER) {
        d.slot = parity ^ 1u;             /* heard in the other parity */
        d.hz = hz;
        d.snr = 0;                        /* the report: the link's line doesn't carry it here */
        if (!fx_seq_answer(&s, &d)) return FXR_E_VALUE;
    }
    const uint8_t keyed = r->run >= FXR_KEYING || r->unkey;
    fx_run_init(r);
    r->seq = s;
    r->mode = mode;
    r->how = how;
    r->parity = parity;
    r->hz = hz;
    r->run = FXR_WAIT;
    r->unkey = keyed;
    r->off_wait = 1;                      /* whatever TX is still on from before passes first */
    r->wd_ms = wd_min * 60000u;
    r->last_cmd = ms;
    if (how == FXR_TEXT) snprintf(r->text, sizeof r->text, "%s", text);
    return FXR_OK;
}

void fx_run_stop(struct fx_run *r, uint8_t why)
{
    if (r->run == FXR_IDLE) return;
    if (r->run >= FXR_KEYING) r->unkey = 1;
    fx_seq_stop(&r->seq);
    r->run = FXR_IDLE;
    r->stop = why;
}

static enum fxr_act halt(struct fx_run *r, uint8_t why)
{
    fx_run_stop(r, why);
    if (!r->unkey) return FXR_NONE;
    r->unkey = 0;
    return FXR_UNKEY;
}

void fx_run_rx(struct fx_run *r, int64_t slot, const struct fx_decode *list, int n)
{
    if (r->run != FXR_IDLE && r->how != FXR_TEXT && fx_parity(slot) != r->parity) fx_seq_rx(&r->seq, list, n);
}

static enum fxr_act tick(struct fx_run *r, const struct fx_run_in *in, uint32_t *lead_ms)
{
    if (r->unkey) { r->unkey = 0; return FXR_UNKEY; }
    if (r->run == FXR_IDLE) return FXR_NONE;
    if (!in->link_up) return halt(r, FXR_S_LINK_LOST);
    if (in->ms - r->last_cmd >= r->wd_ms) return halt(r, FXR_S_WATCHDOG);
    if (in->ptt) return halt(r, FXR_S_PTT);
    if (in->other) return halt(r, FXR_S_OTHER);
    const int64_t slot = fx_slot_of((enum fx_mode)r->mode, in->utc_ms);
    const uint32_t into = (uint32_t)fx_ms_into((enum fx_mode)r->mode, in->utc_ms), late = fx_run_late_ms(r->mode);
    switch (r->run) {
    case FXR_WAIT:
        if (r->off_wait) {                /* our own unkey, or the one before a restart */
            if (in->tx_on || in->pending) return FXR_NONE;
            r->off_wait = 0;
        }
        if (in->tx_on || in->pending) return halt(r, FXR_S_OTHER);
        if (slot == r->slot_seen || fx_parity(slot) != r->parity) return FXR_NONE;
        if (into > late) { r->slot_seen = slot; return FXR_NONE; }      /* too late in this one: the next */
        if (r->how != FXR_TEXT && in->decoding && into < late / 2u) return FXR_NONE;   /* the reply first */
        if (in->wait) return FXR_NONE;    /* this slot if it still allows it after the stop, else the next */
        r->slot_seen = slot;
        r->seq0 = r->seq;
        r->held = 0;
        if (r->how != FXR_TEXT && !fx_seq_tx(&r->seq, slot, r->text)) {
            if (r->seq.state < FXS_CQ || r->seq.state > FXS_73) return halt(r, FXR_S_DONE);
            return FXR_NONE;
        }
        r->slot = slot;
        r->run = FXR_KEYING;
        return FXR_KEY;
    case FXR_KEYING:
        if (in->wait && !in->tx_on && !in->pending) r->held = 1;
        if (slot != r->slot || into > late) {
            if (!r->held || in->tx_on) return halt(r, FXR_S_LATE);
            r->seq = r->seq0;             /* the stop took this slot: the same again in the next */
            r->run = FXR_WAIT;
            return FXR_NONE;
        }
        if (in->tx_on) {
            *lead_ms = into < FXR_START_MS ? FXR_START_MS - into : 0u;
            r->run = FXR_SENDING;
            return FXR_AUDIO;
        }
        if (r->held) {
            if (in->wait) return FXR_NONE;
            r->held = 0;
            return FXR_KEY;
        }
        if (!in->pending) return halt(r, FXR_S_REFUSED);
        return FXR_NONE;
    case FXR_SENDING:
        if (!in->tx_on) return halt(r, FXR_S_ENDED);
        if (in->pending) return halt(r, FXR_S_OTHER);                   /* a PTT press over ours */
        if (in->audio_done) {
            if (r->how == FXR_TEXT || r->seq.state == FXS_DONE) { r->run = FXR_IDLE; r->stop = FXR_S_DONE; }
            else { r->run = FXR_WAIT; r->off_wait = 1; }
            return FXR_UNKEY;
        }
        if (slot != r->slot) return halt(r, FXR_S_LATE);                /* never into the next slot */
        return FXR_NONE;
    default:
        return FXR_NONE;
    }
}

enum fxr_act fx_run_tick(struct fx_run *r, const struct fx_run_in *in, uint32_t *lead_ms)
{
    const enum fxr_act a = tick(r, in, lead_ms);
    r->unkeyed = a == FXR_UNKEY;
    return a;
}

bool fx_run_keyed(const struct fx_run *r)
{
    return r->run == FXR_KEYING || r->run == FXR_SENDING;
}

bool fx_run_audio_free(const struct fx_run *r, const struct fx_run_in *in)
{
    return !fx_run_keyed(r) && !r->unkey && (!in->tx_on || in->other_tx || (in->pending && !r->unkeyed));
}

uint32_t fx_run_wd_left(const struct fx_run *r, uint32_t ms)
{
    if (r->run == FXR_IDLE) return 0;
    const uint32_t gone = ms - r->last_cmd;
    return gone >= r->wd_ms ? 0 : (r->wd_ms - gone + 999u) / 1000u;
}
