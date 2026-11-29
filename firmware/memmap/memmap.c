/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: MEM fields to and from the channel record. See memmap.h.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "memmap.h"
#include "cat_proto.h"
#include <string.h>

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
        r->flags &= ~CHAN_FLAG_SKIP;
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
    if (chan_write_record(set->u.mem.index, &r) != 0) return OPE_BAD_VALUE;
    return memmap_get(set->u.mem.index, answer);
}
