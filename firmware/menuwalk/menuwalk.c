/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "menuwalk.h"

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
