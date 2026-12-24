/* SPDX-License-Identifier: GPL-3.0-or-later
 * The QSO sequencer: see fx_seq.h. */
#include "fx_seq.h"
#include <stdio.h>
#include <string.h>

void fx_seq_init(struct fx_seq *s, const struct fx_seq_cfg *c)
{
    memset(s, 0, sizeof *s);
    s->cfg = *c;
}

static void say(struct fx_seq *s, uint8_t state, const char *extra)
{
    s->state = state;
    s->misses = 0;
    if (state == FXS_CQ) snprintf(s->tx, sizeof s->tx, "CQ %s %s", s->cfg.mycall, s->cfg.mygrid);
    else snprintf(s->tx, sizeof s->tx, "%s %s %s", s->their, s->cfg.mycall, extra);
}

static void say_report(struct fx_seq *s, uint8_t state, bool r)
{
    char x[8];
    snprintf(x, sizeof x, "%s%c%02d", r ? "R" : "", s->rpt_sent < 0 ? '-' : '+', s->rpt_sent < 0 ? -s->rpt_sent : s->rpt_sent);
    say(s, state, x);
}

void fx_seq_cq(struct fx_seq *s, int parity)
{
    s->parity = (uint8_t)(parity & 1);
    s->cq_sent = 0;
    s->their[0] = 0;
    say(s, FXS_CQ, "");
}

static int8_t clamp_rpt(int v) { return (int8_t)(v < -30 ? -30 : v > 49 ? 49 : v); }

bool fx_seq_answer(struct fx_seq *s, const struct fx_decode *d)
{
    if (d->kind != FX_K_CQ && !(strcmp(d->call_to, s->cfg.mycall) == 0 && (d->kind == FX_K_CALL || d->kind == FX_K_GRID)))
        return false;
    if (!d->call_de[0] || strcmp(d->call_de, s->cfg.mycall) == 0) return false;
    snprintf(s->their, sizeof s->their, "%s", d->call_de);
    memcpy(s->their_grid, d->grid, sizeof s->their_grid);
    s->parity = (uint8_t)(fx_parity(d->slot) ^ 1);
    s->rpt_sent = clamp_rpt(d->snr);
    s->confirmed = false;
    if (d->kind == FX_K_CQ) say(s, FXS_GRID, s->cfg.mygrid);
    else say_report(s, FXS_REPORT, false);   /* they called us: give them a report */
    return true;
}

static void missed(struct fx_seq *s)
{
    if (++s->misses > s->cfg.retries) s->state = FXS_GAVE_UP;
}

/* sec-fixes-3: a sender a CQ run can answer: not nobody, not a call that is only a hash not heard yet ("<...>", which
 * can't be sent back), and not our own call, with or without a hash's brackets. */
static bool answerable(const struct fx_seq *s, const char *de)
{
    const size_t n = strlen(s->cfg.mycall);
    if (!de[0] || !strcmp(de, "<...>")) return false;
    if (de[0] == '<') return !(strncmp(de + 1, s->cfg.mycall, n) == 0 && de[1 + n] == '>');
    return strcmp(de, s->cfg.mycall) != 0;
}

void fx_seq_rx(struct fx_seq *s, const struct fx_decode *list, int n)
{
    if (s->state == FXS_CQ) {
        const struct fx_decode *best = NULL;           /* the strongest station answering */
        for (int i = 0; i < n; i++) {
            const struct fx_decode *d = &list[i];
            if (strcmp(d->call_to, s->cfg.mycall) || !(d->kind == FX_K_GRID || d->kind == FX_K_CALL || d->kind == FX_K_REPORT)) continue;
            if (!answerable(s, d->call_de)) continue;
            if (!best || d->snr > best->snr) best = d;
        }
        if (best) {
            snprintf(s->their, sizeof s->their, "%s", best->call_de);
            memcpy(s->their_grid, best->grid, sizeof s->their_grid);
            s->rpt_sent = clamp_rpt(best->snr);
            if (best->kind == FX_K_REPORT) { s->rpt_rcvd = best->report; say_report(s, FXS_RREPORT, true); }
            else say_report(s, FXS_REPORT, false);
        } else if (s->cfg.cq_max && s->cq_sent >= s->cfg.cq_max) s->state = FXS_GAVE_UP;
        return;
    }
    if (s->state < FXS_GRID || s->state > FXS_RR73) return;
    const struct fx_decode *d = NULL;                  /* their latest to us */
    for (int i = 0; i < n; i++)
        if (!strcmp(list[i].call_to, s->cfg.mycall) && !strcmp(list[i].call_de, s->their)) d = &list[i];
    uint8_t k = d ? d->kind : FX_K_OTHER;
    switch (s->state) {
    case FXS_GRID:
        if (k == FX_K_REPORT) { s->rpt_rcvd = d->report; s->rpt_sent = clamp_rpt(d->snr); say_report(s, FXS_RREPORT, true); }
        else if (k == FX_K_RREPORT) { s->rpt_rcvd = d->report; say(s, FXS_RR73, "RR73"); }
        else missed(s);
        break;
    case FXS_REPORT:
        if (k == FX_K_RREPORT) { s->rpt_rcvd = d->report; say(s, FXS_RR73, "RR73"); }
        else missed(s);                                /* silence, or their grid again: the report again */
        break;
    case FXS_RREPORT:
        if (k == FX_K_RR73 || k == FX_K_RRR || k == FX_K_73) say(s, FXS_73, "73");
        else missed(s);
        break;
    case FXS_RR73:
        if (k == FX_K_73) { s->confirmed = true; s->state = FXS_DONE; }
        else if (k == FX_K_RREPORT) missed(s);         /* they missed our RR73: once more */
        else s->state = FXS_DONE;                      /* RR73 sent with both reports in: logged */
        break;
    }
}

bool fx_seq_tx(struct fx_seq *s, int64_t slot, char text[FX_TEXT_LEN])
{
    if (s->state < FXS_CQ || s->state > FXS_73 || fx_parity(slot) != s->parity) return false;
    if (s->state == FXS_CQ) {
        if (s->cfg.cq_max && s->cq_sent >= s->cfg.cq_max) { s->state = FXS_GAVE_UP; return false; }
        s->cq_sent++;
    }
    memcpy(text, s->tx, FX_TEXT_LEN);
    s->sends++;
    if (s->state == FXS_73) { s->state = FXS_DONE; s->confirmed = true; }
    return true;
}

void fx_seq_stop(struct fx_seq *s)
{
    if (s->state != FXS_DONE) s->state = FXS_STOPPED;
}
