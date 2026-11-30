/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the NavTex receiver. SITOR-B (collective FEC) at 100
 * baud, 170 Hz shift, written from our reading of the public ITU-R M.476/M.625
 * and M.540 descriptions; no code from any other decoder.
 *
 * Audio: the SSB path's 12 kHz audio. The default centre is 1000 Hz: 518 kHz
 * received in USB with the dial at 517.000 kHz. B (binary 1) is the higher
 * tone (centre + 85 Hz, M.476 Table 1), Y (0) the lower; "invert" swaps them (LSB).
 *
 * Each character is a 7-bit word with four B and three Y elements (35 words),
 * sent first bit = most significant. Every character goes out twice: the DX
 * copy, and the RX copy five character slots later, DX and RX slots
 * alternating. The receiver locks to the 7-bit boundary that gives the most
 * valid words, learns which slots are DX from the phasing signals and from
 * copies that match, and takes the DX copy when it is valid, else the RX copy,
 * else prints '*'. Messages are framed by "ZCZC B1B2B3B4" and "NNNN"; one with
 * no NNNN is closed, marked incomplete, after a set time with no characters.
 *
 * The bits come from fsk/fsk.c, the two-tone energy detector: packet/afsk.c's
 * discriminator was tried first and failed 3 dB sooner. Portable C11, no
 * allocation.
 */
#ifndef NAVTEX_H
#define NAVTEX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "fsk.h"

/* the 35 symbols, in table order */
enum { NTX_CR = 26, NTX_LF, NTX_LTRS, NTX_FIGS, NTX_SP, NTX_BLANK, NTX_ALPHA, NTX_BETA, NTX_RQ, NTX_NSYM };
extern const uint8_t navtex_code[NTX_NSYM];   /* symbol -> 7-bit word */
int navtex_symbol(uint8_t word);              /* 7-bit word -> symbol, or -1 */
/* one ASCII character as words (a shift first when needed): how many, 0 if
 * the character has no code. *figs holds the shift state between calls. */
int navtex_text_words(char c, bool *figs, uint8_t out[2]);

struct navtex_cfg {
    float fs;            /* sample rate, Hz */
    float centre_hz;     /* midway between the tones */
    bool invert;         /* B is the upper tone */
    float timeout_s;     /* a message with no characters for this long ends */
};
void navtex_cfg_default(struct navtex_cfg *c, float fs);   /* 1000 Hz, B low, 10 s */

struct navtex_msg {
    char station, subject;   /* B1, B2 ('*' when lost) */
    int number;              /* B3B4, 0..99, or -1 when lost */
    bool complete;           /* ended by NNNN; false: timed out or cut by a new ZCZC */
    uint16_t chars, errors;  /* text characters, and of those, '*' */
};
enum navtex_ev { NAVTEX_CHAR, NAVTEX_MSG_START, NAVTEX_MSG_END };
/* NAVTEX_CHAR: every character decoded, in or out of a message; the others
 * carry the message header (and at the end, its counts) */
typedef void (*navtex_cb)(void *user, enum navtex_ev ev, char c, const struct navtex_msg *m);

struct navtex_rx {
    struct fsk_rx dm;
    navtex_cb cb;
    void *user;
    float score[7];          /* how often each bit phase gives a valid word */
    float par;               /* > 0: odd slots carry the RX copies */
    uint32_t slot, idle, timeout;
    int8_t phase;            /* locked bit phase, -1 when not locked */
    uint8_t sr, bitn, figs, state, hdr_n;
    uint8_t ring[8];         /* the last slots' words */
    char win[4], hdr[4];
    struct navtex_msg msg;
};

bool navtex_init(struct navtex_rx *r, const struct navtex_cfg *c, navtex_cb cb, void *user);
void navtex_feed(struct navtex_rx *r, const float *x, size_t n);
void navtex_feed_s16(struct navtex_rx *r, const int16_t *x, size_t n);   /* full scale = 1.0 */
bool navtex_locked(const struct navtex_rx *r);

#endif
