/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: channel mode on the radio. See chanui.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "chanui.h"
#include <stdio.h>
#include <string.h>
#include "memmap.h"
#include "keys.h"
#include "oproto.h"
#include "cat_proto.h"
#include "worldchan.h"

static void ext_read(uint16_t idx, uint8_t e[CHAN_EXT_SIZE]);
static void name_of(uint16_t idx, char out[CHAN_NAME_LEN + 1]);

static const char name_set[] = CHANUI_NAME_CHARS;
#define NAME_SET_N ((int)sizeof name_set - 1)

/* Common repeater and split offsets, Hz: a turn moves to the next one past the current. */
static const int32_t offsets[] = { -7600000, -5000000, -1600000, -1000000, -600000, -500000, -100000, 0,
                                   100000, 500000, 600000, 1000000, 1600000, 5000000, 7600000 };
#define OFFSETS ((int)(sizeof offsets / sizeof offsets[0]))

static int wrap(int v, int m) { return ((v % m) + m) % m; }

bool chanui_in_use(uint16_t idx)
{
    if (idx >= CHAN_COUNT) return false;   /* chan_get gives channel 1000 for these; built-in ones: chanui_usable */
    const chan_record_t *r = chan_get(idx);
    return r && r->rx_hz != 0 && r->rx_hz != 0xFFFFFFFFu;
}

bool chanui_usable(uint16_t idx) { return wc_is(idx) ? wc_has(idx) : chanui_in_use(idx); }

int chanui_next(uint16_t from, int dir, uint16_t count)
{
    if (wc_is(from)) return wc_has(from) ? wc_step(from, dir < 0 ? -1 : 1) : -1;   /* its own list */
    if (!count) return -1;
    for (int i = 1; i <= count; i++) {
        const int j = wrap((int)from + (dir < 0 ? -i : i), count);
        if (chanui_in_use((uint16_t)j)) return j;
    }
    return -1;
}

bool chanui_scan_mem(void *ctx, uint16_t idx, struct scan_target *t)
{
    const struct chanui_range *g = ctx;           /* SET's two channels, or NULL: all */
    if (g && (idx < g->lo || idx > g->hi)) return false;
    if (!chanui_usable(idx)) return false;
    const chan_record_t *r = wc_get(idx);
    if (r->flags & CHAN_FLAG_SKIP) return false;       /* a built-in list's data channels have it too */
    t->hz = r->rx_hz;
    t->mode = r->rx_mode;
    return true;
}

bool chanui_carrier(bool fm, bool squelched, uint32_t s_units, uint8_t level)
{
    return fm ? !squelched : s_units >= level;
}

bool chanui_scan_signal(bool fm, bool squelched, bool sql_off, uint32_t s_count, uint8_t level)
{
    /* sm.s_count counts half S units from S0.5 (the meter's label is (count + 1) / 2): S5 at 9, as shown.
     * FM with the squelch off is never squelched, so the S level decides there too. */
    return chanui_carrier(fm && !sql_off, squelched, (s_count + 1u) / 2u, level);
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

static bool is_watts(uint8_t b) { return (b & CHANUI_WATTS_BIT) != 0u && (b & 0x7Fu) < CHANUI_WATTS_N; }

/* ---- the levels saved with a channel (M16) --------------------------------------------- */
/* what the stock adds to a level to keep it in a byte: AGC threshold -20.., the compressor -1.., bass and treble -20.. */
static const int8_t lv_add[CUI_LV_N] = { [CUI_LV_THRESH] = 20, [CUI_LV_COMP] = 1, [CUI_LV_BASS] = 20, [CUI_LV_TREBLE] = 20 };

__attribute__((weak)) bool chanui_levels_now(int16_t lv[CUI_LV_N]) { (void)lv; return false; }

bool chanui_levels(uint16_t idx, int16_t lv[CUI_LV_N])
{
    if (!chanui_in_use(idx)) return false;
    const chan_record_t *r = chan_get(idx);
    if (!(r->flags & CHAN_FLAG_LEVELS)) return false;
    for (unsigned i = 0; i < CUI_LV_N; i++) lv[i] = (int16_t)(r->levels[i] - lv_add[i]);
    return true;
}

bool chanui_levels_next(struct chanui_lv_own *s, uint16_t idx, bool on, const int16_t now[CUI_LV_N], int16_t set[CUI_LV_N])
{
    if (on && idx != CHANUI_ON_NONE && chanui_levels(idx, set)) {
        if (!s->in) memcpy(s->own, now, sizeof s->own);
        s->in = true;
        return true;
    }
    if (!s->in) return false;
    s->in = false;
    memcpy(set, s->own, sizeof s->own);
    return true;
}

/* ---- the store ---------------------------------------------------------------------- */
int chanui_store_vfo(uint16_t idx, const struct chanui_vfo *v, const char name[CHAN_NAME_LEN])
{
    if (idx >= CHAN_COUNT) return -1;                /* a built-in one is never written */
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
    if (!was) r.flags &= ~CHAN_FLAG_SKIP;            /* a new channel: not skipped */
    r.flags &= ~CHAN_FLAG_TX_OFF;                    /* a save from the VFO: TX on (review-251 F7); the programmer's TX row keeps the user's */
    memcpy(r.name, name, CHAN_NAME_LEN);
    r.filter_path = v->filter < CHANUI_FILTER_PATHS ? v->filter : 0;
    int16_t lev[CUI_LV_N];                           /* always saved, as the stock's: the setting says only whether a recall sets them */
    if (chanui_levels_now(lev)) {
        for (unsigned i = 0; i < CUI_LV_N; i++) {
            const int b = lev[i] + lv_add[i];
            r.levels[i] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
        }
        r.flags |= CHAN_FLAG_LEVELS;
    } else if (!was) r.flags &= ~CHAN_FLAG_LEVELS;
    uint8_t x[CHAN_EXT_SIZE], o[CHAN_EXT_SIZE];      /* the power; a new channel's extension starts clean */
    ext_read(idx, x);
    memcpy(o, x, sizeof o);
    if (!was) memset(x + 1, 0, CHAN_EXT_SIZE - 1);
    const uint8_t lv = v->power <= CHANUI_POWERS ? v->power : 0;
    const bool st = v->step && v->step <= CHANUI_STEPS;          /* chan-steps: the VFO's step as it is */
    x[CHANUI_EXT_STEP] = st ? v->step : chanui_power_step(lv);
    x[CHANUI_EXT_POWER] = st ? chanui_power_from_step(v->step) : lv;
    if (is_watts(v->watts) && lv) {                  /* watts-power: the watts, over a level at or under them */
        x[CHANUI_EXT_STEP] = v->watts;
        x[CHANUI_EXT_POWER] = lv;
    }
    /* chan-capacity: the record and a changed ext stored together, or neither */
    return memcmp(o, x, sizeof x) ? chan_write_record_ext(idx, &r, x) : chan_write_record(idx, &r);
}

uint16_t chanui_filter(uint16_t idx)
{
    const chan_record_t *r = wc_get(idx);
    return chanui_usable(idx) && r->filter_path && r->filter_path < CHANUI_FILTER_PATHS ? r->filter_path : 0;
}

bool chanui_prio(uint16_t prio, struct scan_target *t)
{
    if (!prio || prio > CHAN_COUNT || !chanui_in_use((uint16_t)(prio - 1u))) return false;
    const chan_record_t *r = chan_get((uint16_t)(prio - 1u));
    t->hz = r->rx_hz;
    t->mode = r->rx_mode;
    return true;
}

void chanui_set_scan(struct chanui *u, uint8_t range, uint16_t from, uint16_t to)
{
    u->scan_range = range <= 2 ? range : 0;
    uint16_t a = from ? (uint16_t)(from - 1u) : 0, b = to ? (uint16_t)(to - 1u) : 0;
    if (u->count && a >= u->count) a = (uint16_t)(u->count - 1u);
    if (u->count && b >= u->count) b = (uint16_t)(u->count - 1u);
    u->range.lo = a < b ? a : b;
    u->range.hi = a < b ? b : a;
}

/* SET's two channels bound a scan from VFO mode (its help text); channel mode scans them all. */
const struct chanui_range *chanui_scan_ctx(const struct chanui *u)
{
    return u->scan_range == 1 && u->state == CUI_VFO ? &u->range : NULL;
}

uint16_t chanui_scan_first(const struct chanui *u)
{
    if (chanui_scan_ctx(u) && (u->cur < u->range.lo || u->cur > u->range.hi)) return u->range.lo;
    return wc_is(u->cur) && u->state != CUI_CHAN ? 0 : u->cur;   /* from the VFO: the user's channels */
}

/* What a channel scan runs over: the built-in list of the channel it starts on, else the user's own */
void chanui_scan_span(const struct chanui *u, uint16_t *first, uint16_t *count)
{
    const bool list = u->state == CUI_CHAN && wc_is(u->cur);
    *first = list ? (uint16_t)(u->cur & 0xFF00u) : 0;
    *count = list ? wc_count(u->cur) : u->count;
}

static bool power_steps;
static const uint8_t power_step_of[CHANUI_POWERS + 1] = { 0, 1, 1, 2, 6, 25 };   /* power-steps-3 */

void chanui_power_steps(bool on) { power_steps = on; }
static uint8_t step_top = 25u, step_fm_top = 25u;   /* steps-30-fix: the stock's top until the glue sets the board's */
void chanui_step_tops(uint8_t top, uint8_t fm_top) { step_top = top; step_fm_top = fm_top; }
__attribute__((weak)) uint8_t chanui_watts_turn(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, int delta, uint8_t *under)
{
    (void)tx_hz; (void)rx_mode; (void)watts; (void)step; (void)delta; (void)under;
    return CHANUI_IN_STEPS;
}
__attribute__((weak)) const char *chanui_watts_text(uint32_t tx_hz, uint8_t rx_mode, uint8_t watts, uint8_t step, char *b, size_t n)
{
    (void)tx_hz; (void)rx_mode; (void)watts; (void)step; (void)b; (void)n;
    return NULL;
}
__attribute__((weak)) const char *chanui_watts_why(uint32_t tx_hz) { (void)tx_hz; return NULL; }
/* The top for a channel's mode, as the glue set it from the drive path's (eepromcal_step_top) */
static uint8_t mode_top(const chan_record_t *r)
{
    const bool fm = r->rx_mode == CAT_M_NFM || r->rx_mode == CAT_M_WFM;
    const uint8_t top = fm ? step_fm_top : step_top;
    return top == 0u || top > CHANUI_STEPS ? CHANUI_STEPS : top;
}
bool chanui_power_steps_on(void) { return power_steps; }

uint8_t chanui_power_step(uint8_t p) { return p <= CHANUI_POWERS ? power_step_of[p] : 0; }

uint8_t chanui_power_from_step(uint8_t step)
{
    uint8_t p = 1;
    for (uint8_t i = 1; i <= CHANUI_POWERS; i++)
        if (power_step_of[i] <= step && power_step_of[i] > power_step_of[p]) p = i;   /* 1 W never: min's step */
    return p;
}

uint8_t chanui_ext_power(uint16_t idx)
{
    uint8_t e[CHAN_EXT_SIZE];
    ext_read(idx, e);
    return e[CHANUI_EXT_POWER];
}

uint8_t chanui_ext_step(uint16_t idx)
{
    uint8_t e[CHAN_EXT_SIZE];
    ext_read(idx, e);
    return is_watts(e[CHANUI_EXT_STEP]) ? chanui_power_step(e[CHANUI_EXT_POWER]) : e[CHANUI_EXT_STEP];
}

uint8_t chanui_ext_watts(uint16_t idx)
{
    uint8_t e[CHAN_EXT_SIZE];
    ext_read(idx, e);
    return is_watts(e[CHANUI_EXT_STEP]) ? e[CHANUI_EXT_STEP] : 0u;
}

int chanui_set_step(uint16_t idx, uint8_t step) { return chanui_link_ext(idx, false, step); }

int chanui_link_ext(uint16_t idx, bool fresh, int step)
{
    if (!chanui_in_use(idx)) return -1;
    uint8_t e[CHAN_EXT_SIZE];
    const int n = chanui_ext_next(idx, fresh, step, e);
    return n > 0 ? chan_set_ext(idx, e) : n;
}

static uint8_t (*watts_byte_of)(uint16_t dw, uint8_t *level);
static uint16_t (*watts_dw_of)(uint8_t byte);
void chanui_watts_set(uint8_t (*byte_of)(uint16_t dw, uint8_t *level), uint16_t (*dw_of)(uint8_t byte))
{
    watts_byte_of = byte_of;
    watts_dw_of = dw_of;
}
bool chanui_watts_on(void) { return power_steps && watts_byte_of && watts_dw_of; }

uint16_t chanui_ext_dw(uint16_t idx)
{
    const uint8_t b = chanui_watts_on() ? chanui_ext_watts(idx) : 0u;
    return b ? watts_dw_of(b) : 0u;
}

int chanui_ext_power_next(uint16_t idx, bool fresh, int step, int dw, uint8_t e[CHAN_EXT_SIZE])
{
    if (dw < 0 || !chanui_watts_on()) return chanui_ext_next(idx, fresh, step, e);
    if (step > (int)CHANUI_STEPS) return -1;
    uint8_t o[CHAN_EXT_SIZE], lv = 0;
    const uint8_t b = dw ? watts_byte_of(dw > 0xFFFF ? 0xFFFFu : (uint16_t)dw, &lv) : 0u;
    if (dw && (!is_watts(b) || !lv || lv > CHANUI_POWERS)) return -1;
    ext_read(idx, e);
    memcpy(o, e, sizeof o);
    if (fresh) memset(e + 1, 0, CHAN_EXT_SIZE - 1);
    const int kept = chanui_power_step(o[CHANUI_EXT_POWER]);
    if (dw && !fresh && o[CHANUI_EXT_STEP] == b && (step < 0 || step == kept)) return 0;   /* as it has them */
    if (dw && (step < 0 || step == (int)chanui_power_step(lv))) {
        e[CHANUI_EXT_STEP] = b;
        e[CHANUI_EXT_POWER] = lv;
    } else if (step >= 0) {
        e[CHANUI_EXT_STEP] = (uint8_t)step;
        e[CHANUI_EXT_POWER] = step ? chanui_power_from_step((uint8_t)step) : 0;
    }
    return memcmp(o, e, CHAN_EXT_SIZE) != 0;
}

int chanui_ext_next(uint16_t idx, bool fresh, int step, uint8_t e[CHAN_EXT_SIZE])
{
    if (step > (int)CHANUI_STEPS) return -1;
    uint8_t o[CHAN_EXT_SIZE];
    ext_read(idx, e);
    memcpy(o, e, sizeof o);
    if (fresh) memset(e + 1, 0, CHAN_EXT_SIZE - 1);              /* chan-steps-3: as chanui_store_vfo */
    /* watts-power: the step CHAN told for a channel in watts, sent back with the rest: the watts stay */
    const bool told = is_watts(e[CHANUI_EXT_STEP]) && step == (int)chanui_power_step(e[CHANUI_EXT_POWER]);
    if (step >= 0 && !told) {
        e[CHANUI_EXT_STEP] = (uint8_t)step;
        e[CHANUI_EXT_POWER] = step ? chanui_power_from_step((uint8_t)step) : 0;
    }
    return memcmp(o, e, CHAN_EXT_SIZE) != 0;
}

/* Layout 1; any other version reads as none. A level out of range reads as 0, as the VFO. Byte 5 out
 * returns the step: the stored one while byte 2 is its level (chanui_power_from_step), else byte 2's
 * level's step (0 stored, out of range, or a level an older build changed). Nothing is written here.
 * Known gap, accepted (chan-steps-review finding 1): an older build's write that leaves byte 2 as it
 * was (its power turned up and back, or a save at that level) keeps byte 5 too, so back on this build
 * the channel recalls the step it had before, not the step that build showed. No byte tells them apart. */
static void ext_read(uint16_t idx, uint8_t e[CHAN_EXT_SIZE])
{
    if (chan_get_ext(idx, e) != 0 || e[0] != CHANUI_EXT_VERSION)
        memset(e, 0, CHAN_EXT_SIZE);
    if (e[CHANUI_EXT_POWER] > CHANUI_POWERS) e[CHANUI_EXT_POWER] = 0;
    const uint8_t s = e[CHANUI_EXT_STEP];
    e[0] = CHANUI_EXT_VERSION;
    if (is_watts(s) && e[CHANUI_EXT_POWER]) return;      /* watts-power: kept as they are, for a write of another byte too */
    const bool kept = s >= 1 && s <= CHANUI_STEPS && chanui_power_from_step(s) == e[CHANUI_EXT_POWER];
    e[CHANUI_EXT_STEP] = kept ? s : chanui_power_step(e[CHANUI_EXT_POWER]);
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
    case CUI_I_TX:     r.flags ^= CHAN_FLAG_TX_OFF; break;   /* chan-txoff */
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
        if (power_steps) {   /* chan-steps: a step to the radio's top for the channel's mode (steps-30-fix), 0 as the VFO */
            const uint8_t top = mode_top(&r), w5 = e[CHANUI_EXT_STEP];
            uint8_t under = 0;
            const uint8_t w = chanui_watts_turn(r.tx_hz, r.rx_mode, is_watts(w5) ? w5 : 0u, is_watts(w5) ? 0u : w5, delta, &under);
            if (w != CHANUI_IN_STEPS) {
                e[CHANUI_EXT_STEP] = w;
                e[CHANUI_EXT_POWER] = w ? chanui_power_from_step(under) : 0;
                return chan_set_ext(idx, e);
            }
            if (is_watts(e[CHANUI_EXT_STEP])) e[CHANUI_EXT_STEP] = chanui_power_step(e[CHANUI_EXT_POWER]);   /* watts-power: on from the step under them */
            const uint8_t s = e[CHANUI_EXT_STEP] > top ? top : e[CHANUI_EXT_STEP];   /* a step above it goes on from the top */
            e[CHANUI_EXT_STEP] = (uint8_t)wrap(s + delta, top + 1);
            e[CHANUI_EXT_POWER] = e[CHANUI_EXT_STEP] ? chanui_power_from_step(e[CHANUI_EXT_STEP]) : 0;
        } else {
            e[CHANUI_EXT_POWER] = (uint8_t)wrap(e[CHANUI_EXT_POWER] + delta, CHANUI_POWERS + 1);
            e[CHANUI_EXT_STEP] = chanui_power_step(e[CHANUI_EXT_POWER]);
        }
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
    u->on = CHANUI_ON_NONE;
    u->scan_on = CHANUI_ON_NONE;
    u->sel = WC_P_MINE;
    u->at = CHANUI_ON_NONE;
}

void chanui_set_vfo(struct chanui *u, const struct chanui_vfo *v) { u->vfo = *v; }

bool chanui_owns_keys(const struct chanui *u) { return u->state != CUI_VFO || u->scanning; }

bool chanui_in_list(const struct chanui *u) { return u->list != 0; }

void chanui_scan_hz(struct chanui *u, uint32_t hz) { u->scan_hz = hz; }

void chanui_scan_state(struct chanui *u, bool scanning, uint8_t stop, uint16_t mem)
{
    u->scanning = scanning;
    u->last_stop = stop;
    if (!scanning) { u->scan_hz = 0; u->scan_on = CHANUI_ON_NONE; }
    if (mem < u->count || wc_has(mem)) u->cur = mem;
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
    if (u->list) { u->state = CUI_LIST; return e ? CUI_A_REFUSED : CUI_A_DRAW; }
    u->state = CUI_CHAN;
    if (e) return CUI_A_REFUSED;
    u->cur = u->pick;
    return CUI_A_RECALL;
}

/* ---- the channels list ----------------------------------------------------------------- */
#define SET_OF(a) ((uint8_t)((a) >> 8 & 0x7Fu))

/* The open list's channels: the user's own, or a built-in one's */
uint16_t chanui_list_span(const struct chanui *u, uint16_t *base)
{
    *base = wc_is(u->cur) ? (uint16_t)(u->cur & 0xFF00u) : 0u;
    return wc_is(u->cur) ? wc_sets[SET_OF(u->cur)].channels : u->count;
}

/* The list of lists: the line selected, or 0 when its list isn't there */
static unsigned page_at(const struct chanui *u, uint8_t p[WC_PAGE_MAX], unsigned *n)
{
    *n = wc_page(u->region, p);
    for (unsigned i = 0; i < *n; i++) if (p[i] == u->sel) return i;
    return 0;
}

static enum chanui_act page_turn(struct chanui *u, int delta)
{
    uint8_t p[WC_PAGE_MAX];
    unsigned n;
    int i = (int)page_at(u, p, &n);
    for (int k = delta < 0 ? -delta : delta; k > 0; k--)
        do i = wrap(i + (delta < 0 ? -1 : 1), (int)n); while (!wc_p_list(p[i]));   /* past a heading */
    u->sel = p[i];
    return CUI_A_DRAW;
}

static enum chanui_act page_heading(struct chanui *u)   /* the first list under the next heading; after the last, the top */
{
    uint8_t p[WC_PAGE_MAX];
    unsigned n, i = page_at(u, p, &n);
    while (++i < n && wc_p_list(p[i])) { }
    u->sel = i + 1u < n ? p[i + 1u] : p[0];
    return CUI_A_DRAW;
}

static enum chanui_act page_open(struct chanui *u)
{
    u->state = CUI_LISTS;
    u->mine = 0;
    for (uint16_t i = 0; i < u->count; i++) u->mine += chanui_in_use(i);
    return CUI_A_DRAW;
}

bool chanui_set_region(struct chanui *u, uint8_t region)
{
    if (u->region == region) return false;
    u->region = region;
    return u->state == CUI_LISTS;
}

/* The list selected, on the channel in use when it is in it; else the user's own on its first empty channel, a built-in
 * one where it was left */
static enum chanui_act list_into(struct chanui *u)
{
    const bool on = u->list_from == CUI_CHAN && (u->sel == WC_P_MINE ? !wc_is(u->list_back) : wc_is(u->list_back) && SET_OF(u->list_back) == u->sel);
    u->state = CUI_LIST;
    u->typed = 0;
    if (on) u->cur = u->list_back;
    else if (u->sel == WC_P_MINE) { const int n = chanui_first_empty(u->count); u->cur = n < 0 ? 0 : (uint16_t)n; }
    else u->cur = wc_is(u->at) && SET_OF(u->at) == u->sel ? u->at : WC_ADDR(u->sel, 0);
    return CUI_A_DRAW;
}

/* A digit: the first channel whose number has the value typed so far; a value only longer numbers begin with waits for
 * the next digit, and one that none has starts again with this digit */
static unsigned number_of(uint16_t idx)
{
    char no[WC_NO_LEN + 1];
    if (!wc_is(idx)) return idx + 1u;
    wc_number(idx, no);
    unsigned v = 0;
    const char *p = no;
    while (*p && (*p < '0' || *p > '9')) p++;             /* WX1, 21A, B04E */
    for (; *p >= '0' && *p <= '9'; p++) v = v * 10u + (unsigned)(*p - '0');
    return v;
}

static enum chanui_act digit(struct chanui *u, unsigned d)
{
    uint16_t base;
    const uint16_t n = chanui_list_span(u, &base);
    unsigned t = u->typed * 10u + d;
    for (int again = 0; again < 2; again++, t = d) {
        bool more = false;
        for (uint16_t i = 0; t && t < 10000u && i < n; i++) {
            const unsigned v = number_of((uint16_t)(base + i));
            if (v == t) { u->typed = (uint16_t)t; u->cur = (uint16_t)(base + i); return CUI_A_DRAW; }
            for (unsigned w = v / 10u; w && !more; w /= 10u) more = w == t;
        }
        if (more) { u->typed = (uint16_t)t; return CUI_A_DRAW; }
    }
    u->typed = 0;
    return CUI_A_NONE;
}

static enum chanui_act say(struct chanui *u, const char *t)
{
    snprintf(u->say, sizeof u->say, "%s", t);
    return CUI_A_SAY;
}

/* A built-in channel into the first empty one of the user's own, as an ordinary channel. One on the same frequencies, mode
 * and tone is the same channel, as the app has it: it says where. It writes the store, so it stays in flash bank 1 (B2_KEEP) */
enum chanui_act chanui_copy(struct chanui *u, uint16_t idx)
{
    if (!wc_is(idx) || !wc_has(idx)) return CUI_A_NONE;
    const chan_record_t c = *wc_get(idx);
    int to = -1;
    for (uint16_t i = 0; i < u->count; i++) {
        if (!chanui_in_use(i)) { if (to < 0) to = i; continue; }
        const chan_record_t *r = chan_get(i);
        if (r->rx_hz != c.rx_hz || (r->tx_hz ? r->tx_hz : r->rx_hz) != c.tx_hz || r->rx_mode != c.rx_mode || r->tx_ctcss != c.tx_ctcss || r->_pre[0x26]) continue;
        snprintf(u->say, sizeof u->say, "Already in My channels: CH%03u", i + 1u);
        return CUI_A_SAY;
    }
    if (to < 0) return say(u, "My channels is full");
    chan_record_t r = *chan_get((uint16_t)to);            /* what else the empty record holds stays, as a save's does */
    r._pre[0x26] = 0;
    r.rx_hz = c.rx_hz;
    r.tx_hz = c.tx_hz;
    r.rx_mode = c.rx_mode;
    r.tx_mode = c.tx_mode;
    r.tx_ctcss = c.tx_ctcss;
    r.rx_ctcss = c.rx_ctcss;
    r.filter_path = 0;                                    /* the mode's */
    r.flags = (r.flags & ~(CHAN_FLAG_SKIP | CHAN_FLAG_TX_OFF | CHAN_FLAG_SPLIT | CHAN_FLAG_LEVELS)) | c.flags;
    memcpy(r.name, c.name, CHAN_NAME_LEN);
    uint8_t x[CHAN_EXT_SIZE], o[CHAN_EXT_SIZE];           /* the power as the VFO's, no DCS */
    ext_read((uint16_t)to, o);
    memcpy(x, o, sizeof x);
    memset(x + 1, 0, sizeof x - 1u);
    if (memcmp(o, x, sizeof x) ? chan_write_record_ext((uint16_t)to, &r, x) : chan_write_record((uint16_t)to, &r)) return CUI_A_REFUSED;
    u->mine++;
    snprintf(u->say, sizeof u->say, "Copied to CH%03u", (unsigned)to + 1u);
    return CUI_A_SAY;
}

static enum chanui_act list_open(struct chanui *u, uint8_t from)
{
    u->list = 1;
    u->list_from = from;
    u->list_back = u->cur;
    if (from != CUI_CHAN) return page_open(u);       /* on the list used last */
    u->sel = wc_is(u->cur) ? SET_OF(u->cur) : (uint8_t)WC_P_MINE;
    return list_into(u);
}

static enum chanui_act list_close(struct chanui *u)
{
    u->list = 0;
    u->cur = u->list_back;
    if (u->list_from != CUI_CHAN) { u->state = CUI_VFO; return CUI_A_DRAW; }
    if (!chanui_usable(u->cur)) {                    /* cleared from the list */
        const int n = chanui_next(u->cur, 1, u->count);
        if (n < 0) { u->state = CUI_VFO; return CUI_A_LEAVE; }
        u->cur = (uint16_t)n;
    }
    u->state = CUI_CHAN;
    return CUI_A_RECALL;                             /* again: the list may have edited it */
}

static enum chanui_act list_vfo(struct chanui *u)
{
    u->list = 0;
    u->cur = u->list_back;
    u->state = CUI_VFO;
    return u->list_from == CUI_CHAN ? CUI_A_LEAVE : CUI_A_DRAW;
}

/* The stock's 0x42 (docs/reports/cat-unknown.md): 1 recalls the current channel in channel mode, 0 goes to
 * VFO mode. From VFO mode 1 takes the last channel, or the next in use after it; from the list, the one in
 * use when the list opened (the list closes as if never opened). */
enum chanui_act chanui_cat_mode(struct chanui *u, uint8_t want)
{
    if (want > 1 || u->scanning) return CUI_A_NONE;
    if (u->state != CUI_VFO && u->state != CUI_CHAN && u->state != CUI_LIST && u->state != CUI_LISTS) return CUI_A_NONE;
    if (!want) {
        if (u->list) return list_vfo(u);
        if (u->state != CUI_CHAN) return CUI_A_NONE;
        u->state = CUI_VFO;
        return CUI_A_LEAVE;
    }
    if (u->list && u->list_from == CUI_CHAN) return list_close(u);
    if (u->list) { u->list = 0; u->cur = u->list_back; u->state = CUI_VFO; }
    if (u->state == CUI_CHAN) return CUI_A_RECALL;
    if (!chanui_in_use(u->cur)) {                    /* CAT goes to the user's own only: from a built-in one, the first */
        const int n = chanui_next(wc_is(u->cur) ? (uint16_t)(u->count - 1u) : u->cur, 1, u->count);
        if (n < 0) return CUI_A_EMPTY;
        u->cur = (uint16_t)n;
    }
    u->state = CUI_CHAN;
    return CUI_A_ENTER;
}

static enum chanui_act edit(struct chanui *u, int delta)
{
    return chanui_edit(u->cur, u->item, delta) ? CUI_A_REFUSED : CUI_A_RECALL;
}

/* chan-fix: here, not in the glue, so the host tests check the map. BAND counts only held, A/B only
 * pressed; any other key reaches chanui only in a scan (uikeys.c uk_route), where it stops it. */
uint8_t chanui_key_of(uint8_t code, bool is_long)
{
    if (code >= KEY_DIGIT0 && code < KEY_DIGIT0 + 10u && !is_long) return (uint8_t)(CUI_K_DIGIT0 + code - KEY_DIGIT0);
    switch (code) {
    case KEY_BAND:  return is_long ? (uint8_t)CUI_K_AF_LONG : 0xFFu;
    case KEY_UP:    return is_long ? (uint8_t)CUI_K_UP_LONG : (uint8_t)CUI_K_UP;
    case KEY_DOWN:  return is_long ? (uint8_t)CUI_K_DOWN_LONG : (uint8_t)CUI_K_DOWN;
    case KEY_LEFT:  return is_long ? (uint8_t)CUI_K_LEFT_LONG : (uint8_t)CUI_K_LEFT;
    case KEY_RIGHT: return is_long ? (uint8_t)CUI_K_RIGHT_LONG : (uint8_t)CUI_K_RIGHT;
    case KEY_MENU:
    case KEY_KNOB:  return is_long ? (uint8_t)CUI_K_MENU_LONG : (uint8_t)CUI_K_MENU;
    case KEY_AB:    return is_long ? 0xFFu : (uint8_t)CUI_K_AB;
    default:        return (uint8_t)CUI_K_OTHER;
    }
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
    if (u->state == CUI_LIST && wc_is(u->cur)) u->at = u->cur;   /* its list is left on it, whichever key closes it */
    if (u->list && key == CUI_K_AF_LONG) return list_close(u);
    if (u->list && key == CUI_K_AB) return list_vfo(u);
    if (key == CUI_K_AB && u->state != CUI_VFO) { u->state = CUI_VFO; return CUI_A_LEAVE; }   /* chan-fix: from the pick, name entry and menus too */
    const int ud = key == CUI_K_UP || key == CUI_K_UP_LONG ? 1 : key == CUI_K_DOWN || key == CUI_K_DOWN_LONG ? -1 : 0;
    const int lr = key == CUI_K_RIGHT_LONG ? 1 : key == CUI_K_LEFT_LONG ? -1 : 0;
    switch (u->state) {
    case CUI_VFO:
        if (key == CUI_K_AF_LONG) return list_open(u, CUI_VFO);
        if (lr) {
            u->scan_dir = (int8_t)lr;
            u->scan_chan = u->scan_range != 0;       /* SET's Scan range: two channels or the channels */
            return u->scan_chan ? CUI_A_SCAN_MEM : CUI_A_SCAN_BAND;
        }
        return CUI_A_NONE;
    case CUI_CHAN:
        if (key == CUI_K_AF_LONG) return list_open(u, CUI_CHAN);
        if (key == CUI_K_AB) { u->state = CUI_VFO; return CUI_A_LEAVE; }
        if (ud) return step(u, ud);
        if (wc_is(u->cur)) {                                  /* a built-in one: read only, no menu and no store */
            if (key == CUI_K_MENU) return say(u, "Built in: ▶ copies it to edit");
            if (key == CUI_K_RIGHT) return chanui_copy(u, u->cur);
            if (!lr) return CUI_A_NONE;                        /* held: its list scanned, below */
        }
        if (key == CUI_K_MENU) { u->state = CUI_MENU; u->item = 0; return CUI_A_DRAW; }
        if (key == CUI_K_LEFT || key == CUI_K_RIGHT) { u->state = CUI_PICK; u->pick = u->cur; return CUI_A_DRAW; }
        if (lr) { u->scan_dir = (int8_t)lr; u->scan_chan = 1; return CUI_A_SCAN_MEM; }
        return CUI_A_NONE;
    case CUI_LISTS:
        if (ud) return chanui_turn(u, ud);
        if (key == CUI_K_RIGHT) return page_heading(u);
        if (key == CUI_K_MENU) return list_into(u);
        if (key == CUI_K_LEFT) return list_close(u);
        return CUI_A_NONE;
    case CUI_LIST:
        if (key >= CUI_K_DIGIT0) return digit(u, (unsigned)key - CUI_K_DIGIT0);
        u->typed = 0;
        if (ud) return chanui_turn(u, ud);
        if (wc_is(u->cur)) {
            if (key == CUI_K_RIGHT) return chanui_copy(u, u->cur);
            if (lr) return say(u, "MENU goes to it, then hold to scan");
        }
        if (key == CUI_K_MENU && !chanui_usable(u->cur)) {   /* save here: the name entry next */
            u->pick = u->cur;
            u->renaming = 0;
            u->state = CUI_NAME;
            chanui_name_start(&u->name, NULL, false);
            return CUI_A_DRAW;
        }
        if (key == CUI_K_MENU) {                              /* go to it: channel mode */
            u->list = 0;
            u->state = CUI_CHAN;
            return u->list_from == CUI_CHAN ? CUI_A_RECALL : CUI_A_ENTER;
        }
        if (key == CUI_K_RIGHT && chanui_in_use(u->cur)) { u->state = CUI_MENU; u->item = CUI_I_SAVE; return CUI_A_DRAW; }
        if (key == CUI_K_LEFT) return page_open(u);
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
                u->state = u->item == CUI_I_CLEAR || u->item == CUI_I_SAVE ? CUI_CONFIRM : CUI_EDIT;
                u->confirm = u->item;
            }
            return CUI_A_DRAW;
        }
        if (key == CUI_K_LEFT || key == CUI_K_AF_LONG) { u->state = u->list ? CUI_LIST : CUI_CHAN; return CUI_A_DRAW; }
        return CUI_A_NONE;
    case CUI_EDIT:
        if (ud) return edit(u, ud);
        if (key == CUI_K_MENU || key == CUI_K_LEFT) { u->state = CUI_MENU; return CUI_A_DRAW; }
        if (key == CUI_K_AF_LONG) { u->state = CUI_CHAN; return CUI_A_DRAW; }
        return CUI_A_NONE;
    case CUI_CONFIRM:
        if (key == CUI_K_MENU && u->confirm == CUI_I_SAVE) {   /* save the VFO over it, the name kept */
            struct chanui_name t;
            char nm[CHAN_NAME_LEN];
            const chan_record_t *o = chan_get(u->cur);
            chanui_name_start(&t, o->_pre[0x26] ? NULL : o->name, true);
            chanui_name_done(&t, nm);
            if (chanui_store_vfo(u->cur, &u->vfo, nm)) { u->state = CUI_MENU; return CUI_A_REFUSED; }
            u->state = u->list ? CUI_LIST : CUI_MENU;
            return CUI_A_DRAW;
        }
        if (key == CUI_K_MENU) {
            chan_record_t r = *chan_get(u->cur);
            r.rx_hz = r.tx_hz = 0;
            memset(r.name, 0, CHAN_NAME_LEN);
            r.flags &= ~(CHAN_FLAG_SKIP | CHAN_FLAG_TX_OFF | CHAN_FLAG_LEVELS);
            if (chan_write_record(u->cur, &r)) { u->state = CUI_MENU; return CUI_A_REFUSED; }
            if (u->list) { u->state = CUI_LIST; return CUI_A_DRAW; }
            const int n = chanui_next(u->cur, 1, u->count);
            if (n < 0) { u->state = CUI_VFO; return CUI_A_LEAVE; }
            u->cur = (uint16_t)n;
            u->state = CUI_CHAN;
            return CUI_A_RECALL;
        }
        if (key != CUI_K_LEFT && key != CUI_K_LEFT_LONG && key != CUI_K_AF_LONG)
            return CUI_A_NONE;   /* fix-359-2: only what the line says: MENU yes, LEFT no (and BAND held, back as everywhere) */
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
    case CUI_MENU: u->item = (uint8_t)wrap(u->item + delta, u->list ? CUI_ITEMS : CUI_I_SAVE); return CUI_A_DRAW;
    case CUI_LISTS: return page_turn(u, delta);
    case CUI_LIST: u->typed = 0; u->cur = wc_is(u->cur) ? wc_step(u->cur, delta) : (uint16_t)wrap(u->cur + delta, u->count); return CUI_A_DRAW;
    case CUI_EDIT: return edit(u, delta);
    default:       return CUI_A_NONE;
    }
}

/* ---- the screen ------------------------------------------------------------------------ */
static const char *const item_names[CUI_ITEMS] = { "TX tone", "RX tone", "DCS", "Offset", "Power", "Skip", "TX",
                                                    "Name", "Clear", "Save over" };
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
    const chan_record_t *r = wc_get(idx);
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
    case CUI_I_POWER: {
        const uint8_t p = e[CHANUI_EXT_POWER];
        const unsigned s = e[CHANUI_EXT_STEP], top = mode_top(r);
        const uint8_t w5 = is_watts((uint8_t)s) ? (uint8_t)s : 0u;
        if (power_steps && s && chanui_watts_text(r->tx_hz, r->rx_mode, w5, w5 ? 0u : (uint8_t)s, b, n) != NULL)
            break;                                       /* watts-screen: "5W", "15W MAX", "~3W" */
        const char *no = power_steps && s ? chanui_watts_why(r->tx_hz) : NULL, *sep = no ? ", " : "", *why = no ? no : "";
        if (power_steps && w5) {                         /* watts on a band with none: keyed at the step under them */
            snprintf(b, n, "step %u%s%s", chanui_power_step(p), sep, why);
            break;
        }
        /* chan-step-mark: a kept step above the mode's top drives at the top; shown as the main view does */
        if (power_steps && s > top) snprintf(b, n, "step %u (%u)%s%s", top, s, sep, why);
        else if (power_steps && s) snprintf(b, n, "step %u%s%s", s, sep, why);
        else snprintf(b, n, "%s", power_names[power_steps ? 0 : p]);
        break;
    }
    case CUI_I_SKIP:  snprintf(b, n, "%s", (r->flags & CHAN_FLAG_SKIP) ? "yes" : "no"); break;
    case CUI_I_TX:    snprintf(b, n, "%s", (r->flags & CHAN_FLAG_TX_OFF) ? "off" : "on"); break;
    case CUI_I_NAME:  snprintf(b, n, "%.12s", r->name); break;
    default: break;
    }
}

static void name_of(uint16_t idx, char out[CHAN_NAME_LEN + 1])
{
    const chan_record_t *r = wc_get(idx);
    memset(out, 0, CHAN_NAME_LEN + 1);
    if (chanui_usable(idx) && !r->_pre[0x26])
        for (unsigned i = 0; i < CHAN_NAME_LEN && r->name[i] >= 0x20 && r->name[i] < 0x7F; i++) out[i] = r->name[i];
}

/* chan-fix: the keys' hint after the text, only when it fits whole */
#define CUI_HINT_SCAN "L:down R:up"
#define CUI_HINT_CHAN "MENU: menu"   /* A/B is on the key line (chanui_bar) */
#define CUI_HINT_MAX  32u   /* fix-359: the whole characters of the 16 px font (9.625 px) on the 320 px line, from x 4 */
static void hint(char *t, size_t n, const char *sep, const char *h)
{
    const size_t l = strlen(t);
    if (l + strlen(sep) + strlen(h) <= CUI_HINT_MAX) snprintf(t + l, n - l, "%s%s", sep, h);
}

uint8_t chanui_text(const struct chanui *u, char label[9], char line[CHANUI_LINE + 1], int *cursor)
{
    char t[96], v[32], nm[CHAN_NAME_LEN + 1];
    uint8_t colour = CUI_C_NORMAL;
    const uint16_t shown = u->state == CUI_PICK || (u->state == CUI_NAME && !u->renaming) ? u->pick : u->cur;
    *cursor = -1;
    t[0] = 0;
    snprintf(v, sizeof v, "CH%03u", (unsigned)(shown + 1u) % 10000u);
    if (wc_is(shown)) { memset(v, 0, 8); wc_number(shown, v); }   /* its plan's own number */
    memcpy(label, v, 8);
    label[8] = 0;
    const char *stop = u->last_stop < sizeof stop_names / sizeof stop_names[0] ? stop_names[u->last_stop] : "";
    switch (u->state) {
    case CUI_VFO:
        label[0] = 0;
        if (u->scanning) {
            snprintf(t, sizeof t, "SCAN %s %s", u->scan_chan ? "chans" : "band", u->scan_dir > 0 ? "up" : "down");
            if (u->scan_hz) {
                const size_t n = strlen(t);
                snprintf(t + n, sizeof t - n, " %lu.%03lu.%03lu", (unsigned long)(u->scan_hz / 1000000u),
                         (unsigned long)(u->scan_hz / 1000u % 1000u), (unsigned long)(u->scan_hz % 1000u));
            }
            hint(t, sizeof t, " ", CUI_HINT_SCAN);   /* which arrow does what (the owner) */
            colour = CUI_C_SCAN;
        }
        else if (*stop) snprintf(t, sizeof t, "Scan stopped: %s", stop);
        break;
    case CUI_CHAN: {
        if (wc_is(u->cur)) {                             /* a built-in one: its name and its list's */
            name_of(u->cur, nm);
            snprintf(t, sizeof t, "%s%s  %s%s%s", u->scanning ? "SCAN " : "", nm, wc_title(u->cur), *stop ? " stop: " : "", stop);
            if (strlen(t) > CUI_HINT_MAX) memcpy(t + CUI_HINT_MAX - 2u, "..", 3);   /* the line's end, and the list's name is longer */
            if (u->scanning) colour = CUI_C_SCAN;
            break;
        }
        const chan_record_t *r = chan_get(u->cur);
        uint8_t e[CHAN_EXT_SIZE];
        ext_read(u->cur, e);
        name_of(u->cur, nm);
        snprintf(t, sizeof t, "%s%s %s%s%s%s%s%s%s%s%s", u->scanning ? "SCAN " : "", label, nm,   /* chan-fix: the number here, not at UHSDR's memory label */
                 (r->flags & CHAN_FLAG_TX_OFF) ? " TXOFF" : "",   /* first: the number leaves room for it on every line */
                 r->tx_hz && r->tx_hz != r->rx_hz ? " SPL" : "", r->tx_ctcss || r->rx_ctcss ? " TON" : "",
                 e[CHANUI_EXT_DCS] ? " DCS" : "", (r->flags & CHAN_FLAG_SKIP) ? " SKP" : "",
                 r->_pre[0x26] ? " DMR" : "", *stop ? " stop: " : "", stop);
        hint(t, sizeof t, "  ", u->scanning ? CUI_HINT_SCAN : CUI_HINT_CHAN);
        if (u->scanning) colour = CUI_C_SCAN;
        break;
    }
    case CUI_PICK:
        name_of(u->pick, nm);
        if (chanui_in_use(u->pick)) snprintf(t, sizeof t, "Replace %s%s%s?", label, nm[0] ? " " : "", nm);   /* fix-359-2: it says what goes */
        else snprintf(t, sizeof t, "Store in %s? (empty)", label);
        hint(t, sizeof t, "  ", "MENU: yes");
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
        snprintf(t, sizeof t, "%s %s? MENU yes, LEFT no", u->confirm == CUI_I_SAVE ? "Save over" : "Clear", label);
        break;
    case CUI_LIST:
        if (wc_is(u->cur) && *wc_place(u->cur)) snprintf(t, sizeof t, "%s  MENU go  RIGHT copy", wc_place(u->cur));   /* who has it, for two of one number */
        else snprintf(t, sizeof t, "%s", wc_is(u->cur) ? "MENU go  RIGHT copy  LEFT lists  A/B VFO"
                                         : chanui_in_use(u->cur) ? "MENU go  RIGHT menu  LEFT lists  A/B VFO"
                                                                 : "MENU save the VFO  LEFT lists  A/B VFO");
        break;
    case CUI_LISTS:
        snprintf(t, sizeof t, "MENU open  RIGHT heading  LEFT close");
        break;
    }
    t[CHANUI_LINE] = 0;
    memcpy(line, t, CHANUI_LINE + 1);
    return colour;
}

int chanui_first_empty(uint16_t count)
{
    for (uint16_t i = 0; i < count; i++)
        if (!chanui_in_use(i)) return i;
    return -1;
}

uint16_t chanui_list_top(uint16_t sel, uint16_t rows, uint16_t count)
{
    if (!rows || count <= rows) return 0;
    uint16_t top = sel > rows / 2u ? (uint16_t)(sel - rows / 2u) : 0;   /* the selection mid-screen */
    return top > count - rows ? (uint16_t)(count - rows) : top;
}

static const char *mode_name(const chan_record_t *r)
{
    if (r->_pre[0x26]) return "DMR";
    switch (r->rx_mode) {
    case CAT_M_USB: return "USB";  case CAT_M_LSB: return "LSB";  case CAT_M_CWR: return "CW";
    case CAT_M_CWL: return "CW";   case CAT_M_AM:  return "AM";   case CAT_M_WFM: return "WFM";
    case CAT_M_NFM: return "FM";   case CAT_M_DIGI: return "DIG"; case CAT_M_PKT: return "PKT";
    case CAT_M_DMR: return "DMR";  default: return "?";
    }
}

void chanui_list_row(uint16_t idx, struct chanui_row *w)
{
    memset(w, 0, sizeof *w);
    if (wc_is(idx)) wc_number(idx, w->num);
    else snprintf(w->num, sizeof w->num, "%u", (unsigned)(idx + 1u) % 10000u);
    w->used = chanui_usable(idx);
    if (!w->used) { memcpy(w->name, "(empty)", 8); return; }
    const chan_record_t *r = wc_get(idx);
    uint8_t e[CHAN_EXT_SIZE];
    ext_read(idx, e);
    name_of(idx, w->name);
    const unsigned mhz = (unsigned)(r->rx_hz / 1000000u) % 10000u, frac = (unsigned)(r->rx_hz % 1000000u / 10u);
    snprintf(w->freq, sizeof w->freq, "%u.%05u", mhz, frac);
    snprintf(w->mode, sizeof w->mode, "%s", mode_name(r));
    memcpy(w->marks, "     ", 6);                  /* T tone (D DCS), S split, K skip */
    if (r->tx_ctcss || r->rx_ctcss) w->marks[0] = 'T';
    else if (e[CHANUI_EXT_DCS]) w->marks[0] = 'D';
    if (r->tx_hz && r->tx_hz != r->rx_hz) w->marks[2] = 'S';
    if (r->flags & CHAN_FLAG_SKIP) w->marks[4] = 'K';
    if (wc_bits(idx) & WC_UNSURE) memcpy(w->marks + 5, " ?", 3);
}

void chanui_page_row(const struct chanui *u, uint8_t line, struct chanui_line *r)
{
    static const char *const region[] = { "", "IARU REGION 1", "IARU REGION 2", "IARU REGION 3", "CANADA", "THE US" };   /* TXP_REGION_* */
    memset(r, 0, sizeof *r);
    r->head = !wc_p_list(line);
    if (line == WC_P_MINE) {
        snprintf(r->name, sizeof r->name, "My channels");
        r->n = u->mine;
    } else if (line == WC_P_REGION) {
        snprintf(r->name, sizeof r->name, "FOR %s", u->region < sizeof region / sizeof region[0] ? region[u->region] : "");
    } else if (r->head) {
        uint8_t p[WC_PAGE_MAX];
        const bool more = wc_page(u->region, p) > 1u && p[1] == WC_P_REGION;   /* some of them are in the region's group */
        snprintf(r->name, sizeof r->name, "%s%s", more ? "MORE " : "", wc_category(line - WC_P_HEAD));
        for (char *c = r->name; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
    } else {
        snprintf(r->name, sizeof r->name, "%s", wc_title(WC_ADDR(line, 0)));
        wc_note(u->region, line, r->note);
        r->n = line < wc_nsets ? wc_sets[line].channels : 0u;
    }
}

unsigned chanui_legend(const struct chanui *u, const char *part[CHANUI_LEGENDS])
{
    uint16_t base;
    const uint16_t count = chanui_list_span(u, &base);
    unsigned n = 0;
    if (!wc_is(u->cur)) {
        part[0] = "T tone"; part[1] = "D DCS"; part[2] = "S split"; part[3] = "K skip";
        return 4;
    }
    static uint16_t of = WC_NONE;                    /* world-lows: the list these are of. The table never changes, so once a list */
    static bool unsure, two, data, tone;
    if (of != base) {
        unsure = two = data = tone = false;
        for (uint16_t i = 0; i < count; i++) {
            const uint8_t b = wc_bits((uint16_t)(base + i));
            unsure |= (b & WC_UNSURE) != 0u;
            data |= (b & WC_DATA) != 0u;
            tone |= WC_TONE(b) != 0u;
            two |= (wc_get((uint16_t)(base + i))->flags & CHAN_FLAG_SPLIT) != 0u;
        }
        of = base;
    }
    if (unsure) part[n++] = "? 1 source";
    if (two)    part[n++] = "S 2 freq";
    if (data)   part[n++] = "K data";
    if (tone)   part[n++] = "T tone";
    return n;
}

/* chan-txoff (chanui.h) */
_Static_assert(CHANUI_ON_NONE == WC_NONE, "no channel");
void chanui_set_on(struct chanui *u, uint16_t idx) { u->on = idx < u->count || wc_has(idx) ? idx : CHANUI_ON_NONE; }
void chanui_scan_on(struct chanui *u, uint16_t idx) { u->scan_on = idx < u->count || wc_has(idx) ? idx : CHANUI_ON_NONE; }
void chanui_back(struct chanui *u, uint16_t idx)
{
    if (!chanui_usable(idx) || u->state != CUI_VFO) return;
    u->cur = idx;
    u->state = CUI_CHAN;
}
bool chanui_freq_moved(struct chanui *u, uint32_t from_hz, uint32_t to_hz)
{
    if (u->scanning || from_hz == to_hz) return false;   /* recall-keyed-8: `on` is the glue's apply's own */
    /* review-251b R11 (the owner, 21 Dec 2026): channel mode, its menu, pick, name entry or list with it, gives way
     * to VFO mode at the new frequency, as A/B leaves it; a list opened from the VFO stays up */
    if (u->list ? u->list_from != CUI_CHAN : u->state == CUI_VFO) return false;
    if (u->list) { u->list = 0; u->cur = u->list_back; }
    u->renaming = 0;
    u->confirm = 0;
    u->state = CUI_VFO;
    return true;
}

/* a built-in channel is never TX off: no address of one passes i < count, and nothing here may read the table (bank 2) */
static bool row_off(const struct chanui *u, uint16_t i)
{
    return i < u->count && chanui_in_use(i) && (chan_get(i)->flags & CHAN_FLAG_TX_OFF) != 0;
}
bool chanui_tx_off(const struct chanui *u) { return row_off(u, u->on) || (u->scanning && row_off(u, u->scan_on)); }

uint16_t chanui_gone(struct chanui *u)
{
    if (u->state == CUI_VFO || (u->list && u->list_from != CUI_CHAN)) return CHANUI_ON_NONE;
    if (u->list) {   /* review-260f 7: the list from channel mode: the channel in use moves on as without the list */
        const int n = chanui_next(u->list_back, 1, u->count);
        if (n >= 0) { u->list_back = (uint16_t)n; return u->list_back; }
        u->list = 0;                                 /* none left: VFO mode, as the list's own Clear leaves it */
        u->cur = u->list_back;
        u->renaming = 0;
        u->confirm = 0;
        u->state = CUI_VFO;
        return CHANUI_ON_NONE;
    }
    u->renaming = 0;
    u->confirm = 0;
    const int n = chanui_next(u->cur, 1, u->count);
    if (n < 0) { u->state = CUI_VFO; return CHANUI_ON_NONE; }
    u->cur = (uint16_t)n;
    u->state = CUI_CHAN;
    return u->cur;
}

const char *const *chanui_bar(const struct chanui *u, unsigned *n)
{
    static const char *const scan[] = { "◀", "down", "▶", "up", "any other", "stop" };
    static const char *const chan[] = { "knob", "ch", "▶", "save", "hold ▶", "scan", "A/B", "VFO" };   /* MENU is on the channel's own line; 32 bytes fit in 3 or 4 pairs */
    static const char *const built[] = { "knob", "ch", "▶", "copy", "hold ▶", "scan", "A/B", "VFO" };
    static const char *const pick[] = { "knob", "ch", "MENU", "save here", "◀", "back", "A/B", "VFO" };
    static const char *const name[] = { "knob", "pick", "◀▶", "move", "MENU", "save", "A/B", "VFO" };
    static const char *const menu[] = { "knob", "row", "MENU", "change", "◀", "back", "A/B", "VFO" };
    static const char *const edit[] = { "knob", "value", "MENU", "done", "A/B", "VFO" };
    static const char *const ask[] = { "MENU", "yes", "◀", "no", "A/B", "VFO" };
#define BAR(a) (*n = (unsigned)(sizeof a / sizeof a[0] / 2u), a)
    *n = 0;
    if (u->scanning) return BAR(scan);
    if (u->list) return NULL;
    switch (u->state) {
    case CUI_CHAN:    if (wc_is(u->cur)) return BAR(built);
                      return BAR(chan);
    case CUI_PICK:    return BAR(pick);
    case CUI_NAME:    return BAR(name);
    case CUI_MENU:    return BAR(menu);
    case CUI_EDIT:    return BAR(edit);
    case CUI_CONFIRM: return BAR(ask);
    default:          return NULL;
    }
#undef BAR
}

enum chanui_act chanui_link_scan(struct chanui *u, uint8_t action, uint8_t kind, uint8_t down)
{
    const int8_t dir = down ? -1 : 1;
    if (action == CUI_LS_STOP) return u->scanning ? CUI_A_SCAN_STOP : CUI_A_NONE;   /* any other key stops it */
    if (action == CUI_LS_SKIP) {                                                     /* LEFT or RIGHT while scanning */
        if (!u->scanning) return CUI_A_NONE;
        u->scan_dir = dir;
        return down ? CUI_A_SCAN_DOWN : CUI_A_SCAN_UP;
    }
    if (action != CUI_LS_START || kind > CUI_LS_CHANNELS || u->scanning || chanui_in_list(u)) return CUI_A_NONE;
    if (u->state == CUI_VFO)
        u->scan_chan = kind == CUI_LS_KEYS ? u->scan_range != 0 : kind == CUI_LS_CHANNELS;
    else if (u->state == CUI_CHAN && kind != CUI_LS_BAND)
        u->scan_chan = 1;
    else
        return CUI_A_NONE;
    u->scan_dir = dir;
    u->last_stop = SCAN_STOP_NONE;
    return u->scan_chan ? CUI_A_SCAN_MEM : CUI_A_SCAN_BAND;
}
