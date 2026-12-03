#include <string.h>
#include "keymsg.h"

void keymsg_list(const struct keyslot_io *io, struct keymsg_list *out)
{
    memset(out, 0, sizeof *out);
    out->msg.type = OP_KEY_LIST;
    out->msg.u.key_list.n = OPROTO_KEY_SLOTS;
    for (uint8_t i = 0; i < OPROTO_KEY_SLOTS; i++) {
        struct keyslot_info in;
        keyslot_info(io, i, &in);   /* empty on any error */
        out->msg.u.key_list.slot[i].present = in.present ? 1u : 0u;
        out->msg.u.key_list.slot[i].id = in.present ? in.id : 0u;
        out->msg.u.key_list.slot[i].net_len = in.present ? in.net_len : 0u;
        memcpy(out->net[i], in.net, sizeof out->net[i]);
        out->msg.u.key_list.slot[i].net = (const uint8_t *)out->net[i];
    }
}

int keymsg_answer(const struct keyslot_io *io, const struct oproto_msg *m, struct keymsg_list *out)
{
    int e = OPE_OK;
    switch (m->type) {
    case OP_KEY_LIST:
        if (!m->u.key_list.ask) e = OPE_BAD_VALUE;
        break;
    case OP_KEY_SET:
        if (m->u.key_set.slot >= KEYSLOT_COUNT || m->u.key_set.master == NULL
            || !keyslot_net_ok(m->u.key_set.net, m->u.key_set.net_len)) e = OPE_BAD_VALUE;
        else if (keyslot_set(io, m->u.key_set.slot, m->u.key_set.net, m->u.key_set.net_len,
                             m->u.key_set.master, NULL) != KEYSLOT_OK) e = OPE_NOT_STORED;
        break;
    case OP_KEY_CLEAR:
        if (m->u.key_clear.slot == OPROTO_KEY_ALL) e = keyslot_clear_all(io) == KEYSLOT_OK ? OPE_OK : OPE_NOT_STORED;
        else if (m->u.key_clear.slot >= KEYSLOT_COUNT) e = OPE_BAD_VALUE;
        else e = keyslot_clear(io, m->u.key_clear.slot) == KEYSLOT_OK ? OPE_OK : OPE_NOT_STORED;
        break;
    default:
        e = OPE_UNKNOWN_TYPE;
        break;
    }
    if (e == OPE_OK) keymsg_list(io, out);
    else memset(out, 0, sizeof *out);
    return e;
}
