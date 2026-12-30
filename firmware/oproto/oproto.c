/* SPDX-License-Identifier: GPL-3.0-or-later
 * The open protocol's codec (docs/protocol.md). See oproto.h.
 */
#include <string.h>
#include "oproto.h"

uint16_t oproto_crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFu;
    static const uint16_t t[16] = {         /* four bits at a time: the I/Q stream sends 197 KB a second */
        0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50A5, 0x60C6, 0x70E7,
        0x8108, 0x9129, 0xA14A, 0xB16B, 0xC18C, 0xD1AD, 0xE1CE, 0xF1EF };
    while (n--) {
        const unsigned b = *p++;
        crc = (uint16_t)(((unsigned)crc << 4) ^ t[(crc >> 12) ^ (b >> 4)]);
        crc = (uint16_t)(((unsigned)crc << 4) ^ t[(crc >> 12) ^ (b & 15u)]);
    }
    return crc;
}

/* ---- tables ---- */

const uint16_t oproto_tones[OPROTO_TONES] = {
    670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148,
    1188, 1230, 1273, 1318, 1365, 1413, 1462, 1500, 1514, 1567, 1598, 1622, 1655, 1679, 1713, 1738, 1773,
    1799, 1835, 1862, 1899, 1928, 1966, 1995, 2035, 2065, 2107, 2138, 2181, 2213, 2257, 2291, 2336, 2371,
    2418, 2455, 2503, 2541 };
/* On the radio in flash sectors 8-9 (.bank2_ro, layout check 5): read only by chanui_text in the main loop. */
const uint16_t oproto_dcs[OPROTO_DCS_CODES]
#if defined(PMR171_BOARD) && defined(__arm__)
    __attribute__((section(".bank2_ro.oproto")))
#endif
    = {
    0023, 0025, 0026, 0031, 0032, 0036, 0043, 0047, 0051, 0053, 0054, 0065, 0071,
    0072, 0073, 0074, 0114, 0115, 0116, 0122, 0125, 0131, 0132, 0134, 0143, 0145,
    0152, 0155, 0156, 0162, 0165, 0172, 0174, 0205, 0212, 0223, 0225, 0226, 0243,
    0244, 0245, 0246, 0251, 0252, 0255, 0261, 0263, 0265, 0266, 0271, 0274, 0306,
    0311, 0315, 0325, 0331, 0332, 0343, 0346, 0351, 0356, 0364, 0365, 0371, 0411,
    0412, 0413, 0423, 0431, 0432, 0445, 0446, 0452, 0454, 0455, 0462, 0464, 0465,
    0466, 0503, 0506, 0516, 0523, 0526, 0532, 0546, 0565, 0606, 0612, 0624, 0627,
    0631, 0632, 0654, 0662, 0664, 0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754 };

/* ---- payloads ---- */

struct wr { uint8_t *p; size_t cap, n; int bad; };
static void w8(struct wr *w, uint32_t v) { if (w->n + 1 > w->cap) { w->bad = 1; return; } w->p[w->n++] = (uint8_t)v; }
static void w16(struct wr *w, uint32_t v) { w8(w, v & 0xFFu); w8(w, (v >> 8) & 0xFFu); }
static void w32(struct wr *w, uint32_t v) { w16(w, v & 0xFFFFu); w16(w, v >> 16); }
static void wbytes(struct wr *w, const uint8_t *b, size_t n)
{
    if (n && !b) { w->bad = 1; return; }
    if (w->n + n > w->cap) { w->bad = 1; return; }
    if (n) memcpy(w->p + w->n, b, n);
    w->n += n;
}

struct rd { const uint8_t *p; size_t n, i; int bad; };
static uint8_t r8(struct rd *r) { if (r->i + 1 > r->n) { r->bad = 1; return 0; } return r->p[r->i++]; }
static uint16_t r16(struct rd *r) { uint16_t a = r8(r); uint16_t b = r8(r); return (uint16_t)(a | (b << 8)); }
static uint32_t r32(struct rd *r) { uint32_t a = r16(r); uint32_t b = r16(r); return a | (b << 16); }
static const uint8_t *rbytes(struct rd *r, size_t n)
{
    if (r->i + n > r->n) { r->bad = 1; return NULL; }
    const uint8_t *q = r->p + r->i;
    r->i += n;
    return q;
}
static const uint8_t *rrest(struct rd *r, uint16_t *len)
{
    *len = (uint16_t)(r->n - r->i);
    return rbytes(r, *len);
}

/* the serial update's bounds (docs/serial-update.md §4): sizes and spans inside sectors 1-11, chunks of 32 to 992 by 32 */
static bool upd_size_ok(uint32_t size) { return size >= 1u && size <= OPROTO_UPD_END; }
static bool upd_chunk_ok(uint32_t c) { return c >= OPROTO_UPD_CHUNK_MIN && c <= OPROTO_UPD_CHUNK_MAX && c % OPROTO_UPD_ALIGN == 0u; }
#ifdef PMR171_DEV_PEEK
static bool peek_len_ok(uint8_t type, size_t n)
{
    if (type == OP_RELAY_TRY) return n == 12u;
    if (type == OP_PEEK) return n != 0u && n % OPROTO_PEEK_SPAN == 0u && n <= OPROTO_PEEK_SPANS * OPROTO_PEEK_SPAN;
    return n > OPROTO_PEEK_SPAN && n <= OPROTO_PAYLOAD_MAX;
}
static bool screen_len_ok(uint16_t w, uint16_t h, size_t n) { return n != 0u && n == 2u * (size_t)w * h && n <= OPROTO_PAYLOAD_MAX - OPROTO_SCREEN_HEAD; }
#endif
/* DIAG: the sector in section 3, nothing else yet; whole words, a hash of 32 bytes */
static bool diag_arg_ok(uint8_t section, uint8_t arg) { return section < OPROTO_DIAG_SECTOR ? arg == 0u : section == OPROTO_DIAG_SECTOR && arg < 16u; }
static bool diag_len_ok(uint8_t section, size_t n) { return section == OPROTO_DIAG_SECTOR ? n == 32u : n != 0u && n % 4u == 0u && n <= OPROTO_DIAG_MAX; }
static bool upd_span_ok(uint32_t off, uint32_t len) { return off <= OPROTO_UPD_END && len <= OPROTO_UPD_END - off; }
/* a chunk may reach the end of sector 11 (stock mode); the writer holds it to its own image and guard */
static bool upd_chunk_span_ok(uint32_t off, uint32_t len) { return off <= OPROTO_UPD_STOCK_END && len <= OPROTO_UPD_STOCK_END - off; }
/* BEGIN's flags: none, the stock flag, or it with the erase flag; a stock image may reach sector 11 */
static bool upd_begin_ok(uint32_t size, uint8_t flags)
{
    if (flags != 0u && flags != OPROTO_UPD_FLAG_STOCK && flags != (OPROTO_UPD_FLAG_STOCK | OPROTO_UPD_FLAG_ERASE)) return false;
    return size >= 1u && size <= (flags ? OPROTO_UPD_STOCK_END : OPROTO_UPD_END);
}

static bool sweep_rows_ok(uint16_t len) { return len && len % OPROTO_SWEEP_ROW == 0u && len <= OPROTO_SWEEP_ROWS * OPROTO_SWEEP_ROW; }

int oproto_msg_encode(const struct oproto_msg *m, uint8_t *p, size_t cap)
{
    struct wr w = { p, cap, 0, 0 };
    switch (m->type) {
    case OP_HELLO:
        if (m->u.hello.name_len > OPROTO_NAME_MAX) return -1;
        w8(&w, m->u.hello.major); w8(&w, m->u.hello.minor); w16(&w, m->u.hello.max_payload);
        w8(&w, m->u.hello.name_len); wbytes(&w, m->u.hello.name, m->u.hello.name_len);
        break;
    case OP_HELLO_ACK:
        w8(&w, m->u.hello_ack.major); w8(&w, m->u.hello_ack.minor); w16(&w, m->u.hello_ack.max_payload);
        w8(&w, m->u.hello_ack.model); w8(&w, m->u.hello_ack.variant); w32(&w, m->u.hello_ack.caps);
        w8(&w, m->u.hello_ack.access);
        if (m->u.hello_ack.name) {      /* 1.3: the radio's release name */
            if (m->u.hello_ack.name_len > OPROTO_NAME_MAX) return -1;
            w8(&w, m->u.hello_ack.name_len); wbytes(&w, m->u.hello_ack.name, m->u.hello_ack.name_len);
            if (m->u.hello_ack.caps2) w32(&w, m->u.hello_ack.caps2);
        }
        break;
    case OP_BYE: case OP_STATE_GET: case OP_CHAN_INFO_GET: case OP_FW_UPDATE:
        break;
    case OP_PING: case OP_PONG:
        w32(&w, m->u.ping.token);
        if (m->type == OP_PONG && m->u.ping.counts) {      /* 1.2: the link's drop counts */
            w32(&w, m->u.ping.too_big); w32(&w, m->u.ping.bad_crc); w32(&w, m->u.ping.bad_len); w32(&w, m->u.ping.idle_drops);
        }
        break;
    case OP_ERROR:
        w8(&w, m->u.error.code); w8(&w, m->u.error.about_type); w8(&w, m->u.error.about_seq); w8(&w, m->u.error.detail);
        break;
    case OP_CONTROL:
        w8(&w, m->u.control.want);
        break;
    case OP_ACCESS:
        w8(&w, m->u.access.access); w8(&w, m->u.access.reason);
        break;
    case OP_STATE:
        w32(&w, m->u.state.rx_hz); w32(&w, m->u.state.tx_hz); w8(&w, m->u.state.mode); w8(&w, m->u.state.flags);
        w16(&w, m->u.state.filter_hz); w16(&w, m->u.state.power_dw);
        {
            const int offs = m->u.state.rit_hz != 0 || m->u.state.xit_hz != 0;   /* vfo-keep: after the step, 0 when not in steps */
            const int tops = m->u.state.step_top != 0;   /* steps-30-fix: the step tops, after RIT and XIT */
            if (m->u.state.power_step || offs || tops) w8(&w, m->u.state.power_step);   /* 1.6 (power-steps): only a radio in steps */
            if (offs || tops) { w16(&w, (uint16_t)m->u.state.rit_hz); w16(&w, (uint16_t)m->u.state.xit_hz); }
            if (tops) { w8(&w, m->u.state.step_top); w8(&w, m->u.state.step_fm_top); }
            const int held = m->u.state.held != 0, lims = held || m->u.state.trip_dw != 0 || m->u.state.tune_dw != 0;
            if (tops && (m->u.state.drive_dw || m->u.state.top_dw || lims)) { w16(&w, m->u.state.drive_dw); w16(&w, m->u.state.top_dw); }   /* watts-app */
            if (tops && lims) { w16(&w, m->u.state.trip_dw); w16(&w, m->u.state.tune_dw); }
            if (tops && held) { w8(&w, m->u.state.held); w8(&w, (uint8_t)m->u.state.held_c); }   /* full-power */
        }
        break;
    case OP_STATE_SET: {
        uint8_t k = m->u.state_set.mask;
        const struct oproto_state *v = &m->u.state_set.v;
        if (k & ~OPROTO_SET_ALL) return -1;
        w8(&w, k);
        if (k & OPROTO_SET_RX) w32(&w, v->rx_hz);
        if (k & OPROTO_SET_TX) w32(&w, v->tx_hz);
        if (k & OPROTO_SET_MODE) w8(&w, v->mode);
        if (k & OPROTO_SET_FILTER) w16(&w, v->filter_hz);
        if (k & OPROTO_SET_POWER) w16(&w, v->power_dw);
        if (k & OPROTO_SET_STEP) w8(&w, v->power_step);
        if (k & OPROTO_SET_BY) w8(&w, m->u.state_set.by);
        break;
    }
    case OP_METERS:
        w16(&w, (uint16_t)m->u.meters.signal_dbm_x10); w16(&w, m->u.meters.fwd_dw); w16(&w, m->u.meters.swr_x100);
        w16(&w, m->u.meters.battery_mv); w16(&w, (uint16_t)m->u.meters.pa_temp_x10);
        break;
    case OP_SUBSCRIBE: case OP_SUBSCRIBED:
        w8(&w, m->u.sub.stream); w8(&w, m->u.sub.rate); w16(&w, m->u.sub.points);
        break;
    case OP_PTT:
        w8(&w, m->u.ptt.on);
        break;
    case OP_PTT_STATE:
        w8(&w, m->u.ptt_state.on); w8(&w, m->u.ptt_state.reason); w8(&w, m->u.ptt_state.txcheck);
        break;
    case OP_TX_STATE:
        w8(&w, m->u.tx_state.band); w8(&w, m->u.tx_state.pins); w16(&w, m->u.tx_state.dac1); w16(&w, m->u.tx_state.dac2);
        w16(&w, m->u.tx_state.factor_x1000); w16(&w, m->u.tx_state.fwd_dw); w16(&w, m->u.tx_state.rev_dw);
        w16(&w, m->u.tx_state.swr_x100); w16(&w, (uint16_t)m->u.tx_state.pa_temp_x10); w16(&w, m->u.tx_state.supply_mv);
        w32(&w, m->u.tx_state.tx_hz); w8(&w, m->u.tx_state.mode); w8(&w, m->u.tx_state.watt_limit);
        break;
    case OP_SPECTRUM:
        if (m->u.spectrum.count > OPROTO_SRC_POINTS) return -1;
        w16(&w, m->u.spectrum.frame); w32(&w, m->u.spectrum.centre_hz); w32(&w, m->u.spectrum.span_hz);
        w16(&w, (uint16_t)m->u.spectrum.floor_dbm_x10); w8(&w, m->u.spectrum.step_x10);
        w16(&w, m->u.spectrum.count); wbytes(&w, m->u.spectrum.points, m->u.spectrum.count);
        if (m->u.spectrum.scale) w8(&w, m->u.spectrum.scale);
        break;
    case OP_TEXT: case OP_TEXT_SEND:
        w8(&w, m->u.text.source); w8(&w, m->u.text.flags); wbytes(&w, m->u.text.text, m->u.text.len);
        break;
    case OP_MEM_GET:
        w16(&w, m->u.mem_get.index);
        break;
    case OP_MEM: case OP_MEM_SET:
        if (m->u.mem.name_len > OPROTO_MEM_NAME_MAX) return -1;
        w16(&w, m->u.mem.index); w8(&w, m->u.mem.flags); w32(&w, m->u.mem.rx_hz); w32(&w, m->u.mem.tx_hz);
        w8(&w, m->u.mem.mode); w16(&w, m->u.mem.tone_dhz); w8(&w, m->u.mem.name_len);
        wbytes(&w, m->u.mem.name, m->u.mem.name_len);
        break;
    case OP_CHAN_INFO: {
        const struct oproto_chan_info *c = &m->u.chan_info;
        if (c->n_ranges > OPROTO_CHAN_RANGES || c->n_power > OPROTO_CHAN_POWERS) return -1;
        w16(&w, c->count); w8(&w, c->name_len); w8(&w, c->raw_len); w32(&w, c->fields);
        wbytes(&w, c->tones, sizeof c->tones); wbytes(&w, c->dcs, sizeof c->dcs);
        w8(&w, c->n_ranges);
        for (unsigned i = 0; i < c->n_ranges; i++) { w32(&w, c->range[i].lo_hz); w32(&w, c->range[i].hi_hz); }
        w8(&w, c->n_power);
        for (unsigned i = 0; i < c->n_power; i++) w16(&w, c->power_dw[i]);
        break;
    }
    case OP_CHAN_READ:
        w16(&w, m->u.chan_read.first); w16(&w, m->u.chan_read.count);
        break;
    case OP_CHAN: case OP_CHAN_SET:
        w16(&w, m->u.chan.index); wbytes(&w, m->u.chan.tags, m->u.chan.len);
        break;
    case OP_CHAN_END:
        w16(&w, m->u.chan_end.next);
        break;
    case OP_LOG_GET:
        w32(&w, m->u.log_get.first); w16(&w, m->u.log_get.count);
        break;
    case OP_LOG_REC:
        w32(&w, m->u.log_rec.number); wbytes(&w, m->u.log_rec.adif, m->u.log_rec.len);
        break;
    case OP_LOG_END:
        w32(&w, m->u.log_end.next);
        break;
    case OP_LOG_ADD:
        wbytes(&w, m->u.log_rec.adif, m->u.log_rec.len);
        break;
    case OP_MENU_READ:
        w16(&w, m->u.menu_read.first); w16(&w, m->u.menu_read.count);
        break;
    case OP_MENU_ITEM:
        if (m->u.menu_item.label_len > OPROTO_LABEL_MAX) return -1;
        w16(&w, m->u.menu_item.item); w16(&w, m->u.menu_item.parent); w8(&w, m->u.menu_item.kind);
        w8(&w, m->u.menu_item.flags); w8(&w, m->u.menu_item.label_len);
        wbytes(&w, m->u.menu_item.label, m->u.menu_item.label_len);
        break;
    case OP_MENU_END:
        w16(&w, m->u.menu_end.next);
        break;
    case OP_SET_GET:
        w16(&w, m->u.set_get.item);
        break;
    case OP_SETTING:
        if (m->u.setting.text_len > OPROTO_LABEL_MAX) return -1;
        w16(&w, m->u.setting.item); w8(&w, m->u.setting.flags); w32(&w, (uint32_t)m->u.setting.value);
        w32(&w, (uint32_t)m->u.setting.min); w32(&w, (uint32_t)m->u.setting.max); w8(&w, m->u.setting.text_len);
        wbytes(&w, m->u.setting.text, m->u.setting.text_len);
        break;
    case OP_SET_STEP:
        w16(&w, m->u.set_step.item); w8(&w, (uint8_t)m->u.set_step.steps);
        break;
    case OP_SET_VALUE:
        w16(&w, m->u.set_value.item); w32(&w, (uint32_t)m->u.set_value.value);
        break;
    case OP_SET_DESC:
        w16(&w, m->u.set_desc.item); w16(&w, m->u.set_desc.from);
        break;
    case OP_SET_DESC_R:
        if (m->u.set_desc_r.unit_len > OPROTO_UNIT_MAX) return -1;
        w16(&w, m->u.set_desc_r.item); w16(&w, m->u.set_desc_r.from); w16(&w, m->u.set_desc_r.count);
        w32(&w, (uint32_t)m->u.set_desc_r.step);
        if (m->u.set_desc_r.from == 0) {        /* the unit and the help come with the first choices */
            w8(&w, m->u.set_desc_r.unit_len); wbytes(&w, m->u.set_desc_r.unit, m->u.set_desc_r.unit_len);
            w8(&w, m->u.set_desc_r.help_len); wbytes(&w, m->u.set_desc_r.help, m->u.set_desc_r.help_len);
        }
        wbytes(&w, m->u.set_desc_r.names, m->u.set_desc_r.names_len);
        break;
    case OP_SET_TEXT:
        if (m->u.set_text.text_len > OPROTO_LABEL_MAX) return -1;
        w16(&w, m->u.set_text.item); w8(&w, m->u.set_text.text_len); wbytes(&w, m->u.set_text.text, m->u.set_text.text_len);
        break;
    case OP_KEY:
        w8(&w, m->u.key.key); w8(&w, m->u.key.action); w8(&w, (uint8_t)m->u.key.steps);
        break;
    case OP_KEY_DONE:
        w8(&w, m->u.key.key); w8(&w, m->u.key.action);
        break;
    case OP_FT8_LIST: case OP_JS8_LIST:
        w16(&w, m->u.ft8_list.slot); w8(&w, m->u.ft8_list.mode); w8(&w, m->u.ft8_list.flags); w8(&w, m->u.ft8_list.n);
        wbytes(&w, m->u.ft8_list.lines, m->u.ft8_list.len);
        break;
    case OP_PACKET:
        w8(&w, m->u.packet.port); w8(&w, m->u.packet.flags);
        wbytes(&w, m->u.packet.frame, m->u.packet.len);
        break;
    case OP_DECODE:
        w8(&w, m->u.decode.decoder); w8(&w, m->u.decode.kind);
        wbytes(&w, m->u.decode.rest, m->u.decode.len);
        break;
    case OP_FT8_CTL:
        w8(&w, m->u.ft8.mode);
        break;
    case OP_FT8_STATE:
        w8(&w, m->u.ft8.mode); w8(&w, m->u.ft8.clock); w32(&w, m->u.ft8.utc_ms); w32(&w, m->u.ft8.slice_cycles);
        break;
    case OP_FT8_CLOCK:
        w32(&w, m->u.ft8.utc_ms);
        break;
    case OP_FT8_STATION:
        if (m->u.ft8_station.len > OPROTO_FT8_STATION_MAX) return -1;
        wbytes(&w, m->u.ft8_station.text, m->u.ft8_station.len);
        break;
    case OP_FT8_SEND:
        if (m->u.ft8_send.len > OPROTO_FT8_TEXT_MAX) return -1;
        w8(&w, m->u.ft8_send.action); w8(&w, m->u.ft8_send.parity); w16(&w, m->u.ft8_send.hz);
        wbytes(&w, m->u.ft8_send.text, m->u.ft8_send.len);
        break;
    case OP_FT8_TX:
        if (m->u.ft8_tx.len > OPROTO_FT8_TEXT_MAX) return -1;
        w8(&w, m->u.ft8_tx.run); w8(&w, m->u.ft8_tx.step); w8(&w, m->u.ft8_tx.stop); w8(&w, m->u.ft8_tx.parity);
        w16(&w, m->u.ft8_tx.hz); w16(&w, m->u.ft8_tx.wd_s);
        wbytes(&w, m->u.ft8_tx.text, m->u.ft8_tx.len);
        break;
    case OP_GPS:
        if (m->u.gps.len > OPROTO_GPS_GRID_MAX) return -1;
        w8(&w, m->u.gps.fix); w8(&w, m->u.gps.flags); w8(&w, m->u.gps.sats);
        w32(&w, (uint32_t)m->u.gps.lat_e7); w32(&w, (uint32_t)m->u.gps.lon_e7); w32(&w, (uint32_t)m->u.gps.alt_dm);
        w16(&w, m->u.gps.speed_dkmh); w16(&w, m->u.gps.course_dd); w16(&w, m->u.gps.year);
        w8(&w, m->u.gps.month); w8(&w, m->u.gps.day); w32(&w, m->u.gps.utc_ms);
        wbytes(&w, m->u.gps.grid, m->u.gps.len);
        break;
    case OP_JS8_MSG: {
#define JM m->u.js8_msg
        if (JM.nfrom > OPROTO_JS8_CALL_MAX || JM.nto > OPROTO_JS8_CALL_MAX || JM.ngrid > OPROTO_JS8_GRID_MAX || JM.len > OPROTO_JS8_TEXT_MAX)
            return -1;
        w8(&w, JM.sub); w8(&w, JM.flags); w8(&w, (uint8_t)JM.snr); w16(&w, JM.hz); w16(&w, JM.slot); w8(&w, JM.cmd);
        w16(&w, (uint16_t)JM.num);
        w8(&w, JM.nfrom); wbytes(&w, JM.from, JM.nfrom); w8(&w, JM.nto); wbytes(&w, JM.to, JM.nto);
        w8(&w, JM.ngrid); wbytes(&w, JM.grid, JM.ngrid); wbytes(&w, JM.text, JM.len);
        break;
    }
    case OP_JS8_TABLE:
        w8(&w, m->u.js8_table.table);
        if (m->u.js8_table.ask) break;
        w8(&w, m->u.js8_table.flags); w8(&w, m->u.js8_table.n); wbytes(&w, m->u.js8_table.rows, m->u.js8_table.len);
        break;
    case OP_JS8_SEND:
        if (m->u.js8_send.len > OPROTO_JS8_TEXT_MAX) return -1;
        w8(&w, m->u.js8_send.action); w16(&w, m->u.js8_send.value);
        wbytes(&w, m->u.js8_send.text, m->u.js8_send.len);
        break;
    case OP_KEY_LIST:
        if (m->u.key_list.ask) break;
        if (m->u.key_list.n > OPROTO_KEY_SLOTS) return -1;
        w8(&w, m->u.key_list.n);
        for (uint8_t i = 0; i < m->u.key_list.n; i++) {
            if (m->u.key_list.slot[i].net_len > OPROTO_KEY_NET_MAX) return -1;
            w8(&w, m->u.key_list.slot[i].present); w16(&w, m->u.key_list.slot[i].id);
            w8(&w, m->u.key_list.slot[i].net_len); wbytes(&w, m->u.key_list.slot[i].net, m->u.key_list.slot[i].net_len);
        }
        break;
    case OP_KEY_SET:
        if (m->u.key_set.slot >= OPROTO_KEY_SLOTS || m->u.key_set.net_len > OPROTO_KEY_NET_MAX) return -1;
        w8(&w, m->u.key_set.slot); w8(&w, m->u.key_set.net_len);
        wbytes(&w, m->u.key_set.net, m->u.key_set.net_len); wbytes(&w, m->u.key_set.master, 32);
        break;
    case OP_KEY_CLEAR:
        w8(&w, m->u.key_clear.slot);
        break;
    case OP_JS8_TX:
        if (m->u.js8_tx.len > OPROTO_JS8_TEXT_MAX) return -1;
        w8(&w, m->u.js8_tx.run); w8(&w, m->u.js8_tx.frame); w8(&w, m->u.js8_tx.frames); w8(&w, m->u.js8_tx.stop);
        w8(&w, m->u.js8_tx.flags); w16(&w, m->u.js8_tx.hz); w16(&w, m->u.js8_tx.wd_s);
        wbytes(&w, m->u.js8_tx.text, m->u.js8_tx.len);
        break;
    case OP_HOP_STATE:
        w8(&w, m->u.hop_state.on); w8(&w, m->u.hop_state.rate); w16(&w, m->u.hop_state.n);
        w8(&w, m->u.hop_state.time); w8(&w, m->u.hop_state.synced);
        w32(&w, (uint32_t)m->u.hop_state.slot); w32(&w, (uint32_t)(m->u.hop_state.slot >> 32));
        w32(&w, m->u.hop_state.refused);
        break;
    case OP_CRYPT_STATE:
        w8(&w, m->u.crypt_state.on); w8(&w, m->u.crypt_state.slot); w16(&w, m->u.crypt_state.id);
        w8(&w, m->u.crypt_state.last); w16(&w, m->u.crypt_state.last_id); w8(&w, m->u.crypt_state.last_own);
        w32(&w, m->u.crypt_state.bad_tags); w32(&w, m->u.crypt_state.replays);
        break;
    case OP_TIME_SET:
        w32(&w, (uint32_t)m->u.time_set.utc_ms); w32(&w, (uint32_t)(m->u.time_set.utc_ms >> 32));
        w16(&w, m->u.time_set.rtt_ms);
        break;
    case OP_TUNER_CTL:
        w8(&w, m->u.tuner_ctl.action);
        break;
    case OP_TUNER_STATE:
        w8(&w, m->u.tuner_state.state); w8(&w, m->u.tuner_state.band);
        w16(&w, m->u.tuner_state.swr_x100); w16(&w, m->u.tuner_state.readings); w8(&w, m->u.tuner_state.end);
        break;
    case OP_SAT_LIST:
        if (m->u.sat_list.ask) break;
        if (m->u.sat_list.n > OPROTO_SAT_SLOTS) return -1;
        w8(&w, m->u.sat_list.n);
        for (uint8_t i = 0; i < m->u.sat_list.n; i++) {
            if (m->u.sat_list.slot[i].name_len > OPROTO_SAT_NAME_MAX) return -1;
            w8(&w, m->u.sat_list.slot[i].present); w32(&w, m->u.sat_list.slot[i].cat); w32(&w, m->u.sat_list.slot[i].epoch_s);
            w8(&w, m->u.sat_list.slot[i].name_len);
            if (m->u.sat_list.slot[i].name_len) wbytes(&w, m->u.sat_list.slot[i].name, m->u.sat_list.slot[i].name_len);
        }
        break;
    case OP_SAT_SET:
        if (m->u.sat_set.slot >= OPROTO_SAT_SLOTS || m->u.sat_set.name_len == 0 || m->u.sat_set.name_len > OPROTO_SAT_NAME_MAX) return -1;
        w8(&w, m->u.sat_set.slot); w8(&w, m->u.sat_set.name_len); wbytes(&w, m->u.sat_set.name, m->u.sat_set.name_len);
        wbytes(&w, m->u.sat_set.l1, OPROTO_SAT_LINE); wbytes(&w, m->u.sat_set.l2, OPROTO_SAT_LINE);
        break;
    case OP_FW_UPDATE_STATE:
        w8(&w, m->u.fw_update.answer); w8(&w, m->u.fw_update.why);
        break;
    case OP_SAT_CLEAR:
        w8(&w, m->u.sat_clear.slot);
        break;
    case OP_TUNER_MEM:
        if (m->u.tuner_mem.ask) break;
        if (m->u.tuner_mem.n > OPROTO_TUNER_MEM_SLOTS) return -1;
        w8(&w, m->u.tuner_mem.n);
        for (uint8_t i = 0; i < m->u.tuner_mem.n; i++) {
            const struct oproto_tuner_slot *s = &m->u.tuner_mem.slot[i];
            w8(&w, s->flags); w8(&w, s->band); w8(&w, s->side); w8(&w, s->l_mask); w8(&w, s->c_mask);
            w32(&w, s->hz); w16(&w, s->swr_x100);
        }
        break;
    case OP_TUNER_MEM_CLEAR:
        w8(&w, m->u.tuner_mem_clear.slot);
        break;
    case OP_SAT_CTL:
        w8(&w, m->u.sat_ctl.action); w8(&w, m->u.sat_ctl.slot); w32(&w, m->u.sat_ctl.down_hz); w32(&w, m->u.sat_ctl.up_hz);
        w8(&w, m->u.sat_ctl.pos); w32(&w, (uint32_t)m->u.sat_ctl.lat_e7); w32(&w, (uint32_t)m->u.sat_ctl.lon_e7);
        w32(&w, (uint32_t)m->u.sat_ctl.alt_dm);
        break;
    case OP_SSTV_ROW: case OP_SSTV_PUT:
        w8(&w, m->u.sstv_row.pic); w8(&w, m->u.sstv_row.mode); w16(&w, m->u.sstv_row.row); w16(&w, m->u.sstv_row.x0);
        wbytes(&w, m->u.sstv_row.px, (size_t)m->u.sstv_row.n * 2u);
        break;
    case OP_SSTV_SEND:
        w8(&w, m->u.sstv_send.action); w8(&w, m->u.sstv_send.mode);
        break;
    case OP_VFO_CTL:   /* ctl-vfo */
        w8(&w, m->u.vfo_ctl.action); w16(&w, (uint16_t)m->u.vfo_ctl.value);
        break;
    case OP_WEFAX_LINE:
        w8(&w, m->u.wefax_line.pic); w16(&w, m->u.wefax_line.line); w16(&w, m->u.wefax_line.width); w16(&w, m->u.wefax_line.x0);
        wbytes(&w, m->u.wefax_line.px, ((size_t)m->u.wefax_line.n + 1u) / 2u);
        break;
    case OP_WEFAX_STATE:
        w8(&w, m->u.wefax_state.state); w16(&w, m->u.wefax_state.lpm); w16(&w, m->u.wefax_state.ioc);
        w16(&w, (uint16_t)m->u.wefax_state.offset_dhz); w16(&w, m->u.wefax_state.lines);
        break;
    case OP_SSTV_TX:
        w8(&w, m->u.sstv_tx.state); w8(&w, m->u.sstv_tx.mode); w16(&w, m->u.sstv_tx.want); w16(&w, m->u.sstv_tx.row); w16(&w, m->u.sstv_tx.late);
        break;
    case OP_SAT_STATE:
        w8(&w, m->u.sat_state.state); w8(&w, m->u.sat_state.slot); w8(&w, m->u.sat_state.time_src); w8(&w, m->u.sat_state.pos_src);
        w16(&w, m->u.sat_state.az_x10); w16(&w, (uint16_t)m->u.sat_state.el_x10); w32(&w, (uint32_t)m->u.sat_state.rate_mms);
        w32(&w, (uint32_t)m->u.sat_state.rx_hz); w32(&w, (uint32_t)m->u.sat_state.tx_hz);
        w32(&w, m->u.sat_state.down_hz); w32(&w, m->u.sat_state.up_hz);
        w32(&w, m->u.sat_state.rise_s); w32(&w, m->u.sat_state.peak_s); w32(&w, m->u.sat_state.set_s); w8(&w, m->u.sat_state.peak_el);
        break;
    case OP_NOISE_STATE:
        w8(&w, m->u.noise_state.flags); w8(&w, m->u.noise_state.nr_type); w32(&w, m->u.noise_state.nb_pulses);
        w16(&w, m->u.noise_state.notch_hz); w16(&w, m->u.noise_state.notch_bw_hz);
        break;
    case OP_SCAN_CTL:
        w8(&w, m->u.scan_ctl.action); w8(&w, m->u.scan_ctl.kind); w8(&w, m->u.scan_ctl.dir);
        break;
    case OP_SCAN_STATE:
        w8(&w, m->u.scan_state.state); w8(&w, m->u.scan_state.kind); w8(&w, m->u.scan_state.stop); w8(&w, m->u.scan_state.flags);
        w16(&w, m->u.scan_state.mem); w32(&w, m->u.scan_state.hz);
        break;
    case OP_WSPR_CTL:
        w8(&w, m->u.wspr_ctl.action); w8(&w, m->u.wspr_ctl.every); w8(&w, m->u.wspr_ctl.hours);
        w16(&w, m->u.wspr_ctl.dw); w16(&w, m->u.wspr_ctl.tone);
        break;
    case OP_WSPR_STATE:
        if (m->u.wspr_state.len > OPROTO_WSPR_TEXT_MAX) return -1;
        w8(&w, m->u.wspr_state.run); w8(&w, m->u.wspr_state.flags); w8(&w, m->u.wspr_state.every); w8(&w, m->u.wspr_state.hours);
        w8(&w, m->u.wspr_state.stop); w16(&w, m->u.wspr_state.dw); w16(&w, m->u.wspr_state.gives_dw); w16(&w, m->u.wspr_state.last_dw);
        w16(&w, m->u.wspr_state.last_swr); w16(&w, m->u.wspr_state.tone); w16(&w, m->u.wspr_state.air_hz); w16(&w, m->u.wspr_state.sent);
        w16(&w, m->u.wspr_state.next_s); w32(&w, m->u.wspr_state.end_s);
        wbytes(&w, m->u.wspr_state.text, m->u.wspr_state.len);
        break;
    case OP_SWEEP:
        w8(&w, m->u.sweep.op);
        if (m->u.sweep.op == OPROTO_SWEEP_STATE) {
            if (m->u.sweep.len > OPROTO_SWEEP_TEXT_MAX) return -1;
            w8(&w, m->u.sweep.run); w8(&w, m->u.sweep.end); w8(&w, m->u.sweep.flags); w8(&w, m->u.sweep.id);
            w16(&w, m->u.sweep.done); w16(&w, m->u.sweep.total); w32(&w, m->u.sweep.lo_hz); w32(&w, m->u.sweep.hi_hz);
            w8(&w, m->u.sweep.watts);
        } else if (m->u.sweep.op == OPROTO_SWEEP_POINTS) {
            if (!sweep_rows_ok(m->u.sweep.len)) return -1;
            w8(&w, m->u.sweep.id); w16(&w, m->u.sweep.first);
        } else
            break;
        wbytes(&w, m->u.sweep.data, m->u.sweep.len);
        break;
    case OP_JS8_CTL:
        w8(&w, m->u.js8_ctl.mode); w16(&w, (uint16_t)m->u.js8_ctl.offset_ms);
        break;
    case OP_TEXT_STATE:
        w8(&w, m->u.text_state.target); w8(&w, m->u.text_state.wpm); w16(&w, m->u.text_state.queued);
        w16(&w, m->u.text_state.room);
        if (m->u.text_state.has_stops) w8(&w, m->u.text_state.stops);
        break;
    case OP_TEXT_STATE_GET:
        w8(&w, m->u.text_state.target);
        break;
    case OP_UPDATE_BEGIN:
        if (!upd_begin_ok(m->u.upd_begin.size, m->u.upd_begin.flags) || !upd_chunk_ok(m->u.upd_begin.chunk)) return -1;
        w32(&w, m->u.upd_begin.size); wbytes(&w, m->u.upd_begin.sha256, 32u); w8(&w, m->u.upd_begin.model);
        w8(&w, m->u.upd_begin.variant); w16(&w, m->u.upd_begin.chunk); wbytes(&w, m->u.upd_begin.first, 32u);
        if (m->u.upd_begin.flags) w8(&w, m->u.upd_begin.flags);   /* the flags byte only when a flag is set */
        break;
    case OP_UPDATE_STATE:
        w8(&w, m->u.upd_state.state); w8(&w, m->u.upd_state.reason); w32(&w, m->u.upd_state.next); w32(&w, m->u.upd_state.size);
        wbytes(&w, m->u.upd_state.sha256, 32u); w8(&w, m->u.upd_state.erased); w8(&w, m->u.upd_state.to_erase); w16(&w, m->u.upd_state.held);
        break;
    case OP_UPDATE_CHUNK:
        if (!m->u.upd_chunk.data || !upd_chunk_ok(m->u.upd_chunk.len) || m->u.upd_chunk.offset % OPROTO_UPD_ALIGN
            || !upd_chunk_span_ok(m->u.upd_chunk.offset, m->u.upd_chunk.len)) return -1;
        w32(&w, m->u.upd_chunk.offset); w32(&w, m->u.upd_chunk.crc); wbytes(&w, m->u.upd_chunk.data, m->u.upd_chunk.len);
        break;
    case OP_UPDATE_ACK:
        w32(&w, m->u.upd_ack.next); w8(&w, m->u.upd_ack.status);
        break;
    case OP_UPDATE_END:
        break;
    case OP_FLASH_READ:
        if (m->u.flash_read.len == 0u || m->u.flash_read.len > OPROTO_UPD_READ_MAX || !upd_span_ok(m->u.flash_read.offset, m->u.flash_read.len)) return -1;
        w32(&w, m->u.flash_read.offset); w16(&w, m->u.flash_read.len);
        break;
    case OP_FLASH_DATA:
        if (!m->u.flash_data.data || m->u.flash_data.len == 0u || m->u.flash_data.len > OPROTO_UPD_READ_MAX
            || !upd_span_ok(m->u.flash_data.offset, m->u.flash_data.len)) return -1;
        w32(&w, m->u.flash_data.offset); wbytes(&w, m->u.flash_data.data, m->u.flash_data.len);
        break;
    case OP_DIAG_GET:
        if (!diag_arg_ok(m->u.diag.section, m->u.diag.arg)) return -1;
        w8(&w, m->u.diag.section); w8(&w, m->u.diag.arg);
        break;
    case OP_DIAG:
        if (!m->u.diag.data || !diag_arg_ok(m->u.diag.section, m->u.diag.arg) || !diag_len_ok(m->u.diag.section, m->u.diag.len)) return -1;
        w8(&w, m->u.diag.section); w8(&w, m->u.diag.arg); wbytes(&w, m->u.diag.data, m->u.diag.len);
        break;
    case OP_RESTART:
        if (m->u.restart.how > OPROTO_RESTART_NOT_SAVED) return -1;
        w8(&w, m->u.restart.how);
        break;
#ifdef PMR171_DEV_PEEK
    case OP_PEEK: case OP_PEEK_DATA: case OP_RELAY_TRY:
        if (!m->u.peek.data || !peek_len_ok(m->type, m->u.peek.len)) return -1;
        wbytes(&w, m->u.peek.data, m->u.peek.len);
        break;
    case OP_SCREEN_GET: case OP_SCREEN_DATA:
        w16(&w, m->u.screen.x); w16(&w, m->u.screen.y); w16(&w, m->u.screen.w); w16(&w, m->u.screen.h);
        if (m->type == OP_SCREEN_GET) break;
        if (!m->u.screen.px || !screen_len_ok(m->u.screen.w, m->u.screen.h, m->u.screen.len)) return -1;
        w16(&w, m->u.screen.draws); wbytes(&w, m->u.screen.px, m->u.screen.len);
        break;
#endif
    case OP_UPDATE_GET:
        if (m->u.upd_get.has_size) { if (!upd_size_ok(m->u.upd_get.size)) return -1; w32(&w, m->u.upd_get.size); }
        break;
    case OP_AUDIO:
        w16(&w, m->u.audio.counter); w8(&w, m->u.audio.format); wbytes(&w, m->u.audio.samples, m->u.audio.len);
        break;
    case OP_IQ:
        w16(&w, m->u.iq.counter); w8(&w, m->u.iq.format); w8(&w, 0); w32(&w, m->u.iq.centre_hz); wbytes(&w, m->u.iq.body, m->u.iq.len);
        break;
    default:
        return -1;
    }
    return w.bad ? -1 : (int)w.n;
}

/* WSPR_CTL's choices, each list a string (octal) */
static bool one_of(const char *list, uint16_t v)
{
    while (*list) if ((uint8_t)*list++ == v) return true;
    return false;
}
#define FIXED_OK() do { if (r.bad) return OPE_BAD_LENGTH; } while (0)

/* Value checks only on what a client sends: what a radio sends may grow in a minor version. */
int oproto_msg_decode(uint8_t type, const uint8_t *p, size_t n, struct oproto_msg *m)
{
    struct rd r = { p, n, 0, 0 };
    memset(m, 0, sizeof *m);
    m->type = type;
    switch (type) {
    case OP_HELLO:
        m->u.hello.major = r8(&r); m->u.hello.minor = r8(&r); m->u.hello.max_payload = r16(&r);
        m->u.hello.name_len = r8(&r);
        FIXED_OK();
        if (m->u.hello.name_len > OPROTO_NAME_MAX || m->u.hello.max_payload < OPROTO_CLIENT_MIN) return OPE_BAD_VALUE;
        m->u.hello.name = rbytes(&r, m->u.hello.name_len);
        break;
    case OP_HELLO_ACK:
        m->u.hello_ack.major = r8(&r); m->u.hello_ack.minor = r8(&r); m->u.hello_ack.max_payload = r16(&r);
        m->u.hello_ack.model = r8(&r); m->u.hello_ack.variant = r8(&r); m->u.hello_ack.caps = r32(&r);
        m->u.hello_ack.access = r8(&r);
        if (!r.bad && r.i < r.n) {      /* 1.3: the radio's release name, absent from older radios */
            m->u.hello_ack.name_len = r8(&r);
            if (m->u.hello_ack.name_len > OPROTO_NAME_MAX) return OPE_BAD_VALUE;
            m->u.hello_ack.name = rbytes(&r, m->u.hello_ack.name_len);
            FIXED_OK();
            m->u.hello_ack.caps2 = r.n - r.i >= 4u ? r32(&r) : 0u;   /* absent from older radios */
        }
        break;
    case OP_BYE: case OP_STATE_GET: case OP_CHAN_INFO_GET: case OP_FW_UPDATE:
        break;
    case OP_PING: case OP_PONG:
        m->u.ping.token = r32(&r);
        m->u.ping.counts = 0;
        if (type == OP_PONG && !r.bad && r.i < r.n) {      /* 1.2: the link's drop counts, all four or none */
            m->u.ping.counts = 1;
            m->u.ping.too_big = r32(&r); m->u.ping.bad_crc = r32(&r); m->u.ping.bad_len = r32(&r); m->u.ping.idle_drops = r32(&r);
        }
        break;
    case OP_ERROR:
        m->u.error.code = r8(&r); m->u.error.about_type = r8(&r); m->u.error.about_seq = r8(&r); m->u.error.detail = r8(&r);
        break;
    case OP_CONTROL:
        m->u.control.want = r8(&r);
        FIXED_OK();
        if (m->u.control.want > 1) return OPE_BAD_VALUE;
        break;
    case OP_ACCESS:
        m->u.access.access = r8(&r); m->u.access.reason = r8(&r);
        break;
    case OP_STATE:
        m->u.state.rx_hz = r32(&r); m->u.state.tx_hz = r32(&r); m->u.state.mode = r8(&r); m->u.state.flags = r8(&r);
        m->u.state.filter_hz = r16(&r); m->u.state.power_dw = r16(&r);
        if (!r.bad && r.i < r.n) m->u.state.power_step = r8(&r);   /* 1.6 (power-steps) */
        if (!r.bad && r.i < r.n) { m->u.state.rit_hz = (int16_t)r16(&r); m->u.state.xit_hz = (int16_t)r16(&r); }   /* vfo-keep: RIT, XIT in Hz */
        if (!r.bad && r.i < r.n) { m->u.state.step_top = r8(&r); m->u.state.step_fm_top = r8(&r); }   /* steps-30-fix */
        if (!r.bad && r.i < r.n) { m->u.state.drive_dw = r16(&r); m->u.state.top_dw = r16(&r); }   /* watts-app */
        if (!r.bad && r.i < r.n) { m->u.state.trip_dw = r16(&r); m->u.state.tune_dw = r16(&r); }
        if (!r.bad && r.i < r.n) { m->u.state.held = r8(&r); m->u.state.held_c = (int8_t)r8(&r); }   /* full-power */
        break;
    case OP_STATE_SET: {
        struct oproto_state *v = &m->u.state_set.v;
        uint8_t k = m->u.state_set.mask = r8(&r);
        FIXED_OK();
        if (k & ~OPROTO_SET_ALL) return OPE_BAD_VALUE;
        if (k & OPROTO_SET_RX) v->rx_hz = r32(&r);
        if (k & OPROTO_SET_TX) v->tx_hz = r32(&r);
        if (k & OPROTO_SET_MODE) v->mode = r8(&r);
        if (k & OPROTO_SET_FILTER) v->filter_hz = r16(&r);
        if (k & OPROTO_SET_POWER) v->power_dw = r16(&r);
        if (k & OPROTO_SET_STEP) v->power_step = r8(&r);
        if (k & OPROTO_SET_BY) m->u.state_set.by = r8(&r);
        FIXED_OK();
        if ((k & OPROTO_SET_MODE) && v->mode > OPROTO_MODE_MAX) return OPE_BAD_VALUE;
        if ((k & OPROTO_SET_BY) && m->u.state_set.by > OPROTO_BY_MAX) return OPE_BAD_VALUE;
        break;
    }
    case OP_METERS:
        m->u.meters.signal_dbm_x10 = (int16_t)r16(&r); m->u.meters.fwd_dw = r16(&r); m->u.meters.swr_x100 = r16(&r);
        m->u.meters.battery_mv = r16(&r); m->u.meters.pa_temp_x10 = (int16_t)r16(&r);
        break;
    case OP_SUBSCRIBE: case OP_SUBSCRIBED:
        m->u.sub.stream = r8(&r); m->u.sub.rate = r8(&r); m->u.sub.points = r16(&r);
        FIXED_OK();
        if (type == OP_SUBSCRIBE && (m->u.sub.stream < OPS_STATE || m->u.sub.stream >= OPS_END)) return OPE_BAD_VALUE;
        break;
    case OP_PTT:
        m->u.ptt.on = r8(&r);
        FIXED_OK();
        if (m->u.ptt.on > 1) return OPE_BAD_VALUE;
        break;
    case OP_PTT_STATE:
        m->u.ptt_state.on = r8(&r); m->u.ptt_state.reason = r8(&r); m->u.ptt_state.txcheck = r8(&r);
        break;
    case OP_TX_STATE:
        m->u.tx_state.band = r8(&r); m->u.tx_state.pins = r8(&r); m->u.tx_state.dac1 = r16(&r); m->u.tx_state.dac2 = r16(&r);
        m->u.tx_state.factor_x1000 = r16(&r); m->u.tx_state.fwd_dw = r16(&r); m->u.tx_state.rev_dw = r16(&r);
        m->u.tx_state.swr_x100 = r16(&r); m->u.tx_state.pa_temp_x10 = (int16_t)r16(&r); m->u.tx_state.supply_mv = r16(&r);
        m->u.tx_state.tx_hz = r32(&r); m->u.tx_state.mode = r8(&r); m->u.tx_state.watt_limit = r8(&r);
        break;
    case OP_SPECTRUM:
        m->u.spectrum.frame = r16(&r); m->u.spectrum.centre_hz = r32(&r); m->u.spectrum.span_hz = r32(&r);
        m->u.spectrum.floor_dbm_x10 = (int16_t)r16(&r); m->u.spectrum.step_x10 = r8(&r); m->u.spectrum.count = r16(&r);
        FIXED_OK();
        if (m->u.spectrum.count > OPROTO_SRC_POINTS) return OPE_BAD_VALUE;
        m->u.spectrum.points = rbytes(&r, m->u.spectrum.count);
        if (!r.bad && r.i < r.n) m->u.spectrum.scale = r8(&r);
        break;
    case OP_TEXT: case OP_TEXT_SEND:
        m->u.text.source = r8(&r); m->u.text.flags = r8(&r);
        FIXED_OK();
        if (type == OP_TEXT_SEND && (m->u.text.source < 1 || m->u.text.source > 5)) return OPE_BAD_VALUE;
        m->u.text.text = rrest(&r, &m->u.text.len);
        break;
    case OP_MEM_GET:
        m->u.mem_get.index = r16(&r);
        break;
    case OP_MEM: case OP_MEM_SET:
        m->u.mem.index = r16(&r); m->u.mem.flags = r8(&r); m->u.mem.rx_hz = r32(&r); m->u.mem.tx_hz = r32(&r);
        m->u.mem.mode = r8(&r); m->u.mem.tone_dhz = r16(&r); m->u.mem.name_len = r8(&r);
        FIXED_OK();
        if (m->u.mem.name_len > OPROTO_MEM_NAME_MAX) return OPE_BAD_VALUE;
        if (type == OP_MEM_SET && m->u.mem.mode > OPROTO_MODE_MAX) return OPE_BAD_VALUE;
        m->u.mem.name = rbytes(&r, m->u.mem.name_len);
        break;
    case OP_CHAN_INFO: {
        struct oproto_chan_info *c = &m->u.chan_info;
        c->count = r16(&r); c->name_len = r8(&r); c->raw_len = r8(&r); c->fields = r32(&r);
        const uint8_t *t = rbytes(&r, sizeof c->tones), *d = rbytes(&r, sizeof c->dcs);
        c->n_ranges = r8(&r);
        FIXED_OK();
        memcpy(c->tones, t, sizeof c->tones); memcpy(c->dcs, d, sizeof c->dcs);
        if (c->n_ranges > OPROTO_CHAN_RANGES) return OPE_BAD_VALUE;
        for (unsigned i = 0; i < c->n_ranges; i++) { c->range[i].lo_hz = r32(&r); c->range[i].hi_hz = r32(&r); }
        c->n_power = r8(&r);
        FIXED_OK();
        if (c->n_power > OPROTO_CHAN_POWERS) return OPE_BAD_VALUE;
        for (unsigned i = 0; i < c->n_power; i++) c->power_dw[i] = r16(&r);
        break;
    }
    case OP_CHAN_READ:
        m->u.chan_read.first = r16(&r); m->u.chan_read.count = r16(&r);
        FIXED_OK();
        if (!m->u.chan_read.count) return OPE_BAD_VALUE;
        break;
    case OP_CHAN: case OP_CHAN_SET: {
        m->u.chan.index = r16(&r);
        FIXED_OK();
        m->u.chan.tags = rrest(&r, &m->u.chan.len);
        struct oproto_chan c;
        int e = oproto_chan_parse(m->u.chan.tags, m->u.chan.len, type == OP_CHAN_SET, &c);
        if (e != OPE_OK) return e;
        break;
    }
    case OP_CHAN_END:
        m->u.chan_end.next = r16(&r);
        break;
    case OP_LOG_GET:
        m->u.log_get.first = r32(&r); m->u.log_get.count = r16(&r);
        break;
    case OP_LOG_REC:
        m->u.log_rec.number = r32(&r);
        FIXED_OK();
        m->u.log_rec.adif = rrest(&r, &m->u.log_rec.len);
        break;
    case OP_LOG_END:
        m->u.log_end.next = r32(&r);
        break;
    case OP_LOG_ADD:
        m->u.log_rec.adif = rrest(&r, &m->u.log_rec.len);
        break;
    case OP_MENU_READ:
        m->u.menu_read.first = r16(&r); m->u.menu_read.count = r16(&r);
        FIXED_OK();
        if (m->u.menu_read.count == 0) return OPE_BAD_VALUE;
        break;
    case OP_MENU_ITEM:
        m->u.menu_item.item = r16(&r); m->u.menu_item.parent = r16(&r); m->u.menu_item.kind = r8(&r);
        m->u.menu_item.flags = r8(&r); m->u.menu_item.label_len = r8(&r);
        FIXED_OK();
        if (m->u.menu_item.label_len > OPROTO_LABEL_MAX || m->u.menu_item.kind > OPROTO_MENU_KIND_MAX) return OPE_BAD_VALUE;
        m->u.menu_item.label = rbytes(&r, m->u.menu_item.label_len);
        break;
    case OP_MENU_END:
        m->u.menu_end.next = r16(&r);
        break;
    case OP_SET_GET:
        m->u.set_get.item = r16(&r);
        break;
    case OP_SETTING:
        m->u.setting.item = r16(&r); m->u.setting.flags = r8(&r); m->u.setting.value = (int32_t)r32(&r);
        m->u.setting.min = (int32_t)r32(&r); m->u.setting.max = (int32_t)r32(&r); m->u.setting.text_len = r8(&r);
        FIXED_OK();
        if (m->u.setting.text_len > OPROTO_LABEL_MAX) return OPE_BAD_VALUE;
        m->u.setting.text = rbytes(&r, m->u.setting.text_len);
        break;
    case OP_SET_STEP:
        m->u.set_step.item = r16(&r); m->u.set_step.steps = (int8_t)r8(&r);
        FIXED_OK();
        if (m->u.set_step.steps == 0) return OPE_BAD_VALUE;
        break;
    case OP_SET_VALUE:
        m->u.set_value.item = r16(&r); m->u.set_value.value = (int32_t)r32(&r);
        break;
    case OP_SET_DESC:
        m->u.set_desc.item = r16(&r); m->u.set_desc.from = r16(&r);
        break;
    case OP_SET_DESC_R: {
        m->u.set_desc_r.item = r16(&r); m->u.set_desc_r.from = r16(&r); m->u.set_desc_r.count = r16(&r);
        m->u.set_desc_r.step = (int32_t)r32(&r);
        if (m->u.set_desc_r.from == 0) {
            m->u.set_desc_r.unit_len = r8(&r);
            FIXED_OK();
            if (m->u.set_desc_r.unit_len > OPROTO_UNIT_MAX) return OPE_BAD_VALUE;
            m->u.set_desc_r.unit = rbytes(&r, m->u.set_desc_r.unit_len);
            m->u.set_desc_r.help_len = r8(&r);
            FIXED_OK();
            m->u.set_desc_r.help = rbytes(&r, m->u.set_desc_r.help_len);
        }
        FIXED_OK();
        m->u.set_desc_r.names = rrest(&r, &m->u.set_desc_r.names_len);
        unsigned i = 0, k = 0;
        for (; i < m->u.set_desc_r.names_len; k++)
            i += 1u + m->u.set_desc_r.names[i];
        if (i != m->u.set_desc_r.names_len) return OPE_BAD_LENGTH;   /* a name cut short */
        if ((unsigned)m->u.set_desc_r.from + k > m->u.set_desc_r.count) return OPE_BAD_VALUE;
        break;
    }
    case OP_SET_TEXT:
        m->u.set_text.item = r16(&r); m->u.set_text.text_len = r8(&r);
        FIXED_OK();
        if (m->u.set_text.text_len > OPROTO_LABEL_MAX) return OPE_BAD_VALUE;
        m->u.set_text.text = rbytes(&r, m->u.set_text.text_len);
        break;
    case OP_KEY:
        m->u.key.key = r8(&r); m->u.key.action = r8(&r); m->u.key.steps = (int8_t)r8(&r);
        FIXED_OK();
        if (m->u.key.action > OPKA_TURN || (m->u.key.action == OPKA_TURN && m->u.key.steps == 0)) return OPE_BAD_VALUE;
        break;
    case OP_KEY_DONE:
        m->u.key.key = r8(&r); m->u.key.action = r8(&r);
        break;
    case OP_FT8_LIST: {
        m->u.ft8_list.slot = r16(&r); m->u.ft8_list.mode = r8(&r); m->u.ft8_list.flags = r8(&r); m->u.ft8_list.n = r8(&r);
        FIXED_OK();
        m->u.ft8_list.lines = rrest(&r, &m->u.ft8_list.len);
        if (m->u.ft8_list.mode == OPROTO_FT8_OFF || m->u.ft8_list.mode > OPROTO_FT8_FT4) return OPE_BAD_VALUE;
        size_t at = 0;
        struct oproto_ft8_line l;
        for (unsigned i = 0; i < m->u.ft8_list.n; i++) {
            const int k = oproto_ft8_line_get(m->u.ft8_list.lines + at, m->u.ft8_list.len - at, &l);
            if (k <= 0) return OPE_BAD_LENGTH;
            at += (size_t)k;
        }
        if (at != m->u.ft8_list.len) return OPE_BAD_LENGTH;
        break;
    }
    case OP_PACKET: {
        m->u.packet.port = r8(&r); m->u.packet.flags = r8(&r);
        FIXED_OK();
        m->u.packet.frame = rrest(&r, &m->u.packet.len);
        const int e = oproto_packet_check(m->u.packet.port, m->u.packet.flags, m->u.packet.len);
        if (e != OPE_OK) return e;
        break;
    }
    case OP_DECODE: {
        m->u.decode.decoder = r8(&r); m->u.decode.kind = r8(&r);
        FIXED_OK();
        m->u.decode.rest = rrest(&r, &m->u.decode.len);
        const int e = oproto_decode_check(m->u.decode.decoder, m->u.decode.kind, m->u.decode.rest, m->u.decode.len);
        if (e != OPE_OK) return e;
        break;
    }
    case OP_FT8_CTL:
        m->u.ft8.mode = r8(&r);
        FIXED_OK();
        if (m->u.ft8.mode > OPROTO_FT8_FT4 && m->u.ft8.mode != OPROTO_FT8_OLIVIA) return OPE_BAD_VALUE;
        break;
    case OP_FT8_STATE:
        m->u.ft8.mode = r8(&r); m->u.ft8.clock = r8(&r); m->u.ft8.utc_ms = r32(&r);
        m->u.ft8.slice_cycles = 0;
        if (!r.bad && r.i < r.n) m->u.ft8.slice_cycles = r32(&r);   /* a radio before ft8-fixes sends 6 bytes */
        break;
    case OP_FT8_CLOCK:
        m->u.ft8.utc_ms = r32(&r);
        FIXED_OK();
        if (m->u.ft8.utc_ms >= OPROTO_FT8_DAY_MS) return OPE_BAD_VALUE;
        break;
    case OP_FT8_STATION:
        m->u.ft8_station.text = rrest(&r, &m->u.ft8_station.len);
        if (m->u.ft8_station.len > OPROTO_FT8_STATION_MAX) return OPE_BAD_VALUE;
        break;
    case OP_FT8_SEND:
        m->u.ft8_send.action = r8(&r); m->u.ft8_send.parity = r8(&r); m->u.ft8_send.hz = r16(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        m->u.ft8_send.text = rrest(&r, &m->u.ft8_send.len);
        if (m->u.ft8_send.action > OPROTO_FT8_TEXT || m->u.ft8_send.parity > 1u || m->u.ft8_send.len > OPROTO_FT8_TEXT_MAX)
            return OPE_BAD_VALUE;
        break;
    case OP_FT8_TX:
        m->u.ft8_tx.run = r8(&r); m->u.ft8_tx.step = r8(&r); m->u.ft8_tx.stop = r8(&r); m->u.ft8_tx.parity = r8(&r);
        m->u.ft8_tx.hz = r16(&r); m->u.ft8_tx.wd_s = r16(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        m->u.ft8_tx.text = rrest(&r, &m->u.ft8_tx.len);
        if (m->u.ft8_tx.len > OPROTO_FT8_TEXT_MAX) return OPE_BAD_VALUE;
        break;
    case OP_GPS:
        m->u.gps.fix = r8(&r); m->u.gps.flags = r8(&r); m->u.gps.sats = r8(&r);
        m->u.gps.lat_e7 = (int32_t)r32(&r); m->u.gps.lon_e7 = (int32_t)r32(&r); m->u.gps.alt_dm = (int32_t)r32(&r);
        m->u.gps.speed_dkmh = r16(&r); m->u.gps.course_dd = r16(&r); m->u.gps.year = r16(&r);
        m->u.gps.month = r8(&r); m->u.gps.day = r8(&r); m->u.gps.utc_ms = r32(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        m->u.gps.grid = rrest(&r, &m->u.gps.len);
        if (m->u.gps.len > OPROTO_GPS_GRID_MAX) return OPE_BAD_VALUE;
        break;
    case OP_JS8_LIST: {
        m->u.ft8_list.slot = r16(&r); m->u.ft8_list.mode = r8(&r); m->u.ft8_list.flags = r8(&r); m->u.ft8_list.n = r8(&r);
        FIXED_OK();
        m->u.ft8_list.lines = rrest(&r, &m->u.ft8_list.len);
        if (m->u.ft8_list.mode >= OPROTO_JS8_SUBS) return OPE_BAD_VALUE;
        size_t at = 0;
        struct oproto_ft8_line l;
        for (unsigned i = 0; i < m->u.ft8_list.n; i++) {
            const int k = oproto_ft8_line_get(m->u.ft8_list.lines + at, m->u.ft8_list.len - at, &l);
            if (k <= 0 || l.len > OPROTO_JS8_FRAME_MAX) return OPE_BAD_LENGTH;
            at += (size_t)k;
        }
        if (at != m->u.ft8_list.len) return OPE_BAD_LENGTH;
        break;
    }
    case OP_JS8_MSG:
        JM.sub = r8(&r); JM.flags = r8(&r); JM.snr = (int8_t)r8(&r); JM.hz = r16(&r); JM.slot = r16(&r); JM.cmd = r8(&r);
        JM.num = (int16_t)r16(&r);
        FIXED_OK();
        JM.nfrom = r8(&r); JM.from = rbytes(&r, JM.nfrom); JM.nto = r8(&r); JM.to = rbytes(&r, JM.nto);
        JM.ngrid = r8(&r); JM.grid = rbytes(&r, JM.ngrid);
        FIXED_OK();
        JM.text = rrest(&r, &JM.len);
        if (JM.sub >= OPROTO_JS8_SUBS || JM.nfrom > OPROTO_JS8_CALL_MAX || JM.nto > OPROTO_JS8_CALL_MAX ||
            JM.ngrid > OPROTO_JS8_GRID_MAX || JM.len > OPROTO_JS8_TEXT_MAX) return OPE_BAD_VALUE;
        break;
#undef JM
    case OP_JS8_TABLE: {
        m->u.js8_table.table = r8(&r);
        FIXED_OK();
        m->u.js8_table.ask = r.n == 1;             /* a client's: one byte asks for the table */
        m->u.js8_table.flags = 0; m->u.js8_table.n = 0; m->u.js8_table.len = 0; m->u.js8_table.rows = NULL;
        if (!m->u.js8_table.ask) {
            m->u.js8_table.flags = r8(&r); m->u.js8_table.n = r8(&r);
            FIXED_OK();
            m->u.js8_table.rows = rrest(&r, &m->u.js8_table.len);
            size_t at = 0;
            struct oproto_js8_row x;
            for (unsigned i = 0; i < m->u.js8_table.n; i++) {
                const int k = oproto_js8_row_get(m->u.js8_table.rows + at, m->u.js8_table.len - at, &x);
                if (k <= 0) return OPE_BAD_LENGTH;
                at += (size_t)k;
            }
            if (at != m->u.js8_table.len) return OPE_BAD_LENGTH;
        }
        if (m->u.js8_table.table > OPROTO_JS8_INBOX) return OPE_BAD_VALUE;
        break;
    }
    case OP_JS8_SEND:
        m->u.js8_send.action = r8(&r); m->u.js8_send.value = r16(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        m->u.js8_send.text = rrest(&r, &m->u.js8_send.len);
        if (m->u.js8_send.action > OPROTO_JS8_AUTO || m->u.js8_send.len > OPROTO_JS8_TEXT_MAX
            || (m->u.js8_send.action == OPROTO_JS8_AUTO && m->u.js8_send.value > OPROTO_JS8_AUTO_MAX)) return OPE_BAD_VALUE;
        break;
    case OP_KEY_LIST:
        m->u.key_list.ask = n == 0;
        m->u.key_list.n = 0;
        if (n == 0) break;
        m->u.key_list.n = r8(&r);
        if (m->u.key_list.n != OPROTO_KEY_SLOTS) return OPE_BAD_VALUE;   /* the radio lists all four (protocol.md) */
        for (uint8_t i = 0; i < m->u.key_list.n; i++) {
            m->u.key_list.slot[i].present = r8(&r); m->u.key_list.slot[i].id = r16(&r);
            m->u.key_list.slot[i].net_len = r8(&r);
            if (r.bad) return OPE_BAD_LENGTH;
            if (m->u.key_list.slot[i].net_len > OPROTO_KEY_NET_MAX || m->u.key_list.slot[i].present > 1) return OPE_BAD_VALUE;
            m->u.key_list.slot[i].net = rbytes(&r, m->u.key_list.slot[i].net_len);
        }
        if (r.bad || r.i != r.n) return OPE_BAD_LENGTH;
        break;
    case OP_KEY_SET:
        m->u.key_set.slot = r8(&r); m->u.key_set.net_len = r8(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (n != 2u + m->u.key_set.net_len + 32u) return OPE_BAD_LENGTH;
        if (m->u.key_set.slot >= OPROTO_KEY_SLOTS || m->u.key_set.net_len > OPROTO_KEY_NET_MAX) return OPE_BAD_VALUE;
        m->u.key_set.net = rbytes(&r, m->u.key_set.net_len); m->u.key_set.master = rbytes(&r, 32);
        for (uint8_t i = 0; i < m->u.key_set.net_len; i++)   /* printable ASCII: the LCD's font */
            if (m->u.key_set.net[i] < 0x20u || m->u.key_set.net[i] > 0x7Eu) return OPE_BAD_VALUE;
        break;
    case OP_KEY_CLEAR:
        m->u.key_clear.slot = r8(&r);
        if (r.bad || r.i != r.n) return OPE_BAD_LENGTH;
        if (m->u.key_clear.slot >= OPROTO_KEY_SLOTS && m->u.key_clear.slot != OPROTO_KEY_ALL) return OPE_BAD_VALUE;
        break;
    case OP_JS8_TX:
        m->u.js8_tx.run = r8(&r); m->u.js8_tx.frame = r8(&r); m->u.js8_tx.frames = r8(&r); m->u.js8_tx.stop = r8(&r);
        m->u.js8_tx.flags = r8(&r); m->u.js8_tx.hz = r16(&r); m->u.js8_tx.wd_s = r16(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        m->u.js8_tx.text = rrest(&r, &m->u.js8_tx.len);
        if (m->u.js8_tx.len > OPROTO_JS8_TEXT_MAX) return OPE_BAD_VALUE;
        break;
    case OP_HOP_STATE:
        m->u.hop_state.on = r8(&r); m->u.hop_state.rate = r8(&r); m->u.hop_state.n = r16(&r);
        m->u.hop_state.time = r8(&r); m->u.hop_state.synced = r8(&r);
        m->u.hop_state.slot = r32(&r); m->u.hop_state.slot |= (uint64_t)r32(&r) << 32;
        m->u.hop_state.refused = r32(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (m->u.hop_state.on > 1u || m->u.hop_state.synced > 1u || m->u.hop_state.time > OPROTO_HOP_TIME_OWN
            || m->u.hop_state.rate == 0u || m->u.hop_state.rate > 50u || 1000u % m->u.hop_state.rate != 0u   /* 1 2 4 5 8 10 20 25 40 50 */
            || m->u.hop_state.n > OPROTO_HOP_CH_MAX) return OPE_BAD_VALUE;
        break;
    case OP_CRYPT_STATE:
        m->u.crypt_state.on = r8(&r); m->u.crypt_state.slot = r8(&r); m->u.crypt_state.id = r16(&r);
        m->u.crypt_state.last = r8(&r); m->u.crypt_state.last_id = r16(&r); m->u.crypt_state.last_own = r8(&r);
        m->u.crypt_state.bad_tags = r32(&r); m->u.crypt_state.replays = r32(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (m->u.crypt_state.on > 1u || m->u.crypt_state.slot >= OPROTO_KEY_SLOTS
            || m->u.crypt_state.last > OPROTO_CRYPT_RX_MAX) return OPE_BAD_VALUE;
        break;
    case OP_TIME_SET:
        m->u.time_set.utc_ms = r32(&r); m->u.time_set.utc_ms |= (uint64_t)r32(&r) << 32;
        m->u.time_set.rtt_ms = r16(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        break;
    case OP_TUNER_CTL:
        m->u.tuner_ctl.action = r8(&r);
        FIXED_OK();
        if (m->u.tuner_ctl.action > OPROTO_TUNE_START) return OPE_BAD_VALUE;
        break;
    case OP_TUNER_STATE:
        m->u.tuner_state.state = r8(&r); m->u.tuner_state.band = r8(&r);
        m->u.tuner_state.swr_x100 = r16(&r); m->u.tuner_state.readings = r16(&r); m->u.tuner_state.end = r8(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (m->u.tuner_state.state > 2u || m->u.tuner_state.end > OPROTO_TUNER_END_MAX
            || (m->u.tuner_state.band >= OPROTO_TUNER_BANDS && m->u.tuner_state.band != OPROTO_TUNER_BAND_NONE)) return OPE_BAD_VALUE;
        break;
    case OP_SAT_LIST:
        m->u.sat_list.ask = n == 0;
        if (n == 0) break;
        m->u.sat_list.n = r8(&r);
        if (m->u.sat_list.n > OPROTO_SAT_SLOTS) return OPE_BAD_VALUE;
        for (uint8_t i = 0; i < m->u.sat_list.n; i++) {
            m->u.sat_list.slot[i].present = r8(&r); m->u.sat_list.slot[i].cat = r32(&r); m->u.sat_list.slot[i].epoch_s = r32(&r);
            m->u.sat_list.slot[i].name_len = r8(&r);
            if (r.bad) return OPE_BAD_LENGTH;
            if (m->u.sat_list.slot[i].name_len > OPROTO_SAT_NAME_MAX || m->u.sat_list.slot[i].present > 1) return OPE_BAD_VALUE;
            m->u.sat_list.slot[i].name = rbytes(&r, m->u.sat_list.slot[i].name_len);
        }
        if (r.bad || r.i != r.n) return OPE_BAD_LENGTH;
        break;
    case OP_SAT_SET:
        m->u.sat_set.slot = r8(&r); m->u.sat_set.name_len = r8(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (n != 2u + m->u.sat_set.name_len + 2u * OPROTO_SAT_LINE) return OPE_BAD_LENGTH;
        if (m->u.sat_set.slot >= OPROTO_SAT_SLOTS || m->u.sat_set.name_len == 0 || m->u.sat_set.name_len > OPROTO_SAT_NAME_MAX) return OPE_BAD_VALUE;
        m->u.sat_set.name = rbytes(&r, m->u.sat_set.name_len);
        m->u.sat_set.l1 = rbytes(&r, OPROTO_SAT_LINE); m->u.sat_set.l2 = rbytes(&r, OPROTO_SAT_LINE);
        break;
    case OP_FW_UPDATE_STATE:
        m->u.fw_update.answer = r8(&r); m->u.fw_update.why = r8(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (m->u.fw_update.answer > 2u || m->u.fw_update.why > 3u) return OPE_BAD_VALUE;
        break;
    case OP_SAT_CLEAR:
        m->u.sat_clear.slot = r8(&r);
        if (r.bad || r.i != r.n) return OPE_BAD_LENGTH;
        if (m->u.sat_clear.slot >= OPROTO_SAT_SLOTS && m->u.sat_clear.slot != OPROTO_SAT_ALL) return OPE_BAD_VALUE;
        break;
    case OP_TUNER_MEM:
        m->u.tuner_mem.ask = n == 0;
        if (n == 0) break;
        m->u.tuner_mem.n = r8(&r);
        if (m->u.tuner_mem.n > OPROTO_TUNER_MEM_SLOTS) return OPE_BAD_VALUE;
        if (n != 1u + (size_t)m->u.tuner_mem.n * OPROTO_TUNER_MEM_ROW) return OPE_BAD_LENGTH;
        for (uint8_t i = 0; i < m->u.tuner_mem.n; i++) {
            struct oproto_tuner_slot *s = &m->u.tuner_mem.slot[i];
            s->flags = r8(&r); s->band = r8(&r); s->side = r8(&r); s->l_mask = r8(&r); s->c_mask = r8(&r);
            s->hz = r32(&r); s->swr_x100 = r16(&r);
            if (s->flags > (OPROTO_TUNER_MEM_STORED | OPROTO_TUNER_MEM_CARRIED)
                || ((s->flags & OPROTO_TUNER_MEM_STORED) && s->band >= OPROTO_TUNER_BANDS)) return OPE_BAD_VALUE;
        }
        break;
    case OP_TUNER_MEM_CLEAR:
        m->u.tuner_mem_clear.slot = r8(&r);
        if (r.bad || r.i != r.n) return OPE_BAD_LENGTH;
        if (m->u.tuner_mem_clear.slot >= OPROTO_TUNER_MEM_SLOTS && m->u.tuner_mem_clear.slot != OPROTO_TUNER_MEM_ALL) return OPE_BAD_VALUE;
        break;
    case OP_SAT_CTL:
        m->u.sat_ctl.action = r8(&r); m->u.sat_ctl.slot = r8(&r); m->u.sat_ctl.down_hz = r32(&r); m->u.sat_ctl.up_hz = r32(&r);
        m->u.sat_ctl.pos = r8(&r); m->u.sat_ctl.lat_e7 = (int32_t)r32(&r); m->u.sat_ctl.lon_e7 = (int32_t)r32(&r);
        m->u.sat_ctl.alt_dm = (int32_t)r32(&r);
        FIXED_OK();
        if (m->u.sat_ctl.action > 1u || m->u.sat_ctl.pos > 1u) return OPE_BAD_VALUE;
        if (m->u.sat_ctl.action == 1u && (m->u.sat_ctl.slot >= OPROTO_SAT_SLOTS || m->u.sat_ctl.down_hz == 0)) return OPE_BAD_VALUE;
        if (m->u.sat_ctl.pos && (m->u.sat_ctl.lat_e7 < -900000000 || m->u.sat_ctl.lat_e7 > 900000000
                                 || m->u.sat_ctl.lon_e7 < -1800000000 || m->u.sat_ctl.lon_e7 > 1800000000)) return OPE_BAD_VALUE;
        break;
    case OP_SSTV_ROW: case OP_SSTV_PUT: {
        uint16_t len;
        m->u.sstv_row.pic = r8(&r); m->u.sstv_row.mode = r8(&r); m->u.sstv_row.row = r16(&r); m->u.sstv_row.x0 = r16(&r);
        FIXED_OK();
        m->u.sstv_row.px = rrest(&r, &len);
        m->u.sstv_row.n = (uint16_t)(len / 2u);
        if (len == 0u || (len & 1u) || m->u.sstv_row.n > OPROTO_SSTV_PART) return OPE_BAD_LENGTH;
        if (m->u.sstv_row.mode >= OPROTO_SSTV_MODES || m->u.sstv_row.row >= OPROTO_SSTV_ROWS
            || (uint32_t)m->u.sstv_row.x0 + m->u.sstv_row.n > OPROTO_SSTV_W) return OPE_BAD_VALUE;
        break;
    }
    case OP_SSTV_SEND:
        m->u.sstv_send.action = r8(&r); m->u.sstv_send.mode = r8(&r);
        FIXED_OK();
        if (m->u.sstv_send.action > 1u || (m->u.sstv_send.action && m->u.sstv_send.mode >= OPROTO_SSTV_MODES)) return OPE_BAD_VALUE;
        break;
    case OP_VFO_CTL:   /* ctl-vfo */
        m->u.vfo_ctl.action = r8(&r); m->u.vfo_ctl.value = (int16_t)r16(&r);
        FIXED_OK();
        if (oproto_vfo_ctl_check(m->u.vfo_ctl.action, m->u.vfo_ctl.value)) return OPE_BAD_VALUE;
        break;
    case OP_WEFAX_LINE: {
        uint16_t len;
        m->u.wefax_line.pic = r8(&r); m->u.wefax_line.line = r16(&r); m->u.wefax_line.width = r16(&r); m->u.wefax_line.x0 = r16(&r);
        FIXED_OK();
        m->u.wefax_line.px = rrest(&r, &len);
        if (m->u.wefax_line.width == 0u || m->u.wefax_line.width > OPROTO_WEFAX_W || (m->u.wefax_line.x0 & 1u)
            || m->u.wefax_line.x0 >= m->u.wefax_line.width) return OPE_BAD_VALUE;
        const uint32_t left = (uint32_t)m->u.wefax_line.width - m->u.wefax_line.x0, two = 2u * (uint32_t)len;
        m->u.wefax_line.n = (uint16_t)(two < left ? two : left);
        if (len == 0u || (m->u.wefax_line.n + 1u) / 2u != len || m->u.wefax_line.n > OPROTO_WEFAX_PART) return OPE_BAD_LENGTH;
        break;
    }
    case OP_WEFAX_STATE:
        m->u.wefax_state.state = r8(&r); m->u.wefax_state.lpm = r16(&r); m->u.wefax_state.ioc = r16(&r);
        m->u.wefax_state.offset_dhz = (int16_t)r16(&r); m->u.wefax_state.lines = r16(&r);
        FIXED_OK();
        if (m->u.wefax_state.state > OPROTO_WEFAX_STOPPED) return OPE_BAD_VALUE;
        break;
    case OP_SSTV_TX:
        m->u.sstv_tx.state = r8(&r); m->u.sstv_tx.mode = r8(&r); m->u.sstv_tx.want = r16(&r); m->u.sstv_tx.row = r16(&r); m->u.sstv_tx.late = r16(&r);
        FIXED_OK();
        if (m->u.sstv_tx.state > OPROTO_SSTV_STOPPED || m->u.sstv_tx.mode >= OPROTO_SSTV_MODES) return OPE_BAD_VALUE;
        break;
    case OP_SAT_STATE:
        m->u.sat_state.state = r8(&r); m->u.sat_state.slot = r8(&r); m->u.sat_state.time_src = r8(&r); m->u.sat_state.pos_src = r8(&r);
        m->u.sat_state.az_x10 = r16(&r); m->u.sat_state.el_x10 = (int16_t)r16(&r); m->u.sat_state.rate_mms = (int32_t)r32(&r);
        m->u.sat_state.rx_hz = (int32_t)r32(&r); m->u.sat_state.tx_hz = (int32_t)r32(&r);
        m->u.sat_state.down_hz = r32(&r); m->u.sat_state.up_hz = r32(&r);
        m->u.sat_state.rise_s = r32(&r); m->u.sat_state.peak_s = r32(&r); m->u.sat_state.set_s = r32(&r); m->u.sat_state.peak_el = r8(&r);
        FIXED_OK();
        if (m->u.sat_state.state > OPROTO_SAT_STATE_MAX || m->u.sat_state.time_src > 2u || m->u.sat_state.pos_src > 2u
            || m->u.sat_state.az_x10 >= 3600u || m->u.sat_state.el_x10 < -900 || m->u.sat_state.el_x10 > 900
            || m->u.sat_state.peak_el > 90u) return OPE_BAD_VALUE;
        break;
    case OP_NOISE_STATE:
        m->u.noise_state.flags = r8(&r); m->u.noise_state.nr_type = r8(&r); m->u.noise_state.nb_pulses = r32(&r);
        m->u.noise_state.notch_hz = r16(&r); m->u.noise_state.notch_bw_hz = r16(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if ((m->u.noise_state.flags & ~OPROTO_NOISE_FLAGS) || m->u.noise_state.nr_type > OPROTO_NOISE_NR_MAX) return OPE_BAD_VALUE;
        break;
    case OP_SCAN_CTL:
        m->u.scan_ctl.action = r8(&r); m->u.scan_ctl.kind = r8(&r); m->u.scan_ctl.dir = r8(&r);
        FIXED_OK();
        if (m->u.scan_ctl.action > OPROTO_SCAN_SKIP || m->u.scan_ctl.kind > OPROTO_SCAN_CHANNELS || m->u.scan_ctl.dir > 1u)
            return OPE_BAD_VALUE;
        break;
    case OP_SCAN_STATE:
        m->u.scan_state.state = r8(&r); m->u.scan_state.kind = r8(&r); m->u.scan_state.stop = r8(&r);
        m->u.scan_state.flags = r8(&r); m->u.scan_state.mem = r16(&r); m->u.scan_state.hz = r32(&r);
        FIXED_OK();
        if (m->u.scan_state.state > 2u || m->u.scan_state.kind > 1u || m->u.scan_state.stop > OPROTO_SCAN_STOP_MAX
            || (m->u.scan_state.flags & ~1u)) return OPE_BAD_VALUE;
        break;
    case OP_WSPR_CTL:
        m->u.wspr_ctl.action = r8(&r); m->u.wspr_ctl.every = r8(&r); m->u.wspr_ctl.hours = r8(&r);
        m->u.wspr_ctl.dw = r16(&r); m->u.wspr_ctl.tone = r16(&r);
        FIXED_OK();
        if (m->u.wspr_ctl.action > OPROTO_WSPR_NEXT) return OPE_BAD_VALUE;
        if (m->u.wspr_ctl.action != OPROTO_WSPR_STOP
            && ((m->u.wspr_ctl.action == OPROTO_WSPR_START && !one_of("\2\3\5\12", m->u.wspr_ctl.every))
                || !one_of("\1\2\4\10\30", m->u.wspr_ctl.hours) || !one_of("\2\5\12\24\62", m->u.wspr_ctl.dw)
                || (m->u.wspr_ctl.tone && (m->u.wspr_ctl.tone < 1410u || m->u.wspr_ctl.tone > 1590u)))) return OPE_BAD_VALUE;
        break;
    case OP_WSPR_STATE:
        m->u.wspr_state.run = r8(&r); m->u.wspr_state.flags = r8(&r); m->u.wspr_state.every = r8(&r); m->u.wspr_state.hours = r8(&r);
        m->u.wspr_state.stop = r8(&r); m->u.wspr_state.dw = r16(&r); m->u.wspr_state.gives_dw = r16(&r); m->u.wspr_state.last_dw = r16(&r);
        m->u.wspr_state.last_swr = r16(&r); m->u.wspr_state.tone = r16(&r); m->u.wspr_state.air_hz = r16(&r); m->u.wspr_state.sent = r16(&r);
        m->u.wspr_state.next_s = r16(&r); m->u.wspr_state.end_s = r32(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        m->u.wspr_state.text = rrest(&r, &m->u.wspr_state.len);
        if (m->u.wspr_state.run > 3u || m->u.wspr_state.len > OPROTO_WSPR_TEXT_MAX) return OPE_BAD_VALUE;
        break;
    case OP_SWEEP:
        m->u.sweep.op = r8(&r);
        if (r.bad) return OPE_BAD_LENGTH;
        if (m->u.sweep.op > OPROTO_SWEEP_POINTS) return OPE_BAD_VALUE;
        if (m->u.sweep.op == OPROTO_SWEEP_STATE) {
            m->u.sweep.run = r8(&r); m->u.sweep.end = r8(&r); m->u.sweep.flags = r8(&r); m->u.sweep.id = r8(&r);
            m->u.sweep.done = r16(&r); m->u.sweep.total = r16(&r); m->u.sweep.lo_hz = r32(&r); m->u.sweep.hi_hz = r32(&r);
            m->u.sweep.watts = r8(&r);
            if (r.bad) return OPE_BAD_LENGTH;
            m->u.sweep.data = rrest(&r, &m->u.sweep.len);
            if (m->u.sweep.run > OPROTO_SWEEP_ENDED || m->u.sweep.len > OPROTO_SWEEP_TEXT_MAX) return OPE_BAD_VALUE;
        } else if (m->u.sweep.op == OPROTO_SWEEP_POINTS) {
            m->u.sweep.id = r8(&r); m->u.sweep.first = r16(&r);
            if (r.bad) return OPE_BAD_LENGTH;
            m->u.sweep.data = rrest(&r, &m->u.sweep.len);
            if (!sweep_rows_ok(m->u.sweep.len)) return OPE_BAD_LENGTH;
        }
        break;
    case OP_JS8_CTL:
        m->u.js8_ctl.mode = r8(&r); m->u.js8_ctl.offset_ms = (int16_t)r16(&r);
        FIXED_OK();
        if (m->u.js8_ctl.mode > OPROTO_JS8_SUBS || m->u.js8_ctl.offset_ms < -OPROTO_JS8_OFFSET_MAX ||
            m->u.js8_ctl.offset_ms > OPROTO_JS8_OFFSET_MAX) return OPE_BAD_VALUE;
        break;
    case OP_TEXT_STATE:
        m->u.text_state.target = r8(&r); m->u.text_state.wpm = r8(&r); m->u.text_state.queued = r16(&r);
        m->u.text_state.room = r16(&r);
        m->u.text_state.has_stops = !r.bad && r.i < r.n;   /* CW from radios that count their stops */
        m->u.text_state.stops = m->u.text_state.has_stops ? r8(&r) : 0u;
        break;
    case OP_TEXT_STATE_GET:
        m->u.text_state.target = r8(&r);
        FIXED_OK();
        if (m->u.text_state.target < 1 || m->u.text_state.target > 5) return OPE_BAD_VALUE;
        break;
    /* the serial update: exact lengths, so a short or long payload is refused */
    case OP_UPDATE_BEGIN:
        if (n != OPROTO_UPD_BEGIN_LEN && n != OPROTO_UPD_BEGIN_STOCK_LEN) return OPE_BAD_LENGTH;
        m->u.upd_begin.size = r32(&r); memcpy(m->u.upd_begin.sha256, rbytes(&r, 32u), 32u);
        m->u.upd_begin.model = r8(&r); m->u.upd_begin.variant = r8(&r); m->u.upd_begin.chunk = r16(&r);
        memcpy(m->u.upd_begin.first, rbytes(&r, 32u), 32u);
        m->u.upd_begin.flags = n == OPROTO_UPD_BEGIN_STOCK_LEN ? r8(&r) : 0u;
        if (n == OPROTO_UPD_BEGIN_STOCK_LEN && m->u.upd_begin.flags == 0u) return OPE_BAD_LENGTH;   /* no flag: 72 bytes */
        if (!upd_begin_ok(m->u.upd_begin.size, m->u.upd_begin.flags) || !upd_chunk_ok(m->u.upd_begin.chunk)) return OPE_BAD_VALUE;
        break;
    case OP_UPDATE_STATE:
        if (n != OPROTO_UPD_STATE_LEN) return OPE_BAD_LENGTH;
        m->u.upd_state.state = r8(&r); m->u.upd_state.reason = r8(&r); m->u.upd_state.next = r32(&r); m->u.upd_state.size = r32(&r);
        memcpy(m->u.upd_state.sha256, rbytes(&r, 32u), 32u);
        m->u.upd_state.erased = r8(&r); m->u.upd_state.to_erase = r8(&r); m->u.upd_state.held = r16(&r);
        if (m->u.upd_state.state > OPROTO_UPD_WAITING || m->u.upd_state.reason > OPROTO_UPD_WHY_STOCK) return OPE_BAD_VALUE;
        break;
    case OP_UPDATE_CHUNK:
        if (n < 8u || !upd_chunk_ok((uint32_t)(n - 8u))) return OPE_BAD_LENGTH;
        m->u.upd_chunk.offset = r32(&r); m->u.upd_chunk.crc = r32(&r);
        m->u.upd_chunk.len = (uint16_t)(n - 8u); m->u.upd_chunk.data = rbytes(&r, m->u.upd_chunk.len);
        if (m->u.upd_chunk.offset % OPROTO_UPD_ALIGN || !upd_chunk_span_ok(m->u.upd_chunk.offset, m->u.upd_chunk.len)) return OPE_BAD_VALUE;
        break;
    case OP_UPDATE_ACK:
        if (n != 5u) return OPE_BAD_LENGTH;
        m->u.upd_ack.next = r32(&r); m->u.upd_ack.status = r8(&r);
        if (m->u.upd_ack.status > OPROTO_UPD_ACK_FLASH) return OPE_BAD_VALUE;
        break;
    case OP_UPDATE_END:
        if (n != 0u) return OPE_BAD_LENGTH;
        break;
    case OP_FLASH_READ:
        if (n != 6u) return OPE_BAD_LENGTH;
        m->u.flash_read.offset = r32(&r); m->u.flash_read.len = r16(&r);
        if (m->u.flash_read.len == 0u || m->u.flash_read.len > OPROTO_UPD_READ_MAX
            || !upd_span_ok(m->u.flash_read.offset, m->u.flash_read.len)) return OPE_BAD_VALUE;   /* inside sectors 1-11 only */
        break;
    case OP_FLASH_DATA:
        if (n < 5u || n - 4u > OPROTO_UPD_READ_MAX) return OPE_BAD_LENGTH;
        m->u.flash_data.offset = r32(&r); m->u.flash_data.len = (uint16_t)(n - 4u);
        m->u.flash_data.data = rbytes(&r, m->u.flash_data.len);
        if (!upd_span_ok(m->u.flash_data.offset, m->u.flash_data.len)) return OPE_BAD_VALUE;
        break;
    case OP_DIAG_GET:
    case OP_DIAG:
        if (type == OP_DIAG_GET ? n != 2u : n < 2u) return OPE_BAD_LENGTH;
        m->u.diag.section = r8(&r); m->u.diag.arg = r8(&r); m->u.diag.len = (uint16_t)(n - 2u);
        if (type == OP_DIAG && !diag_len_ok(m->u.diag.section, n - 2u)) return OPE_BAD_LENGTH;
        if (!diag_arg_ok(m->u.diag.section, m->u.diag.arg)) return OPE_BAD_VALUE;
        m->u.diag.data = n > 2u ? rbytes(&r, n - 2u) : NULL;
        break;
    case OP_RESTART:
        if (n != 1u) return OPE_BAD_LENGTH;
        m->u.restart.how = r8(&r);
        if (m->u.restart.how > OPROTO_RESTART_NOT_SAVED) return OPE_BAD_VALUE;
        break;
#ifdef PMR171_DEV_PEEK
    case OP_PEEK: case OP_PEEK_DATA: case OP_RELAY_TRY:
        if (!peek_len_ok(type, n)) return OPE_BAD_LENGTH;
        m->u.peek.len = (uint16_t)n; m->u.peek.data = rbytes(&r, n);
        break;
    case OP_SCREEN_GET: case OP_SCREEN_DATA:       /* the window itself is the glue's to check: it has the reasons */
        if (type == OP_SCREEN_GET ? n != 8u : n <= OPROTO_SCREEN_HEAD) return OPE_BAD_LENGTH;
        m->u.screen.x = r16(&r); m->u.screen.y = r16(&r); m->u.screen.w = r16(&r); m->u.screen.h = r16(&r);
        if (type == OP_SCREEN_GET) break;
        m->u.screen.draws = r16(&r); m->u.screen.len = (uint16_t)(n - OPROTO_SCREEN_HEAD);
        if (!screen_len_ok(m->u.screen.w, m->u.screen.h, m->u.screen.len)) return OPE_BAD_LENGTH;
        m->u.screen.px = rbytes(&r, m->u.screen.len);
        break;
#endif
    case OP_UPDATE_GET:
        if (n != 0u && n != 4u) return OPE_BAD_LENGTH;
        if (n == 4u) {
            m->u.upd_get.has_size = true; m->u.upd_get.size = r32(&r);
            if (!upd_size_ok(m->u.upd_get.size)) return OPE_BAD_VALUE;
        }
        break;
    case OP_AUDIO:
        m->u.audio.counter = r16(&r); m->u.audio.format = r8(&r);
        FIXED_OK();
        if (m->u.audio.format != 1 && m->u.audio.format != 2) return OPE_BAD_VALUE;   /* 1: 48 kHz, 2: 12 kHz */
        m->u.audio.samples = rrest(&r, &m->u.audio.len);
        break;
    case OP_IQ:
        m->u.iq.counter = r16(&r); m->u.iq.format = r8(&r); (void)r8(&r); m->u.iq.centre_hz = r32(&r);
        FIXED_OK();
        if (m->u.iq.format != 1) return OPE_BAD_VALUE;
        m->u.iq.body = rrest(&r, &m->u.iq.len);
        break;
    default:
        return OPE_UNKNOWN_TYPE;
    }
    return r.bad ? OPE_BAD_LENGTH : OPE_OK;
}

/* ---- channel tags ---- */

/* the fixed size of a known tag, 0 for the variable ones (name, raw), -1 unknown */
static int tag_size(uint8_t t)
{
    switch (t) {
    case OPT_RX_HZ: case OPT_TX_HZ: case OPT_STEP_HZ: case OPT_OFFSET_HZ: case OPT_DMR_OWN: case OPT_DMR_CALL:
        return 4;
    case OPT_RX_TONE: case OPT_TX_TONE: case OPT_RX_DCS: case OPT_TX_DCS: case OPT_WATTS:
        return 2;
    case OPT_MODE: case OPT_POWER: case OPT_POWER_STEP: case OPT_FLAGS: case OPT_DMR_TYPE: case OPT_DMR_CC: case OPT_DMR_SLOT:
        return 1;
    case OPT_NAME: case OPT_RAW:
        return 0;
    default:
        return -1;
    }
}

int oproto_chan_parse(const uint8_t *p, size_t n, bool values, struct oproto_chan *c)
{
    memset(c, 0, sizeof *c);
    struct rd r = { p, n, 0, 0 };
    while (r.i < r.n) {
        uint8_t t = r8(&r), len = r8(&r);
        const uint8_t *v = rbytes(&r, len);
        if (r.bad) return OPE_BAD_LENGTH;
        int sz = tag_size(t);
        if (sz < 0) continue;
        if (sz > 0 && len != sz) return OPE_BAD_LENGTH;
        if (t == OPT_RAW && !len) return OPE_BAD_LENGTH;
        if (values && (c->have & OPROTO_TAG_BIT(t))) return OPE_BAD_VALUE;
        c->have |= OPROTO_TAG_BIT(t);
        struct rd q = { v, len, 0, 0 };
        switch (t) {
        case OPT_RX_HZ: c->rx_hz = r32(&q); break;
        case OPT_TX_HZ: c->tx_hz = r32(&q); break;
        case OPT_STEP_HZ: c->step_hz = r32(&q); break;
        case OPT_OFFSET_HZ: c->offset_hz = (int32_t)r32(&q); break;
        case OPT_DMR_OWN: c->dmr_own = r32(&q); break;
        case OPT_DMR_CALL: c->dmr_call = r32(&q); break;
        case OPT_RX_TONE: c->rx_tone = r16(&q); break;
        case OPT_TX_TONE: c->tx_tone = r16(&q); break;
        case OPT_RX_DCS: c->rx_dcs = r16(&q); break;
        case OPT_TX_DCS: c->tx_dcs = r16(&q); break;
        case OPT_MODE: c->mode = r8(&q); break;
        case OPT_POWER: c->power = r8(&q); break;
        case OPT_POWER_STEP: c->power_step = r8(&q); break;
        case OPT_WATTS: c->watts_dw = r16(&q); break;
        case OPT_FLAGS: c->flags = r8(&q); break;
        case OPT_DMR_TYPE: c->dmr_type = r8(&q); break;
        case OPT_DMR_CC: c->dmr_cc = r8(&q); break;
        case OPT_DMR_SLOT: c->dmr_slot = r8(&q); break;
        case OPT_NAME: c->name_len = len; c->name = v; break;
        default: c->raw_len = len; c->raw = v; break;
        }
    }
    if (!values) return OPE_OK;
    if (c->mode > OPROTO_CHAN_MODE_MAX || c->name_len > OPROTO_CHAN_NAME_MAX) return OPE_BAD_VALUE;
    for (unsigned i = 0; i < c->name_len; i++) if (c->name[i] < 0x20 || c->name[i] > 0x7E) return OPE_BAD_VALUE;
    if ((c->rx_dcs & 0x7E00u) || (c->tx_dcs & 0x7E00u)) return OPE_BAD_VALUE;
    if (c->flags & ~(OPROTO_CF_SKIP | OPROTO_CF_TX_OFF)) return OPE_BAD_VALUE;
    if (c->power_step > OPROTO_CHAN_STEP_MAX) return OPE_BAD_VALUE;
    if (c->dmr_type > 2 || c->dmr_cc > 15) return OPE_BAD_VALUE;
    if ((c->have & OPROTO_TAG_BIT(OPT_DMR_SLOT)) && (c->dmr_slot < 1 || c->dmr_slot > 2)) return OPE_BAD_VALUE;
    return OPE_OK;
}

int oproto_chan_tags(const struct oproto_chan *c, uint8_t *p, size_t cap)
{
    struct wr w = { p, cap, 0, 0 };
    static const uint8_t ORDER[] = { OPT_RX_HZ, OPT_TX_HZ, OPT_MODE, OPT_RX_TONE, OPT_TX_TONE, OPT_RX_DCS, OPT_TX_DCS,
                                     OPT_NAME, OPT_POWER, OPT_STEP_HZ, OPT_OFFSET_HZ, OPT_FLAGS, OPT_POWER_STEP, OPT_WATTS, OPT_DMR_OWN,
                                     OPT_DMR_CALL, OPT_DMR_TYPE, OPT_DMR_CC, OPT_DMR_SLOT, OPT_RAW };
    for (unsigned k = 0; k < sizeof ORDER; k++) {
        uint8_t t = ORDER[k];
        if (!(c->have & OPROTO_TAG_BIT(t))) continue;
        int sz = tag_size(t);
        uint8_t len = (uint8_t)(t == OPT_NAME ? c->name_len : t == OPT_RAW ? c->raw_len : sz);
        if (t == OPT_RAW && !len) return -1;
        w8(&w, t); w8(&w, len);
        switch (t) {
        case OPT_RX_HZ: w32(&w, c->rx_hz); break;
        case OPT_TX_HZ: w32(&w, c->tx_hz); break;
        case OPT_STEP_HZ: w32(&w, c->step_hz); break;
        case OPT_OFFSET_HZ: w32(&w, (uint32_t)c->offset_hz); break;
        case OPT_DMR_OWN: w32(&w, c->dmr_own); break;
        case OPT_DMR_CALL: w32(&w, c->dmr_call); break;
        case OPT_RX_TONE: w16(&w, c->rx_tone); break;
        case OPT_TX_TONE: w16(&w, c->tx_tone); break;
        case OPT_RX_DCS: w16(&w, c->rx_dcs); break;
        case OPT_TX_DCS: w16(&w, c->tx_dcs); break;
        case OPT_MODE: w8(&w, c->mode); break;
        case OPT_POWER: w8(&w, c->power); break;
        case OPT_POWER_STEP: w8(&w, c->power_step); break;
        case OPT_WATTS: w16(&w, c->watts_dw); break;
        case OPT_FLAGS: w8(&w, c->flags); break;
        case OPT_DMR_TYPE: w8(&w, c->dmr_type); break;
        case OPT_DMR_CC: w8(&w, c->dmr_cc); break;
        case OPT_DMR_SLOT: w8(&w, c->dmr_slot); break;
        case OPT_NAME: wbytes(&w, c->name, c->name_len); break;
        default: wbytes(&w, c->raw, c->raw_len); break;
        }
    }
    return w.bad ? -1 : (int)w.n;
}

size_t oproto_frame_msg(const struct oproto_msg *m, uint8_t seq, uint8_t *out, size_t cap)
{
    if (cap < OPROTO_HEADER + 2u) return 0;
    size_t room = cap - OPROTO_HEADER - 2u;
    if (room > OPROTO_PAYLOAD_MAX) room = OPROTO_PAYLOAD_MAX;
    int n = oproto_msg_encode(m, out + OPROTO_HEADER, room);
    if (n < 0) return 0;
    out[0] = OPROTO_SYNC0; out[1] = OPROTO_SYNC1;
    out[2] = (uint8_t)n; out[3] = (uint8_t)(n >> 8);
    out[4] = m->type; out[5] = seq;
    uint16_t c = oproto_crc16(out + 2, (size_t)n + 4u);
    out[OPROTO_HEADER + n] = (uint8_t)c; out[OPROTO_HEADER + n + 1] = (uint8_t)(c >> 8);
    return (size_t)n + OPROTO_HEADER + 2u;
}

int oproto_vfo_ctl_check(uint8_t action, int16_t value)
{
    if (action > OPROTO_VFO_ACTION_MAX) return -1;
    if (action == OPROTO_VFO_SPLIT && value != 0 && value != 1) return -1;
    if ((action == OPROTO_VFO_RIT || action == OPROTO_VFO_XIT) && (value > OPROTO_VFO_OFFSET_MAX || value < -OPROTO_VFO_OFFSET_MAX)) return -1;
    return 0;
}

uint8_t oproto_type_from(uint8_t type)
{
    switch (type) {
    case OP_HELLO: case OP_BYE: case OP_CONTROL: case OP_STATE_GET: case OP_STATE_SET: case OP_SUBSCRIBE:
    case OP_PTT: case OP_TEXT_SEND: case OP_MEM_GET: case OP_MEM_SET: case OP_LOG_GET: case OP_LOG_ADD:
    case OP_CHAN_INFO_GET: case OP_CHAN_READ: case OP_CHAN_SET:
    case OP_MENU_READ: case OP_SET_GET: case OP_SET_STEP: case OP_SET_VALUE: case OP_KEY: case OP_TEXT_STATE_GET:
    case OP_SET_DESC: case OP_SET_TEXT:
    case OP_FT8_CTL: case OP_FT8_CLOCK: case OP_FT8_STATION: case OP_FT8_SEND: case OP_JS8_SEND:
    case OP_KEY_SET: case OP_KEY_CLEAR:
    case OP_TIME_SET:
    case OP_SAT_SET: case OP_SAT_CLEAR: case OP_SAT_CTL: case OP_TUNER_MEM_CLEAR: case OP_VFO_CTL: case OP_SCAN_CTL:
    case OP_TUNER_CTL: case OP_WSPR_CTL:
    case OP_SSTV_SEND: case OP_SSTV_PUT: case OP_FW_UPDATE:
    case OP_UPDATE_BEGIN: case OP_UPDATE_CHUNK: case OP_UPDATE_END: case OP_FLASH_READ: case OP_UPDATE_GET:
    case OP_DIAG_GET:
#ifdef PMR171_DEV_PEEK
    case OP_PEEK: case OP_SCREEN_GET:
#endif
        return 1;
    case OP_HELLO_ACK: case OP_ACCESS: case OP_STATE: case OP_METERS: case OP_SUBSCRIBED: case OP_PTT_STATE:
    case OP_TX_STATE: case OP_SPECTRUM: case OP_TEXT: case OP_MEM: case OP_LOG_REC: case OP_LOG_END:
    case OP_CHAN_INFO: case OP_CHAN: case OP_CHAN_END:
    case OP_MENU_ITEM: case OP_MENU_END: case OP_SETTING: case OP_KEY_DONE: case OP_TEXT_STATE: case OP_SET_DESC_R:
    case OP_FT8_LIST: case OP_FT8_STATE: case OP_FT8_TX: case OP_DECODE: case OP_GPS: case OP_JS8_LIST: case OP_JS8_MSG: case OP_JS8_TX:
    case OP_HOP_STATE: case OP_TUNER_STATE: case OP_NOISE_STATE: case OP_SAT_STATE: case OP_SCAN_STATE: case OP_WSPR_STATE:
    case OP_SSTV_ROW: case OP_SSTV_TX:
    case OP_WEFAX_LINE: case OP_WEFAX_STATE: case OP_FW_UPDATE_STATE:
    case OP_UPDATE_STATE: case OP_UPDATE_ACK: case OP_FLASH_DATA:
    case OP_CRYPT_STATE: case OP_DIAG: case OP_IQ:
#ifdef PMR171_DEV_PEEK
    case OP_PEEK_DATA: case OP_SCREEN_DATA:
#endif
        return 2;
    case OP_PING: case OP_PONG: case OP_ERROR: case OP_AUDIO: case OP_PACKET: case OP_JS8_TABLE: case OP_JS8_CTL:
    case OP_KEY_LIST: case OP_SAT_LIST: case OP_TUNER_MEM: case OP_RESTART: case OP_SWEEP:
#ifdef PMR171_DEV_PEEK
    case OP_RELAY_TRY:
#endif
        return 3;
    default:
        return 0;
    }
}

bool oproto_needs_control(const struct oproto_msg *m)
{
    switch (m->type) {
    case OP_STATE_SET: case OP_MEM_SET: case OP_CHAN_SET: case OP_LOG_ADD: case OP_AUDIO:
    case OP_SET_STEP: case OP_SET_VALUE: case OP_SET_TEXT: case OP_KEY: case OP_FT8_CTL: case OP_FT8_CLOCK:
    case OP_FT8_STATION: case OP_PACKET:   /* PACKET from a client asks to send it */
    case OP_JS8_CTL: case OP_KEY_SET: case OP_KEY_CLEAR:
    case OP_TIME_SET:
    case OP_SAT_SET: case OP_SAT_CLEAR: case OP_FW_UPDATE: case OP_TUNER_MEM_CLEAR: case OP_VFO_CTL:
    case OP_UPDATE_BEGIN: case OP_UPDATE_CHUNK: case OP_UPDATE_END: case OP_FLASH_READ:   /* UPDATE_GET reads only, as DIAG_GET */
    case OP_RESTART:
        return true;
    case OP_SAT_CTL:   /* a stop needs no control */
        return m->u.sat_ctl.action != 0;
    case OP_SCAN_CTL:  /* ctl-scan: a stop needs no control */
        return m->u.scan_ctl.action != OPROTO_SCAN_STOP;
    case OP_WSPR_CTL:  /* wspr-send-3: a stop needs no control */
        return m->u.wspr_ctl.action != OPROTO_WSPR_STOP;
    case OP_SWEEP:       /* sweep-app: only a start needs it */
        return m->u.sweep.op == OPROTO_SWEEP_START;
    case OP_TUNER_CTL:   /* ctl-tune: a stop needs no control */
        return m->u.tuner_ctl.action != OPROTO_TUNE_STOP;
    case OP_SSTV_PUT:
        return true;
    case OP_SSTV_SEND:   /* a stop needs no control */
        return m->u.sstv_send.action != 0;
    /* a message that only stops or unkeys needs no control: any link can end TX */
    case OP_PTT:
        return m->u.ptt.on != 0;
    case OP_FT8_SEND:
        return m->u.ft8_send.action != OPROTO_FT8_STOP;
    case OP_JS8_SEND:
        return m->u.js8_send.action != OPROTO_JS8_STOP;
    case OP_TEXT_SEND:   /* only the plain clear, no other flag, no text, a real target: it cancels the send */
        return !(m->u.text.flags == OPROTO_TS_CLEAR && m->u.text.len == 0 && m->u.text.source >= 1 && m->u.text.source <= 5);
    default:
        return false;
    }
}

/* ---- decoder ---- */

enum { D_NEED, D_FRAME, D_SYNC, D_LEN, D_CRC };

void oproto_dec_init(struct oproto_dec *d) { memset(d, 0, sizeof *d); }

static int dec_check(const struct oproto_dec *d, uint16_t *total)
{
    if (d->n == 0) return D_NEED;
    if (d->buf[0] != OPROTO_SYNC0) return D_SYNC;
    if (d->n < 2) return D_NEED;
    if (d->buf[1] != OPROTO_SYNC1) return D_SYNC;
    if (d->n < 4) return D_NEED;
    uint16_t len = (uint16_t)(d->buf[2] | (d->buf[3] << 8));
    if (len > OPROTO_PAYLOAD_MAX) return D_LEN;
    uint16_t t = (uint16_t)(len + OPROTO_HEADER + 2u);
    if (d->n < t) return D_NEED;
    uint16_t got = (uint16_t)(d->buf[OPROTO_HEADER + len] | (d->buf[OPROTO_HEADER + len + 1] << 8));
    if (oproto_crc16(d->buf + 2, (size_t)len + 4u) != got) return D_CRC;
    *total = t;
    return D_FRAME;
}

/* sec-fixes-1: what a frame leaves behind is zeroed however it ends (it may hold a KEY_SET's key): past n, buf is 0 */
static void dec_drop(struct oproto_dec *d, uint16_t k)
{
    const uint16_t left = k >= d->n ? 0u : (uint16_t)(d->n - k);
    if (left) memmove(d->buf, d->buf + k, left);
    memset(d->buf + left, 0, (size_t)(d->n - left));
    d->n = left;
}

void oproto_dec_cut(struct oproto_dec *d) { dec_drop(d, d->n); }

unsigned oproto_dec_feed(struct oproto_dec *d, uint8_t b, uint32_t now_ms, oproto_frame_fn fn, void *ctx)
{
    unsigned got = 0;
    if (d->n && (int32_t)(now_ms - d->last_ms) >= (int32_t)OPROTO_IDLE_MS) { oproto_dec_cut(d); d->idle_drops++; }   /* signed: a later stamp is not old */
    d->last_ms = now_ms;
    if (d->n == 0 && b != OPROTO_SYNC0) { d->skipped++; return 0; }
    d->buf[d->n++] = b;
    for (;;) {
        uint16_t t = 0;
        int r = dec_check(d, &t);
        if (r == D_NEED) break;
        if (r == D_FRAME) {
            d->frames++;
            got++;
            if (fn) fn(ctx, d->buf[4], d->buf[5], d->buf + OPROTO_HEADER, (uint16_t)(t - OPROTO_HEADER - 2u));
            dec_drop(d, t);
            continue;
        }
        if (r == D_LEN) d->bad_len++;
        else if (r == D_CRC) d->bad_crc++;
        uint16_t i = 1;                       /* drop the first byte, then up to the next sync */
        while (i < d->n && d->buf[i] != OPROTO_SYNC0) i++;
        d->skipped += i;
        dec_drop(d, i);
    }
    return got;
}

bool oproto_dec_busy(const struct oproto_dec *d, uint32_t now_ms)
{
    return d->n > 0 && (int32_t)(now_ms - d->last_ms) < (int32_t)OPROTO_IDLE_MS;   /* a now read before the last byte's stamp: busy */
}

/* ---- keep-alive, reducer, budget ---- */

void oproto_ka_set(struct oproto_ka *k, bool on, uint32_t now_ms) { k->keyed = on; k->last_ms = now_ms; }

bool oproto_ka_expired(const struct oproto_ka *k, uint32_t now_ms)
{
    return k->keyed && oproto_elapsed(now_ms, k->last_ms, OPROTO_PTT_TIMEOUT_MS);
}

size_t oproto_reduce(const uint8_t *in, size_t n_in, uint8_t *out, size_t n_out)
{
    if (n_out < OPROTO_POINTS_MIN || n_out > n_in || n_out > OPROTO_SRC_POINTS) return 0;
    for (size_t i = 0; i < n_out; i++) {
        size_t a = i * n_in / n_out, b = (i + 1) * n_in / n_out;
        uint8_t m = in[a];
        for (size_t j = a + 1; j < b; j++)
            if (in[j] > m) m = in[j];
        out[i] = m;
    }
    return n_out;
}

void oproto_stream_clamp(uint8_t kind, uint8_t stream, uint8_t *rate, uint16_t *points)
{
    if (*rate > OPROTO_RATE_MAX) *rate = OPROTO_RATE_MAX;
    if (stream != OPS_SPECTRUM) { *points = 0; return; }
    if (*points < OPROTO_POINTS_MIN) *points = OPROTO_POINTS_MIN;
    if (*points > OPROTO_SRC_POINTS) *points = OPROTO_SRC_POINTS;
    if (kind == OPL_BT) {
        uint32_t most = OPROTO_BT_STREAM_BPS / (*points + OPROTO_SPECTRUM_HEAD + OPROTO_HEADER + 2u);
        if (*rate > most) *rate = (uint8_t)most;
    }
}

/* ---- the radio's side of a link ---- */

void oproto_link_init(struct oproto_link *l, uint8_t kind, uint8_t model, uint8_t variant, uint32_t caps,
                      const struct oproto_handlers *h, void *ctx)
{
    memset(l, 0, sizeof *l);
    l->kind = kind; l->model = model; l->variant = variant; l->caps = caps;
    l->h = h; l->ctx = ctx;
}

static int link_offer(struct oproto_link *l, const struct oproto_msg *m, int seq, size_t keep)
{
    uint8_t s = seq < 0 ? l->push_seq++ : (uint8_t)seq;
    size_t cap = l->client_max ? (size_t)l->client_max + OPROTO_HEADER + 2u : sizeof l->out;
    size_t n = oproto_frame_msg(m, s, l->out, cap);
    if (!n) {
        if (cap < sizeof l->out && oproto_frame_msg(m, s, l->out, sizeof l->out)) {
            l->too_big++;                       /* it would never fit this client: dropped, not waited on */
            return OPL_TOO_BIG;
        }
        return OPL_NOT_SENT;
    }
    if (l->h->room && l->h->room(l->ctx) < n + keep)
        return OPL_NOT_SENT;                    /* no room now: the caller can tell, and try again */
    l->h->send(l->ctx, l->out, n);
    return OPL_SENT;
}

int oproto_link_offer(struct oproto_link *l, const struct oproto_msg *m, int seq)
{
    return link_offer(l, m, seq, 0);
}

bool oproto_pager_start(struct oproto_pager *p, uint16_t first, uint16_t end, uint8_t seq)
{
    if (p->active) return false;
    p->next = first;
    p->end = end;
    p->seq = seq;
    p->active = 1;
    return true;
}

void oproto_keydone_hold(struct oproto_keydone *d, uint8_t key, uint8_t action, uint8_t seq, uint32_t now)
{
    d->held = true;
    d->key = key;
    d->action = action;
    d->seq = seq;
    d->since_ms = now;
}

bool oproto_keydone_due(const struct oproto_keydone *d, int32_t turn_left, bool key_up, bool long_seen, bool queued)
{
    if (!d->held || queued)
        return false;
    if (d->action == OPKA_TURN)
        return turn_left == 0;
    if (d->action == OPKA_HOLD)
        return key_up || long_seen;
    return key_up;
}

bool oproto_keydone_take(struct oproto_keydone *d, struct oproto_msg *m, uint8_t *seq)
{
    if (!d->held)
        return false;
    memset(m, 0, sizeof *m);
    m->type = OP_KEY_DONE;
    m->u.key.key = d->key;
    m->u.key.action = d->action;
    *seq = d->seq;
    d->held = false;
    return true;
}

bool oproto_pager_pump(struct oproto_pager *p, struct oproto_link *l, size_t keep)
{
    if (!p->active) return false;
    if (!l->hello) { p->active = 0; return false; }   /* the link closed: the reply ends there */
    unsigned skips = 0;
    for (;;) {
        struct oproto_msg m;
        memset(&m, 0, sizeof m);
        const bool more = p->next < p->end;
        if (more && !p->item(p->ctx, p->next, &m)) {
            p->next++;
            if (++skips >= OPROTO_PAGER_SKIPS) return true;
            continue;
        }
        if (!more) p->last(p->ctx, p->end, &m);
        if (link_offer(l, &m, p->seq, keep) == OPL_NOT_SENT) return true;   /* the same frame next pump */
        if (!more) { p->active = 0; return false; }
        p->next++;
    }
}

bool oproto_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq)
{
    return oproto_link_offer(l, m, seq) == OPL_SENT;
}

/* A KEY_SET's master is zeroed in the link's frame buffer once handled or refused. */
static void key_set_wipe(const struct oproto_msg *m)
{
    if (m->type != OP_KEY_SET || m->u.key_set.master == NULL) return;
    volatile uint8_t *v = (volatile uint8_t *)(uintptr_t)m->u.key_set.master;
    for (unsigned i = 0; i < 32; i++) v[i] = 0;
}

static void link_error(struct oproto_link *l, uint8_t code, uint8_t type, uint8_t seq, uint8_t detail)
{
    if (type == OP_ERROR) return;             /* never an error about an error */
    struct oproto_msg e = { .type = OP_ERROR };
    e.u.error.code = code; e.u.error.about_type = type; e.u.error.about_seq = seq; e.u.error.detail = detail;
    oproto_link_send(l, &e, seq);
}

static void link_ack(struct oproto_link *l, uint8_t seq)
{
    struct oproto_msg a = { .type = OP_HELLO_ACK };
    a.u.hello_ack.major = OPROTO_MAJOR; a.u.hello_ack.minor = OPROTO_MINOR;
    a.u.hello_ack.max_payload = OPROTO_PAYLOAD_MAX; a.u.hello_ack.model = l->model;
    a.u.hello_ack.variant = l->variant; a.u.hello_ack.caps = l->h->caps ? l->h->caps(l->ctx, l->caps) : l->caps; a.u.hello_ack.caps2 = l->caps2; a.u.hello_ack.access = l->access;
    if (l->release) {
        size_t n = strlen(l->release);
        a.u.hello_ack.name_len = (uint8_t)(n > OPROTO_NAME_MAX ? OPROTO_NAME_MAX : n); a.u.hello_ack.name = (const uint8_t *)l->release;
    }
    oproto_link_send(l, &a, seq);
}

static void link_ptt_state(struct oproto_link *l, int seq, uint8_t on, uint8_t reason, uint8_t txcheck)
{
    struct oproto_msg p = { .type = OP_PTT_STATE };
    p.u.ptt_state.on = on; p.u.ptt_state.reason = reason; p.u.ptt_state.txcheck = txcheck;
    oproto_link_send(l, &p, seq);
}

/* drops a keyed link's PTT: the app unkeys, and the client hears why when it can */
static void link_drop_ptt(struct oproto_link *l, uint8_t reason, bool tell)
{
    if (!l->ka.keyed) return;
    oproto_ka_set(&l->ka, false, l->now_ms);
    if (l->h->on_ptt_drop) l->h->on_ptt_drop(l->ctx, l, reason);
    if (tell) link_ptt_state(l, -1, 0, reason, 0);
}

bool oproto_link_near(uint8_t kind) { return kind == OPL_USB || kind == OPL_BT; }

static void link_frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t n)
{
    struct oproto_link *l = ctx;
    struct oproto_msg m;
    l->heard_ms = l->now_ms;
    uint8_t from = oproto_type_from(type);
    if (!from) { link_error(l, OPE_UNKNOWN_TYPE, type, seq, 0); return; }
    if (!(from & 1)) { link_error(l, OPE_WRONG_SIDE, type, seq, 0); return; }
    if (type == OP_HELLO && n >= 2 && p[0] != OPROTO_MAJOR) {   /* another major: its HELLO may differ past byte 1 */
        l->hello = 0;
        link_ack(l, seq);
        link_error(l, OPE_VERSION, type, seq, p[0]);
        return;
    }
    int r = oproto_msg_decode(type, p, n, &m);
    if (r != OPE_OK) { link_error(l, (uint8_t)r, type, seq, 0); return; }
    if (!l->hello && type != OP_HELLO && type != OP_PING && type != OP_BYE) {
        link_error(l, OPE_HELLO_FIRST, type, seq, 0);
        return;
    }
    switch (type) {
    case OP_HELLO:                  /* a new session: nothing carries over from the last one */
        if (l->hello_why) {
            const uint8_t why = l->hello_why(l->ctx);
            if (why) { link_error(l, OPE_BUSY, type, seq, why); return; }
        }
        link_drop_ptt(l, OPP_LINK_CLOSED, false);
        l->access = OPA_LISTEN;
        l->hello = 1;
        l->client_minor = m.u.hello.minor;
        l->client_max = m.u.hello.max_payload > OPROTO_PAYLOAD_MAX ? OPROTO_PAYLOAD_MAX : m.u.hello.max_payload;
        link_ack(l, seq);
        break;
    case OP_PING: {
        struct oproto_msg q = { .type = OP_PONG };
        q.u.ping.token = m.u.ping.token;
        if (l->client_minor >= 2) {     /* a 1.2 client reads the link's drop counts here */
            q.u.ping.counts = 1; q.u.ping.too_big = l->too_big; q.u.ping.bad_crc = l->dec.bad_crc;
            q.u.ping.bad_len = l->dec.bad_len; q.u.ping.idle_drops = l->dec.idle_drops;
        }
        oproto_link_send(l, &q, seq);
        return;
    }
    case OP_BYE:
        link_drop_ptt(l, OPP_LINK_CLOSED, false);
        l->access = OPA_LISTEN;
        l->hello = 0;
        break;
    default:
        break;
    }
    if (oproto_needs_control(&m) && l->access != OPA_CONTROL) {
        if (type == OP_PTT) link_ptt_state(l, seq, 0, OPP_LISTEN_ONLY, 0);
        else { key_set_wipe(&m); link_error(l, OPE_LISTEN_ONLY, type, seq, 0); }
        return;
    }
    if (type == OP_KEY_SET && l->kind != OPL_USB && l->kind != OPL_BT) {   /* never over an open LAN link */
        key_set_wipe(&m);
        link_error(l, OPE_LINK_REFUSED, type, seq, 0);
        return;
    }
    if (type == OP_RESTART && !oproto_link_near(l->kind)) {   /* a RESTART relayed over a near link for a guest
                                                                 (RELAY, #269) must be refused here too (review-358 M3) */
        link_error(l, OPE_LINK_REFUSED, type, seq, OPROTO_WHY_NOT_NEAR);
        return;
    }
#ifdef PMR171_DEV_PEEK
    if ((type == OP_PEEK || type == OP_SCREEN_GET || type == OP_RELAY_TRY) && l->kind != OPL_USB) {   /* the cable alone: never Bluetooth, a network or another port */
        link_error(l, OPE_LINK_REFUSED, type, seq, OPROTO_WHY_NOT_USB);
        return;
    }
#endif
    if (type == OP_PTT) {
        if (m.u.ptt.on && l->ka.keyed) { oproto_ka_set(&l->ka, true, l->now_ms); return; }  /* the keep-alive */
        if (!m.u.ptt.on) oproto_ka_set(&l->ka, false, l->now_ms);
    }
    if (l->h->on_msg) l->h->on_msg(l->ctx, l, seq, &m);
    key_set_wipe(&m);
}

void oproto_link_rx(struct oproto_link *l, const uint8_t *p, size_t n, uint32_t now_ms)
{
    l->now_ms = now_ms;
    for (size_t i = 0; i < n; i++)
        oproto_dec_feed(&l->dec, p[i], now_ms, link_frame, l);
}

bool oproto_link_wants(const struct oproto_link *l, const uint8_t *p, size_t n, uint32_t now_ms)
{
    if (oproto_dec_busy(&l->dec, now_ms)) return true;
    if (n == 0 || p[0] != OPROTO_SYNC0) return false;
    return n == 1 || p[1] == OPROTO_SYNC1;
}

void oproto_link_tick(struct oproto_link *l, uint32_t now_ms)
{
    l->now_ms = now_ms;
    if (oproto_ka_expired(&l->ka, now_ms)) link_drop_ptt(l, OPP_LAPSED, true);
}

void oproto_link_set_access(struct oproto_link *l, uint8_t access, uint8_t reason)
{
    l->access = access;
    if (access != OPA_CONTROL) link_drop_ptt(l, OPP_OPERATOR, true);
    struct oproto_msg a = { .type = OP_ACCESS };
    a.u.access.access = access; a.u.access.reason = reason;
    oproto_link_send(l, &a, -1);
}

void oproto_link_ptt_result(struct oproto_link *l, int seq, bool on, uint8_t reason, uint8_t txcheck, uint32_t now_ms)
{
    l->now_ms = now_ms;
    oproto_ka_set(&l->ka, on, now_ms);
    link_ptt_state(l, seq, on ? 1 : 0, reason, txcheck);
}

void oproto_link_close(struct oproto_link *l)
{
    link_drop_ptt(l, OPP_LINK_CLOSED, false);
    l->access = OPA_LISTEN;
    l->hello = 0;
    l->client_max = 0;
    oproto_dec_init(&l->dec);
}

size_t oproto_ft8_line_put(uint8_t *p, size_t cap, const struct oproto_ft8_line *l)
{
    const size_t len = l->len > OPROTO_FT8_TEXT_MAX ? OPROTO_FT8_TEXT_MAX : l->len;
    if (cap < OPROTO_FT8_LINE_HEAD + len || (len && !l->text)) return 0;
    const uint16_t dt = (uint16_t)l->dt_cs;
    p[0] = (uint8_t)l->snr; p[1] = (uint8_t)(dt & 0xFFu); p[2] = (uint8_t)(dt >> 8);
    p[3] = (uint8_t)(l->hz & 0xFFu); p[4] = (uint8_t)(l->hz >> 8); p[5] = l->kind; p[6] = (uint8_t)len;
    if (len) memcpy(p + OPROTO_FT8_LINE_HEAD, l->text, len);
    return OPROTO_FT8_LINE_HEAD + len;
}

int oproto_ft8_line_get(const uint8_t *p, size_t n, struct oproto_ft8_line *l)
{
    if (!p || n < OPROTO_FT8_LINE_HEAD) return -1;
    const size_t len = p[6];
    if (len > OPROTO_FT8_TEXT_MAX || n < OPROTO_FT8_LINE_HEAD + len) return -1;
    l->snr = (int8_t)p[0];
    l->dt_cs = (int16_t)(uint16_t)(p[1] | (p[2] << 8));
    l->hz = (uint16_t)(p[3] | (p[4] << 8));
    l->kind = p[5];
    l->len = (uint8_t)len;
    l->text = (const char *)p + OPROTO_FT8_LINE_HEAD;
    return (int)(OPROTO_FT8_LINE_HEAD + len);
}

size_t oproto_js8_row_put(uint8_t *p, size_t cap, const struct oproto_js8_row *x)
{
    const size_t n = OPROTO_JS8_ROW_HEAD + 1u + x->ncall + x->ntext;
    if (x->ncall > OPROTO_JS8_CALL_MAX || x->ntext > OPROTO_JS8_TEXT_MAX || cap < n || (x->ncall && !x->call) || (x->ntext && !x->text))
        return 0;
    p[0] = x->cmd; p[1] = x->flags; p[2] = (uint8_t)x->snr; p[3] = (uint8_t)(x->hz & 0xFFu); p[4] = (uint8_t)(x->hz >> 8);
    for (int i = 0; i < 4; i++) p[5 + i] = (uint8_t)(x->age_s >> (8 * i));
    p[9] = x->ncall;
    if (x->ncall) memcpy(p + OPROTO_JS8_ROW_HEAD, x->call, x->ncall);
    p[OPROTO_JS8_ROW_HEAD + x->ncall] = x->ntext;
    if (x->ntext) memcpy(p + OPROTO_JS8_ROW_HEAD + 1u + x->ncall, x->text, x->ntext);
    return n;
}

int oproto_js8_row_get(const uint8_t *p, size_t n, struct oproto_js8_row *x)
{
    if (!p || n < OPROTO_JS8_ROW_HEAD + 1u || p[9] > OPROTO_JS8_CALL_MAX || n < OPROTO_JS8_ROW_HEAD + 1u + p[9]) return -1;
    const uint8_t nc = p[9], nt = p[OPROTO_JS8_ROW_HEAD + nc];
    if (nt > OPROTO_JS8_TEXT_MAX || n < OPROTO_JS8_ROW_HEAD + 1u + nc + nt) return -1;
    x->cmd = p[0]; x->flags = p[1]; x->snr = (int8_t)p[2]; x->hz = (uint16_t)(p[3] | (p[4] << 8));
    x->age_s = (uint32_t)p[5] | ((uint32_t)p[6] << 8) | ((uint32_t)p[7] << 16) | ((uint32_t)p[8] << 24);
    x->ncall = nc; x->ntext = nt;
    x->call = (const char *)p + OPROTO_JS8_ROW_HEAD;
    x->text = (const char *)p + OPROTO_JS8_ROW_HEAD + 1u + nc;
    return (int)(OPROTO_JS8_ROW_HEAD + 1u + nc + nt);
}

int oproto_decode_check(uint8_t decoder, uint8_t kind, const uint8_t *rest, size_t len)
{
    static const uint8_t kinds[4] = { 0, 0x07, 0x09, 0x10 };   /* NavTex text, start, end; DSC text, call; Hell columns */
    if (decoder < OPROTO_DEC_NAVTEX || decoder > OPROTO_DEC_HELL || kind > 7u || !(kinds[decoder] & (1u << kind))) return OPE_BAD_VALUE;
    switch (kind) {
    case OPROTO_DEC_MSG_START: return len == 3u ? OPE_OK : OPE_BAD_LENGTH;
    case OPROTO_DEC_MSG_END:
        if (len != 5u) return OPE_BAD_LENGTH;
        return rest[0] <= 1u ? OPE_OK : OPE_BAD_VALUE;
    case OPROTO_DEC_DSC_CALL: {
        if (len < 1u || len < 1u + rest[0] + OPROTO_DEC_DSC_FIELDS) return OPE_BAD_LENGTH;
        const uint8_t ni = rest[rest[0] + OPROTO_DEC_DSC_FIELDS];
        if (ni > OPROTO_DEC_DSC_INFO) return OPE_BAD_VALUE;
        return len == 1u + rest[0] + OPROTO_DEC_DSC_FIELDS + ni ? OPE_OK : OPE_BAD_LENGTH;
    }
    case OPROTO_DEC_HELL_COLS:
        return len >= 4u + OPROTO_DEC_HELL_ROWS && (len - 4u) % OPROTO_DEC_HELL_ROWS == 0 ? OPE_OK : OPE_BAD_LENGTH;
    default: return OPE_OK;
    }
}

int oproto_packet_check(uint8_t port, uint8_t flags, size_t len)
{
    if (port != 0u || (flags & (uint8_t)~OPROTO_PACKET_OWN)) return OPE_BAD_VALUE;
    return len >= OPROTO_PACKET_MIN && len <= OPROTO_PACKET_MAX ? OPE_OK : OPE_BAD_LENGTH;
}

uint16_t oproto_x10(float v)
{
    if (!(v > 0.0f))
        return 0;                           /* NaN and negatives: casting them is undefined */
    return v >= 6553.5f ? 65535u : (uint16_t)(v * 10.0f);
}
