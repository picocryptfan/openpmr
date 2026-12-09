/* SPDX-License-Identifier: GPL-3.0-or-later
 * The SCT3258 DMR baseband's packet layer (docs/dmr-design.md, job 1): build and parse the
 * packets on its host port, the parity field, the field table for what DMR needs first,
 * reply checks and reply time-outs. Portable C11, no hardware calls.
 *
 * A packet: start bytes 84 A9 61, a 2-byte length (most significant byte first) counting the
 * fields that follow the 6-byte header, a type byte, the fields (an id byte and its data),
 * an optional parity field (id 0x2F and the parity byte), then one zero byte when the total
 * is odd (the port moves 16-bit words); the pad is not counted in the length.
 * Sources: the chip maker's SCT3258 datasheet and CT3258 packet document (read, not copied),
 * and the stock packets in docs/dmr-design.md. Where they disagree or say nothing, the
 * field's entry in dmr_pkt.c says "not known". */
#ifndef DMR_PKT_H
#define DMR_PKT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DMR_START0 0x84u
#define DMR_START1 0xA9u
#define DMR_START2 0x61u
#define DMR_HDR_LEN 6u

/* The type byte. */
#define DMR_T_AMBE_BYPASS  0x80u /* to an external vocoder */
#define DMR_T_CODEC_BYPASS 0x40u /* the rest goes to the codec as is */
#define DMR_T_READ         0x20u /* a read; the chip's own reports carry it (the boot reply does) */
#define DMR_T_FAR          0x10u /* far end registers, on a read */
#define DMR_T_KIND         0x0Fu
enum
{
    DMR_PT_CONTROL = 0,
    DMR_PT_DPMR = 3,
    DMR_PT_PROGRAM = 4,
    DMR_PT_DMR = 5
};

/* Field ids. */
enum
{
    DMR_F_CHAN_D = 0x01,          /* coded voice */
    DMR_F_VOCODER_SEL = 0x10,
    DMR_F_CHIP_RESET = 0x14,
    DMR_F_PARITY_ENABLE = 0x16,
    DMR_F_ACK = 0x17,             /* the chip's status and error report */
    DMR_F_WORK_MODE = 0x18,
    DMR_F_CARRIER_READY = 0x19,
    DMR_F_NEW_EVENT = 0x1B,
    DMR_F_REPORT_FIELD = 0x1D,
    DMR_F_CALL_STOP = 0x21,
    DMR_F_CALL_MATCH = 0x27,
    DMR_F_CODEC_SELECT = 0x2D,
    DMR_F_PARITY = 0x2F,          /* the parity field's id; also SYNC_MISS_CNT's id in the field table */
    DMR_F_Q_PRODUCT = 0x30,
    DMR_F_Q_HW_VER = 0x31,
    DMR_F_Q_SW_VER = 0x32,
    DMR_F_Q_CUSTOMER = 0x33,
    DMR_F_GROUP_ID = 0x36,        /* DMR group id list entry */
    DMR_F_DATA_FRAME = 0x43,
    DMR_F_CALLED_ID = 0x50,       /* 24-bit binary */
    DMR_F_OWN_ID = 0x51,          /* 24-bit binary */
    DMR_F_MIC_GAIN = 0x68,
    DMR_F_SPK_GAIN = 0x69,
    DMR_F_SQ_LEVEL = 0x6C,        /* RSSI and squelch levels */
    DMR_F_SLC = 0x6E,
    DMR_F_CALL_SLOT = 0x6F,
    DMR_F_FLC = 0x76,             /* full LC: call type (FLCO), feature id, service options */
    DMR_F_CC = 0x77,              /* colour code */
    DMR_F_CALL_START = 0x78,
    DMR_F_CALL_OPTION = 0x79,
    DMR_F_SLOT_TYPE = 0x7B,
    DMR_F_CALLED_BCD = 0x7D,
    DMR_F_OWN_BCD = 0x7E,
    DMR_F_SLOT_FOUND = 0x7F
};

/* ACK (0x17) codes. */
enum
{
    DMR_ACK_OK = 0,         /* no error; after a reset: reset done, no firmware running */
    DMR_ACK_READY = 1,      /* after a reset: firmware loaded, ready for commands */
    DMR_ACK_TOO_LONG = 2,
    DMR_ACK_PARITY = 3,
    DMR_ACK_UNKNOWN = 4,
    DMR_ACK_LEN_MISMATCH = 5,
    DMR_ACK_FIELD_ERR = 6,
    DMR_ACK_SENT = 0x0A     /* not an error: a message has gone out to the far end */
};

/* NEW_EVENT (0x1B) codes used in DMR mode. */
enum
{
    DMR_EV_DATA_SYNC_FEC = 1,
    DMR_EV_DATA_SYNC = 4,
    DMR_EV_VOICE_SYNC = 5,
    DMR_EV_SYNC_LOST = 8,
    DMR_EV_CARRIER = 12,
    DMR_EV_CARRIER_LOST = 13,
    DMR_EV_UNSUPPORTED = 14,
    DMR_EV_WRONG_VOCODER = 15
};

/* Call types for the full LC's FLCO bits (ETSI TS 102 361-2). */
#define DMR_FLCO_GROUP   0x00u
#define DMR_FLCO_PRIVATE 0x03u

#define DMR_LEN_VAR 0xFFu /* a field whose length is in its data or is the rest of the packet */

/* Which packet types a field may go in (bit n = type n). */
#define DMR_IN(t) (1u << (t))

/* Who sends the field. */
#define DMR_FL_HOST 0x01u   /* the host writes it */
#define DMR_FL_CHIP 0x02u   /* the chip sends it as a report */
#define DMR_FL_QUERY 0x04u  /* the host sends the id alone; the reply carries data */

typedef struct
{
    uint8_t id;
    uint8_t types; /* DMR_IN() mask */
    uint8_t len;   /* the whole field, id included; DMR_LEN_VAR when it varies */
    uint8_t alt;   /* a second length the documents also give (not known which holds), else 0 */
    uint8_t resp;  /* the reply's field length, id included; DMR_LEN_VAR when it varies */
    uint8_t flags;
    uint16_t reply_ms; /* reply time-out */
} dmr_field_info_t;

/* The field's table entry, or NULL. */
const dmr_field_info_t *dmr_field_info(uint8_t id);

/* Results. */
enum
{
    DMR_OK = 0,
    DMR_E_SHORT = -1,     /* not all of the packet is here yet */
    DMR_E_START = -2,     /* no start bytes: drop a byte and look again */
    DMR_E_LEN = -3,       /* length 0, or more than the caller's limit */
    DMR_E_PARITY = -4,    /* parity byte wrong */
    DMR_E_PARITY_ID = -5, /* parity expected, the field before the parity byte isn't 0x2F */
    DMR_E_FIELD = -6,     /* unknown id, wrong length, or not allowed in this packet type */
    DMR_E_ROOM = -7,      /* the caller's buffer is too small */
    DMR_E_ARG = -8
};

/* XOR of the length bytes, the type, the fields and the parity id: everything but the start
 * bytes and the parity byte itself. from_len is the packet from its first length byte. */
uint8_t dmr_parity(const uint8_t *from_len, size_t n);

/* Building: begin, add fields, end. Each field is checked against the table (length, packet
 * type, host-sent). A read (DMR_T_READ) is refused: what a read request carries is not known. */
typedef struct
{
    uint8_t *buf;
    size_t cap;
    size_t n;
    bool parity;
    uint8_t type;
    uint8_t fields;
    bool solo; /* PARITY_ENABLE: the only field its packet may hold */
    int err;
} dmr_builder_t;

void dmr_build_begin(dmr_builder_t *b, uint8_t *buf, size_t cap, uint8_t type, bool parity);
void dmr_build_field(dmr_builder_t *b, uint8_t id, const uint8_t *data, size_t n);
/* Returns the bytes to write (pad included), or a DMR_E_ code. */
int dmr_build_end(dmr_builder_t *b);

/* One packet with one field, the common case. */
int dmr_build1(uint8_t *buf, size_t cap, uint8_t type, bool parity, uint8_t id, const uint8_t *data, size_t n);

typedef struct
{
    uint8_t type;
    const uint8_t *body; /* the fields, parity field left out */
    uint16_t body_len;
} dmr_pkt_t;

/* Parse one packet at the start of buf. parity: whether parity is on (it is off after a reset).
 * max_len caps the length field. On DMR_OK, *used is the bytes taken (pad included); on
 * DMR_E_START, *used is 1; on DMR_E_LEN, DMR_E_PARITY or DMR_E_PARITY_ID, *used skips the
 * whole packet as its length gives it, or 1 for DMR_E_LEN; on DMR_E_SHORT, *used is 0. */
int dmr_parse(const uint8_t *buf, size_t n, bool parity, uint16_t max_len, dmr_pkt_t *out, size_t *used);

/* Walk the fields of a packet the chip sent, by the table's lengths. A variable-length field
 * takes the rest of the packet. Returns 1 with *f filled, 0 at the end, DMR_E_FIELD for an id
 * not in the table or a field running past the end. */
typedef struct
{
    uint8_t id;
    const uint8_t *data;
    uint16_t n;
} dmr_field_t;

int dmr_field_next(const dmr_pkt_t *p, size_t *off, dmr_field_t *f);

/* Is this packet the reply to a request whose last field was sent_id? */
enum
{
    DMR_R_OK = 0,       /* echoed with 00, or a query's answer (*data, *n set) */
    DMR_R_REFUSED = 1,  /* echoed with a non-zero code (*code) */
    DMR_R_ERROR = 2,    /* an ACK with an error code 2-6 (*code) */
    DMR_R_OTHER = 3     /* not a reply to this request: a report */
};

int dmr_reply_check(const dmr_pkt_t *p, uint8_t sent_id, uint8_t *code, const uint8_t **data, uint16_t *n);

/* The reply time-out for a request whose last field is id: the table's, or 40 ms. */
uint16_t dmr_reply_ms(uint8_t id);

/* Field data helpers. */
void dmr_put_id24(uint8_t out[3], uint32_t id);
uint32_t dmr_get_id24(const uint8_t in[3]);
/* An 8-digit id in BCD, most significant digit first, as DMR_GROUP_ID and the BCD id fields
 * carry it. Returns false when id has more than 8 digits. */
bool dmr_put_bcd8(uint8_t out[4], uint32_t id);

#endif
