/* drivewin: the drive windows a steady carrier stays out of (window-guard, #411).
 *
 * At some drives the HF amplifier sends a signal at half the carrier's frequency. On 17 and 12 m one window of drive has
 * it, across the whole band and from the start of a key-up to its end, whatever the heat; near full power 10 m has one
 * from 29.3 to 29.7 MHz alone, so a row is a stretch of frequency, not always a band. A steady carrier whose drive is
 * inside goes to the window's lower edge, never up. SSB and AM swing through every level, so the guard does nothing for
 * them (a steady tone in USB gave the same line as CW); there only the supply helps: at 13.8 V every point read passed.
 *
 * A drive is the amplifier's, x 10000 of full: the factor (eepromcal_hfp_factor) times the level what is sent has against
 * CW's (dwin_level_t), as the windows were read in CW. The rows are @aramder's readings of 24 and 25 Dec 2026 on one PMR-171,
 * board variant 2, power range 1, 12.0 V. No reading, no row: another model, variant, range or band drives as before.
 *   17 m: over 0.0792 (-55 dBc, 0.34 W) and under 0.1089 (-62 or lower, about 4 W). Between them 0.0891 gave -26 to -33,
 *         and 0.0990 -35 to -58 over seven key-ups, three of them worse than -46, so it is inside. At 13.2 V one
 *         reading was -49 and at 13.6 V one was -54; the supply figure hasn't been read beside a meter: clear over 13.6 V.
 *   12 m: over 0.0792 (under -73 dBc in three key-ups, 0.33 W) and under 0.0990 (under -78). 0.0891 gave -34 to -37 at
 *         12.0 V, -51 at 12.8, -57 at 13.2, and passed at 13.8. No supply lets it go until a meter has been at the radio's
 *         own socket (@aramder's review of #432). Keyed, the radio's figure reads 0.02 V under the supply's terminals at
 *         12.0 V and 0.09 under at 13.8, leads included: low, so a window is kept a little longer, never let go early.
 *   10 m, over 29.000 MHz to the filter's end (ten-window, readings of 25 and 26 Dec 2026): over 0.1056 (step 12) and
 *         under 0.1760 (step 20). 0.1320 to 0.1584 gave -37.5 to -47.7 at 29.30 to 29.69 MHz, at 12.0 V and, about a step higher up, at
 *         13.8 V: no supply clears it. Both edges are inferred, neither was read there. The lower: at 29.000 step 12
 *         passed at both supplies (-56), and 13 and 14 didn't, at other fractions of the carrier. The upper: step 18 was
 *         still at -41.6 at 13.8 V; step 19 read -71 or lower at 12.0 V and clean at 13.8 V, so step 20 has one to spare. 29.0 to 29.3 MHz wasn't read and counts as inside; 29.000
 *         was, and is clean at steps 16 to 19, as 28.0 and 28.5 are.
 * 15 m passes but for its lowest powers. 10 m's lower windows (step 8 across the band, 13 and 14 at 28.0 and 29.0) have no
 * row: step 7 was never read, and 5 and 6 are no better place (docs/reports/ten-window.md).
 * Under the windows, at 0.6 to 20 mW, the line is over the limit too (15 m's steps 5 and 6, -26 to -38; 10 m's). The guard moves no drive there
 * and makes none there better. Nothing was read under 12.0 V, so there a row always holds in full.
 *
 * Portable C11, no hardware. */
#ifndef DRIVEWIN_H
#define DRIVEWIN_H

#include <stdint.h>

#define DWIN_READS     4u       /* the supply counts once read this many times in a row in a key-up, the lowest of them */
#define DWIN_MIN_10MV  1200u    /* 12.0 V, the lowest supply any reading was made at */

typedef struct {
    uint16_t lo, hi;            /* drive x 10000: inside is over lo and under hi; both 0: no window */
    uint16_t clear_10mv;        /* the supply read keyed over which it is gone, 0 never */
} dwin_win_t;
typedef struct {
    uint8_t model, variant, range;
    uint32_t from_hz, to_hz;    /* both in */
    dwin_win_t own;             /* at the stock's bias */
    uint8_t bias_pct;           /* bias-offset: from this percent up the window is the next one; 0 never read */
    dwin_win_t bias;
} dwin_row_t;

/* The row for hz, NULL for none. */
const dwin_row_t *dwin_row(uint8_t model, uint8_t variant, uint8_t range, uint32_t hz);
/* The radio's rows in turn, n from 0, NULL past the last. */
const dwin_row_t *dwin_nth(uint8_t model, uint8_t variant, uint8_t range, unsigned n);

/* The level of what is sent, against CW's at one factor: the least and the most it has. A window is judged by both, and its
 * edge by the most, so that no carrier's edge is inside. test_digsend reads each of these from the radio's own audio path. */
typedef struct { float lo, hi; } dwin_level_t;
#define DWIN_L_TUNE ((dwin_level_t){ 1.037f, 1.053f })  /* TUNE: 1.040 (own-gain); kept as wide as it was with the user's compressor */
#define DWIN_L_TUNE_CW ((dwin_level_t){ 1.0f, 1.0f })       /* TUNE in CW */
#define DWIN_L_TUNE_FM ((dwin_level_t){ 0.875f, 0.875f })   /* and in FM, FM's own carrier */
#define DWIN_L_RTTY ((dwin_level_t){ 1.109f, 1.110f })  /* RTTY's own generator, whatever the compressor, and in TUNE */
#define DWIN_L_PATH 1.037f                              /* the most the SSB path gives: its ALC holds the tones there */
/* The radio's own tones in USB and LSB, from from_hz to to_hz of audio. own-gain: one level, whatever the TX compressor is set
 * to, since tx_processor.c gives them a gain of their own (TX_OWN_GAIN). lo is SSTV's and Olivia's mean level too: they swing */
dwin_level_t dwin_tones(uint16_t from_hz, uint16_t to_hz);

/* 1 when the supply read (10 mV, 0 not known), or the bias, leaves r with no window */
int dwin_clear(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv);
/* The factor a steady carrier of level l gets for factor f: the one that puts its most on the lower edge inside r's window,
 * else f itself, to the bit. bias_pct: the band's percentage now. supply_10mv: read in this key-up, 0 not known. At 0, or
 * under DWIN_MIN_10MV, the window at the stock's bias holds in full, so it holds from a key-up's first drive. */
float dwin_factor(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv, dwin_level_t l, float f);
float dwin_drive(const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv, float drive);    /* the same, a drive as CW's */

/* One key-up: the supply read in it, and the lift, the one time its power comes up again from the edge once the supply clears
 * the window. The lift is DWIN_LIFT in drive a supply read (80 ms): at most 1 dB of power, 17 m's whole window in 1.4 s. The
 * watt protection reads every step of it. The SWR trip does not: its time starts at 0.25 W on the stock's scale, which is
 * about 1.6 W shown at a trim of 100 (1.1 to 2.7 W at trims 140 to 60), and under that only its count of 25 results in a
 * row works, as in any key-up at that power. From there up a high SWR trips it in about 0.16 s, two steps. After the lift the
 * guard goes on: a read that no longer clears the window brings the edge back at once, to the unkey. Main loop only. */
#define DWIN_LIFT      1.02f
typedef struct {
    uint16_t v[DWIN_READS];
    uint8_t n, at;
    uint8_t lifted, fell;       /* a carrier went into the window on a clear supply; that supply fell since */
    float put, from;            /* the factor the guard left, and the most the lift may bring it to */
} dwin_key_t;
/* A factor was worked out: set as asked, got what the guard leaves of it with the supply read, edge what it leaves with none.
 * now: the one in use; keyed 0: a new key-up. may: the call may raise the power. Returns the factor to use: a call while
 * keyed never goes further into a window than the lift has. */
float dwin_note(dwin_key_t *k, int keyed, int may, float set, float got, float edge, float now);
void dwin_read(dwin_key_t *k, uint32_t v10mv);          /* one supply read, keyed */
uint16_t dwin_supply(const dwin_key_t *k);              /* the lowest of the last DWIN_READS, 0 not known or fallen since */
void dwin_judge(dwin_key_t *k, int clear);              /* after a read: clear is dwin_clear's word for dwin_supply */
/* After a read: the factor to use, from set, as asked, and now, the one in use. supply_10mv: dwin_supply's, or 0 for a carrier
 * that keeps the edge to its unkey. Lower at once, whatever put the factor in the window; higher only by the lift, on a supply
 * that clears it, from the very factor the guard left, and never over what was set */
float dwin_after(dwin_key_t *k, const dwin_row_t *r, uint8_t bias_pct, uint16_t supply_10mv, dwin_level_t l, float set, float now);

#endif
