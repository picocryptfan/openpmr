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

#define FWP_RELEASE "updater"

typedef void (*fwp_send_fn)(void *ctx, uint8_t link, const uint8_t *p, size_t n);

typedef struct {
    fw_t fw;
    struct oproto_dec dec[2];
    fwp_send_fn send;
    void *ctx;
    uint32_t now_ms;
    uint16_t battery_mv;
    uint8_t hello[2];              /* the link has said HELLO since its last BYE: it gets the pushes */
    uint8_t seq[2];                /* the last request's seq on each link */
    uint8_t rescue;                /* boot-rescue: opened by the start-up code; set after fwp_init */
    uint8_t restart;               /* in a rescue with nothing begun, a client asked for a normal start and was answered */
    uint32_t offered_ms;           /* the last UPDATE_BEGIN taken up, refused or not: the rescue's count runs from it */
    uint32_t rescue_wait_ms;       /* in a rescue: that count's length, for UPDATE_STATE's next; 0: none */
    uint8_t out[OPROTO_FRAME_MAX];
} fwp_t;

/* ops.changed should call fwp_push_state(); the handoff's BEGIN, when given, starts at once. */
void fwp_init(fwp_t *p, const fw_ops_t *ops, const fw_config_t *cfg, uint16_t battery_mv,
              fwp_send_fn send, void *ctx);
int fwp_start(fwp_t *p, uint8_t link, const fw_begin_t *b);   /* fw_begin's result */
void fwp_rx(fwp_t *p, uint8_t link, const uint8_t *data, size_t n, uint32_t now_ms);
void fwp_push_state(fwp_t *p);     /* UPDATE_STATE to every link that said HELLO */
void fwp_link_lost(fwp_t *p, uint8_t link);
int fwp_done(const fwp_t *p);      /* the update checked out: send, wait, mark, reset */

#endif
