#ifndef TEXTRX_H
#define TEXTRX_H
/*
 * CW, RTTY and PSK31 receive: audio at 12 kHz in, a block at a time, characters out
 * through a callback. Each keeps its own small state, no copy of its input and no
 * allocation; the cost per sample is a turn of one oscillator and a few sums, the
 * rest runs at a lower rate. Portable C11; receive only.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXTRX_FS 12000u                /* the audio rate each decoder takes */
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

/* ---- CW: one tone, keyed; the speed tracked from 5 to 50 WPM ---- */
#define CWRX_DEC 24u                    /* the envelope a step: 2 ms */
#define CWRX_STEP_HZ (TEXTRX_FS / CWRX_DEC)
#define CWRX_BLANK_RUN 96u              /* blanked samples in a row before the blanker looks again: 8 ms */
#define CWRX_WPM_MIN 5u
#define CWRX_WPM_MAX 50u
#define CWRX_EL_MAX 7u                  /* elements a character, at most */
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
struct rttyrx {
    textrx_char_cb out; void *user;
    struct rttyrx_cfg cfg;
    struct textrx_nco nco, tone;        /* to the centre; the half shift at 1500 Hz */
    float ai, aq; uint8_t k;
    float f[8], alpha;                  /* mark and space, two one-pole low passes each, complex */
    float mpk, spk, nf;                 /* the tones' levels and the floor */
    float hav, lav;                     /* the stronger and the weaker tone, averaged */
    bool sq;                            /* squelch open */
    float spb, pos, acc;                /* samples a bit, where the character is, the bit's sum */
    uint8_t st, bit, code;              /* hunting / in a character; the bit (0 start, 1-5 data, 6 stop) */
    uint16_t markrun;                   /* samples of mark in a row */
    bool figs;
};
void rttyrx_init(struct rttyrx *d, const struct rttyrx_cfg *cfg, textrx_char_cb out, void *user);
void rttyrx_feed(struct rttyrx *d, const float *x, size_t n);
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
struct pskrx {
    textrx_char_cb out; void *user;
    float f0, f;                        /* the set frequency, the one the AFC holds */
    struct textrx_nco nco;
    float ai, aq; uint8_t k, dec;       /* dec: 12 kHz samples to one of the 8 a symbol */
    float hi[PSKRX_TAPS], hq[PSKRX_TAPS]; uint8_t hp;   /* the matched filter's history */
    float s2i, s2q, ri, rq, pw;         /* AFC: the squared signal, its lag product, its power */
    float en[PSKRX_SPS]; uint8_t ph, slot, since;       /* energy at each of the 8 phases of a symbol; the one decided at */
    float pi, pq;                       /* the last symbol */
    float q;                            /* how clean the symbols are: 1 clean, 0.64 noise */
    uint16_t word; uint8_t last;
};
void pskrx_init(struct pskrx *d, float hz, textrx_char_cb out, void *user);
void pskrx_set_freq(struct pskrx *d, float hz);
void pskrx_set_baud(struct pskrx *d, float baud);    /* 31.25 (at init), 62.5 or 125 */
void pskrx_feed(struct pskrx *d, const float *x, size_t n);
float pskrx_freq(const struct pskrx *d);
bool pskrx_dcd(const struct pskrx *d);
extern const uint16_t pskrx_varicode[256];      /* G3PLX varicode, characters 0-255, MSB first, no trailing zeros */
char pskrx_varichar(uint16_t code);             /* the character, 0 when none */
#endif
