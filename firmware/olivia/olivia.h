/* olivia: Olivia and Contestia MFSK, sender and receiver, for the radio
 * and the host (coverage row 34). Portable C11, no allocation: the sender
 * is a caller-owned struct, the receiver lays its working set out in the
 * mode arena (firmware/arena). The module never keys anything; the glue
 * feeds it audio and takes audio from it.
 *
 * Audio: float samples at 8 kHz, full scale +-1.0. Float because the
 * decoders' audio tap in the fork hands out float blocks (as firmware/ft8
 * takes them), the M7 has a single-precision FPU, and every stage here
 * works in float anyway; the glue converts to the codec's int16 once.
 *
 * The signal, written from fldigi 4.2 (src/include/jalocha/pj_mfsk.h,
 * pj_fht.h, pj_gray.h; src/olivia/olivia.cxx), our own code. Each
 * constant below was checked against that source, and our sender's
 * blocks and bursts were decoded by fldigi's own classes on the host
 * (docs/reports/olivia-host.md):
 *  - 8000 Hz internal rate (olivia.cxx samplerate, MFSK_Transmitter)
 *  - bits per symbol = log2(tones); tones 4..256, bandwidth 125..2000 Hz
 *    in powers of two times 125 (MFSK_Transmitter::Preset)
 *  - symbol length = 2^(bits + 7 - log2(bw / 125)) samples, symbols spaced
 *    half of that, tones 2 FFT bins apart (CarrierSepar = 2)
 *  - first carrier bin = (symlen / 16) * ((centre - fc_off) / 500) + 1,
 *    fc_off = bw * (1 - 0.5 / tones) / 2 (olivia.cxx tx_init)
 *  - symbol shape 1 - cos over the symbol length; phase carried across
 *    symbols, then a random +-symlen/4 jump (MFSK_Modulator::Send)
 *  - tone = first + 2 * gray(symbol), gray(b) = b ^ (b >> 1)
 *  - block = 2^(char bits - 1) symbols: 64 for Olivia (7-bit characters),
 *    32 for Contestia (6-bit); one character per bit of the symbol
 *  - character c -> +-1 at Walsh index c (or -1 at c - block), inverse
 *    Hadamard (pj_fht.h IFHT order), then scrambled
 *  - scrambler words: Olivia 0xE257E6D0291574EC, Contestia 0xEDB88320;
 *    character i starts at code bit i * 13 (Olivia) or i * 5 (Contestia),
 *    wrapping at the block length
 *  - interleave: character i, time t lands on bit (i + t) mod bits of
 *    symbol t; a negative chip sets the bit
 *  - Contestia's map: a-z folded to A-Z, ' ' 59, '\r' 60, '\n' 0, 33..90
 *    minus 32, backspace 61, anything else '?' (MFSK_Encoder) */
#ifndef OLIVIA_H
#define OLIVIA_H

#include <stddef.h>
#include <stdint.h>
#include "arena.h"

#define OL_RATE        8000u
#define OL_SYMLEN_MAX  1024u   /* every fldigi standard pair needs <= 512 */
#define OL_SPB_MAX     64u
#define OL_TEXT_MAX    512u

enum ol_kind { OL_OLIVIA = 0, OL_CONTESTIA = 1 };

#define OL_SCR_OLIVIA    0xE257E6D0291574ECull
#define OL_SCR_CONTESTIA 0xEDB88320ull

struct ol_geom {
    uint8_t  kind, bps;        /* bits per symbol = log2(tones) */
    uint16_t tones, bw;        /* bw in Hz */
    uint16_t spb;              /* symbols per block (64 or 32) */
    uint16_t symlen, symsep;   /* samples: shape length, symbol spacing */
    uint16_t first;            /* first carrier, in bins of OL_RATE/symlen */
    float    bin_hz, tone_hz, baud, cps;   /* cps: characters a second */
};
/* 0, or -1 when the pair or the centre is out of range */
int ol_geom(struct ol_geom *g, uint8_t kind, uint16_t tones, uint16_t bw, float centre_hz);

/* the stages, public for the tests */
static inline uint8_t ol_gray(uint8_t b) { return (uint8_t)(b ^ (b >> 1)); }
uint8_t ol_ungray(uint8_t g);
void ol_fht(float *d, unsigned n);      /* forward, pj_fht.h order */
void ol_ifht(int16_t *d, unsigned n);   /* inverse; fht(ifht(x)) = n x */
int  ol_scr_bit(uint8_t kind, unsigned i);          /* code bit i mod block */
uint8_t ol_char_code(uint8_t kind, uint8_t ch);     /* text -> Walsh index */
int  ol_code_char(uint8_t kind, uint8_t code);      /* index -> text, -1 none */
/* chars[bps] (text) -> sym[spb] (binary symbol values, before Gray) */
void ol_encode_block(uint8_t kind, uint8_t bps, const uint8_t *chars, uint8_t *sym);

/* ---- sender ---- */
struct ol_tx {
    struct ol_geom g;
    char     text[OL_TEXT_MAX];
    uint32_t len, pos;         /* pos: the text sent or on air */
    uint32_t blocks;           /* blocks to send */
    volatile uint32_t block;   /* the one being sent */
    volatile uint32_t enc;     /* blocks encoded: out[b & 1] holds block b */
    uint32_t epos, bpos[2];    /* the encoder's text point; pos once each buffer's block starts */
    uint16_t lead, sym;        /* nul blocks first; symbol in the block */
    uint8_t  ahead, starved;   /* blocks encoded only by ol_tx_encode; one wasn't ready: the burst ended */
    uint8_t  out[2][OL_SPB_MAX];
    int32_t  phase;
    uint32_t rng;
    uint32_t left;             /* samples still to hand out */
    uint16_t tp, chunk_pos;    /* tap pointer; read point in chunk */
    float    tap[OL_SYMLEN_MAX];
    float    cosv[OL_SYMLEN_MAX];
    float    chunk[OL_SYMLEN_MAX / 2];
};
/* lead_blocks of nul before the text, one after; text up to OL_TEXT_MAX-1.
 * 0, or -1 when the pair, centre or text is refused. */
int ol_tx_prepare(struct ol_tx *t, uint8_t kind, uint16_t tones, uint16_t bw,
                  float centre_hz, const char *text, uint16_t lead_blocks);
uint32_t ol_tx_total(const struct ol_tx *t);   /* samples in the burst */
/* up to n samples into out; returns how many, 0 at the end */
uint32_t ol_tx_fill(struct ol_tx *t, float *out, uint32_t n);
/* the next block's symbols ahead (the scrambler and the IFHTs), from the main loop once ahead is set:
 * the interrupt's ol_tx_fill then only shapes symbols, and a block not ready when its time comes ends
 * the burst (starved set, fill returns 0). Without ahead, fill encodes each block as it starts.
 * 1 when a block was encoded, 0 when none is due. */
int ol_tx_encode(struct ol_tx *t);

/* ---- receiver ----
 * Knows only the pair and the nominal centre. Every quarter symbol
 * length (two looks a symbol) it takes a Hann-windowed FFT of the last
 * symbol length, and for each frequency offset (one bin = half a tone,
 * +-margin tones) turns the tone powers into soft bits (max-log, scaled
 * by the symbol's total power). Each look's latest block of symbols is
 * de-scrambled and Walsh-decoded; its S/N (peak over the other Walsh
 * outputs' rms, averaged over the characters) feeds a leaky integrator
 * per offset, look and block alignment. A block prints when its
 * candidate leads every integrator and its own S/N passes the threshold,
 * and the next block, a block later (+-1 look, +-1 bin), does the same: a
 * block of latency that keeps partial blocks and noise from printing. A
 * last block with no successor prints when its S/N passes
 * OL_RX_THRESH_END. */
#define OL_RX_MARGIN  4u      /* tones each side: +-125 Hz at 31.25 Hz tones */
#ifndef OL_RX_THRESH
#define OL_RX_THRESH  3.2f    /* block S/N to print; fldigi's default sync threshold */
#endif
#ifndef OL_RX_THRESH_END
#define OL_RX_THRESH_END 6.0f /* an unconfirmed last block prints above this */
#endif
struct ol_rx;
struct ol_rx_stats { uint32_t slices, blocks, chars; float snr, offset_hz; size_t arena_used; };
/* claims the arena for owner and lays the working set out in it; NULL
 * with *rc set when the arena is held or too small, NULL with ARENA_OK
 * when the pair, centre or margin is refused. margin 0: OL_RX_MARGIN */
struct ol_rx *ol_rx_open(struct arena *a, uint8_t owner, uint8_t kind, uint16_t tones,
                         uint16_t bw, float centre_hz, uint8_t margin, enum arena_rc *rc);
enum arena_rc ol_rx_close(struct ol_rx *r);
void ol_rx_feed(struct ol_rx *r, const float *x, uint32_t n);
uint32_t ol_rx_read(struct ol_rx *r, char *buf, uint32_t max);   /* decoded text */
void ol_rx_stats(const struct ol_rx *r, struct ol_rx_stats *s);

#endif
