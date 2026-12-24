#ifndef DECRX_H
#define DECRX_H
/*
 * The radio's NavTex, DSC and Feld Hell receive, between the audio tap and the
 * outputs. The audio interrupt copies each block into a decrx_ring (a block that
 * doesn't fit is dropped whole and counted: the push never waits); the main loop
 * pops a bounded slice, brings it to the decoder's rate (half-band stages of 2
 * from 24 or 48 kHz to 12 kHz) and feeds the decoder. What it decodes goes to a
 * character callback (the screen) and to a queue of records, each the payload of
 * one DECODE (0x94) message after its decoder and kind bytes (docs/protocol.md).
 * Portable C11, no allocation; receive only.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "navtex.h"
#include "dsc.h"
#include "hell.h"
#include "afsk.h"
#include "ax25.h"
#include "sstv.h"
#include "wefax.h"

enum decrx_mode { DECRX_OFF = 0, DECRX_NAVTEX = 1, DECRX_DSC_HF = 2, DECRX_DSC_VHF = 3, DECRX_HELL = 4, DECRX_APRS = 5, DECRX_SSTV = 6, DECRX_WEFAX = 7 };
#define DECRX_MODE_MAX 7u
#define DECRX_FS_SSB  12000u            /* NavTex, DSC MF/HF, Feld Hell and APRS (AFSK 1200 from FM audio, decimated by 4) */
#define DECRX_FS_VHF  48000u            /* DSC channel 70, FM audio */

/* DECODE's decoder and kind bytes */
enum { DECRX_DEC_NAVTEX = 1, DECRX_DEC_DSC = 2, DECRX_DEC_HELL = 3 };
/* an AX.25 frame: not a DECODE but the payload of PACKET (0x98): u8 port (0 RF), u8 flags, the frame without its FCS */
#define DECRX_DEC_PACKET 0x98u
#define DECRX_PKT_LOW_FEC 0x02u         /* PACKET record flags (b[1]): IL2P at the lower FEC level; stays on the radio */
#define DECRX_APRS_LINE 64u             /* characters of a frame's screen line, SRC>DEST,PATH:info cut to fit */
enum { DECRX_K_TEXT = 0, DECRX_K_MSG_START = 1, DECRX_K_MSG_END = 2, DECRX_K_DSC_CALL = 3, DECRX_K_HELL = 4 };
#define DECRX_TEXT_MAX  64u             /* characters a text record */
#define DECRX_DSC_TEXT  120u            /* a call's line, at most */
#define DECRX_DSC_FIELDS 43u            /* the call's fixed fields after its line, then info[ninfo] */
#define DECRX_HELL_COLS 16u             /* columns a record: about 0.9 s */
#define DECRX_HELL_REC  (4u + DECRX_HELL_COLS * HELL_ROWS)
#define DECRX_PKT_REC   (2u + AX25_FRAME_MAX)
#define DECRX_REC_MAX   (DECRX_PKT_REC > DECRX_HELL_REC ? DECRX_PKT_REC : DECRX_HELL_REC)

#define DECRX_RING_N 8192u              /* a power of two: 170 ms at 48 kHz, 680 ms at 12 kHz */
struct decrx_ring {
    float buf[DECRX_RING_N];
    volatile uint32_t head, tail;       /* samples pushed and popped */
    volatile uint32_t overruns;         /* blocks dropped for want of room */
};
void decrx_ring_init(struct decrx_ring *r);                           /* with the writer stopped */
bool decrx_ring_push(struct decrx_ring *r, const float *x, uint32_t n);   /* the writer; false (counted) when it doesn't all fit */
uint32_t decrx_ring_pop(struct decrx_ring *r, float *out, uint32_t max);  /* the reader */

/* a half-band low pass and decimation by 2 (19 taps, Hamming) */
struct decrx_half { float z[19]; uint8_t ph; };
size_t decrx_half_run(struct decrx_half *h, const float *x, size_t n, float *out);   /* outputs written */

struct decrx_rec { uint8_t decoder, kind; uint16_t len; uint8_t b[DECRX_REC_MAX]; };
#define DECRX_Q 8u
typedef void (*decrx_text_cb)(void *user, char c);

struct decrx {
    uint8_t mode, stages;               /* half-band stages before the decoder */
    uint32_t rate, fs;                  /* the tap's rate, the decoder's */
    struct decrx_half h[2];
    union { struct navtex_rx nav; struct dsc_rx dsc; struct hell_rx hell;
            struct { struct afsk_demod m; struct hdlc_multi h; } pkt; } u;
    struct sstv_rx *sstv;               /* SSTV (13.6 KB): the caller's RAM (the mode arena), never the union */
    struct wefax_rx *wefax;             /* WeFax (7 KB): the same */
    struct decrx_rec cur;               /* the text or Hell record being filled (len 0: none) */
    struct decrx_rec q[DECRX_Q];
    uint8_t qh, qt;                     /* records queued and taken */
    uint32_t qlost;                     /* records dropped for want of room */
    decrx_text_cb text;
    void *user;
};
/* false when the mode is off or wants another rate than the tap's can give */
bool decrx_open(struct decrx *d, uint8_t mode, uint32_t tap_rate, decrx_text_cb text, void *user);
/* SSTV: rx is the caller's while it is open; each row goes to row as it completes (sstv.h) */
bool decrx_open_sstv(struct decrx *d, uint32_t tap_rate, struct sstv_rx *rx, sstv_row_cb row, void *user);
/* WeFax: rx is the caller's while it is open; lpm 60, 90, 120 or 240, width up to WEFAX_MAXW (1809 for IOC 576,
 * 905 for 288); each line to row once (wefax.h) */
bool decrx_open_wefax(struct decrx *d, uint32_t tap_rate, struct wefax_rx *rx, uint16_t lpm, uint16_t width,
                      wefax_row_cb row, void *user);
uint32_t decrx_rate_ok(uint8_t mode, uint32_t tap_rate);   /* the stages + 1, or 0 when it can't run */
void decrx_feed(struct decrx *d, const float *x, size_t n);
void decrx_flush(struct decrx *d);                          /* the record being filled into the queue */
const struct decrx_rec *decrx_peek(const struct decrx *d);  /* the oldest record, or NULL */
void decrx_pop(struct decrx *d);
/* the decoders' callbacks (decrx_open sets them; public for the tests) */
void decrx_navtex_ev(void *user, enum navtex_ev ev, char c, const struct navtex_msg *m);
void decrx_dsc_call(void *user, const struct dsc_call *c);
void decrx_hell_col(void *user, uint32_t col, const uint8_t px[HELL_ROWS]);
void decrx_packet_frame(void *user, const uint8_t *frame, size_t len);   /* FCS checked and cut */
/* the same from pk_rx (pk_frame_cb): PK_RX_LOW_FEC marks the record and starts its line "[low FEC] " */
void decrx_packet_rx(void *user, const uint8_t *frame, size_t len, unsigned flags);
/* "SRC>DEST,PATH:info", unprintable bytes as dots, cut to max - 1; NUL ended, its length */
size_t decrx_aprs_line(const struct ax25_frame *f, char *out, size_t max);
#endif
