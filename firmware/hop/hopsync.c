/* Hop time base and sync: see hopsync.h. */
#include "hopsync.h"
#include <string.h>
#include "crypt.h"
#include "ax25.h"

#define EPOCH_US ((int64_t)HOP_EPOCH_MS * 1000)

static int64_t iabs64(int64_t v) { return v < 0 ? -v : v; }

static uint64_t lost_us(uint8_t src)
{
    return src == HS_SRC_GPS ? HS_LOST_GPS_US : src == HS_SRC_APP ? HS_LOST_APP_US : HS_LOST_BURST_US;
}

static uint32_t dwell_us(const hs_clock_t *c) { return 1000000u / (c->rate ? c->rate : HOP_DEF_RATE); }

void hs_init(hs_clock_t *c, uint8_t mode, unsigned rate, uint16_t hold_s)
{
    memset(c, 0, sizeof *c);
    c->mode = mode <= HOP_TIME_BURSTS ? mode : HOP_TIME_AUTO;
    c->rate = (uint8_t)(hop_rate_ok(rate) ? rate : HOP_DEF_RATE);
    c->hold_s = hold_s < HOP_HOLD_MIN_S ? HOP_HOLD_MIN_S : hold_s > HOP_HOLD_MAX_S ? HOP_HOLD_MAX_S : hold_s;
}

int hs_utc_valid(const hs_clock_t *c) { return c->src != HS_SRC_NONE; }

uint64_t hs_utc_us(const hs_clock_t *c, uint64_t tick_us)
{
    int64_t u = (int64_t)tick_us + c->offset_us;
    return u < 0 ? 0u : (uint64_t)u;
}

uint64_t hs_utc_ms(const hs_clock_t *c, uint64_t tick_us) { return hs_utc_us(c, tick_us) / 1000u; }

static int fresh(const hs_clock_t *c, uint8_t src, uint64_t tick)
{
    return c->have[src] && tick >= c->last_tick[src] && tick - c->last_tick[src] <= lost_us(src);
}

enum hs_state hs_state(const hs_clock_t *c, uint64_t tick_us)
{
    if (!hs_utc_valid(c)) return HS_NONE;
    uint64_t age = tick_us > c->set_tick ? tick_us - c->set_tick : 0u, lost = lost_us(c->src);
    if (age <= lost) return HS_SYNCED;
    if (age <= lost + (uint64_t)c->hold_s * 1000000u) return HS_HOLD;
    return HS_PARKED;
}

void hs_hop_state(const hs_clock_t *c, uint64_t tick_us, uint8_t *time, uint8_t *synced)
{
    enum hs_state s = hs_state(c, tick_us);
    if (time) *time = (s == HS_SYNCED || s == HS_HOLD) ? c->src : HS_SRC_NONE;
    if (synced) *synced = s == HS_SYNCED;
}

/* The Hop time setting's order: a source counts when the mode allows it and, in
 * auto, no higher one (GPS 1, app 2, burst 3) is still fresh. */
static int allowed(const hs_clock_t *c, uint8_t src, uint64_t tick)
{
    if (c->mode == HOP_TIME_GPS) return src == HS_SRC_GPS;
    if (c->mode == HOP_TIME_BURSTS) return src == HS_SRC_BURST;
    for (uint8_t h = HS_SRC_GPS; h < src; h++) if (fresh(c, h, tick)) return 0;
    return 1;
}

static void set_clock(hs_clock_t *c, uint8_t src, int64_t offset, uint64_t tick)
{
    c->offset_us = offset; c->src = src; c->set_tick = tick;
    c->last_tick[src] = tick; c->have[src] = 1;
}

void hs_gps_pulse(hs_clock_t *c, uint64_t tick_us) { c->pulse_tick = tick_us; c->pulse_ok = 1; }

int hs_gps_nmea(hs_clock_t *c, uint64_t unix_s, uint64_t tick_us)
{
    if (!c->pulse_ok || tick_us < c->pulse_tick || tick_us - c->pulse_tick >= 1000000u) return 0;
    c->pulse_ok = 0;
    if (!allowed(c, HS_SRC_GPS, tick_us)) return 0;
    int64_t meas = (int64_t)(unix_s * 1000000u) - (int64_t)c->pulse_tick;
    enum hs_state st = hs_state(c, tick_us);
    int locked = c->src == HS_SRC_GPS && (st == HS_SYNCED || st == HS_HOLD);
    if (locked) {
        int64_t err = meas - c->offset_us;
        if (iabs64(err) <= HS_GPS_GUARD_US) {
            set_clock(c, HS_SRC_GPS, c->offset_us + err / (1 << HS_GPS_SHIFT), tick_us);
            c->gps_ncand = 0;
            return 1;
        }
        c->gps_ignored++;
    }
    /* first lock or re-lock: pairs that agree with each other, two (or HS_GPS_RELOCK
     * outliers in a row when locked) */
    if (c->gps_ncand && iabs64(meas - c->gps_cand) <= HS_GPS_GUARD_US) c->gps_ncand++;
    else c->gps_ncand = 1;
    c->gps_cand = meas;
    if (c->gps_ncand >= (locked ? HS_GPS_RELOCK : 2u)) {
        set_clock(c, HS_SRC_GPS, meas, tick_us);
        c->gps_ncand = 0;
        return 1;
    }
    return 0;
}

int hs_time_set(hs_clock_t *c, uint64_t utc_ms, uint16_t rtt_ms, uint64_t tick_us)
{
    if (utc_ms < HOP_EPOCH_MS || utc_ms > HS_UTC_MAX_MS) return 0;   /* also keeps utc_ms * 1000 in range */
    if (!allowed(c, HS_SRC_APP, tick_us)) return 0;
    int64_t utc = (int64_t)(utc_ms * 1000u) + (int64_t)rtt_ms * 500;
    set_clock(c, HS_SRC_APP, utc - (int64_t)tick_us, tick_us);
    return 1;
}

uint32_t hs_guard_us(unsigned rate) { return hop_rate_ok(rate) ? 100000u / rate : 0u; }

uint32_t hs_drift_s(unsigned rate, unsigned ppm) { return ppm ? hs_guard_us(rate) / ppm : UINT32_MAX; }

static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int hs_rendezvous(const uint8_t master[32], uint16_t n, uint8_t rkey[32], uint16_t *idx)
{
    if (!master || !rkey || !idx || n < 2u) return -1;
    if (crypt_subkey(rkey, master, CRYPT_SUB_RENDEZVOUS) != 0) { crypt_wipe(rkey, 32); return -1; }
    uint8_t mac[64];
    crypt_hmac_sha512(mac, rkey, 32, (const uint8_t *)"channel", 7);
    uint64_t lim = (0x100000000ull / n) * n;
    uint32_t w = le32(mac);
    for (unsigned i = 0; i < 16u; i++) {
        uint32_t v = le32(mac + 4u * i);
        if (v < lim) { w = v; break; }
    }
    *idx = (uint16_t)(w % n);
    crypt_wipe(mac, sizeof mac);
    return 0;
}

static void burst_tag(uint8_t tag[8], const uint8_t rkey[32], const uint8_t *info)
{
    uint8_t mac[64];
    crypt_hmac_sha512(mac, rkey, 32, info, HS_BURST_INFO_LEN - 8u);
    memcpy(tag, mac, 8);
    crypt_wipe(mac, sizeof mac);
}

size_t hs_burst_build(const uint8_t rkey[32], uint16_t key_id, uint64_t slot,
                      const char *src_call, uint8_t *out, size_t max)
{
    if (!rkey || !out) return 0;
    uint8_t info[HS_BURST_INFO_LEN] = { 'H', 'S', '1' };
    for (unsigned i = 0; i < 8u; i++) info[3 + i] = (uint8_t)(slot >> (8u * i));
    info[11] = (uint8_t)key_id; info[12] = (uint8_t)(key_id >> 8);
    burst_tag(info + 13, rkey, info);
    struct ax25_frame f;
    if (!ax25_ui(&f, HS_BURST_DEST, src_call ? src_call : "NOCALL", NULL, info, sizeof info)) return 0;
    return ax25_encode(&f, out, max);
}

/* 1 good, -1 our key id with a failed tag, 0 not a burst or another key's */
static int burst_check(const uint8_t rkey[32], uint16_t key_id, const uint8_t *frame, size_t len, uint64_t *slot)
{
    struct ax25_frame f;
    if (!rkey || !frame || !ax25_decode(frame, len, &f)) return 0;
    if (strcmp(f.dest.call, HS_BURST_DEST) != 0 || f.control != AX25_CTL_UI
        || f.info_len != HS_BURST_INFO_LEN || memcmp(f.info, "HS1", 3) != 0) return 0;
    if ((uint16_t)(f.info[11] | f.info[12] << 8) != key_id) return 0;
    uint8_t tag[8], d = 0;
    burst_tag(tag, rkey, f.info);
    for (unsigned i = 0; i < 8u; i++) d |= (uint8_t)(tag[i] ^ f.info[13 + i]);
    if (d) return -1;
    uint64_t s = 0;
    for (unsigned i = 0; i < 8u; i++) s |= (uint64_t)f.info[3 + i] << (8u * i);
    if (slot) *slot = s;
    return 1;
}

int hs_burst_check(const uint8_t rkey[32], uint16_t key_id, const uint8_t *frame, size_t len, uint64_t *slot)
{
    return burst_check(rkey, key_id, frame, len, slot) == 1;
}

uint32_t hs_burst_air_us(const uint8_t *frame, size_t len)
{
    uint8_t levels[160];
    size_t bits = hdlc_tx_build(frame, len, HS_BURST_PRE, HS_BURST_TAIL, levels, sizeof levels * 8u);
    if (bits <= (HS_BURST_TAIL - 1u) * 8u) return 0;
    bits -= (HS_BURST_TAIL - 1u) * 8u;   /* the frame ends at its closing flag */
    return (uint32_t)((bits * 1000000u + HS_BURST_BAUD / 2u) / HS_BURST_BAUD);
}

int hs_burst_rx(hs_clock_t *c, const uint8_t rkey[32], uint16_t key_id,
                const uint8_t *frame, size_t len, uint64_t end_tick_us)
{
    uint64_t slot = 0;
    int r = burst_check(rkey, key_id, frame, len, &slot);
    if (r < 0) c->burst_bad++;
    if (r != 1 || !allowed(c, HS_SRC_BURST, end_tick_us)) return 0;
    enum hs_state st = hs_state(c, end_tick_us);
    /* while synced by bursts, an older slot is a replay */
    if (c->src == HS_SRC_BURST && (st == HS_SYNCED || st == HS_HOLD) && slot <= c->burst_slot) return 0;
    uint32_t air = hs_burst_air_us(frame, len);
    if (!air || end_tick_us < air) return 0;
    int64_t edge_utc = EPOCH_US + (int64_t)(slot * dwell_us(c));
    set_clock(c, HS_SRC_BURST, edge_utc - (int64_t)(end_tick_us - air), end_tick_us);
    c->burst_slot = slot;
    return 1;
}

void hs_tx_keyup(hs_clock_t *c, uint64_t tick_us) { c->tx_armed = 1; c->next_burst = tick_us; }
void hs_tx_unkey(hs_clock_t *c) { c->tx_armed = 0; }

int hs_tx_burst_due(hs_clock_t *c, uint64_t tick_us)
{
    if (!c->tx_armed || tick_us < c->next_burst) return 0;
    c->next_burst += HS_BURST_PERIOD_US;
    if (c->next_burst <= tick_us) c->next_burst = tick_us + HS_BURST_PERIOD_US;
    return 1;
}

uint64_t hs_next_edge(const hs_clock_t *c, uint64_t tick_us, uint64_t *edge_tick)
{
    int64_t rel = (int64_t)hs_utc_us(c, tick_us) - EPOCH_US;
    uint64_t d = dwell_us(c), s = 0;
    if (rel > 0) s = ((uint64_t)rel + d - 1u) / d;
    if (edge_tick) *edge_tick = (uint64_t)(EPOCH_US + (int64_t)(s * d) - c->offset_us);
    return s;
}

uint16_t hs_channel(const hs_clock_t *c, hop_t *h, uint16_t rdv_idx, uint64_t tick_us, uint64_t *slot)
{
    enum hs_state st = hs_state(c, tick_us);
    if (st == HS_SYNCED || st == HS_HOLD) {
        uint64_t s = hop_slot(hs_utc_ms(c, tick_us), c->rate);
        if (slot) *slot = s;
        return hop_index(h, s);
    }
    if (slot) *slot = 0;
    return rdv_idx;
}
