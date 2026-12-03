/* arq: our ARQ over codec2's data modes (docs/arq-design.md §2): the frames,
 * and one station's session engine. Portable C11, no allocation, no globals,
 * no clock of its own: the caller passes the time in ms (it may wrap) to
 * arq_rx and arq_poll, and arq_poll hands back the over to send now, or
 * nothing and the time to poll again.
 *
 * Frames, big-endian: [0] type (high nibble) and flags (low), [1] session.
 * A signalling frame (OPEN, OPEN_ACK, ACK, CLOSE, CLOSE_ACK, ID, BEACON) is
 * always ARQ_SIG_BYTES, zero padded; a DATA frame is 4 header bytes and the
 * step's payload, ARQ_UNIT-byte units. The message on air is a 48-byte
 * descriptor (units 0-1) and then the body; DATA's sequence is the frame's
 * first unit. Calls go 6 bits a character (0 none, 1-10 '0'-'9', 11-36
 * 'A'-'Z', 37 '/', 38 '-'), 10 at most in 8 bytes; a grid 4 in 3 bytes. */
#ifndef ARQ_H
#define ARQ_H

#include <stddef.h>
#include <stdint.h>

enum arq_type { ARQ_OPEN = 1, ARQ_OPEN_ACK, ARQ_DATA, ARQ_ACK, ARQ_CLOSE, ARQ_CLOSE_ACK,
                ARQ_ID, ARQ_BEACON, ARQ_ADAPTER = 15 };
/* flags: DATA */
#define ARQ_F_LAST      1u   /* the message's last frame */
#define ARQ_F_BURST_END 2u   /* the burst's last frame: the receiver answers now */
/* flags: ACK */
#define ARQ_F_HAVE_DATA 1u
/* flags: CLOSE */
#define ARQ_F_YOUR_TURN 1u
/* OPEN_ACK's flags are the steps its sender can receive (bits 0-2). */

#define ARQ_SIG_BYTES   14u
#define ARQ_DATA_HDR    4u
#define ARQ_UNIT        24u
#define ARQ_DESC_BYTES  48u  /* 2 units */
#define ARQ_DESC_UNITS  2u
#define ARQ_STEPS       3u
#define ARQ_FRAME_MAX   (ARQ_DATA_HDR + 506u)
#define ARQ_CALL_MAX    10u
#define ARQ_NAME_MAX    22u
#define ARQ_CRYPT_HDR   11u
#define ARQ_BURST_MAX   4u
#define ARQ_WINDOW      32u  /* frames an ACK's bitmap covers */
/* A map's bytes for messages up to cap bytes: a bit a unit, the descriptor's too. */
#define ARQ_MAP_BYTES(cap) (((uint32_t)(cap) / ARQ_UNIT + ARQ_DESC_UNITS + 8u) / 8u)

enum arq_kind { ARQ_CHAT = 1, ARQ_FILE, ARQ_MAIL };

/* modes, as datac's enum datac_mode (datac.h), kept apart so this builds alone */
enum arq_mode { ARQ_M_DATAC0 = 0, ARQ_M_DATAC1, ARQ_M_DATAC3, ARQ_M_DATAC4, ARQ_M_DATAC13, ARQ_MODES };

struct arq_mode_info { uint16_t payload, frame_ms, preamble_ms; int8_t floor_db; };
const struct arq_mode_info *arq_mode_info(enum arq_mode m);
enum arq_mode arq_step_mode(unsigned step);     /* DATA mode of a step */
enum arq_mode arq_sig_mode(unsigned step);      /* signalling mode of a step */
unsigned arq_step_units(unsigned step);         /* units a DATA frame holds: 2, 5, 21 */
/* air time of a burst of n frames in mode m, one preamble */
uint32_t arq_air_ms(enum arq_mode m, unsigned n);

/* One decoded frame. */
struct arq_frame {
    uint8_t type, flags, session;
    char call[ARQ_CALL_MAX + 1];    /* OPEN, OPEN_ACK, CLOSE, CLOSE_ACK, ID, BEACON: own call */
    uint32_t target;                /* OPEN: the target's CRC24; OPEN_ACK: the opener's */
    uint8_t steps;                  /* OPEN: the steps it can receive */
    int8_t snr;                     /* OPEN_ACK, ACK: 0.5 dB steps */
    uint16_t seq;                   /* DATA: first unit; ACK: first missing unit */
    uint32_t bitmap;                /* ACK */
    uint8_t step, burst;            /* ACK: wanted next */
    uint8_t result;                 /* CLOSE, CLOSE_ACK: 0 none, 1 CRC good, 2 CRC bad */
    uint8_t msg;                    /* ACK: the message's CRC32, low byte (0 before its descriptor) */
    char grid[5];                   /* ID, BEACON */
    const uint8_t *data;            /* DATA: the payload (in the decoded buffer) */
    uint16_t data_len;
};

/* Encode: the frame's length, 0 when a field is out of range or max is short.
 * DATA's length is ARQ_DATA_HDR + data_len (data_len a step's payload). */
size_t arq_encode(uint8_t *out, size_t max, const struct arq_frame *f);
/* Decode: 0, or -1 for any bad length, type or field (the frame is refused). */
int arq_decode(struct arq_frame *f, const uint8_t *in, size_t len);

uint32_t arq_crc24(const char *call);           /* CRC-24/OPENPGP of the call's characters */
uint32_t arq_crc32(uint32_t crc, const uint8_t *p, size_t n);   /* IEEE, start with 0 */
int arq_call_pack(uint8_t out[8], const char *call);           /* 0, -1 bad call */
int arq_call_unpack(char out[ARQ_CALL_MAX + 1], const uint8_t in[8]);

/* The descriptor (units 0-1 of a message). */
struct arq_desc {
    uint8_t kind, sealed;
    uint32_t length, crc, id;       /* the body on air (sealed when sealed) */
    char name[ARQ_NAME_MAX + 1];
    uint8_t crypt[ARQ_CRYPT_HDR];   /* when sealed: cryptdata's version 3 header */
};
int arq_desc_pack(uint8_t out[ARQ_DESC_BYTES], const struct arq_desc *d);
int arq_desc_unpack(struct arq_desc *d, const uint8_t in[ARQ_DESC_BYTES]);

/* ---- the session ---- */

/* A held message: the receiving side keeps partial messages by sender and
 * message id to resume them (§2). Memory the caller's: buf rx_cap bytes, map
 * ARQ_MAP_BYTES(rx_cap); the rest is the ARQ's. */
struct arq_held {
    uint8_t *buf, *map;
    char from[ARQ_CALL_MAX + 1];
    struct arq_desc desc;
    uint32_t units, base, used;     /* used: 0 free, else when last resumed (a count) */
    uint8_t done;
    uint8_t handed;                 /* the app sets it once it has taken the message: evicted first */
};


struct arq_cfg {
    char call[ARQ_CALL_MAX + 1];
    char grid[5];
    uint8_t steps;                  /* steps this station can receive, bits 0-2 */
    uint8_t tries;                  /* 5: misses at step 0 that end a session */
    uint32_t idle_ms;               /* 60 000 */
    uint32_t turn_ms;               /* 2 000: two key-ups and sync */
    uint32_t gap_ms;                /* 500: no key-up sooner after a frame heard (its postamble, the far end's TX to RX) */
    uint32_t ldpc_ms;               /* 3 000: a weak frame's LDPC (datac-fit §2) */
    uint32_t over_max_ms;           /* 20 000: a burst grows while its over stays under */
    int8_t up_db, down_db;          /* 3, 1: margins over a step's floor */
    uint32_t id_ms;                 /* 600 000 */
    uint32_t listen_ms;             /* 3 000: clear before OPEN, BEACON or a turn */
    uint8_t busy_tries;             /* 10 */
    uint32_t seed;                  /* sessions and busy waits */
    uint8_t *rx_buf;                /* the message being received (body only) */
    uint32_t rx_cap;
    uint8_t *rx_map;                /* a bit a unit received: ARQ_MAP_BYTES(rx_cap) */
    uint8_t *tx_map;                /* a bit a unit acked: ARQ_MAP_BYTES(tx_cap) */
    uint32_t tx_cap;                /* the largest body arq_queue takes */
    struct arq_held *store;         /* store_n held messages; 0: one, in rx_buf and rx_map */
    uint8_t store_n;
};
void arq_cfg_default(struct arq_cfg *c, const char *call);
/* The caller's memory for a station that sends and receives messages up to
 * max_len bytes: rx_buf (max_len) and both maps. struct arq itself is apart. */
uint32_t arq_mem_bytes(uint32_t max_len);

enum arq_state { ARQ_IDLE, ARQ_CALLING, ARQ_SEND, ARQ_RECV, ARQ_CLOSING };
enum arq_end { ARQ_END_NONE, ARQ_END_DONE, ARQ_END_LOST, ARQ_END_IDLE, ARQ_END_BUSY, ARQ_END_REFUSED };

/* events since the last arq_events (bits) */
#define ARQ_EV_OPENED   1u
#define ARQ_EV_SENT     2u     /* the queued message is acked whole */
#define ARQ_EV_RECEIVED 4u     /* a message is in rx_buf whole, CRC good */
#define ARQ_EV_BADCRC   8u
#define ARQ_EV_ENDED    16u    /* see a->end */
#define ARQ_EV_TURN     32u    /* the roles swapped */
#define ARQ_EV_BUSY     64u    /* gave up waiting: "channel busy" */

struct arq_over {               /* what to send now: n frames in one mode, one preamble */
    enum arq_mode mode;
    uint8_t n;
    uint16_t len[ARQ_BURST_MAX];
    uint8_t frame[ARQ_BURST_MAX][ARQ_FRAME_MAX];
};

struct arq_stats {
    uint32_t tx_frames, tx_overs, tx_air_ms, rx_frames, rx_bad, retries, step_ups, step_downs,
             dup_units, ids, ids_heard, busy_waits, sealed_nokey, sealed_bad, store_evicted;
};

struct arq {
    struct arq_cfg c;
    enum arq_state st;
    enum arq_end end;
    uint32_t ev;
    uint8_t session, last_session, sending, peer_steps, peer_has_data, close_turn, close_result;
    char peer[ARQ_CALL_MAX + 1];
    uint32_t rng;
    uint32_t t_heard, t_sent, t_due, t_ack_due, t_id;
    uint8_t tries_left, misses;
    uint8_t ack_pending, id_due, busy_check, busy_left, busy_now, forced, held, awaiting, reply, close_now, tx_started;
    int8_t open_snr;
    uint32_t t_clear;
    /* sending */
    const uint8_t *tx_body;
    uint8_t tx_desc[ARQ_DESC_BYTES];
    uint32_t tx_units;              /* descriptor and body */
    uint32_t tx_base;               /* all units below are acked */
    uint8_t step, burst, last_burst_n;
    uint32_t tx_len;
    uint8_t queued;
    /* receiving */
    struct arq_desc rx_desc;
    uint8_t *rx_buf, *rx_map;       /* the message being received: the store's slot, or the cfg's */
    struct arq_held *rx_slot;
    uint32_t store_clock;
    uint8_t rx_have_desc, rx_done, rx_desc_buf[ARQ_DESC_BYTES], rx_peer_crc_ok;
    uint32_t rx_units, rx_base, rx_peer_crc;
    uint8_t rx_bstep, rx_clean, rx_want_step, rx_want_burst, rx_burst_got, rx_burst_end, rx_sess_desc;
    int16_t rx_snr;
    char rx_from[ARQ_CALL_MAX + 1];
    struct arq_stats s;
};

/* -1 with c->seed 0 (no default: the caller seeds from its RNG, so two radios
 * never draw the same sessions and busy waits); such a station never keys. */
int arq_init(struct arq *a, const struct arq_cfg *c);
/* Queue one message (the body stays the caller's until ARQ_EV_SENT or the
 * session ends). -1 when one is queued already or a field is bad. */
int arq_queue(struct arq *a, uint8_t kind, uint32_t id, const char *name, const uint8_t *body, uint32_t len);
/* The same with Crypt's version 3 header in the descriptor (body sealed). */
int arq_queue_hdr(struct arq *a, uint8_t kind, uint32_t id, const char *name, const uint8_t hdr[ARQ_CRYPT_HDR],
                  const uint8_t *body, uint32_t len);
/* Call a station: OPEN, after the busy check. -1 when not idle. */
int arq_call(struct arq *a, const char *target, uint32_t now);
/* A frame decoded in mode m, at snr (0.5 dB steps). */
void arq_rx(struct arq *a, uint32_t now, enum arq_mode m, const uint8_t *p, size_t n, int8_t snr);
/* 1 and the over to send now, 0 nothing yet; *next the time to poll again. */
int arq_poll(struct arq *a, uint32_t now, struct arq_over *o, uint32_t *next);
/* The caller's busy check: busy or clear now. */
void arq_busy(struct arq *a, uint32_t now, int busy);
/* The operator's press after ARQ_EV_BUSY: send without the check. */
void arq_send_anyway(struct arq *a, uint32_t now);
uint32_t arq_events(struct arq *a);

#endif
