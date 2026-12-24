/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the Bluetooth module on USART1, portable C11.
 *
 * From docs/reports/bt-modes.md (the stock's set-up at 0x0805DF88):
 *  - Boot probe, a state machine run from the main loop, never waiting: at
 *    115200 "AT+QV" (a reply with QV: family A), then "AT+BAUD" (BAUD: family
 *    B), then at 9600 "AT+BAUD8" (OK: the module is moved to 115200 for the next
 *    boot, no set-up this boot); the cycle runs 3 times, then "not detected".
 *  - Each family's set-up in the stock's order, with names from the per-model
 *    table, each queried first and written only when the module reports another.
 *  - The serial entry: one byte stream shared by our protocol (C3), the stock CAT
 *    (A5), the Bluetooth mic's 04 00 xx frames and the module's own text lines,
 *    split by the first byte while every parser is idle (docs/protocol.md
 *    § Byte streams).
 *  - Mic PTT through the TX check; unkeyed when the link drops or no release
 *    comes within the time-out.
 *  - The MUSIC route (A2DP speaker) from the per-model table, off at boot.
 */
#ifndef PMR171_BTMOD_H
#define PMR171_BTMOD_H

#include <stdint.h>

/* The family byte, readable over our protocol as a read-only setting. */
enum bt_family {
    BT_FAM_PROBING = 0,   /* probe or set-up running                          */
    BT_FAM_A,             /* answered AT+QV (KT1025A/BT201 class, guess)      */
    BT_FAM_B,             /* answered AT+BAUD (JDY class, guess)              */
    BT_FAM_MOVED,         /* answered AT+BAUD8 at 9600: set up at next boot   */
    BT_FAM_NONE           /* not detected                                     */
};

#define BT_MODEL_ANY   0xFFu
#define BT_TRIES       3u
#define BT_REPLY_MS    500u    /* wait for a reply line (ours; the stock's not traced) */
#define BT_LINE_MAX    64u
#define BT_MIC_IDLE_MS 100u    /* a partial 04 00 xx frame is dropped after this */
#define BT_TOT_CAP_MS  180000u /* mic PTT limit when the radio's TOT is off      */
/* The mic PTT's accept (link-fixes A): the module passes a paired phone's bytes
 * through, so a 04 00 00 may come from any sender.  The first press after each
 * connection asks the owner on the radio (the glue draws bt_mic_asking) and keys
 * nothing; RIGHT allows, LEFT refuses, as our protocol's control prompt. */
#define BT_MIC_PROMPT_MS 60000u /* an unanswered prompt refuses                  */
#define BT_MIC_GUARD_MS  300u   /* a key press must begin this long after the drawing */
#define BT_MIC_REFUSE_MS 10000u /* after a refusal, presses are dropped this long */
#define BT_NEAR_BYTES    600u   /* after an error on the line: the glue's ring (512) and a link line, whole */
#define BT_TX_WAIT_MS    500u   /* a key-up not seen in TX by then was refused   */
enum bt_mic_ok { BT_MIC_ASK = 0, BT_MIC_ASKED, BT_MIC_ALLOWED };

/* Settings (config ids 492-494 in the fork): 0-15, written with the family's
 * own command.  Family A has AT+CA 0-30 (value x 2) and no mic command known. */
#define BT_VOL_MAX        15u
#define BT_VOL_DEFAULT    5u   /* the stock's AT+VOLUME5 at boot (family B)     */
#define BT_MIC_DEFAULT    5u   /* the stock's AT+MICVL5                          */
#define BT_MUSIC_DEFAULT  15u  /* the stock's AT+VOLUME15 while MUSIC is open    */

/* The per-model Bluetooth row, keyed by model id and board variant A. */
typedef struct {
    uint8_t model, a;          /* model 0-7 and A, or BT_MODEL_ANY              */
    const char *name;          /* the module's name, "<model>-BT"               */
    uint8_t  uart;             /* the STM32 USART number                        */
    char     rx_port; uint8_t rx_pin;   /* 'B', 7: PB7 */
    char     tx_port; uint8_t tx_pin;   /* 'B', 6: PB6 */
    uint32_t baud;
    /* MUSIC route: two expanders, each a mask and its levels with the route in
     * and out.  The stock flags the route in S+0x64 bit 6 ("Bluetooth audio
     * on"); ours is bt_t.music. */
    struct { uint8_t exp; uint16_t mask, in, out; } route[2];
    uint16_t stock_flag_off; uint8_t stock_flag_bit;
} bt_model_t;

/* The row for (model, a): exact, then the model's any-A row, then any model.
 * Returns NULL when the board has no module. */
const bt_model_t *bt_model_for(uint8_t model, uint8_t a);

/* What the module and the radio give the state machine.  Every call returns at
 * once.  send: one command, the glue adds CR LF; returns 0 when queued. */
typedef struct {
    int  (*send)(void *u, const char *cmd);
    void (*set_baud)(void *u, uint32_t baud);
    int  (*route)(void *u, unsigned exp, uint16_t mask, uint16_t value); /* 0 done */
    int  (*tx_check)(void *u);       /* 0: the TX policy allows a key-up now  */
    void (*ptt)(void *u, int on);
    int  (*feed_oproto)(void *u, uint8_t b); /* 1 while its decoder is in a frame */
    int  (*feed_cat)(void *u, uint8_t b);    /* 1 while the A5 parser is in a frame */
    void *u;
    int  (*in_tx)(void *u);          /* 1 in TX, or while the radio holds the key-up's request */
    int  (*feed_kiss)(void *u, uint8_t b);   /* KISS: 1 in a frame, 0 it ended, -1 not KISS's */
} bt_ops_t;

typedef struct {
    const bt_ops_t *ops;
    const bt_model_t *row;
    uint8_t family;            /* enum bt_family                                */
    uint8_t phase, step, tries, sub;
    uint8_t vol, mic, music_vol; /* settings                                    */
    uint8_t music;             /* the MUSIC route is in                          */
    uint8_t link;              /* the module reported a connection               */
    uint8_t keyed;             /* the mic frame keyed the radio                  */
    uint8_t saw_tx;            /* TX seen since that key-up                      */
    uint8_t need_rel;          /* an unkey the mic didn't ask for (a trip, a refusal, the time-out):
                                  a press keys nothing until a release frame, as opctl's need_off */
    uint8_t rel_n;             /* bytes of 04 00 01 seen, in any frame           */
    uint8_t line_at[4];        /* bytes of each of the module's link lines seen, in any frame */
    uint8_t tail[17];          /* the last bytes, as long as the longest of those lines */
    uint16_t near;             /* bytes left in which a line with one byte wrong or lost is one too */
    uint8_t ended;             /* one of them came: what the last device keyed ends (the glue clears it) */
    uint8_t mic_ok;            /* enum bt_mic_ok: the owner's answer this connection */
    uint8_t shown, refused;    /* the prompt drawn; a refusal's window open      */
    uint8_t split;             /* who holds the stream (btmod.c)                 */
    uint8_t mic_n;             /* bytes of a 04 00 xx frame taken */
    uint8_t got;               /* a reply line came since the last command       */
    uint8_t match;             /* that line held what was asked for              */
    uint8_t pending;           /* a setting changed: write it once set up        */
    char want[24];
    char line[BT_LINE_MAX]; uint8_t line_n;
    uint32_t t_cmd, t_mic, t_key, tot_ms;
    uint32_t t_ask, t_shown, t_refused;
    uint32_t t_now;            /* bt_rx's time, for a frame its decoder runs (bt_allowed) */
} bt_t;

/* Boot: the route out (off at boot), the probe starts at the next poll. */
void bt_init(bt_t *b, const bt_ops_t *ops, const bt_model_t *row,
             uint8_t vol, uint8_t mic, uint8_t music_vol, uint32_t tot_ms);
/* Main loop: the probe and set-up steps, the time-outs. */
void bt_poll(bt_t *b, uint32_t now_ms);
/* Main loop: bytes from the UART's receive buffer. */
void bt_rx(bt_t *b, const uint8_t *buf, uint32_t n, uint32_t now_ms);
/* Settings: stored as given (clamped), written to the module once it is set up. */
void bt_set_volume(bt_t *b, uint8_t v);
void bt_set_mic(bt_t *b, uint8_t v);
void bt_set_music_volume(bt_t *b, uint8_t v);
/* MUSIC: open switches the route in; close switches it out and sends the
 * family's pause or disconnect command so the phone stops.  0 done, -1 refused
 * (no module set up, or no route on this board). */
/* 0 done, -1 refused; a close returns -1 when a route write failed: call it again. */
int  bt_music(bt_t *b, int open);
/* The link dropped (the glue's own sign, a line error or the port closing). */
void bt_link_lost(bt_t *b);
/* The UART flagged a byte (a framing error or noise), told before that byte's bt_rx. One such byte ends nothing by
 * itself: a good link has them too. But it may have hit the module's link line, so for BT_NEAR_BYTES a line with one
 * byte wrong or lost ends the allow as the whole line does. */
void bt_line_error(bt_t *b);
/* Bytes went missing uncounted, or errors came together: the link line may have been among them, so it counts as read. */
void bt_line_broken(bt_t *b);

/* The mic PTT ends and needs the owner's accept again (our protocol's Bluetooth
 * port closed by the 5 s silence rule, a new connection). */
void bt_mic_drop(bt_t *b);
/* The accept prompt: whether it is up; its first drawing; the owner's key, with
 * when its press began and whether it was held.  bt_mic_answer returns 1 when the
 * key was spent on the prompt.  A press before the drawing's guard or a held key
 * answers nothing.  Allowing keys nothing: the mic's next press does. */
int  bt_mic_asking(const bt_t *b);
void bt_mic_shown(bt_t *b, uint32_t now_ms);
int  bt_mic_answer(bt_t *b, int allow, uint32_t press_ms, int hold, uint32_t now_ms);

/* bt-cat-ask: the same accept, for a CAT or KISS frame from this connection that changes or sends something,
 * asked by its decoder from inside bt_rx: 1 allowed; 0 not, and the prompt goes up as for the mic's press.
 * The receive-only image asks too: such a frame can tune or switch off. */
int  bt_allowed(bt_t *b);

uint8_t bt_family(const bt_t *b);

#endif /* PMR171_BTMOD_H */
