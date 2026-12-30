/* wattstab: the built-in power table: watts to a drive position and back, by the model id, board variant, power
 * range, band and supply volts (docs/reports/watts-table.md).
 *
 * A position is a power step with a decimal, over 0 and at most 25: the radio's own calibration still scales it as it
 * scales a step. The table is in CW terms; each mode's level at one drive moves it. Watts are the peak in SSB and AM,
 * the carrier in every other mode. Between two points the line is straight in dB of watts against dB of position.
 *
 * The figures are made by tools/watts/gen_table.py from published readings of two radios (tools/watts/readings.txt).
 * A board, range or band without readings has no table here: WATTSTAB_NONE, never a guess.
 *
 * The power range is a setting, not a kind of radio: the stock's 5 W (1) or 20 W (0) choice, store id 12, which picks
 * the pre-PA bias and the trims that are loaded. The table's two ranges come from two radios, each read on one range
 * only. Whether the range or the radio makes the difference between them isn't known yet.
 *
 * On the radio the table is in flash sectors 8-9 (.bank2_ro): call this from the main loop only, never from an
 * interrupt. Portable C11, no hardware. */
#ifndef WATTSTAB_H
#define WATTSTAB_H

#include <stdint.h>
#include "pwrtab.h"             /* pwrtab_kind_t: the kinds of key-up */

#define WATTSTAB_POINTS  13u    /* figures a band, 0.1 to 20 W; its top is one more */
#define WATTSTAB_BANDS   10u    /* the drive's band index 0-9, 160 to 10 m (eepromcal_band_index) */
#define WATTSTAB_POS_MAX 25.0f
#define WATTSTAB_MIN_W   0.1f

typedef enum {
    WATTSTAB_OK = 0,
    WATTSTAB_MAX,       /* the band can't give the figure in this mode at these volts: its most, and those watts */
    WATTSTAB_NONE,      /* no table here: no position, no watts */
    WATTSTAB_BADARG     /* a figure under 0.1 W, infinite or not a number, or an unknown kind: no position, no watts */
} wattstab_status_t;

typedef struct {
    wattstab_status_t st;
    float pos;          /* the drive position, 0 with none */
    float watts;        /* what it gives by the table: the figure asked for, or the band's most */
} wattstab_drive_t;

/* Where: a radio's board and power range, and the drive's band index. */
typedef struct { uint8_t model, variant, range, band; } wattstab_key_t;

/* The position for watts in kind. volts: the supply just before the key-up, read between the 12.0 and 13.8 V rows and
 * held at them outside; under 9.0 or not a number counts as not known and takes the 13.8 V row, whose top needs the least
 * drive. Range 0 has one row, for every supply. */
wattstab_drive_t wattstab_drive(wattstab_key_t key, pwrtab_kind_t kind, float volts, float watts);

/* The watts a position gives in kind: 0 under the table's first point, held at the band's top over its last, and -1
 * with no table, an unknown kind or a position not a number. On 80 m, range 0, it goes on over the top to the most read
 * there, 27 W in FM at step 25; what CW gives past that drive isn't known. No drive is worked out over the top. */
float wattstab_watts(wattstab_key_t key, pwrtab_kind_t kind, float volts, float pos);

/* A kind's level at one drive against CW's; 1 for an unknown kind. window-guard: the drive windows were read in CW. */
float wattstab_level(pwrtab_kind_t kind);

/* watts-about: 1 when hz is inside a band the board's table was measured on, both edges in, with the radio on that power
 * range (watts-join); 0 between them, where the drive takes the nearest band's row, on a band whose row is worked out
 * from the other range (range 0's 60, 30, 15, 12 and 10 m), and on a board or range with no table. */
int wattstab_measured(uint8_t model, uint8_t variant, uint8_t range, uint32_t hz);
/* The band of those hz is inside, 0-9 (160 to 10 m), whatever the range; -1 between them or on another board. */
int wattstab_band_at(uint8_t model, uint8_t variant, uint32_t hz);

#endif
