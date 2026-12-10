/* spkvol: the PMR-171 volume control, one setting (0-30) to the codec's two output
 * registers, a sample gain and the speaker amp's mode.
 *
 * The top step is the stock's loudest clean setting (docs/reports/audio-stock.md, test 7):
 * SVOL 30 (register 2 at +6 dB and UHSDR's sample gain 30 / 2.5 - 5.35 = 6.65) with
 * HVOL 64 (register 3 at -10 dB). Lower steps take both outputs down together by the
 * same number of dB, 1 dB a step at the quiet end, 2 and then 3 dB near the top. Step 1
 * is 50 dB under the top, well below the stock's HVOL 50 (14 dB under HVOL 64).
 *
 * The speaker amp (expander 0 bit 3) always stays in mode 1, the bit set: mode 2 is
 * silent on this unit (the owner heard nothing at HVOL 66-80, where the stock picks it).
 * Portable C11, no libm. */
#ifndef SPKVOL_H
#define SPKVOL_H

#include <stdint.h>

#define SPKVOL_STEPS        30u    /* the top step, UHSDR's AUDIO_GAIN_MAX */
#define SPKVOL_DEFAULT      24u    /* the owner's HVOL 50 (14 dB under the top) */
#define SPKVOL_FRESH        8u     /* a fresh or blank store: about a quarter of the steps, quiet (panel-speed) */
#define SPKVOL_REG_MUTE     0x2Fu  /* WM8731 headphone out: 0x2F and below mute */
#define SPKVOL_REG_0DB      0x79u  /* 0 dB; 1 dB a count, 0x7F is +6 dB */
#define SPKVOL_TOP_SPK_DB   6      /* register 2 at the top: the stock's SVOL 16-30 */
#define SPKVOL_TOP_LINE_DB  (-10)  /* register 3 at the top: the stock's HVOL 64 */
#define SPKVOL_TOP_SOFT     6.65f  /* the stock's sample gain at SVOL 30 */
#define SPKVOL_AMP_MODE     1u     /* expander 0 bit 3 set; mode 2 (clear) is silent */

typedef struct {
    uint8_t spk_reg;   /* register 2 (left, the speaker), 7 bits, without the zero-cross bit */
    uint8_t line_reg;  /* register 3 (right, the handset) in receive */
    uint8_t amp_mode;  /* always SPKVOL_AMP_MODE */
    float   soft_gain; /* sample gain on the speaker channel, 1.0 = none */
} spkvol_t;

/* dB under the top for a step (0 for the top); steps above the top count as the top.
 * Step 0 is mute and returns SPKVOL_ATT_MUTE. */
#define SPKVOL_ATT_MUTE (-128)
int spkvol_att_db(uint8_t step);

/* The registers and sample gain for a step. */
void spkvol_map(uint8_t step, spkvol_t *out);
/* dead-settings: spkvol_map with the handset at the stock's HVOL (50-80, held to it): register 3
 * at the top step is HVOL + 0x2F, as the stock writes it, and each step under the top takes it down
 * as spkvol_map does; HVOL 64 is spkvol_map itself.  The speaker and the amp are as spkvol_map: the
 * stock's rule that picks amp mode 2 above HVOL 65 is not followed, mode 2 is silent on this unit. */
#define SPKVOL_HVOL_MIN 50u
#define SPKVOL_HVOL_MAX 80u
#define SPKVOL_HVOL_REF 64u    /* spkvol_map's handset at the top */
void spkvol_map_hvol(uint8_t step, uint8_t hvol, spkvol_t *out);

/* dead-settings-2: the store's handset mark (EEPROM_PMR171_HVOL_MARK).  A store from before it holds
 * HVOL as the stock's 73, which drove nothing then, so it holds no choice of the user's: it loads
 * once as SPKVOL_HVOL_REF, and no handset gets louder from the update.  A store with the mark keeps
 * its value.  1 when it changed *hvol and *mark. */
#define SPKVOL_HVOL_MARK 1u
int spkvol_hvol_load(uint8_t *hvol, uint8_t *mark);

#endif
