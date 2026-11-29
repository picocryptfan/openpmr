/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the open protocol's codec (docs/protocol.md). The frame
 * and its CRC, a byte-at-a-time decoder that finds frames again after garbage,
 * each message's payload both ways, the radio's side of a link (handshake,
 * listen-only gate, dispatch over callbacks, PTT keep-alive), the spectrum
 * reducer and each link's stream budget. Portable C11, no allocation, no
 * hardware: the glue feeds bytes and the time in and sends what comes out.
 */
#ifndef OPROTO_H
#define OPROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OPROTO_MAJOR            1u
#define OPROTO_MINOR            0u
#define OPROTO_SYNC0            0xC3u
#define OPROTO_SYNC1            0x5Au
#define OPROTO_HEADER           6u      /* sync, length, type, sequence */
#define OPROTO_PAYLOAD_MAX      1024u
#define OPROTO_FRAME_MAX        (OPROTO_PAYLOAD_MAX + OPROTO_HEADER + 2u)
#define OPROTO_CLIENT_MIN       64u     /* the smallest max payload a HELLO may give */
#define OPROTO_NAME_MAX         32u
#define OPROTO_MEM_NAME_MAX     16u
#define OPROTO_IDLE_MS          500u    /* a partial frame idle this long is dropped */
#define OPROTO_PTT_REPEAT_MS    250u    /* the client repeats PTT on this often */
#define OPROTO_PTT_TIMEOUT_MS   1000u   /* and the radio unkeys this long after the last */
#define OPROTO_SRC_POINTS       512u    /* the spectrum the radio reduces from */
#define OPROTO_POINTS_MIN       32u
#define OPROTO_RATE_MAX         30u
#define OPROTO_BT_STREAM_BPS    8000u   /* 70 % of 115200 8N1 */
#define OPROTO_SPECTRUM_HEAD    15u

enum oproto_type {
    OP_HELLO = 0x01, OP_HELLO_ACK = 0x02, OP_BYE = 0x03, OP_PING = 0x04, OP_PONG = 0x05, OP_ERROR = 0x06,
    OP_CONTROL = 0x10, OP_ACCESS = 0x11,
    OP_STATE_GET = 0x20, OP_STATE = 0x21, OP_STATE_SET = 0x22, OP_METERS = 0x23,
    OP_SUBSCRIBE = 0x24, OP_SUBSCRIBED = 0x25,
    OP_PTT = 0x30, OP_PTT_STATE = 0x31,
    OP_SPECTRUM = 0x40,
    OP_TEXT = 0x50, OP_TEXT_SEND = 0x51,
    OP_MEM_GET = 0x60, OP_MEM = 0x61, OP_MEM_SET = 0x62,
    OP_LOG_GET = 0x68, OP_LOG_REC = 0x69, OP_LOG_END = 0x6A, OP_LOG_ADD = 0x6B,
    OP_AUDIO = 0x70,
};

enum oproto_err {
    OPE_OK = 0, OPE_UNKNOWN_TYPE = 1, OPE_BAD_LENGTH = 2, OPE_BAD_VALUE = 3, OPE_LISTEN_ONLY = 4,
    OPE_HELLO_FIRST = 5, OPE_VERSION = 6, OPE_BUSY = 7, OPE_WRONG_SIDE = 8, OPE_TX_REFUSED = 9,
};

enum oproto_access { OPA_LISTEN = 0, OPA_WAITING = 1, OPA_CONTROL = 2 };
enum oproto_ptt_reason { OPP_OK = 0, OPP_TX_CHECK = 1, OPP_LISTEN_ONLY = 2, OPP_LAPSED = 3,
                         OPP_OTHER_SOURCE = 4, OPP_LINK_CLOSED = 5, OPP_OPERATOR = 6 };
enum oproto_link_kind { OPL_USB = 0, OPL_BT = 1, OPL_LAN = 2 };
enum oproto_stream { OPS_STATE = 1, OPS_METERS = 2, OPS_SPECTRUM = 3, OPS_TEXT = 4, OPS_AUDIO = 5 };

#define OPROTO_MODE_MAX         7u
#define OPROTO_SET_RX           0x01u
#define OPROTO_SET_TX           0x02u
#define OPROTO_SET_MODE         0x04u
#define OPROTO_SET_FILTER       0x08u
#define OPROTO_SET_POWER        0x10u
#define OPROTO_SET_ALL          0x1Fu

struct oproto_state { uint32_t rx_hz, tx_hz; uint8_t mode, flags; uint16_t filter_hz, power_dw; };

/* One message. Text, names, points and samples point into the frame they came from. */
struct oproto_msg {
    uint8_t type;
    union {
        struct { uint8_t major, minor; uint16_t max_payload; uint8_t name_len; const uint8_t *name; } hello;
        struct { uint8_t major, minor; uint16_t max_payload; uint8_t model, variant; uint32_t caps; uint8_t access; } hello_ack;
        struct { uint32_t token; } ping;                                 /* PING, PONG */
        struct { uint8_t code, about_type, about_seq, detail; } error;
        struct { uint8_t want; } control;
        struct { uint8_t access, reason; } access;
        struct oproto_state state;
        struct { uint8_t mask; struct oproto_state v; } state_set;
        struct { int16_t signal_dbm_x10; uint16_t fwd_dw, swr_x100, battery_mv; int16_t pa_temp_x10; } meters;
        struct { uint8_t stream, rate; uint16_t points; } sub;           /* SUBSCRIBE, SUBSCRIBED */
        struct { uint8_t on; } ptt;
        struct { uint8_t on, reason, txcheck; } ptt_state;
        struct { uint16_t frame; uint32_t centre_hz, span_hz; int16_t floor_dbm_x10; uint8_t step_x10;
                 uint16_t count; const uint8_t *points; } spectrum;
        struct { uint8_t source, flags; uint16_t len; const uint8_t *text; } text;   /* TEXT, TEXT_SEND */
        struct { uint16_t index; } mem_get;
        struct { uint16_t index; uint8_t flags; uint32_t rx_hz, tx_hz; uint8_t mode; uint16_t tone_dhz;
                 uint8_t name_len; const uint8_t *name; } mem;           /* MEM, MEM_SET */
        struct { uint32_t first; uint16_t count; } log_get;
        struct { uint32_t number; uint16_t len; const uint8_t *adif; } log_rec;      /* LOG_REC; LOG_ADD: len, adif */
        struct { uint32_t next; } log_end;
        struct { uint16_t counter; uint8_t format; uint16_t len; const uint8_t *samples; } audio;
    } u;
};

uint16_t oproto_crc16(const uint8_t *p, size_t n);

/* Payload of m into p (cap bytes): its length, or -1 when it doesn't fit or a count is out of range. */
int oproto_msg_encode(const struct oproto_msg *m, uint8_t *p, size_t cap);
/* p (n bytes) as a message of this type: OPE_OK, OPE_UNKNOWN_TYPE, OPE_BAD_LENGTH or OPE_BAD_VALUE. */
int oproto_msg_decode(uint8_t type, const uint8_t *p, size_t n, struct oproto_msg *m);
/* The whole frame of m into out: its length, or 0 when it doesn't fit. */
size_t oproto_frame_msg(const struct oproto_msg *m, uint8_t seq, uint8_t *out, size_t cap);
/* Which side sends a type: bit 0 the client, bit 1 the radio; 0 = unknown type. */
uint8_t oproto_type_from(uint8_t type);
/* Whether a client message needs control (PTT only when it asks for on). */
bool oproto_needs_control(const struct oproto_msg *m);

/* The decoder. */
typedef void (*oproto_frame_fn)(void *ctx, uint8_t type, uint8_t seq, const uint8_t *payload, uint16_t len);
struct oproto_dec {
    uint8_t buf[OPROTO_FRAME_MAX];
    uint16_t n;
    uint32_t last_ms;
    uint32_t frames, bad_crc, bad_len, skipped, idle_drops;
};
void oproto_dec_init(struct oproto_dec *d);
/* Feeds one byte; calls fn for each whole frame it completes; returns how many. */
unsigned oproto_dec_feed(struct oproto_dec *d, uint8_t b, uint32_t now_ms, oproto_frame_fn fn, void *ctx);
/* Inside a frame, and its last byte under OPROTO_IDLE_MS ago. */
bool oproto_dec_busy(const struct oproto_dec *d, uint32_t now_ms);

/* PTT keep-alive, a pure function of the time. */
struct oproto_ka { bool keyed; uint32_t last_ms; };
void oproto_ka_set(struct oproto_ka *k, bool on, uint32_t now_ms);
bool oproto_ka_expired(const struct oproto_ka *k, uint32_t now_ms);

/* Spectrum: the largest of each run of source points. Returns n_out, or 0 when n_out is out of range. */
size_t oproto_reduce(const uint8_t *in, size_t n_in, uint8_t *out, size_t n_out);
/* A SUBSCRIBE as the radio will serve it on this link (points to range, rate to the link's budget). */
void oproto_stream_clamp(uint8_t kind, uint8_t stream, uint8_t *rate, uint16_t *points);

/* The radio's side of one link. */
struct oproto_link;
struct oproto_handlers {
    void (*send)(void *ctx, const uint8_t *frame, size_t n);
    /* every message that passed the version, direction and control gates (HELLO and BYE too) */
    void (*on_msg)(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m);
    /* the link's PTT must drop now: OPP_LAPSED, OPP_LINK_CLOSED or OPP_OK (BYE) */
    void (*on_ptt_drop)(void *ctx, struct oproto_link *l, uint8_t reason);
};
struct oproto_link {
    struct oproto_dec dec;
    const struct oproto_handlers *h;
    void *ctx;
    uint8_t kind, model, variant, access, hello, client_minor, push_seq;
    uint32_t caps;
    uint16_t client_max;
    uint32_t now_ms;
    struct oproto_ka ka;
    uint8_t out[OPROTO_FRAME_MAX];
};
void oproto_link_init(struct oproto_link *l, uint8_t kind, uint8_t model, uint8_t variant, uint32_t caps,
                      const struct oproto_handlers *h, void *ctx);
void oproto_link_rx(struct oproto_link *l, const uint8_t *p, size_t n, uint32_t now_ms);
/* USB: whether this packet is ours (the decoder is inside a frame, or it starts C3 5A). */
bool oproto_link_wants(const struct oproto_link *l, const uint8_t *p, size_t n, uint32_t now_ms);
/* Drops the link's PTT when its keep-alive lapsed. */
void oproto_link_tick(struct oproto_link *l, uint32_t now_ms);
/* Sends m: as the reply to seq, or as a push (seq < 0) with the link's own count. */
bool oproto_link_send(struct oproto_link *l, const struct oproto_msg *m, int seq);
void oproto_link_set_access(struct oproto_link *l, uint8_t access, uint8_t reason);
/* The app's answer to a PTT on: keyed or not, with PTT_STATE back to the client. */
void oproto_link_ptt_result(struct oproto_link *l, int seq, bool on, uint8_t reason, uint8_t txcheck, uint32_t now_ms);
/* The link dropped: PTT off, listen-only, a new HELLO needed. */
void oproto_link_close(struct oproto_link *l);

#endif
