#ifndef TEXTRX_H
#define TEXTRX_H
/*
 * CW, RTTY and PSK31 receive: audio at 12 kHz in, a block at a time, characters out
 * through a callback. Each keeps its own small state, no copy of its input and no
 * allocation; the cost per sample is a turn of one oscillator and a few sums, the
 * rest runs at a lower rate. Portable C11; receive only.
 */
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXTRX_FS 12000u                /* the audio rate each decoder takes */
/* a sample no sound makes (not a number, infinite, or over 1e6, whose square's square no longer fits) counts as silence: one would stay in the sums for good */
static inline float textrx_sane(float x) { return fabsf(x) < 1e6f ? x : 0.0f; }
typedef void (*textrx_char_cb)(void *user, char c);

/* a complex oscillator: a unit phasor turned a step each sample, its length put back every 64 */
struct textrx_nco { float c, s, dc, ds; uint8_t n; };
void textrx_nco_set(struct textrx_nco *o, float hz, float fs);
static inline void textrx_nco_step(struct textrx_nco *o)
{
    const float c = o->c * o->dc - o->s * o->ds, s = o->s * o->dc + o->c * o->ds;
    o->c = c; o->s = s;
    if (++o->n >= 64u) { const float g = 1.5f - 0.5f * (c * c + s * s); o->c *= g; o->s *= g; o->n = 0; }
}
void textrx_nco_turn(struct textrx_nco *o);     /* the same, one copy in the flash: for the slower rates */

/* ---- CW: one tone, keyed; the speed tracked from 5 to 50 WPM ---- */
#define CWRX_DEC 24u                    /* the envelope a step: 2 ms */
#define CWRX_STEP_HZ (TEXTRX_FS / CWRX_DEC)
#define CWRX_BLANK_RUN 96u              /* blanked samples in a row before the blanker looks again: 8 ms */
#define CWRX_WPM_MIN 5u
#define CWRX_WPM_MAX 50u
#define CWRX_EL_MAX 7u                  /* elements a character, at most */
#define CWRX_RING 512u                  /* ticks kept, 5 to 24 a dit: 2 s and more */
#define CWRX_SUMS 256u                  /* the sound's sums, as far back as a dah reaches */
#define CWRX_RUNS 24u                   /* marks and gaps kept to find the speed by */
struct cwrx {
    textrx_char_cb out; void *user;
    struct textrx_nco nco;
    float ai, aq; uint8_t k;             /* the step's sums */
    float l1i, l1q, l2i, l2q, alpha;    /* two one-pole low passes, 40 Hz */
    float lvl;                          /* the input's mean size, for the blanker */
    uint8_t blank, warm;                /* samples still to blank; steps of the start-up */
    float bi, bq, bt, be; uint16_t bn;   /* this run of blanked samples: its part at the pitch, its energy, its length */
    float nf, peak;                     /* noise floor (from the gaps) and the signal's level, amplitudes */
    bool raw, mark;                     /* above the threshold now; key down after the debounce */
    uint32_t run;                       /* steps in the current state */
    uint8_t pend;                       /* steps the threshold has disagreed with the state */
    float dit, plen;                    /* a dit, in steps, tracked; the last mark */
    uint8_t block, spike; bool noise;   /* the old decoder's settings: see cwrx_settings */
    char el[CWRX_EL_MAX + 2]; uint8_t nel;   /* the character's elements so far, '.' and '-'; nel > CWRX_EL_MAX: too many */
    bool word;                          /* a character since the last word space */
    float wide;                         /* alpha at 40 Hz (or the block's) */
    float zi, zq, ti, tq, off;          /* the step before; how far a mark turns a step, summed; how far off the pitch that is, Hz */
    /* the best path: see cwrx.c */
    float f1i, f1q, f2i, f2q, fal;      /* its two low passes, as wide as the speed needs */
    float sum, q; uint8_t m, mt, nq;    /* this tick's sum; the noise; steps a tick, those summed; ticks heard, to 100 */
    float u, longer, lock;              /* a dit, in ticks; what a mark is longer by; how well the last characters fitted */
    uint32_t wr, rd, done; uint8_t tr;  /* the next tick to hear, the next to work on, the end of the last character printed; ticks since the last look */
    float wp; uint16_t wn;              /* the best path to a word's space under way, and its length */
    uint8_t nrun, prun, scan; bool due; /* the runs kept, the next one's place; the speed being tried; new runs since */
    float tried, fit, fitu;             /* that speed; the best one's misfit, and that one, steps a dit */
    float len[CWRX_RUNS];               /* the last marks (+) and gaps (-), steps */
    uint8_t cm[CWRX_RING], cg[CWRX_RING];   /* the character's elements so far at a mark's end, and at a gap's, as MORSE's */
    uint16_t bm[CWRX_RING], bg[CWRX_RING];  /* how long that mark was, and that gap, and which */
    float s[CWRX_SUMS], a[CWRX_RING], mk[CWRX_RING], gp[CWRX_RING];   /* what the sound says, summed; its size; the best path to a mark's end, and to a gap's */
};
void cwrx_init(struct cwrx *d, float pitch_hz, uint8_t wpm, textrx_char_cb out, void *user);
void cwrx_set_pitch(struct cwrx *d, float pitch_hz);
/* UHSDR's CW decoder settings, acting as they did there: block (8-128, 88 at start) sets how fast the
 * envelope follows, as the old Goertzel's block did (40 Hz at 88, wider and faster when smaller);
 * noise on: a change must hold a quarter dit (off: at once); spike 1: marks and gaps up to 8 old blocks
 * long are lost, 2: those under a third of a dit (0: neither). */
#define CWRX_SPIKE_OFF 0u
#define CWRX_SPIKE_SPIKE 1u
#define CWRX_SPIKE_SHORT 2u
void cwrx_settings(struct cwrx *d, uint8_t block, bool noise, uint8_t spike);
void cwrx_feed(struct cwrx *d, const float *x, size_t n);
void cwrx_flush(struct cwrx *d);                /* print what still waits, up to a second of it: before a transmission */
void cwrx_drop(struct cwrx *d);                 /* drop it: a pause */
uint8_t cwrx_wpm(const struct cwrx *d);
const char *cwrx_lookup(const char *elements);   /* the text for a run of '.' and '-', NULL when none */

/* ---- RTTY: two tones, Baudot, 5 bits with a start bit and 1 to 2 stop bits ---- */
#define RTTYRX_DEC 8u                   /* the tones' rate 1500 Hz */
#define RTTYRX_RATE (TEXTRX_FS / RTTYRX_DEC)
struct rttyrx_cfg {
    float baud;                         /* 45.45 or 50 (any from 20 to 100 works) */
    float shift;                        /* 170 or 450 Hz (up to 1000) */
    float mark_hz;                      /* the mark tone in the audio; space is mark + shift (USB) */
    bool reverse;                       /* mark and space the other way (LSB, or a station sending reversed) */
    bool usos;                          /* back to letters after a space */
};
#define RTTYRX_TBIT 12u                 /* ticks a bit, at most: 11 at 45.45 baud, 10 at 50 (500 Hz) */
#define RTTYRX_RING 128u                /* ticks kept to weigh a character: over 7.5 bits */
#define RTTYRX_WAIT 24u                 /* characters that may wait for a signal in doubt: over 3 s of them */
#define RTTYRX_TRACE 512u               /* ticks kept to look back over: about 5 characters */
struct rttyrx {
    textrx_char_cb out; void *user;
    struct rttyrx_cfg cfg;
    struct textrx_nco nco, tone;        /* to the centre; the half shift at 1500 Hz */
    float ai, aq; uint8_t k;
    float t[4]; uint8_t dec, dk;        /* this tick's sums of mark and space, complex; 1500 Hz samples a tick */
    float sum[4], fresh[4]; uint8_t tbit, bp;   /* each tone summed over the last bit */
    float mpk, spk, nf;                 /* the tones' levels and the floor */
    float hav, lav;                     /* the stronger and the weaker tone, averaged */
    bool sq, over, doubt;               /* squelch open; the signal ended; or it may have been a fade */
    float gone, seen; uint32_t end;     /* how sure it is that the signal has gone, or is back; the tick it went at */
    float r0, way, way0; uint32_t zone, back0, from;   /* how clear the signal was at its end; the tones' ratio since that was seen, summed, and as far as back0, where it may have come back; none printed that began before from */
    uint8_t wn, wait[RTTYRX_WAIT];      /* the characters read since, while that is in doubt */
    uint8_t at[8];                      /* ticks from a character's end back to the end of each of its bits; [7] its start */
    uint32_t n, done;                   /* ticks so far; the last one printed up to */
    float proof; bool proven; uint32_t last;   /* how sure it is that a station keys the tones, as its characters do; the last character's end */
    bool figs;
    /* the arrays last, the smallest first: the rest is within reach of one instruction */
    float box[RTTYRX_TBIT][4];          /* the tones' last ticks, a bit of them */
    uint8_t rest[RTTYRX_RING];          /* the weaker tone over the stronger, 255 for equal */
    float v[RTTYRX_RING], s[RTTYRX_RING];   /* mark (+) or space (-) of the bit ending at each tick; the best path's score to it */
    int8_t u[RTTYRX_TRACE];             /* mark against space at each tick, their share: 127 all mark */
    uint8_t how[RTTYRX_TRACE];          /* how the best path came to each tick: on a mark, or by a character (its code) */
};
void rttyrx_init(struct rttyrx *d, const struct rttyrx_cfg *cfg, textrx_char_cb out, void *user);
void rttyrx_feed(struct rttyrx *d, const float *x, size_t n);
void rttyrx_flush(struct rttyrx *d);            /* print what still waits: before a transmission */
void rttyrx_drop(struct rttyrx *d);             /* drop it: a pause */
void rttyrx_moved(struct rttyrx *d);            /* the dial has moved: drop what is in doubt */
char rttyrx_baudot(uint8_t code, bool figs);     /* the character, 0 for none (shifts, NUL) */
/* reverse for the sideband: mark is the higher RF tone, so the higher audio tone in USB (UHSDR had no
 * reverse setting; a station sending reversed is read with reverse flipped) */
bool rttyrx_sideband_reverse(bool lsb);
/* the send (sideband-free round 4): whether a mark (or a space) goes out on the higher of the two audio tones;
 * mark is the higher RF tone on both sides, so the receive's polarity above reads it */
bool rttytx_high(bool mark, bool lsb);

/* ---- PSK31, PSK63, PSK125: BPSK, varicode; AFC within 50 Hz of the set frequency ---- */
#define PSKRX_DEC 48u                   /* PSK31: 250 Hz, 8 samples a symbol; PSK63 24, PSK125 12 */
#define PSKRX_SPS 8u
#define PSKRX_TAPS 16u
#define PSKRX_AFC_SPAN 50.0f
#define PSKRX_FFT 256u                  /* the search's block: 1 s at PSK31 */
#define PSKRX_BINS 206u                 /* its bins kept: 50 Hz each way */
#define PSKRX_RING 1024u                /* samples kept to go back over, 8 a symbol: 4.1 s at PSK31 */
#define PSKRX_BACK 128u                 /* symbols kept to look back over */
#define PSKRX_CLEAN 64u                 /* symbols whose cleanness is kept: a character's, when it is read */
#define PSKRX_WAIT 24u                  /* characters that may wait for a signal in doubt: 3 bits each at the least, 64 bits */
struct pskrx {
    textrx_char_cb out; void *user;
    float f0, f;                        /* the set frequency, the one the AFC holds */
    struct textrx_nco nco;
    float ai, aq, ni, nq; uint8_t k, dec, tk;   /* this sample's sums, and the next one's; dec: 12 kHz samples to one of the 8 a symbol; tk: to the next turn of the work */
    /* those samples, turned back to the set frequency, and the decoder's place in them: it goes back when a signal is found */
    struct textrx_nco back, fwd;
    uint32_t wr, rd, old;               /* written, decoded; where the last station that the search saw too was heard last */
    uint8_t hp;                         /* the matched filter's place in its history */
    /* the search: the squared signal, turned back to the set frequency, a block at a time through an FFT */
    float all, bins, bi, bq, be;         /* the block's power, squared; its bins' sum so far; its own timing, and power */
    uint32_t zat; uint16_t zn; int16_t most; uint8_t blocks, work;   /* where the block starts; samples since; the largest bin so far; the step of the work, 0 none */
    float ti, tq; uint8_t ph, slot, since;   /* timing: where in the symbol the energy peaks; the phase decided at */
    float pi, pq, lev;                  /* the last symbol; the symbols' size, squared */
    float ri, rq;                       /* the turn a symbol the signal still makes, doubled: what is left of the offset */
    float ui, uq, ue;                   /* the same over a few symbols, and their size */
    float q;                            /* how clean the symbols are: 1 clean, 0.64 noise */
    /* the turn's share of the size, averaged; how sure it is that the signal has gone, or is back; the least size that says so;
     * q at the end, twice; the shares since it was seen, summed, and as far as back0; the timing and power since then */
    float part, gone, seen, was, qend, q0, sum, sum0, fi, fq, fe; uint32_t born, from, end, sure, zone, back0; bool live, over, held;   /* the symbol the decoder began at, those a signal started and went at, the one to print up to, where its end was seen, and where it may have come back; there is one; it may have gone; the search saw it where it is read */
    bool tone;                          /* it was a steady carrier: a birdie, most likely */
    uint8_t w0, wn;                     /* the ring of characters that wait: the first, and how many */
    uint8_t crun; float carr;           /* the steady carrier's bits so far; its score */
    /* the bit being worked on: the step, 0 none; the best way to end on it so far; the sums of six bits' patterns */
    uint8_t step, best; float top;
    uint32_t n, done;                   /* symbols so far; the last one printed up to */
    /* the arrays last, the smallest first: the rest is within reach of one instruction */
    float hi[PSKRX_TAPS], hq[PSKRX_TAPS], x[16];   /* the matched filter's history; the last bits, 1 (+) or 0 (-), as heard */
    uint8_t clean[PSKRX_CLEAN];         /* each symbol's turn along none or a half, 255 all of it */
    uint8_t wait[PSKRX_WAIT]; uint16_t wat[PSKRX_WAIT];   /* the characters that wait, a ring; the bit each ended at */
    uint8_t how[PSKRX_BACK], run[PSKRX_BACK];   /* the character that ends at each bit on the best path, 0 an idle bit, 1 a steady carrier; that carrier's bits up to it */
    float lo[64], low[64], hi6[64];     /* those sums */
    float s[PSKRX_BACK];                /* the best path's score to each bit */
    float pw[PSKRX_BINS], z[PSKRX_FFT][2];   /* the search: each bin's share of the power, averaged over blocks; the block worked on */
    float r[PSKRX_RING][2];             /* 8 samples a symbol, turned back to the set frequency */
};
void pskrx_init(struct pskrx *d, float hz, textrx_char_cb out, void *user);
void pskrx_set_freq(struct pskrx *d, float hz);
void pskrx_set_baud(struct pskrx *d, float baud);    /* 31.25 (at init), 62.5 or 125 */
void pskrx_feed(struct pskrx *d, const float *x, size_t n);
void pskrx_flush(struct pskrx *d);              /* print what still waits: before a transmission */
void pskrx_drop(struct pskrx *d);               /* drop it: a pause */
void pskrx_moved(struct pskrx *d);              /* the dial has moved: drop what is in doubt, go back over nothing before it */
float pskrx_freq(const struct pskrx *d);
bool pskrx_dcd(const struct pskrx *d);
extern const uint16_t pskrx_varicode[256];      /* G3PLX varicode, characters 0-255, MSB first, no trailing zeros */
char pskrx_varichar(uint16_t code);             /* the character, 0 when none */
#endif
