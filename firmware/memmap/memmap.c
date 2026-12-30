/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: MEM fields to and from the channel record. See memmap.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "memmap.h"
#include "cat_proto.h"
#include "chanui.h"
#include <string.h>
#include <stddef.h>

static bool rec_is_dmr(const chan_record_t *r) { return ((const uint8_t *)r)[0x26] != 0; }

/* UHSDR's CTCSS table in 0.1 Hz, index 1..55 (0 is none), as the stock record indexes it:
 * the 50 standard tones and 150.0 (25), 213.8 (45), 221.3 (47), 237.1 (51), 245.5 (53) */
static const uint16_t TONES[MEMMAP_TONES] = {
     670,  693,  719,  744,  770,  797,  825,  854,  885,  915,  948,  974, 1000, 1035, 1072, 1109, 1148,
    1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773,
    1799, 1835, 1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2138, 2181, 2213, 2257, 2291, 2336, 2371,
    2418, 2455, 2503, 2541 };

/* protocol: 0 LSB, 1 USB, 2 CW, 3 CW reverse, 4 AM, 5 FM, 6 digital LSB, 7 digital USB */
uint8_t memmap_mode_to_op(uint8_t m)
{
    switch (m) {
    case CAT_M_LSB: return 0;
    case CAT_M_USB: return 1;
    case CAT_M_CWL: return 2;
    case CAT_M_CWR: return 3;
    case CAT_M_AM:  return 4;
    case CAT_M_DIGI: return 7;
    default:        return 5;   /* NFM, wide FM, packet, DMR */
    }
}

uint8_t memmap_mode_from_op(uint8_t m)
{
    static const uint8_t TO_REC[OPROTO_MODE_MAX + 1] = { CAT_M_LSB, CAT_M_USB, CAT_M_CWL, CAT_M_CWR, CAT_M_AM,
                                                         CAT_M_NFM, CAT_M_DIGI, CAT_M_DIGI };
    return m <= OPROTO_MODE_MAX ? TO_REC[m] : CAT_M_NFM;
}

uint16_t memmap_tone_dhz(uint32_t i) { return i >= 1 && i <= MEMMAP_TONES ? TONES[i - 1] : 0; }

int memmap_tone_index(uint16_t dhz)
{
    if (!dhz) return 0;
    for (unsigned i = 0; i < MEMMAP_TONES; i++) if (TONES[i] == dhz) return (int)i + 1;
    return -1;
}

void memmap_to_mem(const chan_record_t *r, uint16_t idx, struct oproto_msg *m)
{
    memset(m, 0, sizeof *m);
    m->type = OP_MEM;
    m->u.mem.index = idx;
    m->u.mem.flags = (uint8_t)((r->rx_hz ? 1u : 0u) | ((r->flags & CHAN_FLAG_SKIP) ? 2u : 0u));
    m->u.mem.rx_hz = r->rx_hz;
    m->u.mem.tx_hz = r->tx_hz;
    m->u.mem.mode = memmap_mode_to_op(r->rx_mode);
    m->u.mem.tone_dhz = memmap_tone_dhz(r->tx_ctcss);
    uint8_t n = 0;
    while (n < CHAN_NAME_LEN && r->name[n]) n++;
    m->u.mem.name_len = n;
    m->u.mem.name = (const uint8_t *)r->name;
}

int memmap_from_mem(chan_record_t *r, const struct oproto_msg *m, const struct memmap_limits *lim)
{
    const uint8_t f = m->u.mem.flags;
    if (m->u.mem.index >= CHAN_COUNT || (f & ~3u)) return OPE_BAD_VALUE;
    if (!(f & 1u)) {                                   /* not in use: the channel is cleared */
        r->rx_hz = r->tx_hz = 0;
        memset(r->name, 0, CHAN_NAME_LEN);
        r->flags &= ~(CHAN_FLAG_SKIP | CHAN_FLAG_LEVELS);
        return OPE_OK;
    }
    if (m->u.mem.mode > OPROTO_MODE_MAX || m->u.mem.name_len > CHAN_NAME_LEN) return OPE_BAD_VALUE;
    if (m->u.mem.name_len && !m->u.mem.name) return OPE_BAD_VALUE;
    if (m->u.mem.rx_hz < lim->lo_hz || m->u.mem.rx_hz > lim->hi_hz) return OPE_BAD_VALUE;
    if (m->u.mem.tx_hz < lim->lo_hz || m->u.mem.tx_hz > lim->hi_hz) return OPE_BAD_VALUE;
    int tone = memmap_tone_index(m->u.mem.tone_dhz);
    if (tone < 0) return OPE_BAD_VALUE;
    for (unsigned i = 0; i < m->u.mem.name_len; i++)
        if (m->u.mem.name[i] < 0x20 || m->u.mem.name[i] > 0x7E) return OPE_BAD_VALUE;

    if (r->rx_hz != m->u.mem.rx_hz) r->flags &= ~CHAN_FLAG_LEVELS;   /* another channel here now: not the old one's levels */
    r->rx_hz = m->u.mem.rx_hz;
    r->tx_hz = m->u.mem.tx_hz;
    if (memmap_mode_to_op(r->rx_mode) != m->u.mem.mode) r->rx_mode = memmap_mode_from_op(m->u.mem.mode);
    if (memmap_mode_to_op(r->tx_mode) != m->u.mem.mode) r->tx_mode = memmap_mode_from_op(m->u.mem.mode);
    r->tx_ctcss = (uint32_t)tone;
    memset(r->name, 0, CHAN_NAME_LEN);
    if (m->u.mem.name_len) memcpy(r->name, m->u.mem.name, m->u.mem.name_len);
    if (f & 2u) r->flags |= CHAN_FLAG_SKIP; else r->flags &= ~CHAN_FLAG_SKIP;
    return OPE_OK;
}

int memmap_get(uint16_t idx, struct oproto_msg *answer)
{
    if (idx >= CHAN_COUNT) return OPE_BAD_VALUE;
    memmap_to_mem(chan_get(idx), idx, answer);
    return OPE_OK;
}

int memmap_set(const struct oproto_msg *set, const struct memmap_limits *lim, struct oproto_msg *answer)
{
    if (set->u.mem.index >= CHAN_COUNT) return OPE_BAD_VALUE;
    chan_record_t r = *chan_get(set->u.mem.index);
    int e = memmap_from_mem(&r, set, lim);
    if (e != OPE_OK) return e;
    e = chan_write_record(set->u.mem.index, &r);
    if (e) return e == CHAN_NOT_STORED ? OPE_NOT_STORED : OPE_BAD_VALUE;
    return memmap_get(set->u.mem.index, answer);
}

/* ---- protocol 1.1 channels ---- */

/* block offsets of the bytes the named tags carry (raw zeroes them) */
#define R_NUMBER 0x24u
#define R_DMR    0x26u
#define R_NAME   0x27u   /* a DMR channel: call format?, call id BE, own id BE, RX cc, TX cc, slot, format */
#define R_DMR_END 0x34u
static uint8_t named_mask(size_t i)
{
    if (i >= R_NUMBER && i < R_DMR_END) return 0xFF;                       /* number, DMR flag, name or DMR */
    if (i >= offsetof(chan_record_t, rx_hz) && i < offsetof(chan_record_t, rx_hz) + 8) return 0xFF;
    if (i == offsetof(chan_record_t, rx_mode) || i == offsetof(chan_record_t, tx_mode)) return 0xFF;
    if (i == offsetof(chan_record_t, flags)) return (uint8_t)CHAN_FLAG_SPLIT;
    if (i == offsetof(chan_record_t, flags) + 3) return (uint8_t)((CHAN_FLAG_SKIP | CHAN_FLAG_TX_OFF) >> 24);
    if (i >= offsetof(chan_record_t, tx_ctcss) && i < offsetof(chan_record_t, tx_ctcss) + 8) return 0xFF;
    if (i == offsetof(chan_record_t, band)) return 0xFF;
    return 0;
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

uint8_t memmap_chan_mode_to_op(uint8_t m)
{
    switch (m) {
    case CAT_M_WFM: return 8;
    case CAT_M_DMR: return 9;
    case CAT_M_PKT: return 10;
    default:        return memmap_mode_to_op(m);
    }
}

uint8_t memmap_chan_mode_from_op(uint8_t m)
{
    switch (m) {
    case 8:  return CAT_M_WFM;
    case 9:  return CAT_M_DMR;
    case 10: return CAT_M_PKT;
    default: return memmap_mode_from_op(m);
    }
}

void memmap_chan_info(const struct memmap_chan_limits *lim, struct oproto_chan_info *o)
{
    memset(o, 0, sizeof *o);
    o->count = CHAN_COUNT; o->name_len = CHAN_NAME_LEN; o->raw_len = CHAN_RECORD_SIZE; o->fields = MEMMAP_CHAN_FIELDS;
    if (chanui_power_steps_on()) o->fields |= OPROTO_TAG_BIT(OPT_POWER_STEP);   /* chan-steps */
    if (chanui_watts_on()) o->fields |= OPROTO_TAG_BIT(OPT_WATTS);   /* watts-app */
    for (unsigned i = 0; i < OPROTO_TONES; i++)
        if (memmap_tone_index(oproto_tones[i]) > 0) o->tones[i / 8] |= (uint8_t)(1u << (i % 8));
    o->n_ranges = lim->n_ranges > OPROTO_CHAN_RANGES ? OPROTO_CHAN_RANGES : lim->n_ranges;
    for (unsigned i = 0; i < o->n_ranges; i++) { o->range[i].lo_hz = lim->range[i].lo_hz; o->range[i].hi_hz = lim->range[i].hi_hz; }
}

int memmap_to_chan(const chan_record_t *r, bool with_raw, int step, int dw, uint8_t *p, size_t cap)
{
    struct oproto_chan c;
    memset(&c, 0, sizeof c);
    const uint8_t *b = (const uint8_t *)r;
    uint8_t raw[CHAN_RECORD_SIZE];
    c.have = OPROTO_TAG_BIT(OPT_RX_HZ);
    if (r->rx_hz) {
        c.have |= OPROTO_TAG_BIT(OPT_TX_HZ) | OPROTO_TAG_BIT(OPT_MODE) | OPROTO_TAG_BIT(OPT_RX_TONE) |
                  OPROTO_TAG_BIT(OPT_TX_TONE) | OPROTO_TAG_BIT(OPT_OFFSET_HZ) | OPROTO_TAG_BIT(OPT_FLAGS);
        c.rx_hz = r->rx_hz; c.tx_hz = r->tx_hz; c.offset_hz = (int32_t)(r->tx_hz - r->rx_hz);
        c.mode = b[R_DMR] ? 9 : memmap_chan_mode_to_op(r->rx_mode);
        c.rx_tone = memmap_tone_dhz(r->rx_ctcss); c.tx_tone = memmap_tone_dhz(r->tx_ctcss);
        c.flags = (uint8_t)(((r->flags & CHAN_FLAG_SKIP) ? OPROTO_CF_SKIP : 0) | ((r->flags & CHAN_FLAG_TX_OFF) ? OPROTO_CF_TX_OFF : 0));
        if (step >= 0) { c.have |= OPROTO_TAG_BIT(OPT_POWER_STEP); c.power_step = (uint8_t)step; }
        if (dw >= 0) { c.have |= OPROTO_TAG_BIT(OPT_WATTS); c.watts_dw = (uint16_t)dw; }
        if (b[R_DMR]) {
            c.have |= OPROTO_TAG_BIT(OPT_DMR_OWN) | OPROTO_TAG_BIT(OPT_DMR_CALL) | OPROTO_TAG_BIT(OPT_DMR_TYPE) |
                      OPROTO_TAG_BIT(OPT_DMR_CC) | OPROTO_TAG_BIT(OPT_DMR_SLOT);
            c.dmr_call = be32(b + R_NAME + 1); c.dmr_own = be32(b + R_NAME + 5);
            c.dmr_cc = b[R_NAME + 9] & 0x0F; c.dmr_slot = b[R_NAME + 11] == 2 ? 2 : 1; c.dmr_type = b[R_NAME + 12] > 2 ? 0 : b[R_NAME + 12];
        } else {
            c.have |= OPROTO_TAG_BIT(OPT_NAME);
            while (c.name_len < CHAN_NAME_LEN && r->name[c.name_len]) c.name_len++;
            c.name = (const uint8_t *)r->name;
        }
        if (with_raw) {
            for (size_t i = 0; i < CHAN_RECORD_SIZE; i++) raw[i] = (uint8_t)(b[i] & ~named_mask(i));
            c.have |= OPROTO_TAG_BIT(OPT_RAW); c.raw = raw; c.raw_len = CHAN_RECORD_SIZE;
        }
    }
    return oproto_chan_tags(&c, p, cap);
}

static bool in_ranges(uint32_t hz, const struct memmap_chan_limits *lim)
{
    for (unsigned i = 0; i < lim->n_ranges && i < OPROTO_CHAN_RANGES; i++)
        if (hz >= lim->range[i].lo_hz && hz <= lim->range[i].hi_hz) return true;
    return false;
}

int memmap_from_chan(chan_record_t *rec, const struct oproto_chan *c, const struct memmap_chan_limits *lim)
{
    chan_record_t t = *rec;
    uint8_t *b = (uint8_t *)&t;
#define HAS(tag) (c->have & OPROTO_TAG_BIT(tag))
    if (HAS(OPT_RX_HZ) && c->rx_hz == 0) {           /* RX 0 clears the channel */
        uint16_t number; memcpy(&number, b + R_NUMBER, 2);
        memset(&t, 0, sizeof t); memcpy(b + R_NUMBER, &number, 2);
        *rec = t;
        return OPE_OK;
    }
    if (HAS(OPT_RAW)) {
        if (c->raw_len != CHAN_RECORD_SIZE) return OPE_BAD_VALUE;
        for (size_t i = 0; i < CHAN_RECORD_SIZE; i++) {
            uint8_t m = named_mask(i);
            b[i] = (uint8_t)((b[i] & m) | (c->raw[i] & ~m));
        }
    }
    if (HAS(OPT_RX_HZ)) { if (!in_ranges(c->rx_hz, lim)) return OPE_BAD_VALUE; t.rx_hz = c->rx_hz; }
    if (!t.rx_hz) return OPE_BAD_VALUE;                /* an empty channel needs its RX first */
    if (t.rx_hz != rec->rx_hz && !HAS(OPT_RAW)) t.flags &= ~CHAN_FLAG_LEVELS;   /* another channel here now, or a new one: levels only from a backup's raw bytes */
    if (HAS(OPT_TX_HZ)) {
        if (HAS(OPT_OFFSET_HZ) && c->tx_hz != (uint32_t)(t.rx_hz + (uint32_t)c->offset_hz)) return OPE_BAD_VALUE;
        t.tx_hz = c->tx_hz;
    } else if (HAS(OPT_OFFSET_HZ)) {
        t.tx_hz = t.rx_hz + (uint32_t)c->offset_hz;
    } else if (!rec->rx_hz) {
        t.tx_hz = t.rx_hz;                              /* a new channel: simplex */
    }
    if (!in_ranges(t.tx_hz, lim)) return OPE_BAD_VALUE;
    if (HAS(OPT_MODE)) {
        b[R_DMR] = c->mode == 9;
        t.rx_mode = t.tx_mode = memmap_chan_mode_from_op(c->mode);
        if (c->mode == 5 && rec->rx_mode == CAT_M_NFM) t.rx_mode = t.tx_mode = CAT_M_NFM;
    } else if (!rec->rx_hz) {
        t.rx_mode = t.tx_mode = CAT_M_NFM;
    }
    if (HAS(OPT_RX_TONE)) { int i = memmap_tone_index(c->rx_tone); if (i < 0) return OPE_BAD_VALUE; t.rx_ctcss = (uint32_t)i; }
    if (HAS(OPT_TX_TONE)) { int i = memmap_tone_index(c->tx_tone); if (i < 0) return OPE_BAD_VALUE; t.tx_ctcss = (uint32_t)i; }
    if (HAS(OPT_FLAGS)) {
        if (c->flags & OPROTO_CF_SKIP) t.flags |= CHAN_FLAG_SKIP; else t.flags &= ~CHAN_FLAG_SKIP;
        if (c->flags & OPROTO_CF_TX_OFF) t.flags |= CHAN_FLAG_TX_OFF; else t.flags &= ~CHAN_FLAG_TX_OFF;   /* chan-txoff */
    }
    if (b[R_DMR]) {
        if (HAS(OPT_NAME) && c->name_len) return OPE_BAD_VALUE;   /* a DMR channel's fields overlay the name */
        if (HAS(OPT_MODE) && !rec_is_dmr(rec)) memset(b + R_NAME, 0, R_DMR_END - R_NAME);
        if (HAS(OPT_DMR_CALL)) put_be32(b + R_NAME + 1, c->dmr_call);
        if (HAS(OPT_DMR_OWN)) put_be32(b + R_NAME + 5, c->dmr_own);
        if (HAS(OPT_DMR_CC)) b[R_NAME + 9] = b[R_NAME + 10] = c->dmr_cc;
        if (HAS(OPT_DMR_SLOT)) b[R_NAME + 11] = c->dmr_slot;
        if (HAS(OPT_DMR_TYPE)) b[R_NAME + 12] = c->dmr_type;
    } else {
        if (HAS(OPT_DMR_OWN) || HAS(OPT_DMR_CALL) || HAS(OPT_DMR_CC) || HAS(OPT_DMR_SLOT) || HAS(OPT_DMR_TYPE))
            return OPE_BAD_VALUE;
        if (HAS(OPT_MODE) && rec_is_dmr(rec)) memset(b + R_NAME, 0, R_DMR_END - R_NAME);
        if (HAS(OPT_NAME)) {
            if (c->name_len > CHAN_NAME_LEN) return OPE_BAD_VALUE;
            memset(t.name, 0, CHAN_NAME_LEN);
            if (c->name_len) memcpy(t.name, c->name, c->name_len);
        }
    }
#undef HAS
    *rec = t;
    return OPE_OK;
}

int memmap_chan_get(uint16_t idx, uint8_t *buf, size_t cap, struct oproto_msg *answer)
{
    if (idx >= CHAN_COUNT) return OPE_BAD_VALUE;
    const int st = chanui_power_steps_on() ? chanui_ext_step(idx) : -1;   /* chan-steps */
    const int dw = chanui_watts_on() ? chanui_ext_dw(idx) : -1;            /* watts-app */
    int n = memmap_to_chan(chan_get(idx), true, st, dw, buf, cap);
    if (n < 0) n = memmap_to_chan(chan_get(idx), false, st, dw, buf, cap);
    if (n < 0) return OPE_BAD_LENGTH;
    memset(answer, 0, sizeof *answer);
    answer->type = OP_CHAN; answer->u.chan.index = idx; answer->u.chan.len = (uint16_t)n; answer->u.chan.tags = buf;
    return OPE_OK;
}

int memmap_chan_set(const struct oproto_msg *set, const struct memmap_chan_limits *lim, uint8_t *buf, size_t cap,
                    struct oproto_msg *answer)
{
    uint16_t idx = set->u.chan.index;
    if (idx >= CHAN_COUNT) return OPE_BAD_VALUE;
    struct oproto_chan c;
    int e = oproto_chan_parse(set->u.chan.tags, set->u.chan.len, true, &c);
    if (e != OPE_OK) return e;
    chan_record_t r = *chan_get(idx);
    const bool fresh = !chanui_in_use(idx);   /* chan-steps-3: a new channel's extension starts clean */
    e = memmap_from_chan(&r, &c, lim);
    if (e != OPE_OK) return e;
    const bool step = (c.have & OPROTO_TAG_BIT(OPT_POWER_STEP)) && chanui_power_steps_on();   /* chan-steps */
    const bool watts = (c.have & OPROTO_TAG_BIT(OPT_WATTS)) && chanui_watts_on();              /* watts-app */
    /* chan-capacity: the record and its ext are stored together or not at all, so NOT_STORED
     * means nothing changed (docs/protocol.md, CHAN_SET) */
    uint8_t x[CHAN_EXT_SIZE];
    int xs = 0;
    if (r.rx_hz && (fresh || step || watts)) {
        if (r.rx_hz == 0xFFFFFFFFu) return OPE_BAD_VALUE;   /* not in use: as chanui_link_ext */
        xs = chanui_ext_power_next(idx, fresh, step ? c.power_step : -1, watts ? c.watts_dw : -1, x);
        if (xs < 0) return OPE_BAD_VALUE;
    }
    const int w = xs ? chan_write_record_ext(idx, &r, x) : chan_write_record(idx, &r);
    if (w) return w == CHAN_NOT_STORED ? OPE_NOT_STORED : OPE_BAD_VALUE;
    return memmap_chan_get(idx, buf, cap, answer);
}

int memmap_chan_range(uint16_t first, uint16_t count, uint16_t *end)
{
    if (first >= CHAN_COUNT || !count) return OPE_BAD_VALUE;
    uint32_t e = (uint32_t)first + count;
    *end = (uint16_t)(e > CHAN_COUNT ? CHAN_COUNT : e);
    return OPE_OK;
}
