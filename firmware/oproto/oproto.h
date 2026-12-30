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
#define OPROTO_MINOR            6u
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
    OP_PTT = 0x30, OP_PTT_STATE = 0x31, OP_KEY = 0x32, OP_KEY_DONE = 0x33,
    OP_TX_STATE = 0x34,                 /* power-limit: our TX state while keyed, on the METERS stream */
    OP_SPECTRUM = 0x40,
    OP_TEXT = 0x50, OP_TEXT_SEND = 0x51, OP_TEXT_STATE = 0x52, OP_TEXT_STATE_GET = 0x53,
    OP_MEM_GET = 0x60, OP_MEM = 0x61, OP_MEM_SET = 0x62,
    OP_CHAN_INFO_GET = 0x63, OP_CHAN_INFO = 0x64, OP_CHAN_READ = 0x65, OP_CHAN = 0x66, OP_CHAN_END = 0x67,
    OP_CHAN_SET = 0x6C,
    OP_LOG_GET = 0x68, OP_LOG_REC = 0x69, OP_LOG_END = 0x6A, OP_LOG_ADD = 0x6B,
    OP_AUDIO = 0x70,
    OP_MENU_READ = 0x80, OP_MENU_ITEM = 0x81, OP_MENU_END = 0x82, OP_SET_GET = 0x83, OP_SETTING = 0x84,
    OP_SET_STEP = 0x85, OP_SET_VALUE = 0x86, OP_SET_DESC = 0x87, OP_SET_DESC_R = 0x88, OP_SET_TEXT = 0x89,
    OP_FT8_LIST = 0x90, OP_FT8_CTL = 0x91, OP_FT8_STATE = 0x92, OP_FT8_CLOCK = 0x93,
    OP_DECODE = 0x94,
    OP_FT8_STATION = 0x95, OP_FT8_SEND = 0x96, OP_FT8_TX = 0x97,
    OP_PACKET = 0x98,
    OP_GPS = 0x99,
    OP_JS8_LIST = 0x9A, OP_JS8_MSG = 0x9B, OP_JS8_TABLE = 0x9C, OP_JS8_CTL = 0x9D, OP_JS8_SEND = 0x9E, OP_JS8_TX = 0x9F,
    OP_KEY_LIST = 0xA0, OP_KEY_SET = 0xA1, OP_KEY_CLEAR = 0xA2,
    OP_VFO_CTL = 0xA3,   /* ctl-vfo */
    OP_CRYPT_STATE = 0xA5,
    OP_HOP_STATE = 0xA4,
    OP_TIME_SET = 0xA6,
    OP_TUNER_MEM = 0xA7, OP_TUNER_MEM_CLEAR = 0xAF,   /* tuner-link-mem */
    OP_TUNER_STATE = 0xA8,
    OP_NOISE_STATE = 0xA9,
    OP_SCAN_CTL = 0xD8, OP_SCAN_STATE = 0xD9,   /* ctl-scan */
    OP_SAT_LIST = 0xAA, OP_SAT_SET = 0xAB, OP_SAT_CLEAR = 0xAC, OP_SAT_CTL = 0xAD, OP_SAT_STATE = 0xAE,
    OP_SSTV_ROW = 0xB0, OP_SSTV_SEND = 0xB1, OP_SSTV_PUT = 0xB2, OP_SSTV_TX = 0xB3,
    OP_WEFAX_LINE = 0xB4, OP_WEFAX_STATE = 0xB5,
    OP_FW_UPDATE = 0xB6, OP_FW_UPDATE_STATE = 0xB7,
    OP_UPDATE_BEGIN = 0xB8, OP_UPDATE_STATE = 0xB9, OP_UPDATE_CHUNK = 0xBA, OP_UPDATE_ACK = 0xBB,
    OP_UPDATE_END = 0xBC, OP_FLASH_READ = 0xBD, OP_FLASH_DATA = 0xBE, OP_UPDATE_GET = 0xBF,
    OP_TUNER_CTL = 0xD7,   /* ctl-tune */
    OP_WSPR_CTL = 0xDA, OP_WSPR_STATE = 0xDB,   /* wspr-send-3 */
    OP_IQ = 0xDC,          /* fall-hd: the receiver's I/Q, stream 7 (opiq.h) */
    OP_SWEEP = 0xDD,       /* sweep-app: the SWR sweep */
    OP_DIAG_GET = 0xD0, OP_DIAG = 0xD1, OP_RESTART = 0xD2,   /* diag-link: 0xC0-0xCE are taken by open branches */
    OP_PEEK = 0xD3, OP_PEEK_DATA = 0xD4,   /* dev-peek: development builds only (PMR171_DEV_PEEK); ERROR 1 from any other */
    OP_SCREEN_GET = 0xD5, OP_SCREEN_DATA = 0xD6,   /* screen-usb: as PEEK, development builds only */
    OP_RELAY_TRY = 0xDE,   /* coil-check: as PEEK, development builds only; 12 bytes both ways (devpeek/relaytry.h) */
};

/* diag-link (1.6). The first capability word is full, so a second one follows HELLO_ACK's release name.
   DIAG_GET (0xD0) u8 section, u8 arg (the sector, 0-15, in section 3; else 0): reads only, no control, answered while
   keyed but for section 3. DIAG (0xD1) u8 section, u8 arg, then u32 words (sections 0-2; a newer radio adds words at
   the end) or the sector's SHA-256 (32 bytes), never its bytes. RESTART (0xD2, control, oproto_link_near) u8 how; the radio's
   answer is the same type, then it restarts unless how is OPROTO_RESTART_NOT_SAVED. */
#define OPROTO_CAP2_DIAG        (1u << 0)
#define OPROTO_CAP2_STORE       (1u << 4)   /* store-next-7: sectors 12-13 hold the new store, open or not (chs2_there): ask before an older build */
/* dev-peek. PEEK (0xD3, no control, the USB cable only) 1-32 spans of u32 address, u16 bytes; PEEK_DATA (0xD4) the same
   six bytes, then the span's data, for each. Refused whole, with firmware/devpeek's reason: ERROR 3. No code here
   without PMR171_DEV_PEEK. */
#define OPROTO_CAP2_PEEK        (1u << 1)
#define OPROTO_PEEK_SPAN        6u
/* screen-usb. SCREEN_GET (0xD5, no control, the USB cable only) u16 x, y, w, h: at most 8 rows, and what one answer
   holds. SCREEN_DATA (0xD6) the same four, u16 the draws counted on those rows' strips of 8, then w*h pixels read from
   the panel, RGB565, u16 LE each. Refused with firmware/devpeek/scrread.h's reason: ERROR 3 or 7. */
#define OPROTO_CAP2_SCREEN      (1u << 2)
#define OPROTO_SCREEN_HEAD      10u
#define OPROTO_PEEK_SPANS       32u
#define OPROTO_DIAG_MAX         1020u
enum { OPROTO_DIAG_START = 0, OPROTO_DIAG_KEYUP = 1, OPROTO_DIAG_STORE = 2, OPROTO_DIAG_SECTOR = 3 };
enum { OPROTO_RESTART_SAVE = 0, OPROTO_RESTART_UNSAVED = 1, OPROTO_RESTART_NOT_SAVED = 2 };   /* 2: only from the radio, the save failed: no restart */

/* Satellites (1.3, cap bit 25), the sets held in RAM only. SAT_LIST (0xAA) asks (empty) or gives u8 n, then per
   slot u8 present, u32 catalogue number, u32 epoch (Unix s), u8 name_len, name. SAT_SET (0xAB, control) u8 slot,
   u8 name_len (1-24), name, line 1 and line 2 (69 bytes each, no line end): answered with SAT_LIST, or ERROR 3 with
   the core's reason as detail (firmware/sat/sat.h's sat_err negated). SAT_CLEAR (0xAC, control) u8 slot or
   OPROTO_SAT_ALL. SAT_CTL (0xAD, control but a stop) u8 action (0 stop, 1 track), u8 slot, u32 downlink Hz,
   u32 uplink Hz (0 none), u8 pos (0 none, 1 given), s32 lat 1e-7 deg, s32 lon 1e-7 deg, s32 height dm.
   SAT_STATE (0xAE) every 250 ms while tracking, on each change of satellite or state, after HELLO and on taking
   control: u8 state, u8 slot, u8 time source, u8 position source, u16 az 0.1 deg, s16 el 0.1 deg, s32 range
   rate mm/s (positive moving away), s32 receive and s32 transmit corrections Hz, u32 downlink and uplink Hz,
   u32 next pass rise, peak and set (Unix s, 0 none), u8 its peak elevation deg */
#define OPROTO_CAP_SAT          (1u << 25)
/* SSTV (cap bit 26): SSTV_ROW (0xB0, radio) a received row's part as it completes: u8 picture (counts up),
   u8 mode (0 Martin M1, 1 Scottie S1, 2 Robot 36, 3 PD120), u16 row, u16 x0, then RGB565 pixels, u16 LE each,
   1 to OPROTO_SSTV_PART. SSTV_PUT (0xB2, control) the same, a row to send (picture 0). SSTV_SEND (0xB1, control
   but a stop) u8 action (0 stop, 1 arm), u8 mode. SSTV_TX (0xB3, radio) u8 state, u8 mode, u16 want (the
   first row the radio lacks), u16 row (the next on air), u16 late (rows sent twice: the app's came late). */
#define OPROTO_CAP_SSTV         (1u << 26)
#define OPROTO_SSTV_MODES       4u
#define OPROTO_SSTV_PART        160u    /* pixels a message at most: 320 B */
#define OPROTO_SSTV_W           640u
#define OPROTO_SSTV_ROWS        496u
enum { OPROTO_SSTV_IDLE = 0, OPROTO_SSTV_ARMED = 1, OPROTO_SSTV_SENDING = 2, OPROTO_SSTV_DONE = 3, OPROTO_SSTV_STOPPED = 4 };
/* WeFax (cap bit 27), receive only. WEFAX_LINE (0xB4, radio) a received line's part as it completes: u8 picture
   (counts up), u16 line, u16 width (1809 at IOC 576, 905 at 288), u16 x0 (even), then grey 4 bits a pixel, two a
   byte, the first in the high nibble (0 black, 15 white): n = min(2 x bytes, width - x0) pixels, 1 to
   OPROTO_WEFAX_PART. WEFAX_STATE (0xB5, radio) u8 state, u16 lpm, u16 IOC, s16 tuning offset 0.1 Hz, u16 lines in */
#define OPROTO_CAP_WEFAX        (1u << 27)
#define OPROTO_WEFAX_PART       640u    /* pixels a message at most: 320 B */
#define OPROTO_WEFAX_W          1809u
enum { OPROTO_WEFAX_WAITING = 0, OPROTO_WEFAX_PHASING = 1, OPROTO_WEFAX_RECEIVING = 2, OPROTO_WEFAX_STOPPED = 3 };
/* Serial update (cap bit 28, 1.5; docs/serial-update.md §4, docs/protocol.md §3). Offsets count from 0x08020000
   (sector 1); sectors 1-11 end at OPROTO_UPD_END. Each payload has an exact length: a short or long one is ERROR 2.
   oproto_link decodes them and checks control; the app's glue answers them (pmr171_oproto_glue.c). */
#define OPROTO_CAP_UPDATE       (1u << 28)
#define OPROTO_UPD_BASE         0x08020000u
#define OPROTO_UPD_END          0x00160000u   /* 1,441,792 bytes: the end of sector 11 (layout-11) */
#define OPROTO_UPD_ALIGN        32u           /* a flash word */
#define OPROTO_UPD_CHUNK_MIN    32u
#define OPROTO_UPD_CHUNK_MAX    992u          /* a 1008-byte frame */
#define OPROTO_UPD_READ_MAX     (OPROTO_PAYLOAD_MAX - 4u)
#define OPROTO_UPD_BEGIN_LEN    72u
#define OPROTO_UPD_BEGIN_STOCK_LEN 73u        /* with the flags byte, sent only when a flag is set */
#define OPROTO_UPD_FLAG_STOCK   0x01u         /* UPDATE_BEGIN's flags: the maker's firmware, a known file */
#define OPROTO_UPD_FLAG_ERASE   0x02u         /* only with the stock flag: OpenPMR's channels, settings and keys erased too */
#define OPROTO_UPD_STOCK_END    0x00160000u   /* 1,441,792 bytes: the end of sector 11, stock mode's ceiling */
#define OPROTO_UPD_STATE_LEN    46u
enum { OPROTO_UPD_IDLE = 0, OPROTO_UPD_CONFIRM = 1, OPROTO_UPD_REFUSED = 2, OPROTO_UPD_ERASING = 3, OPROTO_UPD_RECEIVING = 4,
       OPROTO_UPD_CHECKING = 5, OPROTO_UPD_VECTORS = 6, OPROTO_UPD_DONE = 7, OPROTO_UPD_FAILED = 8, OPROTO_UPD_WAITING = 9 };
/* reasons: fu_why's codes (0-3), then the update's own */
enum { OPROTO_UPD_WHY_NONE = 0, OPROTO_UPD_WHY_TX = 1, OPROTO_UPD_WHY_TX_REQ = 2, OPROTO_UPD_WHY_BATTERY = 3,
       OPROTO_UPD_WHY_FLOOR = 4, OPROTO_UPD_WHY_MODEL = 5, OPROTO_UPD_WHY_IMAGE = 6, OPROTO_UPD_WHY_FLASH = 7, OPROTO_UPD_WHY_SHA = 8,
       OPROTO_UPD_WHY_NOT_SAVED = 9, OPROTO_UPD_WHY_STOCK = 10 };
enum { OPROTO_UPD_ACK_OK = 0, OPROTO_UPD_ACK_CRC = 1, OPROTO_UPD_ACK_ORDER = 2, OPROTO_UPD_ACK_FLASH = 3 };
#define OPROTO_SAT_SLOTS        16u
#define OPROTO_SAT_ALL          0xFFu
#define OPROTO_SAT_NAME_MAX     24u
#define OPROTO_SAT_LINE         69u
#define OPROTO_SAT_CTL_LEN      23u
#define OPROTO_SAT_STATE_LEN    41u
enum oproto_sat_state { OPROTO_SAT_OFF = 0, OPROTO_SAT_TRACK = 1, OPROTO_SAT_HELD = 2, OPROTO_SAT_NO_TIME = 3,
                        OPROTO_SAT_NO_POS = 4, OPROTO_SAT_EMPTY = 5, OPROTO_SAT_DECAYED = 6, OPROTO_SAT_BAD_FREQ = 7 };
#define OPROTO_SAT_STATE_MAX    7u
enum oproto_sat_src { OPROTO_SAT_SRC_NONE = 0, OPROTO_SAT_SRC_GPS = 1, OPROTO_SAT_SRC_APP = 2 };

/* The tuner memory (tuner-link-mem, cap bit 23). TUNER_MEM (0xA7) asks (empty) or gives u8 n (24), then per slot
   u8 flags (OPROTO_TUNER_MEM_*), u8 band (0-11), u8 side, u8 inductor bits, u8 capacitor bits, u32 Hz (0 carried
   over: anywhere on its band), u16 SWR x100 it was stored at; an empty slot all 0. TUNER_MEM_CLEAR (0xAF, control)
   u8 slot (0-23) or OPROTO_TUNER_MEM_ALL: answered with TUNER_MEM, or ERROR 7 with the reason as detail
   (OPROTO_TUNER_CLR_*; tuner.h's TUN_CLR_*) */
#define OPROTO_TUNER_MEM_SLOTS  24u
#define OPROTO_TUNER_MEM_ALL    0xFFu
#define OPROTO_TUNER_MEM_ROW    11u
#define OPROTO_TUNER_MEM_STORED 0x01u
#define OPROTO_TUNER_MEM_CARRIED 0x02u
#define OPROTO_TUNER_CLR_TX     1u
#define OPROTO_TUNER_CLR_TUNING 2u
#define OPROTO_TUNER_CLR_NONE   3u
struct oproto_tuner_slot { uint8_t flags, band, side, l_mask, c_mask; uint32_t hz; uint16_t swr_x100; };
enum oproto_err {
    OPE_OK = 0, OPE_UNKNOWN_TYPE = 1, OPE_BAD_LENGTH = 2, OPE_BAD_VALUE = 3, OPE_LISTEN_ONLY = 4,
    OPE_HELLO_FIRST = 5, OPE_VERSION = 6, OPE_BUSY = 7, OPE_WRONG_SIDE = 8, OPE_TX_REFUSED = 9, OPE_NOT_STORED = 10,
    OPE_RX_ONLY = 14,
    OPE_LINK_REFUSED = 15,
    OPE_WHY_CAT_KEYED = 1,              /* ERROR 7's detail to a HELLO: a CAT program transmits over this port (cat-unkey-3) */
    OPE_TOO_BIG = 17,                   /* the stream's messages pass the client's max payload (rxaudio-followups) */
};
/* ERROR details: 15 about RESTART, not from a client near the radio (oproto_link_near); 7 about DIAG_GET, the sector was written */
enum { OPROTO_WHY_NOT_NEAR = 1, OPROTO_WHY_SECTOR_WRITTEN = 1, OPROTO_WHY_NOT_USB = 2 };   /* 15 about PEEK: not the USB cable */

enum oproto_access { OPA_LISTEN = 0, OPA_WAITING = 1, OPA_CONTROL = 2 };
enum oproto_ptt_reason { OPP_OK = 0, OPP_TX_CHECK = 1, OPP_LISTEN_ONLY = 2, OPP_LAPSED = 3,
                         OPP_OTHER_SOURCE = 4, OPP_LINK_CLOSED = 5, OPP_OPERATOR = 6 };
enum oproto_link_kind { OPL_USB = 0, OPL_BT = 1, OPL_LAN = 2 };
/* Somebody is near the radio: its own USB cable or Bluetooth, never a network link. The one rule for an action that can
 * leave the radio needing hands (RESTART today). It knows the link, not who is behind it: what relays frames for
 * somebody else (the app's hub, #269's RELAY) refuses theirs itself. */
bool oproto_link_near(uint8_t kind);
enum oproto_stream { OPS_STATE = 1, OPS_METERS = 2, OPS_SPECTRUM = 3, OPS_TEXT = 4, OPS_AUDIO = 5, OPS_GPS = 6, OPS_IQ = 7,
    OPS_END };                          /* stays last: one past the last stream, what SUBSCRIBE and each port's list go by */

#define OPROTO_MODE_MAX         7u
#define OPROTO_SET_RX           0x01u
#define OPROTO_SET_TX           0x02u
#define OPROTO_SET_MODE         0x04u
#define OPROTO_SET_FILTER       0x08u
#define OPROTO_SET_POWER        0x10u
#define OPROTO_SET_STEP         0x20u   /* 1.6 (power-steps): u8 power step 1-25 */
#define OPROTO_SET_BY           0x40u   /* app-hand (OPROTO_CAP2_HAND): u8 enum oproto_by, who sets the frequency and mode; left out: a program */
#define OPROTO_SET_ALL          0x7Fu
/* a program: a side it set stays over its own band changes; a key or a typed frequency, and the dial: as the radio's own */
enum oproto_by { OPROTO_BY_PROGRAM = 0, OPROTO_BY_KEY = 1, OPROTO_BY_DIAL = 2, OPROTO_BY_MAX = 2 };

/* Channels (1.1, capability bit 9): CHAN and CHAN_SET carry u16 index, then tags: u8 tag, u8 length, value. */
#define OPROTO_CAP_CHANNELS     (1u << 9)
enum oproto_tag {
    OPT_RX_HZ = 0x01, OPT_TX_HZ = 0x02, OPT_MODE = 0x03, OPT_RX_TONE = 0x04, OPT_TX_TONE = 0x05,
    OPT_RX_DCS = 0x06, OPT_TX_DCS = 0x07, OPT_NAME = 0x08, OPT_POWER = 0x09, OPT_STEP_HZ = 0x0A,
    OPT_OFFSET_HZ = 0x0B, OPT_FLAGS = 0x0C,
    OPT_POWER_STEP = 0x0D,              /* 1.6 (chan-steps): u8 power step, 0 as the VFO, 1-25 */
    OPT_WATTS = 0x0E,                   /* watts-app: u16 power in 0.1 W, 0 while the channel's power is a step */
    OPT_DMR_OWN = 0x10, OPT_DMR_CALL = 0x11, OPT_DMR_TYPE = 0x12, OPT_DMR_CC = 0x13, OPT_DMR_SLOT = 0x14,
    OPT_RAW = 0x7F,                     /* the model's record, the bytes the named tags carry zeroed */
};
#define OPROTO_TAG_BIT(t)       ((t) == OPT_RAW ? 0x80000000u : (1u << (t)))
#define OPROTO_CHAN_NAME_MAX    32u
#define OPROTO_CHAN_MODE_MAX    10u     /* the eight modes, then 8 wide FM, 9 DMR, 10 packet */
#define OPROTO_CF_SKIP          0x01u   /* FLAGS: skipped in scans */
#define OPROTO_CF_TX_OFF        0x02u   /* FLAGS: receive only */
#define OPROTO_DCS_INVERT       0x8000u /* DCS: the code's octal value in bits 0-8, bit 15 inverted */
#define OPROTO_CHAN_RANGES      4u
#define OPROTO_CHAN_POWERS      8u
#define OPROTO_CHAN_STEP_MAX    30u     /* POWER_STEP: 0 as the VFO, 1-30 (steps-30-fix: was 1-25) */
#define OPROTO_TONES            55u
#define OPROTO_DCS_CODES        104u
extern const uint16_t oproto_tones[OPROTO_TONES];     /* 0.1 Hz; CHAN_INFO's tone bitmap indexes it */
extern const uint16_t oproto_dcs[OPROTO_DCS_CODES];   /* octal values; CHAN_INFO's DCS bitmap indexes it */
struct oproto_chan_info {
    uint16_t count; uint8_t name_len, raw_len; uint32_t fields;   /* fields: OPROTO_TAG_BIT of each tag */
    uint8_t tones[7], dcs[13];                                     /* bit i: table entry i */
    uint8_t n_ranges; struct { uint32_t lo_hz, hi_hz; } range[OPROTO_CHAN_RANGES];
    uint8_t n_power; uint16_t power_dw[OPROTO_CHAN_POWERS];
};
/* One channel's tags, parsed. have: OPROTO_TAG_BIT of each tag present. Name and raw point into the tags. */
struct oproto_chan {
    uint32_t have, rx_hz, tx_hz, step_hz, dmr_own, dmr_call;
    int32_t offset_hz;
    uint16_t rx_tone, tx_tone, rx_dcs, tx_dcs, watts_dw;
    uint8_t mode, power, power_step, flags, dmr_type, dmr_cc, dmr_slot, name_len, raw_len;
    const uint8_t *name, *raw;
};
/* Tags (n bytes) into c: OPE_OK; OPE_BAD_LENGTH when a tag runs past the end or a fixed one has the wrong
 * size; with values set, OPE_BAD_VALUE for a tag twice or a value outside the protocol's range. Unknown tags
 * are skipped. */
int oproto_chan_parse(const uint8_t *p, size_t n, bool values, struct oproto_chan *c);
/* c's tags, in tag order, into p: their length, or -1 when they don't fit. */
int oproto_chan_tags(const struct oproto_chan *c, uint8_t *p, size_t cap);

/* Settings, keys and the text queue (1.1, settings-proto). */
#define OPROTO_CAP_SETTINGS     (1u << 10)  /* MENU_READ, SET_GET, SET_STEP, SET_VALUE, SETTING pushes */
#define OPROTO_CAP_KEYS         (1u << 11)  /* KEY */
#define OPROTO_CAP_TEXT         (1u << 4)   /* TEXT pushes on stream 4: the CW, RTTY and PSK decoders' text */
#define OPROTO_CAP_TEXT_STATE   (1u << 12)  /* TEXT_STATE, TEXT_SEND's clear flag */
#define OPROTO_CAP_FT8          (1u << 13)  /* FT8_CTL, FT8_CLOCK, FT8_STATE, FT8_LIST pushes (1.2) */
#define OPROTO_LABEL_MAX        32u         /* a menu label or a setting's value text */
enum oproto_menu_kind { OPMK_GROUP = 0, OPMK_LIST = 1, OPMK_NUMBER = 2, OPMK_ONOFF = 3, OPMK_INFO = 4, OPMK_ACTION = 5, OPMK_TEXT = 6 };
#define OPROTO_MENU_KIND_MAX    6u
#define OPROTO_CAP_CHS2         (1u << 30)  /* store-v3-2: the store is CHS2 (chs2_in_use); an image past sector 9 only to a radio with it */
#define OPROTO_CAP_UPD11        (1u << 31)  /* layout-11-2: the writer and FLASH_READ take sectors 1-11; an image past sector 9 only to a radio with it */
#define OPROTO_CAP_SETTAB       (1u << 29)  /* the settings table: ids stable, MENU_READ starts with it; SET_DESC, SET_TEXT */
#define OPROTO_UNIT_MAX         8u          /* SET_DESC_R: a unit */
#define OPROTO_MF_ON            0x01u   /* MENU_ITEM flags: the menu shows it now */
#define OPROTO_MF_TX            0x02u   /* TX-related: changes need control and stay behind the TX check */
#define OPROTO_MF_RESTART       0x04u   /* takes effect after a restart */
#define OPROTO_MF_HIDDEN        0x08u   /* hidden now: its show-when is false */
#define OPROTO_SF_NUMBER        0x01u   /* SETTING flags: value, min and max hold */
#define OPROTO_SF_PUSHED        0x02u   /* sent because it changed on the radio */
#define OPROTO_SF_ASK           0x04u   /* an action row asks: a second SET_STEP +1 within 15 s runs it (link-fix) */
enum oproto_key_action { OPKA_PRESS = 0, OPKA_HOLD = 1, OPKA_RELEASE = 2, OPKA_TURN = 3 };
enum oproto_key {                       /* the key map's names (firmware/keys/keys_map.c) */
    OPKEY_0 = 0x00,                     /* the digits, OPKEY_0 + d */
    OPKEY_MODE = 0x10, OPKEY_BAND = 0x11, OPKEY_RF = 0x12, OPKEY_BW = 0x13, OPKEY_AF = 0x14, OPKEY_PA = 0x15,
    OPKEY_MENU = 0x16, OPKEY_UP = 0x17, OPKEY_DOWN = 0x18, OPKEY_LEFT = 0x19, OPKEY_RIGHT = 0x1A,
    OPKEY_ENCODER = 0x20,               /* the tuning encoder: OPKA_TURN only */
    OPKEY_KNOB = 0x21,                  /* dial-fix-2: the knob press (KEY_KNOB): press, hold, release */
};
#define OPROTO_TS_NOW           0x01u   /* TEXT_SEND flags: send now */
#define OPROTO_TS_CLEAR         0x02u   /* clear the queue first; with no text, cancel the send */
#define OPROTO_SCALE_DBM        0x01u   /* SPECTRUM scale: calibrated dBm (0: dB relative to full scale) */

/* full-power: STATE held: what keeps the power under what is set */
enum { OPROTO_HELD_NO, OPROTO_HELD_HEAT, OPROTO_HELD_LONG, OPROTO_HELD_WATT, OPROTO_HELD_STRAY, OPROTO_HELD_SUPPLY };
#define OPROTO_STATE_ABOUT      0x40u   /* watts-join: STATE flags: the watts given for the TX frequency are a guess, not measured there */

struct oproto_state { uint32_t rx_hz, tx_hz; uint8_t mode, flags; uint16_t filter_hz, power_dw; uint8_t power_step; int16_t rit_hz, xit_hz; uint8_t step_top, step_fm_top;
                      uint16_t drive_dw, top_dw, trip_dw, tune_dw;
                      uint8_t held; int8_t held_c; };   /* full-power: STATE only, sent last when held is not 0: OPROTO_HELD_*, the PA's degrees C when it is the heat */
/* power_step 1.6: 0 none; rit_hz, xit_hz (vfo-keep): STATE only, sent when either is not 0; step_top, step_fm_top
 * (steps-30-fix): STATE only, the highest step the radio offers outside FM and in FM, sent after RIT and XIT
 * when step_top is not 0; 0 from an older radio (a client takes 25) */

/* One message. Text, names, points and samples point into the frame they came from. */
struct oproto_msg {
    uint8_t type;
    union {
        struct { uint8_t major, minor; uint16_t max_payload; uint8_t name_len; const uint8_t *name; } hello;
        struct { uint8_t major, minor; uint16_t max_payload; uint8_t model, variant; uint32_t caps; uint8_t access;
                 uint8_t name_len; const uint8_t *name;
                 uint32_t caps2; } hello_ack;   /* name: the release name (1.3), NULL from an older radio; caps2: 0 from an older radio */
        struct { uint32_t token; uint8_t counts; uint32_t too_big, bad_crc, bad_len, idle_drops; } ping;  /* PING, PONG; counts: PONG's 1.2 tail */
        struct { uint8_t code, about_type, about_seq, detail; } error;
        struct { uint8_t want; } control;
        struct { uint8_t access, reason; } access;
        struct oproto_state state;
        struct { uint8_t mask, by; struct oproto_state v; } state_set;
        struct { int16_t signal_dbm_x10; uint16_t fwd_dw, swr_x100, battery_mv; int16_t pa_temp_x10; } meters;
        struct { uint8_t stream, rate; uint16_t points; } sub;           /* SUBSCRIBE, SUBSCRIBED */
        struct { uint8_t on; } ptt;
        struct { uint8_t on, reason, txcheck; } ptt_state;
        struct { uint8_t band, pins; uint16_t dac1, dac2, factor_x1000, fwd_dw, rev_dw, swr_x100; int16_t pa_temp_x10;
                 uint16_t supply_mv; uint32_t tx_hz; uint8_t mode, watt_limit; } tx_state;   /* 24 bytes */
        struct { uint16_t frame; uint32_t centre_hz, span_hz; int16_t floor_dbm_x10; uint8_t step_x10;
                 uint16_t count; const uint8_t *points; uint8_t scale; } spectrum;   /* scale: sent when not 0 */
        struct { uint8_t source, flags; uint16_t len; const uint8_t *text; } text;   /* TEXT, TEXT_SEND */
        struct { uint16_t index; } mem_get;
        struct { uint16_t index; uint8_t flags; uint32_t rx_hz, tx_hz; uint8_t mode; uint16_t tone_dhz;
                 uint8_t name_len; const uint8_t *name; } mem;           /* MEM, MEM_SET */
        struct oproto_chan_info chan_info;
        struct { uint16_t first, count; } chan_read;
        struct { uint16_t index; uint16_t len; const uint8_t *tags; } chan;   /* CHAN, CHAN_SET */
        struct { uint16_t next; } chan_end;
        struct { uint32_t first; uint16_t count; } log_get;
        struct { uint32_t number; uint16_t len; const uint8_t *adif; } log_rec;      /* LOG_REC; LOG_ADD: len, adif */
        struct { uint32_t next; } log_end;
        struct { uint16_t counter; uint8_t format; uint16_t len; const uint8_t *samples; } audio;
        struct { uint16_t counter; uint8_t format; uint32_t centre_hz; uint16_t len; const uint8_t *body; } iq;   /* a flags byte, 0, after format */
        struct { uint16_t first, count; } menu_read;
        struct { uint16_t item, parent; uint8_t kind, flags, label_len; const uint8_t *label; } menu_item;
        struct { uint16_t next; } menu_end;
        struct { uint16_t item; } set_get;
        struct { uint16_t item; uint8_t flags; int32_t value, min, max; uint8_t text_len; const uint8_t *text; } setting;
        struct { uint16_t item; int8_t steps; } set_step;
        struct { uint16_t item; int32_t value; } set_value;
        struct { uint16_t item, from; } set_desc;
        struct { uint16_t item, from, count, names_len; int32_t step; uint8_t unit_len, help_len;
                 const uint8_t *unit, *help, *names; } set_desc_r;      /* names: a length byte and its text, each */
        struct { uint16_t item; uint8_t text_len; const uint8_t *text; } set_text;
        struct { uint8_t key, action; int8_t steps; } key;              /* KEY; KEY_DONE: key, action */
        struct { uint8_t target, wpm; uint16_t queued, room; uint8_t has_stops, stops; } text_state;   /* TEXT_STATE; _GET: target */
        struct { uint16_t slot; uint8_t mode, flags, n; uint16_t len; const uint8_t *lines; } ft8_list;   /* FT8_LIST */
        struct { uint8_t mode, clock; uint32_t utc_ms, slice_cycles; } ft8;   /* FT8_STATE; FT8_CTL: mode; FT8_CLOCK: utc_ms */
        struct { uint16_t len; const uint8_t *text; } ft8_station;   /* FT8_STATION: the callsign, a space, the grid */
        struct { uint8_t action, parity; uint16_t hz, len; const uint8_t *text; } ft8_send;   /* FT8_SEND */
        struct { uint8_t run, step, stop, parity; uint16_t hz, wd_s, len; const uint8_t *text; } ft8_tx;   /* FT8_TX */
        struct { uint8_t decoder, kind; uint16_t len; const uint8_t *rest; } decode;   /* DECODE */
        struct { uint8_t port, flags; uint16_t len; const uint8_t *frame; } packet;   /* PACKET */
        struct { uint8_t fix, flags, sats; int32_t lat_e7, lon_e7, alt_dm; uint16_t speed_dkmh, course_dd, year;
                 uint8_t month, day; uint32_t utc_ms; uint16_t len; const uint8_t *grid; } gps;   /* GPS */
        /* JS8_LIST uses ft8_list, its mode the submode (0-3) and each line's kind the frame bits */
        struct { uint8_t sub, flags; int8_t snr; uint16_t hz, slot; uint8_t cmd; int16_t num;
                 uint8_t nfrom, nto, ngrid; const uint8_t *from, *to, *grid; uint16_t len; const uint8_t *text; } js8_msg;   /* JS8_MSG */
        struct { uint8_t table, flags, n; bool ask; uint16_t len; const uint8_t *rows; } js8_table;   /* JS8_TABLE (ask: a client's) */
        struct { uint8_t mode; int16_t offset_ms; } js8_ctl;   /* JS8_CTL */
        struct { bool ask; uint8_t n; struct { uint8_t present, net_len; uint16_t id; const uint8_t *net; } slot[4]; } key_list;   /* KEY_LIST (ask: a client's) */
        struct { uint8_t slot, net_len; const uint8_t *net, *master; } key_set;   /* KEY_SET: master 32 bytes */
        struct { uint8_t slot; } key_clear;   /* KEY_CLEAR */
        struct { uint8_t on, slot; uint16_t id; uint8_t last; uint16_t last_id; uint8_t last_own; uint32_t bad_tags, replays; } crypt_state;   /* CRYPT_STATE */
        struct { uint8_t action; uint16_t value, len; const uint8_t *text; } js8_send;   /* JS8_SEND */
        struct { uint8_t run, frame, frames, stop, flags; uint16_t hz, wd_s, len; const uint8_t *text; } js8_tx;   /* JS8_TX */
        struct { uint8_t on, rate; uint16_t n; uint8_t time, synced; uint64_t slot; uint32_t refused; } hop_state;   /* HOP_STATE */
        struct { uint64_t utc_ms; uint16_t rtt_ms; } time_set;   /* TIME_SET */
        struct { uint8_t answer, why; } fw_update;   /* FW_UPDATE_STATE (fwupdate.h fu_answer, fu_why) */
        struct { uint8_t state, band; uint16_t swr_x100, readings; uint8_t end; } tuner_state;   /* TUNER_STATE */
        struct { uint8_t action; } tuner_ctl;   /* TUNER_CTL */
        struct { uint8_t flags, nr_type; uint32_t nb_pulses; uint16_t notch_hz, notch_bw_hz; } noise_state;   /* NOISE_STATE */
        struct { uint8_t action, kind, dir; } scan_ctl;   /* SCAN_CTL */
        struct { uint8_t state, kind, stop, flags; uint16_t mem; uint32_t hz; } scan_state;   /* SCAN_STATE */
        struct { uint8_t action, every, hours; uint16_t dw, tone; } wspr_ctl;   /* WSPR_CTL */
        struct { uint8_t run, flags, every, hours, stop; uint16_t dw, gives_dw, last_dw, last_swr, tone, air_hz, sent, next_s;
                 uint32_t end_s; uint16_t len; const uint8_t *text; } wspr_state;   /* WSPR_STATE */
        struct { uint8_t op, run, end, flags, id, watts; uint16_t done, total, first; uint32_t lo_hz, hi_hz;
                 uint16_t len; const uint8_t *data; } sweep;   /* SWEEP: data is STATE's text or POINTS' rows */
        struct { bool ask; uint8_t n; struct { uint8_t present, name_len; uint32_t cat, epoch_s; const uint8_t *name; } slot[OPROTO_SAT_SLOTS]; } sat_list;   /* SAT_LIST (ask: a client's) */
        struct { uint8_t slot, name_len; const uint8_t *name, *l1, *l2; } sat_set;   /* SAT_SET: l1, l2 69 bytes each */
        struct { uint8_t slot; } sat_clear;   /* SAT_CLEAR */
        struct { bool ask; uint8_t n; struct oproto_tuner_slot slot[OPROTO_TUNER_MEM_SLOTS]; } tuner_mem;   /* TUNER_MEM (ask: a client's) */
        struct { uint8_t slot; } tuner_mem_clear;   /* TUNER_MEM_CLEAR */
        struct { uint8_t action, slot, pos; uint32_t down_hz, up_hz; int32_t lat_e7, lon_e7, alt_dm; } sat_ctl;   /* SAT_CTL */
        struct { uint8_t action; int16_t value; } vfo_ctl;   /* VFO_CTL (ctl-vfo) */
        struct { uint8_t state, slot, time_src, pos_src; uint16_t az_x10; int16_t el_x10; int32_t rate_mms, rx_hz, tx_hz;
                 uint32_t down_hz, up_hz, rise_s, peak_s, set_s; uint8_t peak_el; } sat_state;   /* SAT_STATE */
        struct { uint8_t pic, mode; uint16_t row, x0, n; const uint8_t *px; } sstv_row;   /* SSTV_ROW, SSTV_PUT: n pixels, 2n bytes */
        struct { uint8_t action, mode; } sstv_send;                                       /* SSTV_SEND */
        struct { uint8_t state, mode; uint16_t want, row, late; } sstv_tx;                /* SSTV_TX */
        struct { uint8_t pic; uint16_t line, width, x0, n; const uint8_t *px; } wefax_line;   /* WEFAX_LINE: n pixels, (n + 1) / 2 bytes */
        struct { uint8_t state; uint16_t lpm, ioc; int16_t offset_dhz; uint16_t lines; } wefax_state;   /* WEFAX_STATE */
        struct { uint32_t size; uint8_t sha256[32], model, variant; uint16_t chunk; uint8_t first[32], flags; } upd_begin;   /* UPDATE_BEGIN */
        struct { uint8_t state, reason; uint32_t next, size; uint8_t sha256[32], erased, to_erase; uint16_t held; } upd_state;   /* UPDATE_STATE */
        struct { uint32_t offset, crc; uint16_t len; const uint8_t *data; } upd_chunk;   /* UPDATE_CHUNK: len bytes */
        struct { uint32_t next; uint8_t status; } upd_ack;                              /* UPDATE_ACK */
        struct { uint32_t offset; uint16_t len; } flash_read;                           /* FLASH_READ */
        struct { uint32_t offset; uint16_t len; const uint8_t *data; } flash_data;      /* FLASH_DATA: len bytes */
        struct { bool has_size; uint32_t size; } upd_get;                               /* UPDATE_GET: the size optional */
        struct { uint8_t section, arg; uint16_t len; const uint8_t *data; } diag;       /* DIAG_GET; DIAG: len bytes */
        struct { uint8_t how; } restart;                                                /* RESTART: OPROTO_RESTART_* */
        struct { uint16_t len; const uint8_t *data; } peek;                             /* PEEK, PEEK_DATA: the payload */
        struct { uint16_t x, y, w, h, draws, len; const uint8_t *px; } screen;          /* SCREEN_GET; SCREEN_DATA: len bytes */
    } u;
};

/* FT8 and FT4 (1.2): FT8_LIST carries one slot's decodes, in parts when they don't fit
 * one frame (flags bit 0 on the last); each line is s8 SNR, s16 dt in 10 ms, u16 Hz, u8 kind
 * (firmware/ft8 enum fx_kind), u8 n, text[n] */
enum oproto_ft8_mode { OPROTO_FT8_OFF = 0, OPROTO_FT8_FT8 = 1, OPROTO_FT8_FT4 = 2, OPROTO_FT8_OLIVIA = 8 };   /* 8: Olivia or Contestia */
enum oproto_ft8_clock { OPROTO_FT8_CLOCK_LOCAL = 0, OPROTO_FT8_CLOCK_RTC = 1, OPROTO_FT8_CLOCK_LINK = 2, OPROTO_FT8_CLOCK_GPS = 3 };
/* DECODE (0x94): NavTex, DSC and Feld Hell receive; the rest of the payload by kind */
enum { OPROTO_DEC_NAVTEX = 1, OPROTO_DEC_DSC = 2, OPROTO_DEC_HELL = 3 };
enum { OPROTO_DEC_TEXT = 0, OPROTO_DEC_MSG_START = 1, OPROTO_DEC_MSG_END = 2, OPROTO_DEC_DSC_CALL = 3, OPROTO_DEC_HELL_COLS = 4 };
#define OPROTO_DEC_DSC_FIELDS   43u     /* after the call's line: 8 bytes, to, from, pos (10 each), utc (4), u8 ninfo */
#define OPROTO_DEC_DSC_INFO     12u
#define OPROTO_DEC_HELL_ROWS    14u
/* OPE_OK, or why DECODE's decoder, kind and rest don't agree */
int oproto_decode_check(uint8_t decoder, uint8_t kind, const uint8_t *rest, size_t len);
/* PACKET (0x98, cap bit 15): u8 port (0 the radio's RF), u8 flags, an AX.25 frame without its FCS */
#define OPROTO_CAP_PACKET       (1u << 15)
#define OPROTO_PACKET_MIN       15u     /* two addresses and the control byte */
#define OPROTO_PACKET_MAX       328u    /* 10 addresses, control, PID, 256 info */
#define OPROTO_PACKET_OWN       0x01u   /* flags: the radio sent it (none yet) */
int oproto_packet_check(uint8_t port, uint8_t flags, size_t len);
#define OPROTO_FT8_LAST         0x01u   /* FT8_LIST flags: the slot's last part */
#define OPROTO_FT8_LINE_HEAD    7u
#define OPROTO_FT8_TEXT_MAX     35u
#define OPROTO_FT8_DAY_MS       86400000u
/* sending (1.3, cap bit 14): FT8_STATION sets and gives the station, FT8_SEND starts a CQ, an answer
 * or one message, or stops; FT8_TX is the sending state (firmware/ft8/fx_run.h's enums) */
#define OPROTO_CAP_FT8_TX       (1u << 14)
/* GPS (cap bit 16): GPS (0x99) once a second while stream 6 (OPS_GPS) is on, and one at once for any
 * SUBSCRIBE to stream 6 (rate 0 asks for one and stops the stream); flags as firmware/gps GPS_F_* */
#define OPROTO_CAP_GPS          (1u << 16)
#define OPROTO_GPS_HEAD         27u
#define OPROTO_GPS_GRID_MAX     8u
/* JS8 receive (cap bit 17): JS8_LIST a slot's frames (FT8_LIST's form, text up to 12), JS8_MSG a joined message,
 * JS8_TABLE the station's tables (a client's 1 byte asks), JS8_CTL the submode and the slot clock's offset */
#define OPROTO_CAP_JS8          (1u << 17)
#define OPROTO_JS8_SUBS         4u      /* 0 Normal, 1 Fast, 2 Turbo, 3 Slow */
#define OPROTO_JS8_FRAME_MAX    12u
#define OPROTO_JS8_CALL_MAX     11u
#define OPROTO_JS8_GRID_MAX     4u
#define OPROTO_JS8_TEXT_MAX     159u
#define OPROTO_JS8_OFFSET_MAX   5000    /* JS8_CTL offset_ms, either way */
#define OPROTO_JS8_ROW_HEAD     10u
#define OPROTO_JS8_NO_CMD       0xFFu
#define OPROTO_JS8_LOST         0x04u   /* JS8_MSG flags: 0x01 heartbeat, 0x02 CQ, 0x04 a frame lost; a row's 0x01 lost */
#define OPROTO_JS8_NUM_SHIFT    4u      /* JS8_MSG flags bits 4-6: a heartbeat's CQ number (0 CQ CQ CQ, 1 CQ DX, 2 CQ QRP, */
#define OPROTO_JS8_NUM_MASK     0x70u   /* 3 CQ CONTEST, 4 CQ FIELD, 5 CQ FD, 6 CQ CQ, 7 CQ) or HB number; the text says it too */
/* JS8 sending (cap bit 18): JS8_SEND sends a message, a heartbeat or a CQ, sets the automatic replies
 * (value: firmware/js8/js8_station.h enum js8_auto bits, 0 off) or stops; JS8_TX the sending state
 * (firmware/js8/js8_run.h's enums, FT8_TX's numbers) */
#define OPROTO_CAP_JS8_TX       (1u << 18)
/* Key slots (cap bit 19, crypt): KEY_LIST (0xA0) asks (empty) or gives u8 n, then per slot u8 present,
 * u16 id, u8 net_len, net; KEY_SET (0xA1, control, USB or Bluetooth only) u8 slot, u8 net_len, net,
 * master[32]; KEY_CLEAR (0xA2, control) u8 slot or OPROTO_KEY_ALL. No message carries a master back. */
#define OPROTO_CAP_CRYPT        (1u << 19)
#define OPROTO_KEY_SLOTS        4u
#define OPROTO_KEY_NET_MAX      12u
#define OPROTO_KEY_ALL          0xFFu
/* CRYPT_STATE (0xA5, crypt cap bit 19) pushed when it changes, after HELLO and on taking control:
   u8 on, u8 slot (0-3), u16 key id, u8 last receive (OPROTO_CRYPT_RX_*: cryptdata.h's kinds),
   u16 its key id, u8 its OWN ID (sealed only), u32 failed tags, u32 replays dropped */
#define OPROTO_STATE_MAX        21u   /* steps-30-fix-4: STATE's longest payload, with the step, RIT and XIT and the step tops */
#define OPROTO_CRYPT_STATE_LEN  16u
#define OPROTO_CRYPT_RX_MAX     6u   /* 0 none, 1 clear, 2 sealed, 3 unknown id, 4 failed tag, 5 replay, 6 clear dropped */
/* Hopping (1.3, cap bit 20): HOP_STATE (0xA4) pushed when it changes, after HELLO and on taking control */
#define OPROTO_CAP_HOP          (1u << 20)
#define OPROTO_HOP_STATE_LEN    18u
#define OPROTO_HOP_CH_MAX       1000u
/* TIME_SET (0xA6, control, cap bit 20): u64 UTC ms, u16 round trip ms; the radio takes UTC + rtt / 2 */
#define OPROTO_TIME_SET_LEN     10u
/* Tuner (cap bit 23): TUNER_STATE (0xA8) pushed when it changes, after HELLO and on taking control.
   state as tuner.h's state byte (0 bypassed, 1 matched, 2 tuning); band 0-11 (160-4 m) or 0xFF none;
   end as tuner.h's tun_result_t (0 running or none ... 16 bad config, 17 bypass within limit, 18 tune power
   not measured, 19 low power, 20 FM on the direct path, txsw_fm_hi_hz): OPROTO_TUNER_END_MAX is TUN_RES_COUNT - 1 (test_tune_glue checks it) */
#define OPROTO_CAP_TUNER        (1u << 23)
#define OPROTO_TUNER_STATE_LEN  7u
#define OPROTO_TUNER_BANDS      12u
#define OPROTO_TUNER_BAND_NONE  0xFFu
#define OPROTO_TUNER_END_MAX    20u
/* ctl-tune (bit 3 of the second capability word): TUNER_CTL (0xD7) u8 action, 0 stop (needs no control: any tune, a
   start not yet taken up too), 1 start (control). The start is the radio's long TUNE press; it is answered with
   TUNER_STATE as it stands, or refused at once with ERROR 7 and an OPROTO_TUNE_BUSY_* detail, or ERROR 9 whose detail
   is PTT_STATE's code for the reason under OPROTO_TUNE_NO, else an OPROTO_TUNE_NO_*. TX lock is asked before all else. */
#define OPROTO_CAP2_TUNE        (1u << 3)
#define OPROTO_CAP2_WATTS       (1u << 5)   /* watts-app: STATE_SET takes watts, STATE ends with drive_dw, top_dw, trip_dw and tune_dw, CHAN has WATTS */
#define OPROTO_TUNER_CTL_LEN    1u
#define OPROTO_TUNE_STOP        0u
#define OPROTO_TUNE_START       1u
#define OPROTO_TUNE_BUSY_SENDING 1u   /* on the air, a key-up asked for on any route, or another's tune */
#define OPROTO_TUNE_BUSY_SWEEP   2u   /* the SWR sweep runs */
#define OPROTO_TUNE_BUSY_SCAN    3u   /* a scan runs */
#define OPROTO_TUNE_BUSY_APPLY   4u   /* a channel, frequency or mode change is not applied yet */
#define OPROTO_TUNE_BUSY_GAP     5u   /* tune-outside-2: under 2 s after the last carrier for an outside tuner */
#define OPROTO_TUNE_BUSY_REST    6u   /* under 30 s after three of them in a row without a match */
#define OPROTO_TUNE_NO           128u
#define OPROTO_TUNE_NO_RELAYS    129u /* the relays' writes failed */
#define OPROTO_TUNE_NO_UNTESTED  130u /* held off: relays untested on this board */
#define OPROTO_TUNE_NO_RANGE     131u /* outside the tuner's range */
#define OPROTO_TUNE_NO_FM_HI     132u /* FM from 28 MHz */
#define OPROTO_TUNE_NO_WATTS     133u /* the tune's step is over the user's Watt protection */
#define OPROTO_TUNE_NO_CFG       134u /* a tuner setting out of range */
#define OPROTO_TUNE_NO_STEP      135u /* tune-outside-2: no step known for that carrier's 7 W on this band */
#define OPROTO_TUNE_NO_COOL      136u /* join-5: the power is held under the tune's step while the PA cools */
/* Noise tools (1.3, cap bit 24): NOISE_STATE (0xA9) pushed when it changes (the pulse count at most once
   a second), after HELLO and on taking control. u8 flags (OPROTO_NOISE_*), u8 NR type (0 spectral, 1 LMS),
   u32 NB pulses since start-up, u16 manual notch Hz, u16 its -3 dB width Hz */
#define OPROTO_CAP_NOISE        (1u << 24)
#define OPROTO_NOISE_STATE_LEN  10u
/* ctl-vfo (cap bit 21): VFO_CTL (0xA3, control) u8 action, s16 value: the radio's own VFO keys over the link.
   0 A/B (the A/B key: the other VFO active), 1 VFO A, 2 VFO B (the A/B key when the other is active), 3 A=B (A/B held:
   the active VFO's frequency and mode into the other), 4 split (value 0 off, 1 on: the SPLIT key's setter), 5 RIT and
   6 XIT (value Hz, -1200 to 1200, to the nearest 20, 0 off: R/X's offsets, as CAT sets them). Answered by STATE as set;
   ERROR 7 while TX is on or asked for, as STATE_SET's frequencies; the value of actions 0-3 is not read */
#define OPROTO_CAP_VFO          (1u << 21)
#define OPROTO_VFO_CTL_LEN      3u
enum { OPROTO_VFO_SWAP = 0, OPROTO_VFO_A = 1, OPROTO_VFO_B = 2, OPROTO_VFO_COPY = 3, OPROTO_VFO_SPLIT = 4,
       OPROTO_VFO_RIT = 5, OPROTO_VFO_XIT = 6, OPROTO_VFO_ACTION_MAX = 6 };
#define OPROTO_VFO_OFFSET_MAX   1200   /* RIT and XIT, Hz: uikeys.h UK_RX_MAX_HZ */
int oproto_vfo_ctl_check(uint8_t action, int16_t value);   /* 0: VFO_CTL's action and value hold */
/* WSPR beacons (wspr-send-3, bit 6 of the second capability word). WSPR_CTL (0xDA, control but a stop) u8 action (0 stop:
   the rest isn't read, 1 start one slot in every, 2 one beacon in the next slot), u8 every (2, 3, 5 or 10; not read by
   action 2), u8 hours (1, 2, 4, 8 or 24), u16 power in 0.1 W (2, 5, 10, 20 or 50), u16 tone (0 a free one, or 1410 to
   1590 Hz). WSPR_STATE (0xDB), pushed on a change: u8 run (enum wsprt_run), u8 flags, u8 every, u8 hours, u8 stop (enum
   wsprt_stop), u16 power set, u16 what it gives here, u16 the last beacon's by the meter (all 0.1 W, 0 not known), u16 its
   SWR x 100, u16 tone set, u16 the tone on the air, u16 beacons sent, u16 seconds to the next one (run 3: left of this
   one), u32 seconds to the schedule's end, text. Never the call sign or grid. */
#define OPROTO_CAP2_WSPR        (1u << 6)
#define OPROTO_CAP2_HELL        (1u << 7)   /* hell-send: TEXT_SEND target 5, Feld Hell */
#define OPROTO_CAP2_HAND        (1u << 8)   /* app-hand: STATE_SET takes OPROTO_SET_BY */
/* sweep-app (bit 10 of the second capability word). SWEEP (0xDD) u8 op, then by op. A client's: OPROTO_SWEEP_STOP (no
   control: any sweep, the radio's own too), START (control; nothing more: the band the radio is on, at the sweep's own
   power), ASK (no control: answered with STATE and the points so far). The radio's: STATE u8 run, u8 end (sws_stop_t),
   u8 flags, u8 id (counts sweeps, so points are told apart), u16 done, u16 total, u32 lo and hi Hz (the first and the last
   point), u8 watts (0 not known, or the lowest step), text (the radio's words); POINTS u8 id, u16 first, then 1 to
   OPROTO_SWEEP_ROWS rows of u32 Hz, u16 SWR x 100 (0 not read, 0xFFFF all of it comes back; 1000 and up: over 10). */
#define OPROTO_CAP2_SWEEP       (1u << 10)
enum { OPROTO_SWEEP_STOP = 0, OPROTO_SWEEP_START = 1, OPROTO_SWEEP_ASK = 2, OPROTO_SWEEP_STATE = 3, OPROTO_SWEEP_POINTS = 4 };
enum { OPROTO_SWEEP_NONE = 0, OPROTO_SWEEP_RUNS = 1, OPROTO_SWEEP_ENDED = 2 };
#define OPROTO_SWEEP_F_LINK     1u          /* a client started it */
#define OPROTO_SWEEP_F_FLAT     2u          /* the curve isn't trusted: the SWR doesn't change (sws_flat) */
#define OPROTO_SWEEP_F_LIVE     4u          /* it repeats until stopped: the radio's own only */
#define OPROTO_SWEEP_F_NOT      8u          /* the text is why a start was refused: nothing began */
#define OPROTO_SWEEP_STATE_LEN  18u         /* with the op, and the text */
#define OPROTO_SWEEP_TEXT_MAX   64u
#define OPROTO_SWEEP_ROW        6u
#define OPROTO_SWEEP_ROWS       32u
#define OPROTO_WSPR_CTL_LEN     7u
#define OPROTO_WSPR_STATE_LEN   25u         /* and the text */
#define OPROTO_WSPR_TEXT_MAX    64u
#define OPROTO_WSPR_STOP        0u
#define OPROTO_WSPR_START       1u
#define OPROTO_WSPR_NEXT        2u
#define OPROTO_WSPR_F_NEXT      0x01u       /* one beacon asked for */
#define OPROTO_WSPR_F_LINK      0x02u       /* an app started it: its leaving ends it */
#define OPROTO_WSPR_F_NOT       0x04u       /* a beacon can't go now: the text says why; without it, why the last one ended */
#define OPROTO_WSPR_NO_TIME     0xFFFFu     /* no next beacon; the end's is 0xFFFFFFFF */
/* Scans (ctl-scan, cap bit 22). SCAN_CTL (0xD8, control but a stop)
   u8 action (0 stop, 1 start, 2 skip), u8 kind (0 as the keys, 1 the band, 2 the channels), u8 dir (0 up, 1 down):
   the radio acts as its own scan keys (chanui_link_scan). SCAN_STATE (0xD9) pushed on a change: u8 state (0 idle,
   1 scanning, 2 held on a signal), u8 kind (0 band, 1 channels), u8 stop (why the last scan ended: scan.h's
   enum scan_stop), u8 flags (bit 0 on the priority channel), u16 channel (0xFFFF none), u32 Hz. */
#define OPROTO_CAP_SCAN         (1u << 22)
#define OPROTO_SCAN_CTL_LEN     3u
#define OPROTO_SCAN_STATE_LEN   10u
#define OPROTO_SCAN_STOP        0u
#define OPROTO_SCAN_START       1u
#define OPROTO_SCAN_SKIP        2u
#define OPROTO_SCAN_KEYS        0u
#define OPROTO_SCAN_BAND        1u
#define OPROTO_SCAN_CHANNELS    2u
#define OPROTO_SCAN_STOP_MAX    4u
#define OPROTO_NOISE_NR         0x01u
#define OPROTO_NOISE_NB         0x02u
#define OPROTO_NOISE_AUTO_NOTCH 0x04u
#define OPROTO_NOISE_NOTCH      0x08u   /* the manual notch */
#define OPROTO_NOISE_TONE       0x10u   /* UHSDR's PEAK */
#define OPROTO_NOISE_FLAGS      0x1Fu
#define OPROTO_NOISE_NR_MAX     1u
enum oproto_hop_time { OPROTO_HOP_TIME_NONE = 0, OPROTO_HOP_TIME_GPS = 1, OPROTO_HOP_TIME_APP = 2, OPROTO_HOP_TIME_BURST = 3, OPROTO_HOP_TIME_OWN = 4 };
enum oproto_js8_send { OPROTO_JS8_STOP = 0, OPROTO_JS8_MSG = 1, OPROTO_JS8_HB = 2, OPROTO_JS8_CQ = 3, OPROTO_JS8_AUTO = 4 };
#define OPROTO_JS8_AUTO_MAX     0x7Fu
#define OPROTO_JS8_TX_AUTO      0x01u   /* JS8_TX flags: an automatic reply */
#define OPROTO_JS8_TX_AUTO_SHIFT 1u     /* JS8_TX flags bits 1-7: the automatic reply bits held (js8-auto-bit) */
enum oproto_js8_table { OPROTO_JS8_ACTIVITY = 0, OPROTO_JS8_HEARTBEATS = 1, OPROTO_JS8_INBOX = 2 };
struct oproto_js8_row { uint8_t cmd, flags; int8_t snr; uint16_t hz; uint32_t age_s; uint8_t ncall, ntext; const char *call, *text; };
/* one JS8_TABLE row into p: its bytes, 0 when it doesn't fit or a field is too long */
size_t oproto_js8_row_put(uint8_t *p, size_t cap, const struct oproto_js8_row *x);
/* one row from p: its bytes, -1 when short or a field is too long */
int oproto_js8_row_get(const uint8_t *p, size_t n, struct oproto_js8_row *x);
#define OPROTO_FT8_STATION_MAX  17u     /* a callsign of up to 11, a space, a grid of 4 */
enum oproto_ft8_send { OPROTO_FT8_STOP = 0, OPROTO_FT8_CQ = 1, OPROTO_FT8_ANSWER = 2, OPROTO_FT8_TEXT = 3 };
struct oproto_ft8_line { int8_t snr; uint8_t kind; int16_t dt_cs; uint16_t hz; uint8_t len; const char *text; };
/* one line into p: its bytes, 0 when it doesn't fit (text over OPROTO_FT8_TEXT_MAX is cut) */
size_t oproto_ft8_line_put(uint8_t *p, size_t cap, const struct oproto_ft8_line *l);
/* one line from p (n bytes left): the bytes it took, -1 when it's cut short or too long */
int oproto_ft8_line_get(const uint8_t *p, size_t n, struct oproto_ft8_line *l);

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
/* Drops the frame it is inside, and its bytes. */
void oproto_dec_cut(struct oproto_dec *d);
/* Inside a frame, and its last byte under OPROTO_IDLE_MS ago. */
bool oproto_dec_busy(const struct oproto_dec *d, uint32_t now_ms);

/* PTT keep-alive, a pure function of the time. */
/* limit_ms or more lie between the two times. A stamp a little newer than the now beside it is 0 ms old, not 49 days: the
 * glue reads its now once a pass, and the bytes it then takes carry the USB interrupt's own time. A stamp ahead by the
 * limit or more is no such thing, and counts as over: a wait that holds a carrier ends. */
static inline bool oproto_elapsed(uint32_t now_ms, uint32_t since_ms, uint32_t limit_ms)
{
    return now_ms - since_ms >= limit_ms && since_ms - now_ms >= limit_ms;
}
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
    /* bytes the port takes now (link-fix); NULL: no limit. A frame that doesn't fit isn't sent, and
     * oproto_link_send and oproto_link_offer say so (OPL_NOT_SENT), so nothing is dropped unseen. */
    size_t (*room)(void *ctx);
    /* store-v3-fix-3: the caps for this HELLO_ACK from the link's own (bits that follow the radio's
     * state, as OPROTO_CAP_CHS2 after a migration); NULL: the link's caps */
    uint32_t (*caps)(void *ctx, uint32_t caps);
};
struct oproto_link {
    struct oproto_dec dec;
    const struct oproto_handlers *h;
    void *ctx;
    uint8_t kind, model, variant, access, hello, client_minor, push_seq;
    uint32_t caps, caps2;               /* caps2: the second capability word, set after oproto_link_init; sent after the release name */
    uint16_t client_max;
    const char *release;                /* the firmware's release name for HELLO_ACK (1.3); NULL: the 1.2 layout */
    uint32_t too_big;                   /* messages dropped: bigger than this client's max payload; in PONG to a 1.2 client */
    uint32_t now_ms;
    uint32_t heard_ms;                  /* cat-unkey-3: the arrival of the last whole frame */
    /* cat-unkey-3: why a HELLO can't be taken now, 0: it can; NULL: always. Set after oproto_link_init. Not
     * taken: ERROR 7 with this detail (OPE_WHY_*), and the link stays as it was */
    uint8_t (*hello_why)(void *ctx);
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
/* As oproto_link_send, and tells a message too big for the client's max payload (counted in too_big)
 * from one that failed otherwise: a queue drops the first and goes on to the next. */
enum { OPL_NOT_SENT = 0, OPL_SENT = 1, OPL_TOO_BIG = 2 };
int oproto_link_offer(struct oproto_link *l, const struct oproto_msg *m, int seq);
void oproto_link_set_access(struct oproto_link *l, uint8_t access, uint8_t reason);
/* A reply of many frames (CHAN_READ, link-fix), sent as the port has room rather than all at once: item
 * fills frame i of first..end-1 (false: none for i, skipped), last the closing frame (CHAN_END), always
 * sent last. A frame that doesn't fit waits for the next pump; one too big for the client is counted in
 * too_big and skipped. A closed link (no HELLO) ends the reply with no closing frame. */
#define OPROTO_PAGER_SKIPS 64u          /* items skipped in one pump at most (empty channels) */
struct oproto_pager {
    bool (*item)(void *ctx, uint16_t i, struct oproto_msg *m);
    void (*last)(void *ctx, uint16_t end, struct oproto_msg *m);
    void *ctx;
    uint16_t next, end;
    uint8_t seq, active;
};
/* false (and nothing changed) while a reply is still being sent: the caller answers ERROR 7 (busy). */
bool oproto_pager_start(struct oproto_pager *p, uint16_t first, uint16_t end, uint8_t seq);
/* Sends while each frame fits the port's room with keep bytes left over. True while frames are left. */
bool oproto_pager_pump(struct oproto_pager *p, struct oproto_link *l, size_t keep);

/* link-keys: a KEY's KEY_DONE, held until the key has been applied, then sent with the KEY's own
 * sequence number. Never due while a key or turn waits in the radio's key queue (queued).
 * Otherwise due: a turn once the link's steps are all taken (turn_left 0); a press or a release
 * once the link's key is up and the key scan has given its event (key_up, review-fixes-2); a hold
 * once that, or once the scan has given the held key's long (long_seen). */
struct oproto_keydone { bool held; uint8_t seq, key, action; uint32_t since_ms; };
void oproto_keydone_hold(struct oproto_keydone *d, uint8_t key, uint8_t action, uint8_t seq, uint32_t now);
bool oproto_keydone_due(const struct oproto_keydone *d, int32_t turn_left, bool key_up, bool long_seen, bool queued);
/* The held KEY_DONE into m and its seq; d is let go. False when none is held. */
bool oproto_keydone_take(struct oproto_keydone *d, struct oproto_msg *m, uint8_t *seq);
/* The app's answer to a PTT on: keyed or not, with PTT_STATE back to the client. */
void oproto_link_ptt_result(struct oproto_link *l, int seq, bool on, uint8_t reason, uint8_t txcheck, uint32_t now_ms);
/* The link dropped: PTT off, listen-only, a new HELLO needed. */
void oproto_link_close(struct oproto_link *l);

/* A reading in tenths for a u16 field: NaN and negatives 0, held at 65535 (TX_STATE's watts) */
uint16_t oproto_x10(float v);

#endif
