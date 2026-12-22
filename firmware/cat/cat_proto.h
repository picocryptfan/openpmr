/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — CAT protocol core (portable, no hardware deps).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Reconstructed from reverse engineering of the stock firmware, in the radio's
 * own image (SWD backup, linked at 0x08020000; docs/reports/cat-trace.md):
 * CRC 0x080942b8, USB scanner 0x0803ba64, hand-off 0x080945e0, dispatcher
 * 0x08057b28, 0x0B builder 0x08052fb8, 0x2E builder 0x0804a8c4.  Older notes
 * gave 0x08068380 / 0x080A5B9C, from FW-NEW.bin: unrelated code in this image.
 * and cross-checked against Guohetec's own LGPL Hamlib backend and the QRadioBLE
 * app.  See the project's docs/03, docs/06, docs/10, docs/13, docs/17.
 *
 * The stock firmware is a GPLv3 UHSDR derivative; this file is GPLv3 too.
 */
#ifndef PMR171_CAT_PROTO_H
#define PMR171_CAT_PROTO_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* ---- wire format -----------------------------------------------------------
 *   A5 A5 A5 A5 | LEN | CMD | DATA... | CRC_hi CRC_lo
 *   LEN = len(DATA) + 3          (CMD + DATA + 2 CRC bytes)
 *   total  = 8 + len(DATA)
 *   CRC    = CRC-16/CCITT-FALSE over  frame[4 .. 4+LEN-1]  == [LEN,CMD,DATA...]
 *            transmitted big-endian.
 *   Spectrum (0x39's reply, cat_spectrum_frame, spectrum-trace § 3): on USB
 *   and RS-232 A5 A5 A5 A5, 00, 39, 512 points, CRC-16/CCITT-FALSE high, low
 *   over the 514 bytes from the 00 (520 bytes; LEN 0, so not a CAT frame by
 *   LEN); on Bluetooth 7E 7E 7E 7E and 80 points, no CRC (84 bytes).  The
 *   parser takes the 7E frame only; no stream, no on/off or rate byte.
 */
#define CAT_SYNC0            0xA5u
#define CAT_SPEC_SYNC0       0x7Eu
#define CAT_MAX_DATA         252
#define CAT_MAX_FRAME        (8 + CAT_MAX_DATA)
#define CAT_MIN_FRAME        8            /* A5x4 + LEN + CMD + CRCx2 */
/* The largest LEN the parser waits for; a header with a larger one is dropped
 * at once.  The stock queues no frame with a LEN above 0x69 (cat-trace,
 * hand-off 0x080945e0) and remap() in cat_dispatch.c drops them too, but for
 * commands 1, 2, 5, 7 and 8, whose handlers read data[0] only.  The longest
 * data any handler reads is 0x40's 32-byte channel record (LEN 35). */
#define CAT_MAX_LEN          0x69u
/* A partial frame with no new byte for this long is dropped, and the parser
 * waits for a fresh sync (cat_parser_feed_at).  The figure the glue already
 * uses on USB and RS-232 (PMR171_FRAME_IDLE_MS) and btmod on Bluetooth
 * (FRAME_IDLE_MS).  On the slowest link, RS-232 at 9600 8N1 (1.04 ms a byte),
 * the longest real frame (40 bytes) takes 42 ms whole. */
#define CAT_IDLE_MS          500u

/* ---- command ids (see docs/10; handlers exist for 0x00..0x69) ------------- */
enum cat_cmd {
    CAT_CONNECT        = 0x00,  /* keys TX like PTT d0 0, replies 07 00        */
    CAT_CONNECT_ALT    = 0x01,  /* d0 1: echo; else nothing (no TX change)     */
    CAT_QUERY_STATUSW  = 0x03,
    CAT_ENABLE         = 0x04,
    CAT_DISABLE        = 0x05,
    CAT_PING           = 0x06,
    CAT_PTT            = 0x07,  /* data[0]: 0 = key down, 1 = key up           */
    CAT_SET_FREQ       = 0x09,  /* VFOA u32 BE, VFOB u32 BE                    */
    CAT_SET_MODE       = 0x0A,  /* VFOA mode, VFOB mode                        */
    CAT_STATUS         = 0x0B,  /* poll -> status struct (docs/13)             */
    CAT_POWER          = 0x0C,
    CAT_SPK_VOL        = 0x0D,  CAT_HP_VOL        = 0x0E,
    CAT_MIC_GAIN       = 0x0F,  CAT_COMPRESSION   = 0x10,
    CAT_BASS_EQ        = 0x11,  CAT_TREBLE_EQ     = 0x12,
    CAT_RF_GAIN        = 0x13,  CAT_IF_GAIN       = 0x14,
    CAT_SQUELCH        = 0x15,  CAT_AGC           = 0x16,
    CAT_PREAMP         = 0x17,  CAT_FILTER        = 0x18,
    CAT_NR             = 0x19,  CAT_NB            = 0x1A,
    CAT_VFO_AB         = 0x1B,  CAT_SPLIT         = 0x1C,
    CAT_BAND           = 0x1D,  CAT_NR_THRESH     = 0x1E,
    CAT_NB_THRESH      = 0x1F,  CAT_PEAK_THRESH   = 0x20,
    CAT_ATU            = 0x21,  CAT_SPAN          = 0x22,
    CAT_REF_LEVEL      = 0x23,  CAT_SPEC_RATE     = 0x24,
    CAT_SPEC_MODE      = 0x25,  CAT_CTCSS         = 0x26,
    CAT_DEVICE_TYPE    = 0x27,  CAT_POWER_LEVEL   = 0x28,
    CAT_RIT            = 0x29,  CAT_XIT           = 0x2A,
    CAT_PRE            = 0x2B,  /* app sends it; stock radio has no handler    */
    CAT_HPOWER         = 0x2C,  CAT_METER         = 0x2D,
    CAT_PARAM_SYNC     = 0x2E,  CAT_SIDETONE_HZ   = 0x31,
    CAT_LTIME          = 0x32,  CAT_SPECTRUM_REQ  = 0x39,
    /* the CW_SET panel (bw-cat-trace § 3); clamps in firmware/rxpanel/cwpanel */
    CAT_KEY_MODE       = 0x2F,  CAT_SIDETONE_GAIN = 0x30,
    CAT_CW_33          = 0x33,  CAT_TRAINING      = 0x34,
    CAT_CW_SPEED       = 0x35,  CAT_DECODE        = 0x36,
    CAT_DECODE_THRESH  = 0x37,
    CAT_CHAN_WRITE     = 0x40,  CAT_CHAN_READ     = 0x41,
    CAT_CHAN_WRITE_ACK = 0x43,
    CAT_KEY_SPEED      = 0x08,  /* 5..48 to +0x11b (guess: CW keyer speed)     */
    CAT_MODEL_INFO     = 0x53,  CAT_REGION        = 0x54,
    CAT_MODEL_TICK     = 0x66,  CAT_SET_MODEL     = 0x67,
    CAT_CMD_MAX        = 0x67,  /* stock table ends here; above it echoes      */
    CAT_IDENTIFY       = 0xF0,  /* ours only, read only: "OPMR" + layout ver  */
    CAT_CMD_NONE       = 0x69   /* stock's "nothing queued"; no reply          */
};

enum cat_mode { CAT_M_USB=0, CAT_M_LSB, CAT_M_CWR, CAT_M_CWL, CAT_M_AM,
                CAT_M_WFM, CAT_M_NFM, CAT_M_DIGI, CAT_M_PKT, CAT_M_DMR };

/* ---- CRC ----------------------------------------------------------------- */
uint16_t cat_crc16(const uint8_t *buf, size_t len);   /* CCITT-FALSE          */

/* ---- frame build ------------------------------------------------------------
 * Writes a full frame into out[] (must be >= 8 + data_len).  Returns length.  */
size_t cat_frame_build(uint8_t *out, uint8_t cmd,
                       const uint8_t *data, size_t data_len);

/* ---- incremental parser ---------------------------------------------------- */
typedef struct {
    uint8_t  buf[CAT_MAX_FRAME + 4];
    uint16_t len;
    uint16_t skip;               /* the handed-out frame's bytes, in front of len's */
    uint32_t last_ms;            /* cat_parser_feed_at: when the last byte came */
    bool     pend;               /* an idle drop's hunt runs: pend_byte waits    */
    uint8_t  pend_byte;          /* the byte after the quiet, taken once it ends */
} cat_parser_t;

typedef struct {
    uint8_t        cmd;          /* command id, or 0x7E for a spectrum frame   */
    const uint8_t *data;
    uint8_t        data_len;
    bool           crc_ok;       /* always true for spectrum frames           */
} cat_frame_t;

void cat_parser_init(cat_parser_t *p);

/* Feed one received byte.  Kept better than the stock (on purpose): the state
 * lives here, not per USB packet, so a frame split across packets is kept (the
 * stock's 0x0803ba64 loses it), and LEN is range-checked (the stock's isn't).
 * cat_ctx holds one parser per interface, so two links may interleave.  Returns true and fills *out when a complete frame
 * has been assembled (out->data points into the parser buffer, valid until the
 * next call).  A LEN under 3 or over CAT_MAX_LEN drops the first sync byte and
 * the hunt goes on; so does a bad CRC, once the frame is handed out with
 * crc_ok false, so a real frame among its bytes is still found.  After a true
 * return, call cat_parser_next until it returns false: the buffer may hold
 * more frames.  Frames are taken by LEN, so a payload holding 0xA5/0x7E (as
 * 0x09 SET_FREQ's can) is fine; every CRC is checked, 0x09's too. */
bool cat_parser_feed(cat_parser_t *p, uint8_t byte, cat_frame_t *out);

/* The next frame already in the buffer, with no new byte (see above). */
bool cat_parser_next(cat_parser_t *p, cat_frame_t *out);

/* cat_parser_feed with the time the byte came, in ms (any wrapping counter):
 * when the last byte is CAT_IDLE_MS or more old, a bad header (line noise, a
 * wrong baud) can't hold the link until its LEN of bytes arrives: the stale
 * frame's first sync byte is dropped and the rest hunted as after a bad CRC,
 * so each complete frame behind it (a PTT off) is handed out, late, not lost;
 * then what is still incomplete is dropped and the new byte taken.  As with
 * cat_parser_feed, call cat_parser_next until it returns false: the hunt's
 * later frames, and the new byte, come through it.  A complete frame is taken
 * as cat_parser_feed takes it. */
bool cat_parser_feed_at(cat_parser_t *p, uint8_t byte, uint32_t now_ms,
                        cat_frame_t *out);

/* The 7E frame's point count: 80 (the stock's Bluetooth frame) by default. */
void cat_parser_set_spectrum_len(cat_parser_t *p, uint8_t n);

#endif /* PMR171_CAT_PROTO_H */
