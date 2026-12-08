/* SPDX-License-Identifier: GPL-3.0-or-later
 * musicapp: the MUSIC app's keys, volume, end and screen rows (musicapp.h). */
#include "musicapp.h"
#include "uikeys.h"
#include <stdio.h>

mu_cmd_t mu_key(unsigned key, int is_long, int arg)
{
    mu_cmd_t c = { MU_OP_NONE, 0 };
    const int a = arg > 15 ? 15 : arg < -15 ? -15 : arg;
    switch (key) {
    case UK_ENC:  if (!is_long) c.op = MU_OP_TOGGLE; break;
    case UK_TURN:
    case UK_LR:   if (a) { c.op = MU_OP_VOL; c.val = (int8_t)a; } break;
    default: break;
    }
    return c;
}

int32_t mu_pack(mu_cmd_t c) { return (int32_t)c.op | ((int32_t)(uint8_t)c.val << 8); }
mu_cmd_t mu_unpack(int32_t a) { mu_cmd_t c = { (uint8_t)(a & 0xff), (int8_t)(uint8_t)((a >> 8) & 0xff) }; return c; }

int mu_vol_known(uint8_t family) { return family == 1u || family == 2u; }

uint8_t mu_vol_arg(uint8_t family, uint8_t vol)
{
    if (vol > MU_VOL_MAX) vol = MU_VOL_MAX;
    if (!mu_vol_known(family)) return MU_VOL_STOCK;
    return family == 1u ? (uint8_t)(vol * 2u) : vol;
}

uint8_t mu_vol_step(uint8_t vol, int n)
{
    int v = (int)(vol > MU_VOL_MAX ? MU_VOL_MAX : vol) + n;
    return (uint8_t)(v < 0 ? 0 : v > (int)MU_VOL_MAX ? (int)MU_VOL_MAX : v);
}

int mu_end(const mu_ops_t *o, unsigned cause, uint8_t *last)
{
    if (!o || !o->is_on || !o->close)
        return 1;
    if (!o->is_on(o->u))
        return 0;
    const int r = o->close(o->u);
    const int on = r != 0 || o->is_on(o->u);
    if (last)
        *last = (uint8_t)(on ? MU_END_FAILED : cause);
    return on ? 1 : 0;
}

static const char *const fam_text[] = { "Looking", "Family A", "Family B", "Set up next boot", "Not found" };
static const char *const end_text[] = { "", "Off: left MUSIC", "Off: PTT pressed", "Off: TX asked", "Route stuck on" };

unsigned mu_rows(const mu_screen_t *in, mu_row_t *out)
{
    mu_row_t *r = out;
    const char *a = in->on ? "On" : in->waiting ? "Waiting for FM" : in->err == MU_E_ROUTE ? "No route here"
                  : in->err == MU_E_TX ? "Off: in TX"
                  : in->err == MU_E_MODULE ? "Off: no module" : in->ended < 5u && in->ended ? end_text[in->ended] : "Off";
    r->label = "Bluetooth audio"; snprintf(r->value, MU_VALUE, "%s", a); r++;
    r->label = "Phone"; snprintf(r->value, MU_VALUE, "%s", in->link ? "Connected" : "Not connected"); r++;
    r->label = "Module"; snprintf(r->value, MU_VALUE, "%s", in->family < 5u ? fam_text[in->family] : "Not known"); r++;
    r->label = "Volume";
    if (mu_vol_known(in->family))
        snprintf(r->value, MU_VALUE, "%u of %u", (unsigned)(in->vol > MU_VOL_MAX ? MU_VOL_MAX : in->vol), MU_VOL_MAX);
    else
        snprintf(r->value, MU_VALUE, "-");
    r++;
    return (unsigned)(r - out);
}
