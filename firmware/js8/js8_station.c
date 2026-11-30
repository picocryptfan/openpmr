/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "js8_station.h"
#include <stdio.h>
#include <string.h>

void js8_station_init(struct js8_station *st, const char *mycall, const char *mygrid)
{
    memset(st, 0, sizeof *st);
    snprintf(st->mycall, sizeof st->mycall, "%s", mycall);
    snprintf(st->mygrid, sizeof st->mygrid, "%s", mygrid);
    st->set.hb_minutes = 30;
    st->last_hb_ms = INT64_MIN;
}

static void note(struct js8_heard *t, int *n, int cap, const struct js8_msg *m, int64_t now)
{
    int k = -1;
    for (int i = 0; i < *n; i++) if (!strcmp(t[i].call, m->from)) k = i;
    if (k < 0 && *n < cap) k = (*n)++;
    if (k < 0) { k = 0; for (int i = 1; i < cap; i++) if (t[i].last_ms < t[k].last_ms) k = i; }   /* full: the stalest goes */
    snprintf(t[k].call, sizeof t[k].call, "%s", m->from);
    if (m->grid[0]) snprintf(t[k].grid, sizeof t[k].grid, "%s", m->grid);
    t[k].snr = m->snr; t[k].hz = m->hz; t[k].last_ms = now;
}

static int on(const struct js8_station *st, int bit) { return (st->set.autoreply & bit) != 0; }

int js8_station_heard(struct js8_station *st, const struct js8_msg *m, int64_t t_ms, char *reply, size_t rmax)
{
    if (!m->from[0] || !strcmp(m->from, "<....>")) return 0;
    note(st->act, &st->nact, JS8_ACT_N, m, t_ms);
    if (m->heartbeat) note(st->hb, &st->nhb, JS8_HB_N, m, t_ms);
    if (strcmp(m->to, st->mycall)) return 0;
    if (st->ninbox < JS8_INBOX_N) {
        struct js8_mail *x = &st->inbox[st->ninbox++];
        snprintf(x->from, sizeof x->from, "%s", m->from);
        snprintf(x->text, sizeof x->text, "%s", m->text);
        x->cmd = m->cmd; x->t_ms = t_ms; x->lost = m->lost;
    } else {
        st->inbox_refused++;
    }
    const char *c = js8_cmd_name(m->cmd);
    if (!c || !st->set.autoreply) return 0;
    if ((!strcmp(c, " SNR?") || !strcmp(c, "?")) && on(st, JS8_A_SNR))
        return snprintf(reply, rmax, "%s SNR %+d", m->from, m->snr), 1;
    if (!strcmp(c, " GRID?") && on(st, JS8_A_GRID) && st->mygrid[0])
        return snprintf(reply, rmax, "%s GRID %.4s", m->from, st->mygrid), 1;
    if (!strcmp(c, " INFO?") && on(st, JS8_A_INFO) && st->set.info[0])
        return snprintf(reply, rmax, "%s INFO %s", m->from, st->set.info), 1;
    if (!strcmp(c, " STATUS?") && on(st, JS8_A_STATUS) && st->set.status[0])
        return snprintf(reply, rmax, "%s STATUS %s", m->from, st->set.status), 1;
    if (!strcmp(c, " HEARING?") && on(st, JS8_A_HEARING)) {
        int n = snprintf(reply, rmax, "%s HEARING", m->from);
        for (int i = 0, k = 0; i < st->nact && k < 3 && n > 0 && (size_t)n < rmax; i++)
            if (strcmp(st->act[i].call, m->from)) { n += snprintf(reply + n, rmax - (size_t)n, " %s", st->act[i].call); k++; }
        return 1;
    }
    if ((!strcmp(c, " MSG") || !strcmp(c, " MSG TO:")) && on(st, JS8_A_ACK))
        return snprintf(reply, rmax, "%s ACK", m->from), 1;
    if (!strcmp(c, " QUERY MSGS") && on(st, JS8_A_QUERY))
        return snprintf(reply, rmax, "%s NO", m->from), 1;   /* store and forward isn't built: nothing is held for others */
    return 0;
}

int js8_station_hb_due(struct js8_station *st, int64_t t_ms, struct js8_air *a)
{
    if (!st->set.heartbeat || !st->set.hb_minutes) return 0;
    if (st->last_hb_ms != INT64_MIN && t_ms - st->last_hb_ms < (int64_t)st->set.hb_minutes * 60000) return 0;
    if (js8_pack_heartbeat(st->mycall, st->mygrid, false, 0, JS8_I3_FIRST | JS8_I3_LAST, a)) return 0;
    st->last_hb_ms = t_ms;
    return 1;
}
