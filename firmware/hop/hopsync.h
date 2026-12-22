/* Hop time base and sync (docs/hop-crypt-design.md §3 "The time base", §4 test 8).
 * Host-testable C11, no allocation.
 *
 * Each source keeps its own offset (UTC us = local tick us + offset): GPS, the app's
 * TIME_SET, a sync burst, and the own clock (a transmitter with no fix: the RTC if
 * set, else the last clock it had, else the hop epoch plus its run time). The one
 * that rules now (hs_src_now): the own clock while it transmits on it; a burst heard
 * during an over (the transmitter's clock rules its over, ahead of GPS and the app);
 * then GPS, the app, the own clock after its over; else the last fix (hold). The Hop
 * time setting picks which sources count: auto, GPS only, bursts only. In auto a
 * TIME_SET is refused while GPS is fresh. Between fixes the clock runs on the local
 * tick (no rate correction); hs_guard_us and hs_drift_s give the budget.
 *
 * Sync state: SYNCED while the ruling source is fresh (HS_LOST_*; bursts: until two
 * scheduled bursts are missed) and always while transmitting, then HOLD (hopping on
 * the own clock) for Hop hold seconds, then PARKED on the rendezvous channel with
 * "no sync" until a fix. NONE before any fix (also parked). A TIME_SET whose half
 * round trip is above the guard at the current rate sets the clock but parks.
 *
 * Sync burst: an AX.25 UI frame (dest HOPSYN, the caller's call as source, PID F0)
 * for firmware/packet's 1200 baud AFSK, its format unchanged. Info, 23 bytes: "HS2",
 * u64 slot LE, u16 key id LE, u8 rate, u8 the sender's time source (hs_src), then 8
 * bytes of HMAC-SHA-512 under the rendezvous key over the 15 bytes before. The sender
 * starts it at the edge of that slot; the receiver takes the frame's end tick less
 * its air time (rebuilt with the same flags by hdlc_tx_build) as that slot's edge.
 * Schedule: one at key-up, then at the sender's slots with s mod (5 x rate) = 0, the
 * first at least a burst's span after the key-up one. Both ends sit on the rendezvous
 * channel for every dwell a burst spans (hs_burst_span; the over pauses there).
 * A receiver ignores a burst at another rate; refuses one from a GPS- or app-timed
 * sender whose slot is not after the last such one taken, or whose edge is more than
 * 2 s plus 50 ppm of the time since its last GPS or app fix behind its own clock.
 * An own-clock (or burst-timed) sender's burst is taken unless older than the last
 * one of the same over. Rendezvous key = HKDF(master, "rendezvous"); its channel =
 * HMAC-SHA-512(rendezvous key, "channel") read as little-endian u32 words, the first
 * below the largest multiple of N, mod N.
 */
#ifndef PMR171_HOPSYNC_H
#define PMR171_HOPSYNC_H
#include <stddef.h>
#include <stdint.h>
#include "hop.h"

/* Sources, numbered as HOP_STATE's time field (0 none, 1 GPS, 2 app, 3 burst, 4 own clock). */
enum hs_src { HS_SRC_NONE = 0, HS_SRC_GPS = 1, HS_SRC_APP = 2, HS_SRC_BURST = 3, HS_SRC_OWN = 4, HS_SRC_N = 5 };
enum hs_state { HS_NONE = 0, HS_SYNCED, HS_HOLD, HS_PARKED };

#define HS_GPS_GUARD_US     1000u      /* a pulse further than this from the clock is ignored */
#define HS_GPS_RELOCK       3u         /* that many agreeing outliers in a row re-lock */
#define HS_GPS_SHIFT        2u         /* jitter filter: offset += error / 4 */
#define HS_LOST_GPS_US      2500000u   /* two pulses missed */
#define HS_LOST_APP_US      60000000u  /* the app resends TIME_SET within a minute */
#define HS_LOST_OWN_US      11000000u  /* own clock after its over: two bursts' time */
#define HS_BURST_EVERY_S    5u         /* repeat bursts at slots s mod (5 x rate) = 0 */
#define HS_OLD_BASE_US      2000000u   /* a GPS- or app-timed burst further behind is old */
#define HS_OLD_PPM          50u        /* ... plus 50 ppm of the time since the last fix */
#define HS_UTC_MAX_MS       4102444800000ull   /* 2100-01-01: TIME_SET past it (or before HOP_EPOCH_MS) is refused */
#define HS_BURST_PRE        16u        /* flags before the frame (107 ms, for DCD) */
#define HS_BURST_TAIL       2u
#define HS_BURST_BAUD       1200u
#define HS_BURST_INFO_LEN   23u
#define HS_BURST_DEST       "HOPSYN"
#define HS_FRAME_MAX        64u        /* the burst's AX.25 frame, no FCS: 39 bytes */
/* longest air time: 16 flags, 41 bytes with FCS, worst bit stuffing, closing flag */
#define HS_BURST_MAX_US     ((((HS_BURST_PRE + 1u) * 8u + (41u * 8u * 6u + 4u) / 5u) * 1000000u + HS_BURST_BAUD - 1u) / HS_BURST_BAUD)

typedef struct {
    uint8_t  mode;          /* hop_time: auto, GPS only, bursts only */
    uint8_t  src;           /* hs_src of the last fix taken (offset_us its offset) */
    uint8_t  rate;          /* hops a second, for the burst's slot edges */
    uint16_t hold_s;        /* Hop hold, 5-300 */
    int64_t  offset_us;     /* UTC us since 1970 = tick + offset */
    uint64_t set_tick;      /* tick of the last accepted fix */
    int64_t  off[HS_SRC_N]; /* per source: offset, tick of its last fix, have one */
    uint64_t last_tick[HS_SRC_N];
    uint8_t  have[HS_SRC_N];
    uint32_t app_err_us;    /* the last TIME_SET's half round trip */
    int64_t  ref_off;       /* the last GPS or app fix (or a burst from such a sender) */
    uint64_t ref_tick;  uint8_t have_ref;
    int64_t  rtc_off;   uint8_t have_rtc;
    int64_t  wall_off;  uint8_t have_wall;   /* remote-key-4: the date: the RTC, TIME_SET or GPS, never a burst or the own clock */
    /* GPS */
    uint64_t pulse_tick;  uint8_t pulse_ok;
    int64_t  gps_cand;    uint8_t gps_ncand;   /* first lock or re-lock candidate */
    uint32_t gps_ignored;
    /* bursts */
    uint64_t burst_slot;    /* last taken from a GPS- or app-timed sender: only later count */
    uint8_t  burst_ok;
    uint64_t over_slot;     /* last taken from an own-clock or burst-timed sender */
    uint64_t burst_until;   /* tick when two scheduled bursts after the last are missed */
    uint64_t pause_slot;    /* the last burst sent or taken: rendezvous for its span */
    uint8_t  pause_ok;
    uint32_t burst_bad;     /* bursts whose tag failed */
    uint64_t tx_next_slot;  /* TX: the next scheduled burst's slot */
    uint8_t  tx_first;      /* TX: the key-up burst is still to send */
    uint8_t  tx_own;        /* TX: keyed with no fix, on the own clock */
    uint8_t  tx_armed;      /* 1 from key-up to unkey */
} hs_clock_t;

void     hs_init(hs_clock_t *c, uint8_t mode, unsigned rate, uint16_t hold_s);
int      hs_utc_valid(const hs_clock_t *c);
uint64_t hs_utc_us(const hs_clock_t *c, uint64_t tick_us);
uint64_t hs_utc_ms(const hs_clock_t *c, uint64_t tick_us);
enum hs_state hs_state(const hs_clock_t *c, uint64_t tick_us);
/* The source that rules the clock now (HS_SRC_NONE before any fix). */
uint8_t  hs_src_now(const hs_clock_t *c, uint64_t tick_us);
/* 1 and *utc_ms when the clock traces to GPS or the app (directly or by a burst from
 * a radio timed by them), for checks against UTC such as a sealed frame's age. */
int      hs_utc_trusted(const hs_clock_t *c, uint64_t tick_us, uint64_t *utc_ms);
/* HOP_STATE's fields: time = the source (0 when parked or none), synced = SYNCED. */
void     hs_hop_state(const hs_clock_t *c, uint64_t tick_us, uint8_t *time, uint8_t *synced);

/* GPS: the pulse edge's tick, then the NMEA second it starts (Unix s) when read.
 * Returns 1 when the pair set the clock, 0 when ignored or not paired. */
void     hs_gps_pulse(hs_clock_t *c, uint64_t tick_us);
int      hs_gps_nmea(hs_clock_t *c, uint64_t unix_s, uint64_t tick_us);
/* The apps: TIME_SET's UTC ms and round trip, received at tick: UTC = utc + rtt / 2. */
int      hs_time_set(hs_clock_t *c, uint64_t utc_ms, uint16_t rtt_ms, uint64_t tick_us);
/* The RTC's reading (UTC ms) at tick, when it is set: a transmitter with no fix keys on it. */
int      hs_rtc_set(hs_clock_t *c, uint64_t utc_ms, uint64_t tick_us);
/* remote-key-4: Unix s for checks against the date (a paired record's expiry), 0 until a trusted local source
 * set it: the RTC when set, TIME_SET, a GPS fix, whatever the Hop time row; never a burst or the own clock. */
uint32_t hs_wall_s(const hs_clock_t *c, uint64_t tick_us);

/* The budget: a tenth of the dwell (the dead-time share), and how long drift at ppm
 * takes to use it up (seconds). */
uint32_t hs_guard_us(unsigned rate);
uint32_t hs_drift_s(unsigned rate, unsigned ppm);

/* Rendezvous key and channel index for a set of n channels. 0 on success. */
int      hs_rendezvous(const uint8_t master[32], uint16_t n, uint8_t rkey[32], uint16_t *idx);
/* Builds the burst's AX.25 frame (no FCS) into out; its length, 0 on a bad call. */
size_t   hs_burst_build(const uint8_t rkey[32], uint16_t key_id, uint64_t slot, uint8_t rate,
                        uint8_t time_src, const char *src_call, uint8_t *out, size_t max);
/* 1 when frame is a burst for key_id whose tag passes (slot, rate, source set); 0 otherwise. */
int      hs_burst_check(const uint8_t rkey[32], uint16_t key_id, const uint8_t *frame,
                        size_t len, uint64_t *slot, uint8_t *rate, uint8_t *time_src);
/* Dwells a burst spans at rate: ceil(HS_BURST_MAX_US / dwell). */
unsigned hs_burst_span(unsigned rate);
/* Air time of a frame (no FCS) with the burst's flags, start to closing flag, us. */
uint32_t hs_burst_air_us(const uint8_t *frame, size_t len);
/* Receive: a decoded frame ending at end_tick. Counts a failed tag in burst_bad.
 * Returns 1 when it set the clock. */
int      hs_burst_rx(hs_clock_t *c, const uint8_t rkey[32], uint16_t key_id,
                     const uint8_t *frame, size_t len, uint64_t end_tick_us);
/* Transmit: key-up arms a burst at the next edge (on the own clock when there is no
 * fix), then on the schedule; due returns 1 once per burst, whose slot and edge are
 * hs_next_edge's. Call it at least once a dwell. */
void     hs_tx_keyup(hs_clock_t *c, uint64_t tick_us);
void     hs_tx_unkey(hs_clock_t *c);
int      hs_tx_burst_due(hs_clock_t *c, uint64_t tick_us);
/* The slot whose edge comes next on our clock (where a burst starts), its edge tick. */
uint64_t hs_next_edge(const hs_clock_t *c, uint64_t tick_us, uint64_t *edge_tick);

/* Channel for now: the pattern's while SYNCED or HOLD, the rendezvous one when
 * parked and for every dwell a burst spans. *slot gets the slot (0 when parked). */
uint16_t hs_channel(const hs_clock_t *c, hop_t *h, uint16_t rdv_idx, uint64_t tick_us,
                    uint64_t *slot);
#endif
