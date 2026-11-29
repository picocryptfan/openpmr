/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: APRS (aprs.h).
 */
#include <string.h>
#include "aprs.h"

static void copy(char *dst, size_t cap, const char *s, size_t n)
{
    if (n >= cap) n = cap - 1u;
    memcpy(dst, s, n);
    dst[n] = 0;
}

/* DDMM.hh or DDDMM.hh from micro-degrees, rounded to 1/100 minute */
static void put_dm(char *o, uint32_t ud, unsigned dd)
{
    uint32_t deg = ud / 1000000u;
    uint32_t hm = (uint32_t)(((uint64_t)(ud % 1000000u) * 6000u + 500000u) / 1000000u);
    if (hm >= 6000u) { deg++; hm -= 6000u; }
    size_t k = 0;
    if (dd == 3u) o[k++] = (char)('0' + deg / 100u);
    o[k++] = (char)('0' + deg / 10u % 10u);
    o[k++] = (char)('0' + deg % 10u);
    o[k++] = (char)('0' + hm / 1000u);
    o[k++] = (char)('0' + hm / 100u % 10u);
    o[k++] = '.';
    o[k++] = (char)('0' + hm / 10u % 10u);
    o[k++] = (char)('0' + hm % 10u);
}

static bool get_dm(const uint8_t *s, unsigned dd, uint32_t *ud)
{
    uint32_t v[7];
    unsigned n = dd + 4u;                               /* digits, with the '.' after the minutes */
    for (unsigned i = 0, j = 0; i <= n; i++) {
        if (i == dd + 2u) { if (s[i] != '.') return false; continue; }
        uint8_t c = s[i];
        if (c == ' ') c = '0';                          /* position ambiguity */
        if (c < '0' || c > '9') return false;
        v[j++] = (uint32_t)(c - '0');
    }
    uint32_t deg = dd == 3u ? v[0] * 100u + v[1] * 10u + v[2] : v[0] * 10u + v[1];
    const uint32_t *m = v + dd;
    uint32_t hm = m[0] * 1000u + m[1] * 100u + m[2] * 10u + m[3];
    if (hm >= 6000u) return false;
    *ud = deg * 1000000u + (uint32_t)(((uint64_t)hm * 1000000u + 3000u) / 6000u);
    return true;
}

static bool table_ok(char t, bool compressed)
{
    return t == '/' || t == '\\' || (t >= 'A' && t <= 'Z') ||
           (compressed ? (t >= 'a' && t <= 'j') : (t >= '0' && t <= '9'));
}

static void put91(char *o, uint32_t v)
{
    for (int i = 3; i >= 0; i--) { o[i] = (char)(33 + v % 91u); v /= 91u; }
}

static bool get91(const uint8_t *s, uint32_t *v)
{
    *v = 0;
    for (int i = 0; i < 4; i++) {
        if (s[i] < 33 || s[i] > 123) return false;
        *v = *v * 91u + (uint32_t)(s[i] - 33);
    }
    return true;
}

size_t aprs_pos_build(const struct aprs_pos *p, char *out, size_t max)
{
    if (p->lat > 90000000 || p->lat < -90000000 || p->lon > 180000000 || p->lon < -180000000 ||
        p->code < 33 || p->code > 126 || !table_ok(p->table, p->compressed)) return 0;
    size_t cl = strlen(p->comment);
    if (cl > APRS_COMMENT_MAX) cl = APRS_COMMENT_MAX;
    size_t need = (p->compressed ? 14u : 20u) + cl;
    if (need + 1u > max) return 0;
    size_t k = 0;
    out[k++] = p->messaging ? '=' : '!';
    if (p->compressed) {
        int64_t y = ((int64_t)(90000000 - p->lat) * 380926 + 500000) / 1000000;
        int64_t x = ((int64_t)(180000000 + p->lon) * 190463 + 500000) / 1000000;
        if (y > 68574960) y = 68574960;
        if (x > 68574960) x = 68574960;
        out[k++] = p->table;
        put91(out + k, (uint32_t)y); k += 4;
        put91(out + k, (uint32_t)x); k += 4;
        out[k++] = p->code;
        out[k++] = ' '; out[k++] = 's'; out[k++] = 'T';     /* no course, speed or range */
    } else {
        put_dm(out + k, (uint32_t)(p->lat < 0 ? -p->lat : p->lat), 2u); k += 7;
        out[k++] = p->lat < 0 ? 'S' : 'N';
        out[k++] = p->table;
        put_dm(out + k, (uint32_t)(p->lon < 0 ? -p->lon : p->lon), 3u); k += 8;
        out[k++] = p->lon < 0 ? 'W' : 'E';
        out[k++] = p->code;
    }
    memcpy(out + k, p->comment, cl);
    k += cl;
    out[k] = 0;
    return k;
}

bool aprs_pos_parse(const uint8_t *info, size_t n, struct aprs_pos *p)
{
    memset(p, 0, sizeof *p);
    if (n < 1) return false;
    size_t k;
    switch (info[0]) {
    case '!': k = 1; break;
    case '=': k = 1; p->messaging = true; break;
    case '/': k = 8; break;                             /* a 7-character time stamp first */
    case '@': k = 8; p->messaging = true; break;
    default: return false;
    }
    if (k >= n) return false;
    const uint8_t *s = info + k;
    size_t left = n - k, used;
    if ((s[0] >= '0' && s[0] <= '9') || s[0] == ' ') {
        if (left < 19u) return false;
        uint32_t la, lo;
        if (!get_dm(s, 2u, &la) || !get_dm(s + 9, 3u, &lo)) return false;
        if ((s[7] != 'N' && s[7] != 'S') || (s[17] != 'E' && s[17] != 'W')) return false;
        if (la > 90000000u || lo > 180000000u || !table_ok((char)s[8], false)) return false;
        p->lat = s[7] == 'S' ? -(int32_t)la : (int32_t)la;
        p->lon = s[17] == 'W' ? -(int32_t)lo : (int32_t)lo;
        p->table = (char)s[8];
        p->code = (char)s[18];
        used = 19u;
    } else {
        if (left < 13u || !table_ok((char)s[0], true)) return false;
        uint32_t y, x;
        if (!get91(s + 1, &y) || !get91(s + 5, &x)) return false;
        p->lat = (int32_t)(90000000 - ((int64_t)y * 1000000 + 190463) / 380926);
        p->lon = (int32_t)(((int64_t)x * 1000000 + 95231) / 190463 - 180000000);
        p->table = (char)s[0];
        p->code = (char)s[9];
        p->compressed = true;
        used = 13u;
    }
    if (p->code < 33 || p->code > 126) return false;
    copy(p->comment, sizeof p->comment, (const char *)s + used, left - used);
    return true;
}

static bool id_ok(const char *s, size_t n)
{
    if (n < 1 || n > APRS_ID_MAX) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return false;
    }
    return true;
}

size_t aprs_msg_build(const struct aprs_msg *m, char *out, size_t max)
{
    size_t al = strlen(m->to), tl = strlen(m->text), il = strlen(m->id);
    if (al < 1 || al > APRS_ADDR_MAX || tl > APRS_TEXT_MAX) return 0;
    if ((m->kind != APRS_MSG_TEXT || il) && !id_ok(m->id, il)) return 0;
    for (size_t i = 0; i < tl; i++) {
        char c = m->text[i];
        if (c < 32 || c > 126 || c == '|' || c == '~' || c == '{') return 0;
    }
    size_t body = m->kind == APRS_MSG_TEXT ? tl + (il ? il + 1u : 0u) : 3u + il;
    if (11u + body + 1u > max) return 0;
    size_t k = 0;
    out[k++] = ':';
    memcpy(out + k, m->to, al);
    memset(out + k + al, ' ', APRS_ADDR_MAX - al);
    k += APRS_ADDR_MAX;
    out[k++] = ':';
    if (m->kind == APRS_MSG_TEXT) {
        memcpy(out + k, m->text, tl); k += tl;
        if (il) { out[k++] = '{'; memcpy(out + k, m->id, il); k += il; }
    } else {
        memcpy(out + k, m->kind == APRS_MSG_ACK ? "ack" : "rej", 3); k += 3;
        memcpy(out + k, m->id, il); k += il;
    }
    out[k] = 0;
    return k;
}

bool aprs_msg_parse(const uint8_t *info, size_t n, struct aprs_msg *m)
{
    memset(m, 0, sizeof *m);
    if (n < 11u || info[0] != ':' || info[10] != ':') return false;
    size_t al = APRS_ADDR_MAX;
    while (al && info[al] == ' ') al--;
    if (al == 0) return false;
    copy(m->to, sizeof m->to, (const char *)info + 1, al);
    const char *b = (const char *)info + 11;
    size_t bl = n - 11u;
    while (bl && (b[bl - 1] == '\r' || b[bl - 1] == '\n')) bl--;
    if (bl > 3u && (memcmp(b, "ack", 3) == 0 || memcmp(b, "rej", 3) == 0) && id_ok(b + 3, bl - 3u)) {
        m->kind = b[0] == 'a' ? APRS_MSG_ACK : APRS_MSG_REJ;
        copy(m->id, sizeof m->id, b + 3, bl - 3u);
        return true;
    }
    m->kind = APRS_MSG_TEXT;
    size_t tl = bl;
    for (size_t i = bl; i > 0; i--) {
        if (b[i - 1] != '{') continue;
        size_t e = i;
        while (e < bl && b[e] != '}' && e - i < APRS_ID_MAX) e++;
        if (id_ok(b + i, e - i)) copy(m->id, sizeof m->id, b + i, e - i);
        tl = i - 1u;
        break;
    }
    copy(m->text, sizeof m->text, b, tl);
    return true;
}

void aprs_msg_next_id(uint32_t *counter, char id[APRS_ID_MAX + 1])
{
    *counter = *counter % 99999u + 1u;
    uint32_t v = *counter;
    char t[6];
    size_t n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    for (size_t i = 0; i < n; i++) id[i] = t[n - 1u - i];
    id[n] = 0;
}

void aprs_list_init(struct aprs_list *l)
{
    memset(l, 0, sizeof *l);
}

const struct aprs_station *aprs_list_find(const struct aprs_list *l, const char *call)
{
    for (size_t i = 0; i < APRS_STATIONS; i++)
        if (l->st[i].used && strcmp(l->st[i].call, call) == 0) return &l->st[i];
    return NULL;
}

size_t aprs_list_count(const struct aprs_list *l)
{
    size_t n = 0;
    for (size_t i = 0; i < APRS_STATIONS; i++) n += l->st[i].used;
    return n;
}

struct aprs_station *aprs_list_heard(struct aprs_list *l, const char *call, const struct aprs_pos *p,
                                     const char *path, uint32_t now)
{
    struct aprs_station *s = (struct aprs_station *)aprs_list_find(l, call), *old = NULL;
    for (size_t i = 0; !s && i < APRS_STATIONS; i++) {
        if (!l->st[i].used) { s = &l->st[i]; break; }
        if (!old || (int32_t)(l->st[i].heard - old->heard) < 0) old = &l->st[i];
    }
    if (!s) s = old;                                    /* full: the one heard longest ago goes */
    if (!s->used || strcmp(s->call, call) != 0) {
        memset(s, 0, sizeof *s);
        copy(s->call, sizeof s->call, call, strlen(call));
        s->used = true;
    }
    s->heard = now;
    copy(s->path, sizeof s->path, path ? path : "", path ? strlen(path) : 0);
    if (p) { s->lat = p->lat; s->lon = p->lon; s->table = p->table; s->code = p->code; s->has_pos = true; }
    return s;
}

size_t aprs_frame(const char *mycall, const char *path, const char *info, uint8_t *out, size_t max)
{
    struct ax25_frame f;
    if (!ax25_ui(&f, APRS_TOCALL, mycall, path, (const uint8_t *)info, strlen(info))) return 0;
    return ax25_encode(&f, out, max);
}

enum aprs_kind aprs_rx(struct aprs_list *l, const struct ax25_frame *f, uint32_t now,
                       struct aprs_pos *pos, struct aprs_msg *msg)
{
    if ((f->control & 0xEFu) != AX25_CTL_UI || !f->has_pid || f->pid != AX25_PID_NONE || f->info_len < 1)
        return APRS_NONE;
    char call[APRS_CALL_MAX + 1], path[APRS_PATH_MAX];
    ax25_addr_format(&f->src, call, sizeof call);
    ax25_path_format(f, path, sizeof path);
    if (aprs_pos_parse(f->info, f->info_len, pos)) {
        aprs_list_heard(l, call, pos, path, now);
        return APRS_POSITION;
    }
    aprs_list_heard(l, call, NULL, path, now);
    if (aprs_msg_parse(f->info, f->info_len, msg)) return APRS_MESSAGE;
    return APRS_OTHER;
}

void aprs_beacon_set(struct aprs_beacon *b, uint32_t interval_s, uint32_t now)
{
    b->interval_s = interval_s;
    b->next_s = now;                                    /* the first one goes at once */
}

bool aprs_beacon_due(struct aprs_beacon *b, uint32_t now)
{
    if (!b->interval_s || (int32_t)(now - b->next_s) < 0) return false;
    b->next_s = now + b->interval_s;
    return true;
}
