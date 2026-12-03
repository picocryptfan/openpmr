/* keymsg: the radio's answers to KEY_LIST, KEY_SET and KEY_CLEAR (oproto 0xA0-0xA2, crypt
 * cap bit 19) over keyslot. The link refuses KEY_SET off USB and Bluetooth, and without
 * control, and wipes its master in the frame buffer after the handler (oproto.c); this
 * keeps no copy of it. Every answer is a KEY_LIST: net names and ids, never a master.
 * Portable C11, no allocation, no globals. */
#ifndef KEYMSG_H
#define KEYMSG_H
#include "keyslot.h"
#include "oproto.h"

struct keymsg_list {
    struct oproto_msg msg;                          /* KEY_LIST, its nets point into net[] */
    char net[OPROTO_KEY_SLOTS][OPROTO_KEY_NET_MAX + 1];
};
/* Fills out with the four slots as KEY_LIST (empty slots: present 0, id 0, no name). */
void keymsg_list(const struct keyslot_io *io, struct keymsg_list *out);
/* m: a client's KEY_LIST (an ask), KEY_SET or KEY_CLEAR. OPE_OK and out the KEY_LIST to send,
 * or the ERROR code: OPE_BAD_VALUE (slot, net name, a KEY_LIST that isn't an ask),
 * OPE_NOT_STORED (the store failed), OPE_UNKNOWN_TYPE (another type). */
int keymsg_answer(const struct keyslot_io *io, const struct oproto_msg *m, struct keymsg_list *out);
#endif
