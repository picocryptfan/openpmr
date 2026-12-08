/* SPDX-License-Identifier: GPL-3.0-or-later
 * musicapp: the MUSIC app, portable C11.  The stock's MUSIC plays a phone's
 * music over Bluetooth to the speaker (docs/reports/bt-modes.md § 3); ours keeps
 * it and ends it as the owner asked (30 Nov 2026, roadmap item 40): leaving the
 * screen, a PTT press or any TX request turns Bluetooth audio off, the route back
 * to receive and the phone told to stop (btmod's bt_music close), before anything
 * else.  A TX request whose end can't finish (a route write failed) is refused.
 *
 * The module's own commands (btmod.c): volume AT+CA 0-30 on family A (the stock's
 * set-up sends AT+CA30) and AT+VOLUME 0-15 on family B (the stock's AT+VOLUME5 and
 * AT+VOLUME15).  Play/pause and next/previous: no command for them is in the
 * stock's code (bt-modes.md, uart-trace), so the screen has none. */
#ifndef PMR171_MUSICAPP_H
#define PMR171_MUSICAPP_H

#include <stddef.h>
#include <stdint.h>

#define MU_VOL_MAX   15u   /* the setting's range, BT_VOL_MAX */
#define MU_VOL_STOCK 15u   /* the stock's AT+VOLUME15 while MUSIC is open */

/* Keys: the knob press turns Bluetooth audio on or off, the knob or LEFT/RIGHT the volume */
enum mu_op { MU_OP_NONE = 0, MU_OP_TOGGLE, MU_OP_VOL };
typedef struct { uint8_t op; int8_t val; } mu_cmd_t;
mu_cmd_t mu_key(unsigned key, int is_long, int arg);   /* uikeys.h's key, as ua_press has it */
int32_t  mu_pack(mu_cmd_t c);
mu_cmd_t mu_unpack(int32_t a);

/* The module family (btmod.h enum bt_family): 1 A, 2 B.  Whether its volume command
 * is known; the value that command takes for a 0-15 setting (A: x 2); the setting
 * after n steps, kept in 0-15. */
int     mu_vol_known(uint8_t family);
uint8_t mu_vol_arg(uint8_t family, uint8_t vol);
uint8_t mu_vol_step(uint8_t vol, int n);

/* Why it ended, kept for the screen */
enum mu_end { MU_END_NONE = 0, MU_END_LEAVE, MU_END_PTT, MU_END_TX, MU_END_FAILED };
/* is_on: the route is in, or wanted; close: 0 once the route is out (call again when not) */
typedef struct { int (*is_on)(void *u); int (*close)(void *u); void *u; } mu_ops_t;
/* Ends MUSIC for cause (MU_END_LEAVE, _PTT or _TX).  0: off, go on (a TX request goes on
 * with every TX check); 1: still on, a TX request is refused.  *last takes the cause, or
 * MU_END_FAILED, when MUSIC was on. */
int mu_end(const mu_ops_t *o, unsigned cause, uint8_t *last);

/* The screen's rows, from what the glue reads */
enum mu_err { MU_E_NONE = 0, MU_E_MODULE, MU_E_ROUTE, MU_E_TX };   /* TX: not turned on in TX */
typedef struct {
    uint8_t on, waiting;        /* the route is in; waiting for broadcast FM to close */
    uint8_t family, link;       /* enum bt_family; the module reported a connection */
    uint8_t vol, err, ended;    /* the MUSIC volume setting; enum mu_err; enum mu_end */
} mu_screen_t;
#define MU_ROWS  4u
#define MU_VALUE 32u
typedef struct { const char *label; char value[MU_VALUE]; } mu_row_t;
unsigned mu_rows(const mu_screen_t *in, mu_row_t *out);

#endif /* PMR171_MUSICAPP_H */
