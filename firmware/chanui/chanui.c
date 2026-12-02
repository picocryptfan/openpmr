/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: channel mode on the radio. See chanui.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "chanui.h"
#include <stdio.h>
#include <string.h>
#include "memmap.h"
#include "oproto.h"

static const char name_set[] = CHANUI_NAME_CHARS;
#define NAME_SET_N ((int)sizeof name_set - 1)

/* Common repeater and split offsets, Hz: a turn moves to the next one past the current. */
static const int32_t offsets[] = { -7600000, -5000000, -1600000, -1000000, -600000, -500000, -100000, 0,
                                   100000, 500000, 600000, 1000000, 1600000, 5000000, 7600000 };
#define OFFSETS ((int)(sizeof offsets / sizeof offsets[0]))

static int wrap(int v, int m) { return ((v % m) + m) % m; }

bool chanui_in_use(uint16_t idx)
{
    const chan_record_t *r = chan_get(idx);
    return r && r->rx_hz != 0 && r->rx_hz != 0xFFFFFFFFu;
}

int chanui_next(uint16_t from, int dir, uint16_t count)
{
    if (!count) return -1;
    for (int i = 1; i <= count; i++) {
        const int j = wrap((int)from + (dir < 0 ? -i : i), count);
        if (chanui_in_use((uint16_t)j)) return j;
    }
    return -1;
}

bool chanui_scan_mem(void *ctx, uint16_t idx, struct scan_target *t)
{
    (void)ctx;
    if (!chanui_in_use(idx)) return false;
    const chan_record_t *r = chan_get(idx);
    if (r->flags & CHAN_FLAG_SKIP) return false;
    t->hz = r->rx_hz;
    t->mode = r->rx_mode;
    return true;
}

bool chanui_carrier(bool fm, bool squelched, uint32_t s_units, uint8_t level)
{
    return fm ? !squelched : s_units >= level;
}

/* ---- the name entry -------------------------------------------------------------- */
void chanui_name_start(struct chanui_name *n, const char *name, bool keep)
{
    memset(n, 0, sizeof *n);
    if (keep && name) {
        for (unsigned i = 0; i < CHAN_NAME_LEN && name[i] >= 0x20 && name[i] < 0x7F; i++)
            n->c[n->len++] = name[i];
        while (n->len && n->c[n->len - 1] == ' ') n->c[--n->len] = 0;
    }
    n->cur = n->len < CHAN_NAME_LEN ? n->len : CHAN_NAME_LEN - 1;
}

void chanui_name_turn(struct chanui_name *n, int delta)
{
    if (n->cur >= n->len) { n->c[n->cur] = ' '; n->len = (uint8_t)(n->cur + 1); }
    const char *p = strchr(name_set, n->c[n->cur]);
    const int at = p && *p ? (int)(p - name_set) : 0;
    n->c[n->cur] = name_set[wrap(at + delta, NAME_SET_N)];
}

void chanui_name_move(struct chanui_name *n, int dir)
{
    if (dir > 0 && n->cur < n->len && n->cur < CHAN_NAME_LEN - 1) n->cur++;
    else if (dir < 0 && n->cur > 0) n->cur--;
}

void chanui_name_done(const struct chanui_name *n, char out[CHAN_NAME_LEN])
{
    memset(out, 0, CHAN_NAME_LEN);
    unsigned len = n->len;
    while (len && n->c[len - 1] == ' ') len--;
    memcpy(out, n->c, len);
}

/* ---- the store ---------------------------------------------------------------------- */
int chanui_store_vfo(uint16_t idx, const struct chanui_vfo *v, const char name[CHAN_NAME_LEN])
{
    const chan_record_t *old = chan_get(idx);
    if (!old || !v->rx_hz) return -1;
    chan_record_t r = *old;
    const bool was = chanui_in_use(idx);
    r._pre[0x26] = 0;                                /* an analogue channel: the name is a name */
    r.rx_hz = v->rx_hz;
    r.tx_hz = v->tx_hz ? v->tx_hz : v->rx_hz;
    r.rx_mode = r.tx_mode = v->mode;
    r.tx_ctcss = v->tx_tone;
    r.rx_ctcss = v->rx_tone;
    if (!was) r.flags &= ~CHAN_FLAG_SKIP;
    memcpy(r.name, name, CHAN_NAME_LEN);
    return chan_write_record(idx, &r);
}

uint8_t chanui_ext_power(uint16_t idx)
{
    uint8_t e[CHAN_EXT_SIZE];
    if (chan_get_ext(idx, e) != 0 || e[0] != CHANUI_EXT_VERSION) return 0;
    return e[CHANUI_EXT_POWER] <= CHANUI_POWERS ? e[CHANUI_EXT_POWER] : 0;
}

static void ext_read(uint16_t idx, uint8_t e[CHAN_EXT_SIZE])
{
    if (chan_get_ext(idx, e) != 0 || e[0] != CHANUI_EXT_VERSION) {
        memset(e, 0, CHAN_EXT_SIZE);
        e[0] = CHANUI_EXT_VERSION;
    }
}

int chanui_edit(uint16_t idx, uint8_t item, int delta)
{
    if (!chanui_in_use(idx)) return -1;
    chan_record_t r = *chan_get(idx);
    uint8_t e[CHAN_EXT_SIZE];
    ext_read(idx, e);
    switch (item) {
    case CUI_I_TXTONE: r.tx_ctcss = (uint32_t)wrap((int)r.tx_ctcss + delta, MEMMAP_TONES + 1); break;
    case CUI_I_RXTONE: r.rx_ctcss = (uint32_t)wrap((int)r.rx_ctcss + delta, MEMMAP_TONES + 1); break;
    case CUI_I_SKIP:   r.flags ^= CHAN_FLAG_SKIP; break;
    case CUI_I_OFFSET: {
        int64_t off = (int64_t)r.tx_hz - r.rx_hz;
        for (int k = 0; k < (delta < 0 ? -delta : delta); k++) {
            int i = delta > 0 ? 0 : OFFSETS - 1;
            if (delta > 0) while (i < OFFSETS && offsets[i] <= off) i++;
            else           while (i >= 0 && offsets[i] >= off) i--;
            if (i < 0 || i >= OFFSETS) break;
            off = offsets[i];
        }
        const int64_t tx = (int64_t)r.rx_hz + off;
        if (tx <= 0 || tx > 0xFFFFFFFFll) return -1;
        r.tx_hz = (uint32_t)tx;
        break;
    }
    case CUI_I_DCS: {
        const int n = (int)OPROTO_DCS_CODES;
        int v = e[CHANUI_EXT_DCS] ? e[CHANUI_EXT_DCS] + ((e[CHANUI_EXT_DCS_INV] & 1) ? n : 0) : 0;
        v = wrap(v + delta, 2 * n + 1);
        e[CHANUI_EXT_DCS] = (uint8_t)(v ? (v - 1) % n + 1 : 0);
        e[CHANUI_EXT_DCS_INV] = (uint8_t)(v > n);
        return chan_set_ext(idx, e);
    }
    case CUI_I_POWER:
        e[CHANUI_EXT_POWER] = (uint8_t)wrap(e[CHANUI_EXT_POWER] + delta, CHANUI_POWERS + 1);
        return chan_set_ext(idx, e);
    default:
        return 0;
    }
    return chan_write_record(idx, &r);
}

/* ---- the keys ------------------------------------------------------------------------ */
void chanui_init(struct chanui *u, uint16_t count)
{
    memset(u, 0, sizeof *u);
    u->count = count;
    u->scan_dir = 1;
}

void chanui_set_vfo(struct chanui *u, const struct chanui_vfo *v) { u->vfo = *v; }

bool chanui_owns_keys(const struct chanui *u) { return u->state != CUI_VFO || u->scanning; }

void chanui_scan_state(struct chanui *u, bool scanning, uint8_t stop, uint16_t mem)
{
    u->scanning = scanning;
    u->last_stop = stop;
    if (mem != SCAN_NO_MEM && mem < u->count) u->cur = mem;
}

static enum chanui_act step(struct chanui *u, int delta)
{
    for (int k = 0; k < (delta < 0 ? -delta : delta); k++) {
        const int n = chanui_next(u->cur, delta, u->count);
        if (n < 0) { u->state = CUI_VFO; return CUI_A_LEAVE; }
        u->cur = (uint16_t)n;
    }
    return CUI_A_RECALL;
}

static enum chanui_act name_finish(struct chanui *u)
{
    char nm[CHAN_NAME_LEN];
    chanui_name_done(&u->name, nm);
    int e;
    if (u->renaming) {
        chan_record_t r = *chan_get(u->cur);
        memcpy(r.name, nm, CHAN_NAME_LEN);
        e = chan_write_record(u->cur, &r);
        u->state = CUI_MENU;
        return e ? CUI_A_REFUSED : CUI_A_DRAW;
    }
    e = chanui_store_vfo(u->pick, &u->vfo, nm);
    u->state = CUI_CHAN;
    if (e) return CUI_A_REFUSED;
    u->cur = u->pick;
    return CUI_A_RECALL;
}

static enum chanui_act edit(struct chanui *u, int delta)
{
    return chanui_edit(u->cur, u->item, delta) ? CUI_A_REFUSED : CUI_A_RECALL;
}

enum chanui_act chanui_key(struct chanui *u, uint8_t key)
{
    if (u->scanning) {
        if (key != CUI_K_LEFT && key != CUI_K_RIGHT)
            return CUI_A_SCAN_STOP;   /* and only that */
        u->scan_dir = key == CUI_K_RIGHT ? 1 : -1;
        return key == CUI_K_RIGHT ? CUI_A_SCAN_UP : CUI_A_SCAN_DOWN;
    }
    u->last_stop = SCAN_STOP_NONE;
    const int ud = key == CUI_K_UP || key == CUI_K_UP_LONG ? 1 : key == CUI_K_DOWN || key == CUI_K_DOWN_LONG ? -1 : 0;
    const int lr = key == CUI_K_RIGHT_LONG ? 1 : key == CUI_K_LEFT_LONG ? -1 : 0;
    switch (u->state) {
    case CUI_VFO:
        if (key == CUI_K_AF_LONG) {
            const int n = chanui_in_use(u->cur) ? u->cur : chanui_next(u->cur, 1, u->count);
            if (n < 0) return CUI_A_EMPTY;
            u->cur = (uint16_t)n;
            u->state = CUI_CHAN;
            return CUI_A_ENTER;
        }
        if (lr) { u->scan_dir = (int8_t)lr; return CUI_A_SCAN_BAND; }
        return CUI_A_NONE;
    case CUI_CHAN:
        if (key == CUI_K_AF_LONG) { u->state = CUI_VFO; return CUI_A_LEAVE; }
        if (ud) return step(u, ud);
        if (key == CUI_K_MENU) { u->state = CUI_MENU; u->item = 0; return CUI_A_DRAW; }
        if (key == CUI_K_LEFT || key == CUI_K_RIGHT) { u->state = CUI_PICK; u->pick = u->cur; return CUI_A_DRAW; }
        if (lr) { u->scan_dir = (int8_t)lr; return CUI_A_SCAN_MEM; }
        return CUI_A_NONE;
    case CUI_PICK:
        if (ud) return chanui_turn(u, ud);
        if (key == CUI_K_MENU) {
            u->state = CUI_NAME;
            u->renaming = 0;
            chanui_name_start(&u->name, chanui_in_use(u->pick) ? chan_get(u->pick)->name : NULL, true);
            return CUI_A_DRAW;
        }
        if (key == CUI_K_AF_LONG || key == CUI_K_LEFT) { u->state = CUI_CHAN; return CUI_A_DRAW; }
        return CUI_A_NONE;
    case CUI_NAME:
        if (ud) return chanui_turn(u, ud);
        if (key == CUI_K_LEFT || key == CUI_K_RIGHT) { chanui_name_move(&u->name, key == CUI_K_RIGHT ? 1 : -1); return CUI_A_DRAW; }
        if (key == CUI_K_LEFT_LONG) { chanui_name_start(&u->name, NULL, false); return CUI_A_DRAW; }
        if (key == CUI_K_RIGHT_LONG) {          /* keep: back to the name as stored */
            const uint16_t i = u->renaming ? u->cur : u->pick;
            chanui_name_start(&u->name, chanui_in_use(i) ? chan_get(i)->name : NULL, true);
            return CUI_A_DRAW;
        }
        if (key == CUI_K_MENU) return name_finish(u);
        if (key == CUI_K_AF_LONG) { u->state = u->renaming ? CUI_MENU : CUI_CHAN; return CUI_A_DRAW; }
        return CUI_A_NONE;
    case CUI_MENU:
        if (ud) return chanui_turn(u, ud);
        if (key == CUI_K_MENU) {
            if (u->item == CUI_I_NAME) {
                u->state = CUI_NAME;
                u->renaming = 1;
                chanui_name_start(&u->name, chan_get(u->cur)->name, true);
            } else {
                u->state = u->item == CUI_I_CLEAR ? CUI_CONFIRM : CUI_EDIT;
            }
            return CUI_A_DRAW;
        }
        if (key == CUI_K_LEFT || key == CUI_K_AF_LONG) { u->state = CUI_CHAN; return CUI_A_DRAW; }
        return CUI_A_NONE;
    case CUI_EDIT:
        if (ud) return edit(u, ud);
        if (key == CUI_K_MENU || key == CUI_K_LEFT) { u->state = CUI_MENU; return CUI_A_DRAW; }
        if (key == CUI_K_AF_LONG) { u->state = CUI_CHAN; return CUI_A_DRAW; }
        return CUI_A_NONE;
    case CUI_CONFIRM:
        if (key == CUI_K_MENU) {
            chan_record_t r = *chan_get(u->cur);
            r.rx_hz = r.tx_hz = 0;
            memset(r.name, 0, CHAN_NAME_LEN);
            r.flags &= ~CHAN_FLAG_SKIP;
            if (chan_write_record(u->cur, &r)) { u->state = CUI_MENU; return CUI_A_REFUSED; }
            const int n = chanui_next(u->cur, 1, u->count);
            if (n < 0) { u->state = CUI_VFO; return CUI_A_LEAVE; }
            u->cur = (uint16_t)n;
            u->state = CUI_CHAN;
            return CUI_A_RECALL;
        }
        u->state = CUI_MENU;
        return CUI_A_DRAW;
    }
    return CUI_A_NONE;
}

enum chanui_act chanui_turn(struct chanui *u, int delta)
{
    if (!delta) return CUI_A_NONE;
    if (u->scanning) return CUI_A_SCAN_STOP;   /* a knob turn stops a scan */
    switch (u->state) {
    case CUI_CHAN: u->last_stop = SCAN_STOP_NONE; return step(u, delta);
    case CUI_PICK: u->pick = (uint16_t)wrap(u->pick + delta, u->count); return CUI_A_DRAW;
    case CUI_NAME: chanui_name_turn(&u->name, delta); return CUI_A_DRAW;
    case CUI_MENU: u->item = (uint8_t)wrap(u->item + delta, CUI_ITEMS); return CUI_A_DRAW;
    case CUI_EDIT: return edit(u, delta);
    default:       return CUI_A_NONE;
    }
}

/* ---- the screen ------------------------------------------------------------------------ */
static const char *const item_names[CUI_ITEMS] = { "TX tone", "RX tone", "DCS", "Offset", "Power", "Skip",
                                                    "Name", "Clear" };
static const char *const power_names[CHANUI_POWERS + 1] = { "as VFO", "min", "low", "medium", "high", "full" };
static const char *const stop_names[] = { "", "key", "PTT", "signal", "no channels" };

static void tone_text(char *b, size_t n, uint32_t idx)
{
    const uint16_t d = memmap_tone_dhz(idx);
    if (!d) snprintf(b, n, "off");
    else snprintf(b, n, "%u.%u Hz", d / 10u, d % 10u);
}

static void value_text(uint16_t idx, uint8_t item, char *b, size_t n)
{
    const chan_record_t *r = chan_get(idx);
    uint8_t e[CHAN_EXT_SIZE];
    ext_read(idx, e);
    const int64_t off = (int64_t)r->tx_hz - r->rx_hz;
    b[0] = 0;
    switch (item) {
    case CUI_I_TXTONE: tone_text(b, n, r->tx_ctcss); break;
    case CUI_I_RXTONE: tone_text(b, n, r->rx_ctcss); break;
    case CUI_I_DCS:
        if (!e[CHANUI_EXT_DCS] || e[CHANUI_EXT_DCS] > OPROTO_DCS_CODES) snprintf(b, n, "off");
        else snprintf(b, n, "D%03o%c", oproto_dcs[e[CHANUI_EXT_DCS] - 1], (e[CHANUI_EXT_DCS_INV] & 1) ? 'I' : 'N');
        break;
    case CUI_I_OFFSET:
        if (off % 1000) snprintf(b, n, "%+lld Hz", (long long)off);
        else snprintf(b, n, "%+lld kHz", (long long)(off / 1000));
        break;
    case CUI_I_POWER: snprintf(b, n, "%s", power_names[e[CHANUI_EXT_POWER] <= CHANUI_POWERS ? e[CHANUI_EXT_POWER] : 0]); break;
    case CUI_I_SKIP:  snprintf(b, n, "%s", (r->flags & CHAN_FLAG_SKIP) ? "yes" : "no"); break;
    case CUI_I_NAME:  snprintf(b, n, "%.12s", r->name); break;
    default: break;
    }
}

static void name_of(uint16_t idx, char out[CHAN_NAME_LEN + 1])
{
    const chan_record_t *r = chan_get(idx);
    memset(out, 0, CHAN_NAME_LEN + 1);
    if (r && chanui_in_use(idx) && !r->_pre[0x26])
        for (unsigned i = 0; i < CHAN_NAME_LEN && r->name[i] >= 0x20 && r->name[i] < 0x7F; i++) out[i] = r->name[i];
}

uint8_t chanui_text(const struct chanui *u, char label[9], char line[CHANUI_LINE + 1], int *cursor)
{
    char t[96], v[32], nm[CHAN_NAME_LEN + 1];
    uint8_t colour = CUI_C_NORMAL;
    const uint16_t shown = u->state == CUI_PICK || (u->state == CUI_NAME && !u->renaming) ? u->pick : u->cur;
    *cursor = -1;
    t[0] = 0;
    snprintf(v, sizeof v, "CH%03u", (unsigned)(shown + 1u) % 10000u);
    memcpy(label, v, 8);
    label[8] = 0;
    const char *stop = u->last_stop < sizeof stop_names / sizeof stop_names[0] ? stop_names[u->last_stop] : "";
    switch (u->state) {
    case CUI_VFO:
        label[0] = 0;
        if (u->scanning) { snprintf(t, sizeof t, "SCAN band %s", u->scan_dir > 0 ? "up" : "down"); colour = CUI_C_SCAN; }
        else if (*stop) snprintf(t, sizeof t, "Scan stopped: %s", stop);
        break;
    case CUI_CHAN: {
        const chan_record_t *r = chan_get(u->cur);
        uint8_t e[CHAN_EXT_SIZE];
        ext_read(u->cur, e);
        name_of(u->cur, nm);
        snprintf(t, sizeof t, "%s%-12s%s%s%s%s%s%s%s", u->scanning ? "SCAN " : "", nm,
                 r->tx_hz && r->tx_hz != r->rx_hz ? " SPL" : "", r->tx_ctcss || r->rx_ctcss ? " TON" : "",
                 e[CHANUI_EXT_DCS] ? " DCS" : "", (r->flags & CHAN_FLAG_SKIP) ? " SKP" : "",
                 r->_pre[0x26] ? " DMR" : "", *stop ? " stop: " : "", stop);
        if (u->scanning) colour = CUI_C_SCAN;
        break;
    }
    case CUI_PICK:
        name_of(u->pick, nm);
        snprintf(t, sizeof t, "Store VFO here? %s", chanui_in_use(u->pick) ? nm : "(empty)");
        if (chanui_in_use(u->pick) && !nm[0]) snprintf(t, sizeof t, "Store VFO here? (in use)");
        colour = CUI_C_PICK;
        break;
    case CUI_NAME:
        snprintf(t, sizeof t, "Name: %-12s MENU done", u->name.c);
        for (unsigned i = 6; i < 18; i++) if (t[i] == ' ') t[i] = '_';
        *cursor = 6 + u->name.cur;
        break;
    case CUI_MENU: case CUI_EDIT:
        value_text(u->cur, u->item, v, sizeof v);
        snprintf(t, sizeof t, "%s %-8s %s", u->state == CUI_EDIT ? "Edit" : "Menu", item_names[u->item], v);
        break;
    case CUI_CONFIRM:
        snprintf(t, sizeof t, "Clear %s? MENU yes, other key no", label);
        break;
    }
    t[CHANUI_LINE] = 0;
    memcpy(line, t, CHANUI_LINE + 1);
    return colour;
}
