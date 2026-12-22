/* SPDX-License-Identifier: GPL-3.0-or-later
 * keyerapp: the KEYER app's logic, portable C11 (roadmap 40, design job 3, keyer-ui).
 * Four clip slots (firmware/keyer), each with its length and where it came from.
 * A clip recorded from received audio is for listening only: PLAY sends it to the
 * speaker, and SEND and LOOP refuse it (the owner, 19 Dec 2026). Clips are sent
 * only from this app (no main-screen key for now). While a send, a loop, a play or
 * a recording runs, any key stops it; the PTT stops a send or a loop in the glue.
 *
 * Keys: the knob or UP/DOWN picks a row (slots 1-4, then the loop's sends and
 * gap); LEFT/RIGHT changes the picked loop setting; 1 REC, 2 PLAY, 3 SEND,
 * 4 LOOP on the picked slot; the knob press plays it; MENU or the press held
 * goes back (uiapps.c). */
#ifndef PMR171_KEYERAPP_H
#define PMR171_KEYERAPP_H
#include <stddef.h>
#include <stdint.h>
#include "keyer.h"

#define KA_SLOTS     KEYER_SLOTS
#define KA_R_SENDS   KA_SLOTS          /* the loop's sends row */
#define KA_R_GAP     (KA_SLOTS + 1u)   /* the loop's gap row */
#define KA_SEL_ROWS  (KA_SLOTS + 2u)   /* rows the knob picks */
#define KA_GAP_STEP_MS 5000u           /* LEFT/RIGHT on the gap: 5 s a step */

/* Where a slot's clip came from: received audio is listen-only */
enum ka_src { KA_SRC_NONE = 0, KA_SRC_RX, KA_SRC_OTHER };

enum ka_op { KA_OP_NONE = 0, KA_OP_SEL, KA_OP_SET, KA_OP_REC, KA_OP_PLAY, KA_OP_SEND, KA_OP_LOOP };
typedef struct { uint8_t op; int8_t val; } ka_cmd_t;
ka_cmd_t ka_key(unsigned key, int is_long, int arg);   /* uikeys.h's key, as ua_press has it */
int32_t  ka_pack(ka_cmd_t c);
ka_cmd_t ka_unpack(int32_t a);

typedef struct { uint32_t ms; uint8_t src; } ka_slot_t;
typedef struct { uint8_t row, sends; uint32_t gap_ms; } ka_state_t;
void ka_init(ka_state_t *s);   /* row 0, the loop at keyer.h's defaults */

/* What the glue does for a command. busy: a send, a loop, a play or a recording runs. */
enum ka_do { KA_DO_NONE = 0, KA_DO_STOP, KA_DO_DRAW, KA_DO_LOOPSET, KA_DO_REC, KA_DO_PLAY, KA_DO_SEND, KA_DO_LOOP, KA_DO_REFUSE };
/* Why the app refuses a command before the glue sees it */
enum ka_refuse { KA_RF_NONE = 0, KA_RF_PICK, KA_RF_EMPTY, KA_RF_LISTEN };
unsigned ka_step(ka_state_t *s, ka_cmd_t c, int busy, const ka_slot_t slot[KA_SLOTS], uint8_t *refuse);
const char *ka_refuse_text(unsigned r);
const char *ka_why_text(unsigned why);   /* enum keyer_why, for the last stop's row */

/* The screen's rows, from what the glue reads */
typedef struct {
    ka_slot_t slot[KA_SLOTS];
    uint8_t row, sends;
    uint32_t gap_ms;
    uint8_t state, why;        /* keyer.h: the send's state and the last stop */
    uint8_t sent;              /* key-ups granted in this send or loop */
    uint8_t playing, recording;
    uint32_t rec_ms;           /* the recording's length so far */
    const char *note;          /* the last refusal or stop's detail, NULL for none */
} ka_screen_t;
#define KA_ROWS   (KA_SEL_ROWS + 1u)
#define KA_VALUE  32u
typedef struct { const char *label; char value[KA_VALUE]; uint8_t sel; } ka_row_t;
unsigned ka_rows(const ka_screen_t *in, ka_row_t *out);
#endif /* PMR171_KEYERAPP_H */
