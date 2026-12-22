/* SPDX-License-Identifier: GPL-3.0-or-later
 * The paired devices and their roles (oppair.h). */
#include "oppair.h"
#include <string.h>

static void put32(uint8_t *b, uint32_t v)
{
    b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *b)
{
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

void oppair_init(struct oppair *p) { memset(p, 0, sizeof *p); }

void oppair_pack(const struct oppair_rec *r, uint8_t out[OPPAIR_REC])
{
    memset(out, 0, OPPAIR_REC);
    if (!r->present)
        return;
    out[0] = 1; out[1] = r->role; out[2] = r->name_len;
    put32(out + 4, r->id_low); put32(out + 8, r->id_high); put32(out + 12, r->expiry_s);
    memcpy(out + 16, r->name, r->name_len);
}

int oppair_unpack(const uint8_t in[OPPAIR_REC], struct oppair_rec *r)
{
    memset(r, 0, sizeof *r);
    if (in[0] == 0)
        return 0;
    if (in[0] != 1 || in[1] > OPPAIR_FULL || in[2] == 0 || in[2] > OPPAIR_NAME_MAX)
        return -1;
    r->present = 1; r->role = in[1]; r->name_len = in[2];
    r->id_low = get32(in + 4); r->id_high = get32(in + 8); r->expiry_s = get32(in + 12);
    memcpy(r->name, in + 16, r->name_len);
    return 0;
}

uint8_t oppair_find(const struct oppair *p, uint32_t id_low, uint32_t id_high, uint32_t now_s)
{
    for (uint8_t i = 0; i < OPPAIR_SLOTS; i++) {
        const struct oppair_rec *r = &p->rec[i];
        if (!r->present || r->id_low != id_low || r->id_high != id_high)
            continue;
        if (r->expiry_s && (now_s == 0 || now_s >= r->expiry_s))   /* remote-key-3: no clock, no expiry to trust */
            return OPPAIR_NONE;
        return i;
    }
    return OPPAIR_NONE;
}

uint8_t oppair_add(struct oppair *p, const struct oppair_rec *r)
{
    if (r->role > OPPAIR_FULL || r->name_len == 0 || r->name_len > OPPAIR_NAME_MAX)
        return OPPAIR_NONE;
    uint8_t slot = OPPAIR_NONE;
    for (uint8_t i = 0; i < OPPAIR_SLOTS && slot == OPPAIR_NONE; i++)
        if (p->rec[i].present && p->rec[i].id_low == r->id_low && p->rec[i].id_high == r->id_high)
            slot = i;                           /* the same device again: its record is replaced */
    for (uint8_t i = 0; i < OPPAIR_SLOTS && slot == OPPAIR_NONE; i++)
        if (!p->rec[i].present)
            slot = i;
    if (slot == OPPAIR_NONE)
        return OPPAIR_NONE;
    struct oppair_rec *d = &p->rec[slot];
    *d = *r;
    d->present = 1;
    memset(d->name + d->name_len, 0, OPPAIR_NAME_MAX - d->name_len);
    for (uint8_t i = 0; i < d->name_len; i++)
        if (d->name[i] < 0x20 || d->name[i] > 0x7E)
            d->name[i] = '?';
    return slot;
}

int oppair_revoke(struct oppair *p, uint8_t slot)
{
    if (slot == OPPAIR_ALL) {
        oppair_init(p);
        return 0;
    }
    if (slot >= OPPAIR_SLOTS)
        return -1;
    memset(&p->rec[slot], 0, sizeof p->rec[slot]);
    return 0;
}

uint8_t oppair_allows(bool remote, uint8_t role, uint8_t what)
{
    if (!remote)
        return OPPAIR_YES;                      /* at the radio or on its own cable: as today */
    if (what == OPPAIR_DO_POWER_OFF || what == OPPAIR_DO_CLOCK || role > OPPAIR_FULL)
        return OPPAIR_NO;                       /* nobody remote switches it off or sets the clock its expiry reads;
                                                   not paired: nothing */
    if (role == OPPAIR_GUEST)                   /* no keys either: they reach every menu */
        return what == OPPAIR_DO_FLASH || what == OPPAIR_DO_SETTING || what == OPPAIR_DO_TXPROT || what == OPPAIR_DO_PANEL
               ? OPPAIR_NO : OPPAIR_YES;
    return what == OPPAIR_DO_TXPROT ? OPPAIR_YES_SHOW : OPPAIR_YES;
}
