/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "js8_station.h"
#include <ctype.h>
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
    if (k >= 0 && t[k].last_ms > now && t[k].last_ms - now < 3600000) return;   /* a message given up on, heard before this one */
    if (k < 0 && *n < cap) k = (*n)++;
    if (k < 0) { k = 0; for (int i = 1; i < cap; i++) if (t[i].last_ms < t[k].last_ms) k = i; }   /* full: the stalest goes */
    snprintf(t[k].call, sizeof t[k].call, "%s", m->from);
    if (m->grid[0]) snprintf(t[k].grid, sizeof t[k].grid, "%s", m->grid);
    t[k].snr = m->snr; t[k].hz = m->hz; t[k].last_ms = now; t[k].sub = m->sub;
}

static int on(const struct js8_station *st, int bit) { return (st->set.autoreply & bit) != 0; }

/* part is one of whole's parts between slashes: K1ABC of VP9/K1ABC and of K1ABC/P */
static bool part_of(const char *whole, const char *part)
{
    const size_t n = strlen(part);
    for (const char *p = whole; p; p = strchr(p, '/') ? strchr(p, '/') + 1 : NULL)
        if (n && !strncmp(p, part, n) && (p[n] == 0 || p[n] == '/')) return true;
    return false;
}

/* a name from the air that goes into our transmission: a callsign, never a group, another word or our own */
static bool a_call(const struct js8_station *st, const char *c)
{
    return c[0] != '@' && js8_call_valid(c) && !part_of(c, st->mycall) && !part_of(st->mycall, c);
}

/* worth a place in the inbox: text, or a short answer (YES, 73, SNR); not a question the radio answers itself */
static bool for_operator(const struct js8_msg *m)
{
    static const char *const none[] = { " SNR?", "?", " GRID?", " INFO?", " STATUS?", " HEARING?", " HEARTBEAT SNR" };
    const char *c = js8_cmd_name(m->cmd);
    for (unsigned i = 0; c && !m->text[0] && i < sizeof none / sizeof *none; i++)
        if (!strcmp(c, none[i])) return false;
    return true;
}

/* The full inbox: whose place m takes. A whole message the oldest's; one with a part missing the oldest such one's, the same
 * station's first, and none (-1) when all are whole: it stays on the decode list and goes to the links */
static int inbox_goes(const struct js8_station *st, const struct js8_msg *m)
{
    int k = -1;
    if (!m->lost) return 0;
    for (int i = st->ninbox - 1; i >= 0; i--) {
        const bool own = !strcmp(st->inbox[i].from, m->from);
        if (st->inbox[i].lost && (own || k < 0 || strcmp(st->inbox[k].from, m->from))) k = i;
    }
    return k;
}

int js8_station_heard(struct js8_station *st, const struct js8_msg *m, int64_t t_ms, char *reply, size_t rmax)
{
    if (!m->from[0] || !strcmp(m->from, "<....>")) return 0;
    note(st->act, &st->nact, JS8_ACT_N, m, t_ms);
    if (m->heartbeat) note(st->hb, &st->nhb, JS8_HB_N, m, t_ms);
    if (strcmp(m->to, st->mycall)) return 0;
    const bool full = st->ninbox == JS8_INBOX_N;
    const int goes = full ? inbox_goes(st, m) : 0;
    if (for_operator(m) && full) st->inbox_dropped++;
    if (for_operator(m) && goes >= 0) {
        if (full) {
            memmove(&st->inbox[goes], &st->inbox[goes + 1], (size_t)(JS8_INBOX_N - 1 - goes) * sizeof st->inbox[0]);
            st->ninbox--;
        }
        struct js8_mail *x = &st->inbox[st->ninbox++];
        snprintf(x->from, sizeof x->from, "%s", m->from);
        snprintf(x->text, sizeof x->text, "%s", m->text);
        x->cmd = m->cmd; x->t_ms = t_ms; x->lost = m->lost;
    }
    const char *c = js8_cmd_name(m->cmd);
    /* damaged, or a frame missing: never answered (JS8Call drops one with wrong check characters) */
    if (!c || !st->set.autoreply || m->lost || !a_call(st, m->from)) return 0;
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
            if (strcmp(st->act[i].call, m->from) && a_call(st, st->act[i].call)) { n += snprintf(reply + n, rmax - (size_t)n, " %s", st->act[i].call); k++; }
        return 1;
    }
    if ((!strcmp(c, " MSG") || !strcmp(c, " MSG TO:")) && on(st, JS8_A_ACK) && !m->cut)   /* only what is all here */
        return snprintf(reply, rmax, "%s ACK", m->from), 1;
    if (!strcmp(c, " QUERY MSGS") && on(st, JS8_A_QUERY))
        return snprintf(reply, rmax, "%s NO", m->from), 1;   /* store and forward isn't built: nothing is held for others */
    return 0;
}

/* The station behind a callsign however it signs: of the parts between slashes, the longest that has a digit and ends in
 * a letter (K1ABC in VE3/K1ABC and K1ABC/P). None, or a sign no callsign has ("<....>"): the string as it is. */
static void base_call(const char *call, char out[JS8_CALL_LEN])
{
    size_t at = 0, len = 0;
    for (size_t i = 0;;) {
        size_t n = 0;
        bool digit = false, ok = true;
        for (; call[i + n] && call[i + n] != '/'; n++) {
            const unsigned char c = (unsigned char)call[i + n];
            digit = digit || isdigit(c);
            ok = ok && isalnum(c);
        }
        if (ok && digit && isalpha((unsigned char)call[i + n - 1]) && n > len) { at = i; len = n; }
        i += n;
        if (!call[i++]) break;
    }
    if (len) snprintf(out, JS8_CALL_LEN, "%.*s", (int)len, call + at);
    else snprintf(out, JS8_CALL_LEN, "%s", call);
}

bool js8_reply_ok(struct js8_replied *r, const char *call, uint32_t ms)
{
    char base[JS8_CALL_LEN];
    base_call(call, base);
    bool room = false;
    for (int i = 0; i < JS8_REPLIED_N; i++) {
        if (r->b[i].call[0] && ms - r->b[i].ms >= JS8_REPLIED_MS) r->b[i].call[0] = 0;
        if (!r->b[i].call[0]) room = true;
        else if (!strcmp(r->b[i].call, base)) return false;
    }
    return room;
}

void js8_reply_sent(struct js8_replied *r, const char *call, uint32_t ms)
{
    for (int i = 0; i < JS8_REPLIED_N; i++) {
        if (r->b[i].call[0]) continue;
        base_call(call, r->b[i].call);
        r->b[i].ms = ms;
        return;
    }
}

int js8_station_hb_due(struct js8_station *st, int64_t t_ms, struct js8_air *a)
{
    if (!st->set.heartbeat || !st->set.hb_minutes) return 0;
    if (st->last_hb_ms != INT64_MIN && t_ms - st->last_hb_ms < (int64_t)st->set.hb_minutes * 60000) return 0;
    if (js8_pack_heartbeat(st->mycall, st->mygrid, false, 0, JS8_I3_FIRST | JS8_I3_LAST, a)) return 0;
    st->last_hb_ms = t_ms;
    return 1;
}
