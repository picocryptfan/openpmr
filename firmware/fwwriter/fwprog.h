/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwprog: the writer program's frame dispatch (docs/serial-update.md §1, §4), portable C.
 * The fork's writer feeds each link's bytes in and sends what comes out; the fw_* core does the
 * rest. Two links (USB, Bluetooth), polled; replies go out on the link that asked. */
#ifndef FWPROG_H
#define FWPROG_H
#include <stddef.h>
#include <stdint.h>
#include "fwwriter.h"
#include "oproto.h"
#include "fw_handoff.h"

#define FWP_RELEASE "updater"

typedef void (*fwp_send_fn)(void *ctx, uint8_t link, const uint8_t *p, size_t n);

typedef struct {
    fw_t fw;
    struct oproto_dec dec[2];
    fwp_send_fn send;
    void *ctx;
    uint32_t now_ms;
    uint16_t battery_mv;
    uint16_t (*supply)(void *ctx); /* read again at each BEGIN from a link; 0, no reading: the last one stands. NULL: none */
    uint8_t hello[2];              /* the link has said HELLO since its last BYE: it gets the pushes */
    uint8_t seq[2];                /* the last request's seq on each link */
    uint8_t rescue;                /* boot-rescue: opened by the start-up code; set after fwp_init */
    uint8_t restart;               /* in a rescue with nothing begun, a client asked for a normal start and was answered */
    uint32_t offered_ms;           /* the last UPDATE_BEGIN taken up, refused or not: the rescue's count runs from it */
    uint32_t rescue_wait_ms;       /* in a rescue: that count's length, for UPDATE_STATE's next; 0: none */
    uint8_t stock_ok;              /* the handoff was a stock one: a link's stock BEGIN may name this file again */
    uint8_t stock_erase;           /* the handoff's erase flag, the radio's yes: a link's BEGIN can't change it */
    uint32_t stock_size;
    uint8_t stock_sha[32];
    uint8_t out[OPROTO_FRAME_MAX];
} fwp_t;

/* ops.changed should call fwp_push_state(); the handoff's BEGIN, when given, starts at once. */
void fwp_init(fwp_t *p, const fw_ops_t *ops, const fw_config_t *cfg, uint16_t battery_mv,
              fwp_send_fn send, void *ctx);
int fwp_start(fwp_t *p, uint8_t link, const fw_begin_t *b);   /* fw_begin's result */
/* A stock handoff's start: fw_begin_stock's result. From then on a link's BEGIN with the stock flag is taken only
 * for the same size and SHA-256 (the file the running firmware checked); any other stock BEGIN is refused (6). */
int fwp_start_stock(fwp_t *p, uint8_t link, const fw_begin_t *b);
/* The handoff's update begun: fwp_start, or with its stock flag fwp_start_stock for a file the list knows (the
 * running firmware checked it too), else FW_R_IMAGE and nothing starts. */
int fwp_start_handoff(fwp_t *p, const fw_handoff_t *h);
void fwp_rx(fwp_t *p, uint8_t link, const uint8_t *data, size_t n, uint32_t now_ms);
void fwp_push_state(fwp_t *p);     /* UPDATE_STATE to every link that said HELLO */
void fwp_link_lost(fwp_t *p, uint8_t link);
/* The writer's screen, line 0 (where "do not remove the battery" stands) and 1: what to do when it waits for the app
 * or has failed; 26 characters at most, NULL to leave the line as it is. */
const char *fwp_hint(uint8_t state, int line);
int fwp_done(const fwp_t *p);      /* the update checked out: send, wait, mark, reset */

#endif
