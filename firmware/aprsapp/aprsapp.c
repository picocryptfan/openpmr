/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the APRS app's station table, message store and texts (aprsapp.h). */
#include "aprsapp.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static void put(char *dst, size_t cap, const char *s)   /* printable ASCII only, cut to fit */
{
    size_t k = 0;
    for (; s && *s && k + 1 < cap; s++)
        if (*s >= 0x20 && *s <= 0x7e)
            dst[k++] = *s;
    dst[k] = 0;
}

static bool same(const char *a, const char *b)   /* calls: case does not count */
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return false;
    }
    return *a == *b;
}

void aa_init(aa_store_t *a) { memset(a, 0, sizeof *a); }

aa_station_t *aa_heard(aa_store_t *a, const char *call, const int32_t *lat, const int32_t *lon, char table, char code,
                       const char *comment, const char *path, uint32_t now)
{
    if (!call || !call[0]) return NULL;
    aa_station_t *s = NULL, *old = NULL;
    for (unsigned i = 0; i < AA_STATIONS && !s; i++)
        if (a->st[i].used && same(a->st[i].call, call)) s = &a->st[i];
    if (!s) {
        for (unsigned i = 0; i < AA_STATIONS; i++) {
            aa_station_t *t = &a->st[i];
            if (!t->used) { old = t; break; }
            if (!old || now - t->heard > now - old->heard) old = t;
        }
        s = old;
        memset(s, 0, sizeof *s);
        put(s->call, sizeof s->call, call);
        s->used = 1;
    }
    if (lat && lon) {
        s->lat = *lat; s->lon = *lon; s->has_pos = 1;
        s->table = table; s->code = code;
    }
    if (comment) put(s->comment, sizeof s->comment, comment);
    if (path) put(s->path, sizeof s->path, path);
    s->heard = now;
    a->changes++;
    return s;
}

int aa_bulletin(const char *to)   /* "BLN" and a digit or a letter: a bulletin or an announcement */
{
    return to && (to[0] == 'B' || to[0] == 'b') && (to[1] == 'L' || to[1] == 'l') && (to[2] == 'N' || to[2] == 'n') && to[3];
}

int aa_message(aa_store_t *a, const char *from, const char *to, const char *text, const char *id, const char *mycall,
               uint32_t now)
{
    if (!from || !to || !text) return -1;
    if (!aa_bulletin(to) && !(mycall && mycall[0] && same(to, mycall))) return -1;
    char t[AA_TEXT], d[AA_ID];
    put(t, sizeof t, text);
    put(d, sizeof d, id ? id : "");
    aa_msg_t *m = NULL;
    for (unsigned i = 0; i < AA_MSGS; i++) {
        aa_msg_t *q = &a->msg[i];
        if (q->used && same(q->from, from) && same(q->to, to) && (d[0] ? !strcmp(q->id, d) : (!q->id[0] && !strcmp(q->text, t)))) {
            q->heard = now;
            a->changes++;
            return 0;
        }
        if (!q->used) { if (!m || m->used) m = q; }
        else if (!m || (m->used && now - q->heard > now - m->heard)) m = q;
    }
    memset(m, 0, sizeof *m);
    put(m->from, sizeof m->from, from);
    put(m->to, sizeof m->to, to);
    memcpy(m->text, t, sizeof t);
    memcpy(m->id, d, sizeof d);
    m->heard = now;
    m->used = m->unread = 1;
    a->changes++;
    return 1;
}

void aa_expire(aa_store_t *a, uint32_t now)
{
    for (unsigned i = 0; i < AA_STATIONS; i++)
        if (a->st[i].used && now - a->st[i].heard >= AA_MAX_AGE_S) {
            memset(&a->st[i], 0, sizeof a->st[i]);
            a->changes++;
        }
}

static unsigned newest(const uint32_t *heard, const uint8_t *used, size_t stride, unsigned n, uint8_t *order)
{
    unsigned k = 0;
    for (unsigned i = 0; i < n; i++) {
        if (!*(const uint8_t *)((const char *)used + i * stride)) continue;
        const uint32_t h = *(const uint32_t *)((const char *)heard + i * stride);
        unsigned j = k++;
        for (; j > 0 && *(const uint32_t *)((const char *)heard + order[j - 1] * stride) < h; j--) order[j] = order[j - 1];
        order[j] = (uint8_t)i;
    }
    return k;
}
unsigned aa_stations(const aa_store_t *a, uint8_t *order)
{
    return newest(&a->st[0].heard, &a->st[0].used, sizeof a->st[0], AA_STATIONS, order);
}
unsigned aa_messages(const aa_store_t *a, uint8_t *order)
{
    return newest(&a->msg[0].heard, &a->msg[0].used, sizeof a->msg[0], AA_MSGS, order);
}
unsigned aa_unread(const aa_store_t *a)
{
    unsigned n = 0;
    for (unsigned i = 0; i < AA_MSGS; i++) n += a->msg[i].used && a->msg[i].unread;
    return n;
}
void aa_seen(aa_store_t *a)
{
    for (unsigned i = 0; i < AA_MSGS; i++)
        if (a->msg[i].unread) { a->msg[i].unread = 0; a->changes++; }
}

#define AA_RAD (3.14159265f / 180e6f)   /* micro-degrees to radians */
void aa_dist_brg(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, uint32_t *metres, uint16_t *deg)
{
    int64_t dl = (int64_t)lon2 - lon1;
    if (dl > 180000000) dl -= 360000000;
    if (dl < -180000000) dl += 360000000;
    const float p1 = (float)lat1 * AA_RAD, p2 = (float)lat2 * AA_RAD;
    const float dp = (float)((int64_t)lat2 - lat1) * AA_RAD, dlr = (float)dl * AA_RAD;
    const float sp = sinf(dp * 0.5f), sl = sinf(dlr * 0.5f);
    float h = sp * sp + cosf(p1) * cosf(p2) * sl * sl;
    if (h > 1.0f) h = 1.0f;
    const float m = 2.0f * 6371008.8f * atan2f(sqrtf(h), sqrtf(1.0f - h));
    *metres = (uint32_t)(m + 0.5f);
    float b = atan2f(sinf(dlr) * cosf(p2), cosf(p1) * sinf(p2) - sinf(p1) * cosf(p2) * cosf(dlr)) * (180.0f / 3.14159265f);
    if (b < 0.0f) b += 360.0f;
    unsigned d = (unsigned)(b + 0.5f);
    *deg = (uint16_t)(d >= 360u ? d - 360u : d);
}

const char *aa_compass(uint16_t deg)
{
    static const char *const p[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                       "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" };
    return p[((unsigned)(deg % 360u) * 10u + 112u) / 225u % 16u];
}

void aa_dist_text(uint32_t m, char *out, size_t n)
{
    if (m < 1000u) snprintf(out, n, "%u m", (unsigned)m);
    else if (m < 99950u) { const unsigned h = (unsigned)((m + 50u) / 100u); snprintf(out, n, "%u.%u km", h / 10u, h % 10u); }
    else snprintf(out, n, "%u km", (unsigned)((m + 500u) / 1000u));
}

void aa_age_text(uint32_t s, char *out, size_t n)
{
    if (s < 10u) snprintf(out, n, "now");
    else if (s < 60u) snprintf(out, n, "%us", (unsigned)s);
    else if (s < 3600u) snprintf(out, n, "%um", (unsigned)(s / 60u));
    else if (s < 360000u) snprintf(out, n, "%uh%02u", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u));
    else snprintf(out, n, "old");
}

static void deg_text(char *o, size_t n, int32_t v, char pos, char neg)
{
    const uint32_t a = (uint32_t)(v < 0 ? -(int64_t)v : v), t = (a + 50u) / 100u;   /* 1/10000 degree */
    snprintf(o, n, "%u.%04u %c", (unsigned)(t / 10000u), (unsigned)(t % 10000u), v < 0 ? neg : pos);
}
void aa_pos_text(int32_t lat, int32_t lon, char *out, size_t n)
{
    char a[16], b[16];
    deg_text(a, sizeof a, lat, 'N', 'S');
    deg_text(b, sizeof b, lon, 'E', 'W');
    snprintf(out, n, "%s %s", a, b);
}

int aa_grid(int32_t lat, int32_t lon, char *out, size_t n)
{
    if (n < 7u || lat < -90000000 || lat > 90000000 || lon < -180000000 || lon > 180000000) { if (n) out[0] = 0; return 0; }
    int64_t x = (int64_t)lon + 180000000, y = (int64_t)lat + 90000000;
    if (x >= 360000000) x = 359999999;
    if (y >= 180000000) y = 179999999;
    out[0] = (char)('A' + x / 20000000); out[1] = (char)('A' + y / 10000000);
    out[2] = (char)('0' + x % 20000000 / 2000000); out[3] = (char)('0' + y % 10000000 / 1000000);
    out[4] = (char)('a' + x % 2000000 * 24 / 2000000); out[5] = (char)('a' + y % 1000000 * 24 / 1000000);
    out[6] = 0;
    return 6;
}

void aa_symbol_text(char table, char code, char *out, size_t n)
{
    static const char *const prim[] = { ">car", "-house", "[person", "bbicycle", "ktruck", "uvan", "vvan", "jjeep",
        "sboat", "Yyacht", "_weather station", "#digipeater", "&gateway", "rrepeater", "Oballoon", "^aircraft",
        "'small aircraft", "Xhelicopter", "RRV", "yhouse, yagi", "aambulance", "ffire truck", "Ubus", "<motorcycle",
        "prover", "lcomputer", "$phone", ";campsite", "hhospital", "!police", "Uschool bus", "=train", NULL };
    static const char *const alt[] = { "#digipeater", "&gateway", "-house", "_weather station", ">car", "kSUV",
        "nnode", "aARES", NULL };
    const char *const *t = table == '/' ? prim : alt;
    for (unsigned i = 0; t[i]; i++)
        if (t[i][0] == code) { snprintf(out, n, "%s (%c%c)", t[i] + 1, table, code); return; }
    snprintf(out, n, "%c%c", table ? table : '?', code ? code : '?');
}

void aa_station_row(const aa_station_t *s, int fix, int32_t my_lat, int32_t my_lon, uint32_t now, aa_row_t *r)
{
    put(r->call, sizeof r->call, s->call);
    if (!s->has_pos) snprintf(r->where, sizeof r->where, "no position");
    else if (!fix) snprintf(r->where, sizeof r->where, "no GPS fix");
    else {
        uint32_t m; uint16_t d; char t[12];
        aa_dist_brg(my_lat, my_lon, s->lat, s->lon, &m, &d);
        aa_dist_text(m, t, sizeof t);
        snprintf(r->where, sizeof r->where, "%s %s", t, aa_compass(d));
    }
    aa_age_text(now - s->heard, r->age, sizeof r->age);
    put(r->comment, sizeof r->comment, s->comment);
}

unsigned aa_detail_rows(const aa_station_t *s, int fix, int32_t my_lat, int32_t my_lon, uint32_t now, aa_pair_t *o)
{
    static const char *const lab[AA_DETAIL_ROWS] = { "Call", "Position", "Grid", "Distance", "Path", "Symbol", "Heard", "Comment" };
    for (unsigned i = 0; i < AA_DETAIL_ROWS; i++) { o[i].label = lab[i]; o[i].value[0] = 0; }
    const size_t n = sizeof o[0].value;
    put(o[0].value, n, s->call);
    if (s->has_pos) {
        aa_pos_text(s->lat, s->lon, o[1].value, n);
        aa_grid(s->lat, s->lon, o[2].value, n);
        if (fix) {
            uint32_t m; uint16_t d; char t[12];
            aa_dist_brg(my_lat, my_lon, s->lat, s->lon, &m, &d);
            aa_dist_text(m, t, sizeof t);
            snprintf(o[3].value, n, "%s at %03u (%s)", t, (unsigned)d, aa_compass(d));
        } else snprintf(o[3].value, n, "no GPS fix here");
        aa_symbol_text(s->table, s->code, o[5].value, n);
    } else {
        snprintf(o[1].value, n, "none heard");
        snprintf(o[2].value, n, "-");
        snprintf(o[3].value, n, "-");
        snprintf(o[5].value, n, "-");
    }
    put(o[4].value, n, s->path[0] ? s->path : "direct");
    char t[8];
    aa_age_text(now - s->heard, t, sizeof t);
    snprintf(o[6].value, n, strcmp(t, "now") ? "%s ago" : "%s", t);
    put(o[7].value, n, s->comment[0] ? s->comment : "-");
    return AA_DETAIL_ROWS;
}

void aa_beacon_text(unsigned minutes, int sent, uint32_t ago_s, char *out, size_t n)
{
    char t[8];
    if (!minutes) { snprintf(out, n, "Beacon off"); return; }
    if (!sent) { snprintf(out, n, "Beacon %u min, none sent yet", minutes); return; }
    aa_age_text(ago_s, t, sizeof t);
    snprintf(out, n, strcmp(t, "now") ? "Beacon %u min, last %s ago" : "Beacon %u min, last %s", minutes, t);
}
