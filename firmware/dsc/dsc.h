/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the DSC receiver, written from our reading of the
 * public ITU-R M.493 and M.541 descriptions; no code from any other decoder.
 *
 * MF/HF: 100 baud, Y (binary 1) = 1615 Hz, B (0) = 1785 Hz
 * (M.493 1.1.1 and 1.4: B is the higher tone, Y is 1), on the SSB path's 12 kHz
 * audio (USB, dial 1.7 kHz below the assigned frequency). Bits from fsk/fsk.c.
 * VHF channel 70: 1200 baud, Y (1) = 1300 Hz, B (0) = 2100 Hz on FM audio (the packet
 * glue's 48 kHz tap). Bits from packet/afsk.c, read raw (no NRZI step) and
 * inverted: its level is 1 on the higher tone.
 *
 * A symbol is 10 bits: a 7-bit value sent least significant bit first, then
 * the count of its B (0) bits in 3 bits, most significant first. Every character
 * goes out twice, DX and, five slots later, RX, with the slots alternating.
 * After the dot pattern, phasing: 125 in the first six DX slots, 111 down to
 * 104 in the first eight RX slots; two DX and one RX, two RX and one DX,
 * or three RX of them fix the slot count (M.493 3.3). Distress and all-ships
 * calls need the format specifier seen twice (4.2).
 * A character is its DX copy when that checks, else its RX copy; with neither,
 * the call is dropped. The call ends at its end-of-sequence (117, 122 or 127)
 * and the error check character after it: the XOR of the format specifier
 * (once) and every character to the end-of-sequence. A call that fails it is
 * refused and counted. Portable C11, no allocation.
 */
#ifndef DSC_H
#define DSC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "fsk.h"
#include "afsk.h"

enum { DSC_DISTRESS = 112, DSC_ALL_SHIPS = 116, DSC_GROUP = 114, DSC_INDIVIDUAL = 120,
       DSC_AUTO = 123, DSC_AREA = 102 };                   /* format specifiers */
enum { DSC_CAT_ROUTINE = 100, DSC_CAT_SAFETY = 108, DSC_CAT_URGENCY = 110, DSC_CAT_DISTRESS = 112 };
enum { DSC_EOS_RQ = 117, DSC_EOS_BQ = 122, DSC_EOS = 127 };
#define DSC_MAXCH 40
#define DSC_MAXINFO 12

uint16_t dsc_word(uint8_t v);       /* a value 0..127 as its 10-bit word, first bit in bit 9 */
int dsc_value(uint16_t word);       /* the value, or -1 when the check bits disagree */

struct dsc_call {
    uint8_t fmt, category, tc1, tc2, eos;
    uint8_t nature, subseq;         /* distress only: its nature, next communications */
    bool vhf;
    char to[11];                    /* address or area, 10 digits ("" for all ships, distress) */
    char from[11];                  /* self-id, 10 digits: the MMSI and a 0 */
    char pos[11], utc[5];           /* distress only: quadrant, lat, lon digits; HHMM */
    uint8_t info[DSC_MAXINFO], ninfo;   /* the frequency or position field, as sent */
};
typedef void (*dsc_cb)(void *user, const struct dsc_call *c);
/* one line for the screen or the link; returns its length */
size_t dsc_call_text(const struct dsc_call *c, char *out, size_t n);

struct dsc_cfg { float fs; bool vhf; float centre_hz; };   /* centre: HF only, 1700 */
void dsc_cfg_hf(struct dsc_cfg *c, float fs);
void dsc_cfg_vhf(struct dsc_cfg *c, float fs);

struct dsc_rx {
    union { struct fsk_rx hf; struct afsk_demod vhf; } dm;
    dsc_cb cb;
    void *user;
    uint64_t hist;                  /* the last bits, newest in bit 0 */
    uint16_t nbits;                 /* bits since a reset (to 60), or into the slot */
    int16_t slot;                   /* the slot being received, -1 while searching */
    int16_t eos_at;
    int8_t dx[DSC_MAXCH], rx[DSC_MAXCH];
    uint8_t ch[DSC_MAXCH];
    bool vhf;
    uint32_t calls, refused, lost;  /* calls out, failed the ECC, dropped part-way */
};

bool dsc_init(struct dsc_rx *d, const struct dsc_cfg *c, dsc_cb cb, void *user);
void dsc_feed(struct dsc_rx *d, const float *x, size_t n);

#endif
