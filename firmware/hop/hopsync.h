/* Hop time base and sync (docs/hop-crypt-design.md §3 "The time base", §4 test 8).
 * Host-testable C11, no allocation.
 *
 * One clock: UTC us = local tick us + offset, and which source set it last
 * (GPS, the app's TIME_SET, or a sync burst). The Hop time setting picks which
 * sources count: auto (GPS, then the app, then bursts: a source is taken unless a
 * higher one is still fresh), GPS only, bursts only. Between fixes the clock runs on
 * the local tick (no rate correction); hs_guard_us and hs_drift_s give the budget.
 *
 * Sync state: SYNCED while the last fix is fresh (HS_LOST_*), then HOLD (hopping on
 * the own clock) for Hop hold seconds, then PARKED on the rendezvous channel with
 * "no sync" until a fix (in practice a burst). NONE before any fix (also parked).
 *
 * Sync burst: an AX.25 UI frame (dest HOPSYN, the caller's call as source, PID F0)
 * for firmware/packet's 1200 baud AFSK, its format unchanged. Info, 21 bytes:
 * "HS1", u64 slot LE, u16 key id LE, then 8 bytes of HMAC-SHA-512 under the
 * rendezvous key over the 13 bytes before. The sender starts it at the edge of that
 * slot; the receiver takes the frame's end tick less its air time (rebuilt with the
 * same flags by hdlc_tx_build) as that slot's edge. Rendezvous key =
 * HKDF(master, "rendezvous"); its channel = HMAC-SHA-512(rendezvous key, "channel")
 * read as little-endian u32 words, the first below the largest multiple of N, mod N.
 */
#ifndef PMR171_HOPSYNC_H
#define PMR171_HOPSYNC_H
#include <stddef.h>
#include <stdint.h>
#include "hop.h"

/* Sources, numbered as HOP_STATE's time field (0 none, 1 GPS, 2 app, 3 burst). */
enum hs_src { HS_SRC_NONE = 0, HS_SRC_GPS = 1, HS_SRC_APP = 2, HS_SRC_BURST = 3 };
enum hs_state { HS_NONE = 0, HS_SYNCED, HS_HOLD, HS_PARKED };

#define HS_GPS_GUARD_US     1000u      /* a pulse further than this from the clock is ignored */
#define HS_GPS_RELOCK       3u         /* that many agreeing outliers in a row re-lock */
#define HS_GPS_SHIFT        2u         /* jitter filter: offset += error / 4 */
#define HS_LOST_GPS_US      2500000u   /* two pulses missed */
#define HS_LOST_APP_US      60000000u  /* the app resends TIME_SET within a minute */
#define HS_LOST_BURST_US    11000000u  /* two bursts missed: the over has ended */
#define HS_BURST_PERIOD_US  5000000u   /* at key-up, then every 5 s */
#define HS_UTC_MAX_MS       4102444800000ull   /* 2100-01-01: TIME_SET past it (or before HOP_EPOCH_MS) is refused */
#define HS_BURST_PRE        16u        /* flags before the frame (107 ms, for DCD) */
#define HS_BURST_TAIL       2u
#define HS_BURST_BAUD       1200u
#define HS_BURST_INFO_LEN   21u
#define HS_BURST_DEST       "HOPSYN"
#define HS_FRAME_MAX        64u        /* the burst's AX.25 frame, no FCS: 37 bytes */

typedef struct {
    uint8_t  mode;          /* hop_time: auto, GPS only, bursts only */
    uint8_t  src;           /* hs_src that set the offset last */
    uint8_t  rate;          /* hops a second, for the burst's slot edges */
    uint16_t hold_s;        /* Hop hold, 5-300 */
    int64_t  offset_us;     /* UTC us since 1970 = tick + offset */
    uint64_t set_tick;      /* tick of the last accepted fix */
    uint64_t last_tick[4];  /* per source; 0 never */
    uint8_t  have[4];
    /* GPS */
    uint64_t pulse_tick;  uint8_t pulse_ok;
    int64_t  gps_cand;    uint8_t gps_ncand;   /* first lock or re-lock candidate */
    uint32_t gps_ignored;
    /* bursts */
    uint64_t burst_slot;    /* last accepted, while synced only later slots count */
    uint32_t burst_bad;     /* bursts whose tag or key id failed */
    uint64_t next_burst;    /* TX: tick of the next burst */
    uint8_t  tx_armed;      /* 1 from key-up to unkey */
} hs_clock_t;

void     hs_init(hs_clock_t *c, uint8_t mode, unsigned rate, uint16_t hold_s);
int      hs_utc_valid(const hs_clock_t *c);
uint64_t hs_utc_us(const hs_clock_t *c, uint64_t tick_us);
uint64_t hs_utc_ms(const hs_clock_t *c, uint64_t tick_us);
enum hs_state hs_state(const hs_clock_t *c, uint64_t tick_us);
/* HOP_STATE's fields: time = the source (0 when parked or none), synced = SYNCED. */
void     hs_hop_state(const hs_clock_t *c, uint64_t tick_us, uint8_t *time, uint8_t *synced);

/* GPS: the pulse edge's tick, then the NMEA second it starts (Unix s) when read.
 * Returns 1 when the pair set the clock, 0 when ignored or not paired. */
void     hs_gps_pulse(hs_clock_t *c, uint64_t tick_us);
int      hs_gps_nmea(hs_clock_t *c, uint64_t unix_s, uint64_t tick_us);
/* The apps: TIME_SET's UTC ms and round trip, received at tick: UTC = utc + rtt / 2. */
int      hs_time_set(hs_clock_t *c, uint64_t utc_ms, uint16_t rtt_ms, uint64_t tick_us);

/* The budget: a tenth of the dwell (the dead-time share), and how long drift at ppm
 * takes to use it up (seconds). */
uint32_t hs_guard_us(unsigned rate);
uint32_t hs_drift_s(unsigned rate, unsigned ppm);

/* Rendezvous key and channel index for a set of n channels. 0 on success. */
int      hs_rendezvous(const uint8_t master[32], uint16_t n, uint8_t rkey[32], uint16_t *idx);
/* Builds the burst's AX.25 frame (no FCS) into out; its length, 0 on a bad call. */
size_t   hs_burst_build(const uint8_t rkey[32], uint16_t key_id, uint64_t slot,
                        const char *src_call, uint8_t *out, size_t max);
/* 1 when frame is a burst for key_id whose tag passes (*slot set); 0 otherwise. */
int      hs_burst_check(const uint8_t rkey[32], uint16_t key_id, const uint8_t *frame,
                        size_t len, uint64_t *slot);
/* Air time of a frame (no FCS) with the burst's flags, start to closing flag, us. */
uint32_t hs_burst_air_us(const uint8_t *frame, size_t len);
/* Receive: a decoded frame ending at end_tick. Counts a failed tag in burst_bad.
 * Returns 1 when it set the clock. */
int      hs_burst_rx(hs_clock_t *c, const uint8_t rkey[32], uint16_t key_id,
                     const uint8_t *frame, size_t len, uint64_t end_tick_us);
/* Transmit: key-up arms a burst now, then every 5 s; due returns 1 once per burst. */
void     hs_tx_keyup(hs_clock_t *c, uint64_t tick_us);
void     hs_tx_unkey(hs_clock_t *c);
int      hs_tx_burst_due(hs_clock_t *c, uint64_t tick_us);
/* The slot whose edge comes next on our clock (where a burst starts), its edge tick. */
uint64_t hs_next_edge(const hs_clock_t *c, uint64_t tick_us, uint64_t *edge_tick);

/* Channel for now: the pattern's while SYNCED or HOLD, the rendezvous one when
 * parked. *slot gets the slot (0 when parked). */
uint16_t hs_channel(const hs_clock_t *c, hop_t *h, uint16_t rdv_idx, uint64_t tick_us,
                    uint64_t *slot);
#endif
