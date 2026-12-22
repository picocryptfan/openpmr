/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: HDLC and AX.25 2.2 frames. The deframer takes data
 * bits (after NRZI) one at a time: flags, bit stuffing, aborts, the FCS (CRC-16
 * as AX.25 uses it: reflected 0x8408, start 0xFFFF, inverted, low byte first).
 * The framer turns a frame into line levels (flags, stuffing, FCS, NRZI) for
 * afsk_mod. AX.25 frames are built and parsed: addresses with SSID, up to 8
 * digipeaters with the has-been-repeated bit, control, PID and info.
 * Portable C11, no allocation, no hardware.
 */
#ifndef PK_AX25_H
#define PK_AX25_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AX25_CALL_MAX   6u
#define AX25_DIGI_MAX   8u
#define AX25_INFO_MAX   256u
#define AX25_FRAME_MAX  (7u * (2u + AX25_DIGI_MAX) + 2u + AX25_INFO_MAX)  /* 328, no FCS */
#define AX25_FRAME_MIN  15u                                               /* 2 addresses + control */
#define AX25_CTL_UI     0x03u
#define AX25_PID_NONE   0xF0u
#define HDLC_RX_MAX     (AX25_FRAME_MAX + 2u)
/* line levels a frame of len bytes needs, at the worst stuffing */
#define HDLC_TX_BITS(len, pre, tail) (((pre) + (tail)) * 8u + ((len) + 2u) * 8u * 6u / 5u + 8u)

uint16_t ax25_crc(const uint8_t *p, size_t n);

typedef void (*hdlc_frame_cb)(void *ctx, const uint8_t *frame, size_t len);   /* FCS checked and cut */

struct hdlc_rx {
    uint8_t buf[HDLC_RX_MAX];
    uint16_t len;
    uint8_t byte, nbits, ones;
    bool in_frame;
    uint32_t frames, bad_fcs;
};

void hdlc_rx_init(struct hdlc_rx *h);
void hdlc_rx_bit(struct hdlc_rx *h, int bit, hdlc_frame_cb cb, void *ctx);

/* several deframers, one per slicer: the first good copy of a frame is
 * delivered, and a copy with the same FCS and length that ends within
 * window ticks of it is dropped (slicers' copies end a few bits apart; a
 * real repeat needs a whole frame more) */
#define HDLC_MULTI_MAX 3
#define HDLC_MULTI_BITS 32u                 /* the window in bit times */
struct hdlc_multi {
    struct hdlc_rx h[HDLC_MULTI_MAX];
    hdlc_frame_cb cb;
    void *ctx;
    uint32_t now, last_at, window, dups;
    uint16_t last_crc, last_len;
    uint8_t n;
    bool seen;
};

void hdlc_multi_init(struct hdlc_multi *m, unsigned n, uint32_t window, hdlc_frame_cb cb, void *ctx);
/* one tick (an audio sample); bits[k] is -1 or deframer k's next bit */
void hdlc_multi_feed(struct hdlc_multi *m, const int *bits);

/* frame (no FCS) to NRZI line levels, packed LSB first; the bit count, or 0
 * when max_bits is too small. pre and tail are flag counts (at least 1). */
size_t hdlc_tx_build(const uint8_t *frame, size_t len, unsigned pre, unsigned tail,
                     uint8_t *levels, size_t max_bits);

struct ax25_addr {
    char call[AX25_CALL_MAX + 1];
    uint8_t ssid;       /* 0..15 */
    bool bit7;          /* C bit on the destination and source, H bit on a digipeater */
};

struct ax25_frame {
    struct ax25_addr dest, src, digi[AX25_DIGI_MAX];
    uint8_t ndigi;
    uint8_t control, pid;
    bool has_pid;
    uint16_t info_len;
    uint8_t info[AX25_INFO_MAX];
};

/* "N0CALL-9", "WIDE2-1*" (the star sets bit7); false on a bad call or SSID */
bool   ax25_addr_parse(const char *s, size_t n, struct ax25_addr *a);
/* "N0CALL-9", no star; the length written (NUL added) */
size_t ax25_addr_format(const struct ax25_addr *a, char *out, size_t max);
/* the digipeater path as "WIDE1-1*,WIDE2-1" */
size_t ax25_path_format(const struct ax25_frame *f, char *out, size_t max);
/* a UI frame, PID F0, command; path is comma separated or NULL */
bool   ax25_ui(struct ax25_frame *f, const char *dest, const char *src, const char *path,
               const uint8_t *info, size_t info_len);
size_t ax25_encode(const struct ax25_frame *f, uint8_t *out, size_t max);  /* 0 on error */
bool   ax25_decode(const uint8_t *p, size_t n, struct ax25_frame *f);
/* a well-formed address field at the start of p: 2 to 10 addresses, the
 * extension bit on the last only, callsigns of A-Z and 0-9 padded with
 * trailing spaces, a control byte after them. Its length, or 0. */
size_t ax25_addr_len(const uint8_t *p, size_t n);

#endif
