/* Hop time base and sync: see hopsync.h. */
#include "hopsync.h"
#include <string.h>
#include "crypt.h"
#include "ax25.h"

#define EPOCH_US ((int64_t)HOP_EPOCH_MS * 1000)

static int64_t iabs64(int64_t v) { return v < 0 ? -v : v; }

static uint32_t dwell_us(const hs_clock_t *c) { return 1000000u / (c->rate ? c->rate : HOP_DEF_RATE); }
static uint64_t period(const hs_clock_t *c) { return (uint64_t)HS_BURST_EVERY_S * c->rate; }
static int coarse(const hs_clock_t *c) { return c->app_err_us > hs_guard_us(c->rate); }

void hs_init(hs_clock_t *c, uint8_t mode, unsigned rate, uint16_t hold_s)
{
    memset(c, 0, sizeof *c);
    c->mode = mode <= HOP_TIME_BURSTS ? mode : HOP_TIME_AUTO;
    c->rate = (uint8_t)(hop_rate_ok(rate) ? rate : HOP_DEF_RATE);
    c->hold_s = hold_s < HOP_HOLD_MIN_S ? HOP_HOLD_MIN_S : hold_s > HOP_HOLD_MAX_S ? HOP_HOLD_MAX_S : hold_s;
}

/* The Hop time setting: GPS only, bursts only, or auto (all). The own clock always. */
static int eligible(const hs_clock_t *c, uint8_t s)
{
    if (s == HS_SRC_OWN) return 1;
    if (c->mode == HOP_TIME_GPS) return s == HS_SRC_GPS;
    if (c->mode == HOP_TIME_BURSTS) return s == HS_SRC_BURST;
    return 1;
}

static uint64_t lost_end(const hs_clock_t *c, uint8_t s)
{
    if (s == HS_SRC_BURST) return c->burst_until;
    return c->last_tick[s] + (s == HS_SRC_GPS ? HS_LOST_GPS_US : s == HS_SRC_APP ? HS_LOST_APP_US : HS_LOST_OWN_US);
}

/* the source's last fix still counts as synced */
static int fresh(const hs_clock_t *c, uint8_t s, uint64_t tick)
{
    if (!c->have[s] || !eligible(c, s)) return 0;
    if (s == HS_SRC_APP && coarse(c)) return 0;
    if (s == HS_SRC_OWN && c->tx_armed) return 1;
    return tick <= lost_end(c, s);
}

uint8_t hs_src_now(const hs_clock_t *c, uint64_t tick_us)
{
    static const uint8_t order[4] = { HS_SRC_BURST, HS_SRC_GPS, HS_SRC_APP, HS_SRC_OWN };
    if (c->tx_armed && c->tx_own) return HS_SRC_OWN;
    for (unsigned i = 0; i < 4u; i++) if (fresh(c, order[i], tick_us)) return order[i];
    uint8_t best = HS_SRC_NONE;   /* none fresh: the last fix, for hold and parking */
    for (uint8_t s = HS_SRC_GPS; s < HS_SRC_N; s++)
        if (c->have[s] && eligible(c, s) && (best == HS_SRC_NONE || c->last_tick[s] >= c->last_tick[best])) best = s;
    return best;
}

int hs_utc_valid(const hs_clock_t *c)
{
    for (uint8_t s = HS_SRC_GPS; s < HS_SRC_N; s++) if (c->have[s] && eligible(c, s)) return 1;
    return 0;
}

uint64_t hs_utc_us(const hs_clock_t *c, uint64_t tick_us)
{
    int64_t u = (int64_t)tick_us + c->off[hs_src_now(c, tick_us)];
    return u < 0 ? 0u : (uint64_t)u;
}

uint64_t hs_utc_ms(const hs_clock_t *c, uint64_t tick_us) { return hs_utc_us(c, tick_us) / 1000u; }

int hs_utc_trusted(const hs_clock_t *c, uint64_t tick_us, uint64_t *utc_ms)
{
    if (!c->have_ref) return 0;
    int64_t u = (int64_t)tick_us + c->ref_off;
    if (utc_ms) *utc_ms = u < 0 ? 0u : (uint64_t)u / 1000u;
    return 1;
}

enum hs_state hs_state(const hs_clock_t *c, uint64_t tick_us)
{
    uint8_t s = hs_src_now(c, tick_us);
    if (s == HS_SRC_NONE) return HS_NONE;
    if (c->tx_armed || fresh(c, s, tick_us)) return HS_SYNCED;   /* the transmitter rules its over */
    if (s == HS_SRC_APP && coarse(c)) return HS_PARKED;
    if (tick_us <= lost_end(c, s) + (uint64_t)c->hold_s * 1000000u) return HS_HOLD;
    return HS_PARKED;
}

void hs_hop_state(const hs_clock_t *c, uint64_t tick_us, uint8_t *time, uint8_t *synced)
{
    enum hs_state s = hs_state(c, tick_us);
    if (time) *time = (s == HS_SYNCED || s == HS_HOLD) ? hs_src_now(c, tick_us) : HS_SRC_NONE;
    if (synced) *synced = s == HS_SYNCED;
}

static void set_clock(hs_clock_t *c, uint8_t src, int64_t offset, uint64_t tick)
{
    c->offset_us = offset; c->src = src; c->set_tick = tick;
    c->off[src] = offset; c->last_tick[src] = tick; c->have[src] = 1;
    if (src == HS_SRC_GPS) { c->wall_off = offset; c->have_wall = 1; }
    if (src == HS_SRC_GPS || (src == HS_SRC_APP && !coarse(c))) { c->ref_off = offset; c->ref_tick = tick; c->have_ref = 1; }
}

void hs_gps_pulse(hs_clock_t *c, uint64_t tick_us) { c->pulse_tick = tick_us; c->pulse_ok = 1; }

int hs_gps_nmea(hs_clock_t *c, uint64_t unix_s, uint64_t tick_us)
{
    if (!c->pulse_ok || tick_us < c->pulse_tick || tick_us - c->pulse_tick >= 1000000u) return 0;
    c->pulse_ok = 0;
    if (!eligible(c, HS_SRC_GPS)) return 0;
    int64_t meas = (int64_t)(unix_s * 1000000u) - (int64_t)c->pulse_tick;
    int locked = c->have[HS_SRC_GPS] && tick_us <= lost_end(c, HS_SRC_GPS) + (uint64_t)c->hold_s * 1000000u;
    if (locked) {
        int64_t err = meas - c->off[HS_SRC_GPS];
        if (iabs64(err) <= HS_GPS_GUARD_US) {
            set_clock(c, HS_SRC_GPS, c->off[HS_SRC_GPS] + err / (1 << HS_GPS_SHIFT), tick_us);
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
    int64_t utc = (int64_t)(utc_ms * 1000u) + (int64_t)rtt_ms * 500;
    if (fresh(c, HS_SRC_GPS, tick_us)) return 0;
    c->wall_off = utc - (int64_t)tick_us; c->have_wall = 1;   /* remote-key-4: the date, whatever the Hop time row */
    if (!eligible(c, HS_SRC_APP)) return 0;
    c->app_err_us = (uint32_t)rtt_ms * 500u;   /* above the guard: the clock is set, not synced */
    set_clock(c, HS_SRC_APP, utc - (int64_t)tick_us, tick_us);
    return 1;
}

int hs_rtc_set(hs_clock_t *c, uint64_t utc_ms, uint64_t tick_us)
{
    if (utc_ms < HOP_EPOCH_MS || utc_ms > HS_UTC_MAX_MS) return 0;
    c->rtc_off = (int64_t)(utc_ms * 1000u) - (int64_t)tick_us; c->have_rtc = 1;
    c->wall_off = c->rtc_off; c->have_wall = 1;
    return 1;
}

uint32_t hs_wall_s(const hs_clock_t *c, uint64_t tick_us)
{
    if (!c->have_wall) return 0;
    const int64_t u = (int64_t)tick_us + c->wall_off;
    return u > 0 ? (uint32_t)((uint64_t)u / 1000000u) : 0u;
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

size_t hs_burst_build(const uint8_t rkey[32], uint16_t key_id, uint64_t slot, uint8_t rate,
                      uint8_t time_src, const char *src_call, uint8_t *out, size_t max)
{
    if (!rkey || !out || !hop_rate_ok(rate) || time_src == HS_SRC_NONE || time_src >= HS_SRC_N) return 0;
    uint8_t info[HS_BURST_INFO_LEN] = { 'H', 'S', '2' };
    for (unsigned i = 0; i < 8u; i++) info[3 + i] = (uint8_t)(slot >> (8u * i));
    info[11] = (uint8_t)key_id; info[12] = (uint8_t)(key_id >> 8);
    info[13] = rate; info[14] = time_src;
    burst_tag(info + 15, rkey, info);
    struct ax25_frame f;
    if (!ax25_ui(&f, HS_BURST_DEST, src_call ? src_call : "NOCALL", NULL, info, sizeof info)) return 0;
    return ax25_encode(&f, out, max);
}

/* 1 good, -1 our key id with a failed tag, 0 not a burst, another key's, or a bad field */
static int burst_check(const uint8_t rkey[32], uint16_t key_id, const uint8_t *frame, size_t len,
                       uint64_t *slot, uint8_t *rate, uint8_t *time_src)
{
    struct ax25_frame f;
    if (!rkey || !frame || !ax25_decode(frame, len, &f)) return 0;
    if (strcmp(f.dest.call, HS_BURST_DEST) != 0 || f.control != AX25_CTL_UI
        || f.info_len != HS_BURST_INFO_LEN || memcmp(f.info, "HS2", 3) != 0) return 0;
    if ((uint16_t)(f.info[11] | f.info[12] << 8) != key_id) return 0;
    uint8_t tag[8], d = 0;
    burst_tag(tag, rkey, f.info);
    for (unsigned i = 0; i < 8u; i++) d |= (uint8_t)(tag[i] ^ f.info[15 + i]);
    if (d) return -1;
    if (!hop_rate_ok(f.info[13]) || f.info[14] == HS_SRC_NONE || f.info[14] >= HS_SRC_N) return 0;
    uint64_t s = 0;
    for (unsigned i = 0; i < 8u; i++) s |= (uint64_t)f.info[3 + i] << (8u * i);
    if (slot) *slot = s;
    if (rate) *rate = f.info[13];
    if (time_src) *time_src = f.info[14];
    return 1;
}

int hs_burst_check(const uint8_t rkey[32], uint16_t key_id, const uint8_t *frame, size_t len,
                   uint64_t *slot, uint8_t *rate, uint8_t *time_src)
{
    return burst_check(rkey, key_id, frame, len, slot, rate, time_src) == 1;
}

unsigned hs_burst_span(unsigned rate)
{
    unsigned r = hop_rate_ok(rate) ? rate : HOP_DEF_RATE, d = 1000000u / r;
    return (HS_BURST_MAX_US + d - 1u) / d;
}

uint32_t hs_burst_air_us(const uint8_t *frame, size_t len)
{
    uint8_t levels[160];
    size_t bits = hdlc_tx_build(frame, len, HS_BURST_PRE, HS_BURST_TAIL, levels, sizeof levels * 8u);
    if (bits <= (HS_BURST_TAIL - 1u) * 8u) return 0;
    bits -= (HS_BURST_TAIL - 1u) * 8u;   /* the frame ends at its closing flag */
    return (uint32_t)((bits * 1000000u + HS_BURST_BAUD / 2u) / HS_BURST_BAUD);
}

/* the first scheduled slot that starts at least a burst's span after slot s */
static uint64_t next_sched(const hs_clock_t *c, uint64_t s)
{
    uint64_t p = period(c);
    return (s + hs_burst_span(c->rate) + p - 1u) / p * p;
}

int hs_burst_rx(hs_clock_t *c, const uint8_t rkey[32], uint16_t key_id,
                const uint8_t *frame, size_t len, uint64_t end_tick_us)
{
    uint64_t slot = 0; uint8_t rate = 0, ts = 0;
    int r = burst_check(rkey, key_id, frame, len, &slot, &rate, &ts);
    if (r < 0) c->burst_bad++;
    if (r != 1 || !eligible(c, HS_SRC_BURST) || rate != c->rate) return 0;   /* another rate: ignored */
    uint64_t d = dwell_us(c);
    if (slot > (HS_UTC_MAX_MS - HOP_EPOCH_MS) * 1000u / d) return 0;      /* past 2100 */
    uint32_t air = hs_burst_air_us(frame, len);
    if (!air || end_tick_us < air) return 0;
    uint64_t edge_tick = end_tick_us - air;
    int64_t edge_utc = EPOCH_US + (int64_t)(slot * d);
    int timed = ts == HS_SRC_GPS || ts == HS_SRC_APP;
    if (timed) {
        /* old: not after the last one taken (in any state), or behind our own UTC */
        if (c->burst_ok && slot <= c->burst_slot) return 0;
        if (c->have_ref) {
            uint64_t since = edge_tick > c->ref_tick ? edge_tick - c->ref_tick : 0u;
            int64_t behind = (int64_t)edge_tick + c->ref_off - edge_utc;
            if (behind > (int64_t)(HS_OLD_BASE_US + since / (1000000u / HS_OLD_PPM))) return 0;
        }
    } else if (fresh(c, HS_SRC_BURST, end_tick_us) && slot <= c->over_slot) {
        return 0;   /* an own-clock over: an earlier burst of it replayed */
    }
    set_clock(c, HS_SRC_BURST, edge_utc - (int64_t)edge_tick, end_tick_us);
    c->burst_until = edge_tick + (next_sched(c, slot) + period(c) + hs_burst_span(c->rate) - slot) * d;
    c->pause_slot = slot; c->pause_ok = 1;
    if (timed) { c->burst_slot = slot; c->burst_ok = 1; c->ref_off = c->off[HS_SRC_BURST]; c->ref_tick = end_tick_us; c->have_ref = 1; }
    else c->over_slot = slot;
    return 1;
}

void hs_tx_keyup(hs_clock_t *c, uint64_t tick_us)
{
    enum hs_state st = hs_state(c, tick_us);
    c->tx_own = 0;
    if (st != HS_SYNCED && st != HS_HOLD) {   /* no fix: the RTC, else the last clock, else the epoch plus run time */
        int64_t off = c->have_rtc ? c->rtc_off : hs_utc_valid(c) ? c->off[hs_src_now(c, tick_us)] : EPOCH_US;
        set_clock(c, HS_SRC_OWN, off, tick_us);
        c->tx_own = 1;
    }
    c->tx_armed = 1; c->tx_first = 1;
}

void hs_tx_unkey(hs_clock_t *c) { c->tx_armed = 0; c->tx_own = 0; }

int hs_tx_burst_due(hs_clock_t *c, uint64_t tick_us)
{
    if (!c->tx_armed) return 0;
    uint64_t s = hs_next_edge(c, tick_us, NULL);
    if (!c->tx_first) {
        if (s > c->tx_next_slot) c->tx_next_slot = (s + period(c) - 1u) / period(c) * period(c);   /* a late call: the next one */
        if (s != c->tx_next_slot) return 0;
    }
    c->tx_first = 0;
    c->tx_next_slot = next_sched(c, s);
    c->pause_slot = s; c->pause_ok = 1;
    if (c->tx_own) c->last_tick[HS_SRC_OWN] = tick_us;
    return 1;
}

uint64_t hs_next_edge(const hs_clock_t *c, uint64_t tick_us, uint64_t *edge_tick)
{
    int64_t off = c->off[hs_src_now(c, tick_us)];
    int64_t rel = (int64_t)tick_us + off - EPOCH_US;
    uint64_t d = dwell_us(c), s = 0;
    if (rel > 0) s = ((uint64_t)rel + d - 1u) / d;
    if (edge_tick) *edge_tick = (uint64_t)(EPOCH_US + (int64_t)(s * d) - off);
    return s;
}

uint16_t hs_channel(const hs_clock_t *c, hop_t *h, uint16_t rdv_idx, uint64_t tick_us, uint64_t *slot)
{
    enum hs_state st = hs_state(c, tick_us);
    if (st == HS_SYNCED || st == HS_HOLD) {
        uint64_t s = hop_slot(hs_utc_ms(c, tick_us), c->rate), span = hs_burst_span(c->rate);
        if (slot) *slot = s;
        if (s % period(c) < span) return rdv_idx;   /* a scheduled burst: the over pauses */
        if (c->pause_ok && s >= c->pause_slot && s - c->pause_slot < span) return rdv_idx;   /* the key-up burst */
        return hop_index(h, s);
    }
    if (slot) *slot = 0;
    return rdv_idx;
}
