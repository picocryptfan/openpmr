/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "menuwalk.h"
#include <stddef.h>

void mw_begin(struct mw_iter *it, mw_get_fn get, void *ctx)
{
    it->get = get; it->ctx = ctx; it->depth = 1; it->grp[0] = 0; it->idx[0] = 0; it->pos = 0;
}

uint16_t mw_id(const struct mw_desc *d, uint16_t pos)
{
    switch (d->kind) {
    case MW_GROUP: return (uint16_t)(MW_ID_GROUP | (d->number & 0x3FFFu));
    case MW_INFO:  return (uint16_t)(MW_ID_INFO | (d->number & 0x1FFFu));
    case MW_TEXT:  return (uint16_t)(MW_ID_TEXT | (pos & 0x1FFFu));
    default:       return (uint16_t)(d->number & 0x7FFFu);
    }
}

bool mw_next(struct mw_iter *it, struct mw_entry *e)
{
    while (it->depth) {
        const uint8_t k = (uint8_t)(it->depth - 1u);
        struct mw_desc d;
        if (!it->get(it->ctx, it->grp[k], it->idx[k], &d) || d.kind == MW_STOP) {
            it->depth--;
            continue;
        }
        it->idx[k]++;
        if (d.kind == MW_SEP || d.kind == MW_BLANK)
            continue;
        e->d = d;
        e->row = MW_ROW_MENU;
        e->pos = it->pos++;
        e->id = mw_id(&d, e->pos);
        e->parent = d.group == 0 ? 0 : (uint16_t)(MW_ID_GROUP | (d.group & 0x3FFFu));
        if (d.kind == MW_GROUP && it->depth < MW_DEPTH) {
            bool loop = false;                  /* a group inside itself is listed, not entered */
            for (uint8_t j = 0; j < it->depth; j++)
                loop |= it->grp[j] == d.number;
            if (!loop) {
                it->grp[it->depth] = d.number;
                it->idx[it->depth] = 0;
                it->depth++;
            }
        }
        return true;
    }
    return false;
}

bool mw_find(mw_get_fn get, void *ctx, uint16_t id, struct mw_entry *e)
{
    struct mw_iter it;
    mw_begin(&it, get, ctx);
    while (mw_next(&it, e))
        if (e->id == id)
            return true;
    return false;
}

uint8_t mw_kind(uint16_t src_kind, bool probed, int32_t lo, int32_t hi, const char *text, bool action)
{
    if (src_kind == MW_GROUP) return MW_K_GROUP;
    if (src_kind != MW_ITEM) return MW_K_INFO;
    if (action) return MW_K_ACTION;
    if (!probed) return MW_K_LIST;              /* only its text counts, stepped */
    if (lo == 0 && hi == 1) return MW_K_ONOFF;
    while (text && *text == ' ') text++;
    const char c = text ? *text : 0;
    return (c >= '0' && c <= '9') || c == '-' || c == '+' ? MW_K_NUMBER : MW_K_LIST;
}

int mw_can_change(uint8_t kind, uint8_t flags, bool tx_busy)
{
    if (kind == MW_K_GROUP || kind == MW_K_INFO || kind == MW_K_ACTION || !(flags & 0x01u))
        return MW_ERR_BAD;                      /* read-only, or not in the menu now */
    if ((flags & 0x02u) && tx_busy)
        return MW_ERR_BUSY;
    return 0;
}

int mw_check_value(bool has_value, int32_t v, int32_t lo, int32_t hi)
{
    return has_value && v >= lo && v <= hi ? 0 : MW_ERR_BAD;
}

int mw_toward(int32_t before, int32_t now, int32_t target, int first_dir, unsigned n)
{
    if (now == target || n >= MW_SET_MAX)
        return 0;
    if (n > 0 && now == before)
        return 0;                               /* the step moved nothing: an end */
    const int dir = now < target ? 1 : -1;
    return first_dir && dir != first_dir ? 0 : dir;   /* stepped past: off the item's grid */
}

void mw_set_start(struct mw_set *s, int32_t now, int32_t target)
{
    s->on = true;
    s->first = 0;
    s->n = 0;
    s->before = now;
    s->target = target;
    s->steps = false;
    s->left = 0;
}

void mw_step_start(struct mw_set *s, int steps)
{
    s->on = steps != 0;
    s->first = steps > 0 ? 1 : -1;
    s->n = 0;
    s->before = s->target = 0;
    s->steps = true;
    s->left = (unsigned)(steps > 0 ? steps : -steps);
}

int mw_set_next(struct mw_set *s, int32_t now)
{
    if (s->steps) {
        if (!s->on || !s->left) {
            s->on = false;
            return 0;
        }
        s->left--;
        s->n++;
        return s->first;
    }
    const int d = s->on ? mw_toward(s->before, now, s->target, s->first, s->n) : 0;
    if (!d) {
        s->on = false;
        return 0;
    }
    if (!s->first)
        s->first = d;
    s->before = now;
    s->n++;
    return d;
}

unsigned mw_pass_steps(bool tx_busy) { return tx_busy ? MW_PASS_STEPS_TX : MW_PASS_STEPS; }

uint16_t mw_hash(const char *text, int32_t v)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < 4; i++) { h ^= (uint8_t)((uint32_t)v >> (8 * i)); h *= 16777619u; }
    while (text && *text) { h ^= (uint8_t)*text++; h *= 16777619u; }
    const uint16_t r = (uint16_t)(h ^ (h >> 16));
    return r ? r : 1u;
}

/* ---- the settings table on the link ---- */
uint16_t mw_row_id(unsigned row)
{
    const unsigned key = st_table[row].key;
    return (uint16_t)(key >= ST_KEY_NONE ? key : MW_ID_ROW + key);
}

uint8_t mw_row_kind(unsigned row)
{
    switch (st_table[row].kind) {
    case ST_LIST:   return MW_K_LIST;
    case ST_NUM:    return MW_K_NUMBER;
    case ST_ONOFF:  return MW_K_ONOFF;
    case ST_TEXT:   return MW_K_TEXT;
    case ST_ACTION: return MW_K_ACTION;
    default:        return MW_K_INFO;
    }
}

uint8_t mw_row_flags(unsigned row)
{
    const uint8_t f = st_table[row].flags;
    return (uint8_t)(MW_MF_ON | ((f & ST_F_TX) ? MW_MF_TX : 0u) | ((f & ST_F_RESTART) ? MW_MF_RESTART : 0u));
}

void mw_all_begin(struct mw_all *a, unsigned model)
{
    a->pos = 0; a->r = 0; a->model = (uint8_t)model; a->group = 0xFFu;
}

/* The settings table's groups and rows on this model, in order: the whole menu (menu-out: UHSDR's tree is gone). */
bool mw_all_next(struct mw_all *a, struct mw_entry *e)
{
    unsigned r = a->r;
    while (r < ST_ROWS && !(st_table[r].models & a->model))
        r++;
    if (r >= ST_ROWS) {
        a->r = (uint16_t)r;
        return false;
    }
    const st_entry_t *s = &st_table[r];
    e->pos = a->pos++;
    if (s->group != a->group) {         /* a group comes before its first row; empty groups are left out */
        a->group = s->group;
        a->r = (uint16_t)r;
        e->row = MW_ROW_GROUP; e->id = (uint16_t)(MW_ID_SGROUP + s->group + 1u); e->parent = 0;
        e->d.group = 0; e->d.kind = MW_GROUP; e->d.number = s->group; e->d.ref = &st_groups[s->group];
        return true;
    }
    a->r = (uint16_t)(r + 1u);
    e->row = (int16_t)r; e->id = mw_row_id(r); e->parent = (uint16_t)(MW_ID_SGROUP + s->group + 1u);
    e->d.group = s->group; e->d.kind = s->kind == ST_INFO ? MW_INFO : MW_ITEM; e->d.number = s->key; e->d.ref = s;
    return true;
}

bool mw_all_find(unsigned model, uint16_t id, struct mw_entry *e)
{
    struct mw_all a;
    mw_all_begin(&a, model);
    while (mw_all_next(&a, e))
        if (e->id == id)
            return true;
    return false;
}

int mw_row_value(unsigned row, bool tx_busy, int32_t *v)
{
    const uint8_t k = mw_row_kind(row);
    const int r = k == MW_K_TEXT ? MW_ERR_BAD : mw_can_change(k, mw_row_flags(row), tx_busy);
    if (r == 0)
        *v = st_clamp(row, *v);                 /* the radio's own range, as its page keeps it */
    return r;
}

int mw_row_steps(unsigned row, bool tx_busy, int steps, int32_t *v)
{
    const int r = steps == 0 ? MW_ERR_BAD : mw_row_value(row, tx_busy, v);
    for (int i = 0; r == 0 && i < (steps < 0 ? -steps : steps); i++)
        *v = st_step(row, *v, steps < 0 ? -1 : 1);
    return r;
}

/* The rows an FT-817 write never sets, the grant or not (review of #347): one 5-byte command with no question asked, and
 * some FT-817 programs write the EEPROM blind. The Transmit page (TX lock, TX range, Region, the SWR, watt and heat
 * trips, the TX timer, VOX), the Links page (RS-232, PTT by RTS, the CAT sandbox, USB control), A-CALL, and the two
 * other rows that make the radio send by itself or for a computer. A new row on those pages is refused too.
 * ft817-supply: and the calibrations, saved like any row: the voltmeter's is what the TX supply check reads, "Low
 * voltage at" is the firmware update's battery limit, the rest are UHSDR's Calib_Val rows. And the two rows that say
 * which radio this is, which pick the power tables and relays: the RX filter model, and Model check, whose answer
 * lets a radio with another model's settings transmit. And the FT8 TX watchdog, a send limit like the TX timer. */
static bool mw_ee_cal(unsigned row)
{
    return row == ST_R_VOLT_CAL || (row >= ST_R_USER_RXF && row <= ST_R_USER_DBM) || row == ST_R_LOWV_AT || row == ST_R_DBM_CAL || row == ST_R_FREQ_CAL
        || row == ST_R_RTC_CAL || (row >= ST_R_RXIQ0 && row <= ST_R_TXIQ19);
}

static bool mw_ee_never(unsigned row)
{
    const unsigned group = st_table[row].group;
    return mw_ee_cal(row) || row == ST_R_RX_MODEL || row == ST_R_MODEL_ASK || group == st_table[ST_R_TXLOCK].group || group == st_table[ST_R_USB_CONTROL].group
        || group == st_table[ST_R_ACL_MODE].group || row == ST_R_APRS_INT || row == ST_R_KISS || row == ST_R_FT8_WD;
}

int mw_ee_write(unsigned model, uint16_t slot, uint16_t raw, bool keyed, bool granted, mw_ee_set_fn set)
{
    if (!granted)
        return MW_ERR_LISTEN;
    if (keyed)
        return MW_ERR_BUSY;
    if (slot >= ST_KEY_NONE)                    /* ST_KEY_NONE + n: a row with no store slot */
        return MW_ERR_BAD;
    for (unsigned i = 0; i < ST_ROWS; i++)
    {
        const st_entry_t *r = &st_table[i];
        if (r->key != slot || !(r->models & model))
            continue;
        if (mw_ee_never(i))                     /* fix-347-2: USB control, the grant's own setting, first */
            return MW_ERR_BAD;
        if (r->lo < INT16_MIN || r->hi > (int32_t)UINT16_MAX)
            return MW_ERR_BAD;
        int32_t v = r->lo < 0 ? (int32_t)(int16_t)raw : (int32_t)raw;   /* a signed row is stored as int16 */
        const int x = mw_row_value(i, keyed, &v);
        return x ? x : set(i, v);
    }
    return MW_ERR_BAD;
}

const char *mw_ee_note(unsigned model, uint16_t slot)
{
    for (unsigned i = 0; slot < ST_KEY_NONE && i < ST_ROWS; i++)
        if (st_table[i].key == slot && (st_table[i].models & model) && mw_ee_never(i))
            return mw_ee_cal(i) ? "FT-817 CAT: calibration not changed" : "FT-817 CAT: that setting not changed";
    return NULL;
}

int mw_action_step(struct mw_arm *a, unsigned row, int port, int steps, bool tx_busy, uint32_t now_ms)
{
    const bool asked = a->on && a->row == row && a->port == port && now_ms - a->at_ms <= MW_ARM_MS;
    a->on = 0;
    if (row != ST_R_CHAN_IMPORT && row != ST_R_CHAN_SETS && row != ST_R_PT_SAVE) return MW_ERR_BAD;   /* the others open a page */
    if (steps != 1) return MW_ERR_BAD;
    if (tx_busy) return MW_ERR_BUSY;
    if (asked || row == ST_R_PT_SAVE) return MW_ACT_RUN;   /* #66 round 7: Save point runs at once, as its page does */
    a->on = 1; a->port = (int8_t)port; a->row = (uint16_t)row; a->at_ms = now_ms;
    return MW_ACT_ASK;
}

const char *mw_action_text(unsigned row)
{
    return row == ST_R_CHAN_IMPORT ? "Replaces every channel stored" : "";
}

int mw_row_text(unsigned row, bool tx_busy, unsigned n)
{
    if (mw_row_kind(row) != MW_K_TEXT || n > (unsigned)st_table[row].hi)   /* the row's own length (16 for the FT8 station) */
        return MW_ERR_BAD;
    return (st_table[row].flags & ST_F_TX) && tx_busy ? MW_ERR_BUSY : 0;
}

uint16_t mw_reply_seen(struct mw_owed *o, uint16_t seen, uint16_t h, uint16_t id, int from)
{
    if (seen == h)
        return h;                           /* no change: nothing owed */
    for (unsigned i = 0; i < o->n; i++)
        if (o->id[i] == id) { o->from[i] = (int8_t)(from < 0 ? -1 : from); return h; }
    if (o->n >= MW_OWED_MAX)
        return seen;                        /* full: the scan pushes it to every port, the asker too */
    o->id[o->n] = id; o->from[o->n] = (int8_t)(from < 0 ? -1 : from); o->n++;
    return h;
}

int mw_owed_peek(const struct mw_owed *o, uint16_t *id, int *from)
{
    if (o->n == 0)
        return 0;
    *id = o->id[0]; *from = o->from[0];
    return 1;
}

void mw_owed_drop(struct mw_owed *o)
{
    if (o->n == 0)
        return;
    for (unsigned i = 1; i < o->n; i++) { o->id[i - 1] = o->id[i]; o->from[i - 1] = o->from[i]; }
    o->n--;
}
