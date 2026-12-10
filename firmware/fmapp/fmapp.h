/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the RADIO app (broadcast FM), the parts that need no hardware.
 *
 * The stock's RADIO app tunes 88.0-108.0 MHz in 100 kHz steps with volume 0-15 and
 * saves only the frequency and the volume (docs/reports/radio-trace.md section 3).
 * Kept: those, with 87.5 MHz as the band's foot (fmchip's band). Added: seek both
 * ways and ten presets on keys 1-9 and 0 (a press recalls, a long press stores).
 *
 * Keys on the screen: the knob steps 100 kHz a detent (the band wraps), up and
 * down seek, left and right set the volume, 0-9 the presets; MENU or the knob
 * held goes back, and leaving the app turns the chip off (the glue).
 *
 * TX: a TX request while FM plays closes FM first (the chip off, its audio lines
 * back), then goes on through every TX check as before; if the close can't finish
 * (a bus error), the request is refused and counted as before (fa_tx_handover).
 */
#ifndef FMAPP_H
#define FMAPP_H
#include <stddef.h>
#include <stdint.h>

#define FA_PRESETS  10u
#define FA_FREQ_MIN 8750u    /* 10 kHz units: 87.5 MHz */
#define FA_FREQ_MAX 10800u   /* 108.0 MHz */
#define FA_STEP     10u      /* 100 kHz */
#define FA_VOL_MAX  15u

typedef struct { uint16_t freq; uint8_t vol; uint16_t preset[FA_PRESETS]; } fa_saved_t;   /* preset 0: empty */

enum fa_op { FA_OP_NONE = 0, FA_OP_STEP, FA_OP_SEEK, FA_OP_VOL, FA_OP_RECALL, FA_OP_STORE };
typedef struct { uint8_t op; int8_t val; } fa_cmd_t;   /* val: steps, the way (+1 up), or the preset (0-9) */

/* What the glue does after fa_apply: bits */
#define FA_DO_TUNE   1u   /* tune to s->freq */
#define FA_DO_VOL    2u   /* set s->vol */
#define FA_DO_SEEK   4u   /* seek, the way in the command's val */
#define FA_DO_MSG    8u   /* *msg is the bottom line's message */

int fa_preset_of_digit(unsigned d);              /* 1-9 to 0-8, 0 to 9; -1 for anything else */
int fa_preset_set(uint16_t f);                   /* a stored preset holds a station */
uint16_t fa_step(uint16_t f, int n);             /* n 100 kHz steps, wrapping within the band */
int fa_preset_of_freq(const fa_saved_t *s, uint16_t f);   /* the first preset that holds f, or -1 */
fa_cmd_t fa_key(unsigned key, int is_long, int arg);     /* uikeys.h's key, as ua_press has it */
int32_t fa_pack(fa_cmd_t c);
fa_cmd_t fa_unpack(int32_t a);
unsigned fa_apply(fa_saved_t *s, fa_cmd_t c, char *msg, size_t n);

/* The screen's rows, from what the glue reads */
enum fa_err { FA_E_NONE = 0, FA_E_MODEL, FA_E_TX, FA_E_CHIP, FA_E_IO, FA_E_MUSIC, FA_E_STUCK };
typedef struct {
    uint8_t open, starting, seeking, err;   /* err: enum fa_err, the last open or close's */
    uint8_t rssi, stereo, vol;              /* the chip's RSSI field (0-127) and its stereo bit */
    uint16_t freq;
    int8_t preset;                          /* the preset that holds freq, or -1 */
} fa_screen_t;
#define FA_ROWS  5u
#define FA_VALUE 32u
typedef struct { const char *label; char value[FA_VALUE]; } fa_row_t;
unsigned fa_rows(const fa_screen_t *in, fa_row_t *out);
void fa_freq_text(uint16_t f, char *buf, size_t n);   /* "93.8 MHz" */

/* TX hand-over: is_open 1 while FM holds its audio lines; close turns the chip off
 * and puts the lines back, and may not finish (a bus error: the poll retries it). */
typedef struct { int (*is_open)(void *u); void (*close)(void *u); void *u; } fa_tx_ops_t;
int fa_tx_handover(const fa_tx_ops_t *o);   /* 0: go on with the TX checks; 1: refused, FM still holds the lines */
#endif
