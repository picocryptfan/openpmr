/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "usbkbd.h"
#include "keys.h"

#include <string.h>

/* HID usages (the keyboard page), under names of their own: ST's header has KEY_ names too */
enum { U_ROLLOVER = 0x01, U_ENTER = 0x28, U_ESC = 0x29, U_BACK = 0x2A, U_TAB = 0x2B, U_F1 = 0x3A, U_F5 = 0x3E, U_F10 = 0x43,
       U_F12 = 0x45, U_RIGHT = 0x4F, U_LEFT = 0x50, U_DOWN = 0x51, U_UP = 0x52, U_KP_ENTER = 0x58, U_MODS = 0xE0 };

/* F5: the front panel has no IF gain key, so it is RF's panel at its IF gain row. F7: the Spectrum panel, BW held, as the stock. */
static const ukb_act_t f_keys[10] = {
    { UKB_KEY, KEY_PA, 0, 0 },   { UKB_KEY, KEY_BAND, 0, 0 }, { UKB_KEY, KEY_BW, 0, 0 }, { UKB_KEY, KEY_RF, 0, 0 },
    { UKB_KEY, KEY_RF, 0, UKB_IFG_ROW }, { UKB_KEY, KEY_MODE, 0, 0 }, { UKB_KEY, KEY_BW, 1, 0 }, { UKB_KEY, KEY_AF, 0, 0 },
    { UKB_KEY, KEY_MENU, 0, 0 }, { UKB_KEY, KEY_MENU, 1, 0 },
};

static uint32_t arrow(uint8_t u)
{
    return u == U_RIGHT ? 1ul << KEY_RIGHT : u == U_LEFT ? 1ul << KEY_LEFT : u == U_DOWN ? 1ul << KEY_DOWN : u == U_UP ? 1ul << KEY_UP : 0u;
}

ukb_act_t ukb_key(uint8_t u, int alt)
{
    ukb_act_t a = { UKB_NONE, 0, 0, 0 };
    if (u <= U_ROLLOVER || arrow(u))
        return a;
    if (u >= U_F1 && u <= U_F12) {
        if (!alt && u <= U_F10)
            return f_keys[u - U_F1];
        if (alt && u <= U_F5) {
            a.kind = UKB_ACALL;
            a.code = (uint8_t)(u - U_F1 + 1u);
        }
        return a;
    }
    switch (u) {
    case U_ENTER: case U_KP_ENTER: return f_keys[8];
    case U_TAB:  a.kind = alt ? UKB_NONE : UKB_TX; break;
    case U_ESC:  a.kind = UKB_ESC; break;
    case U_BACK: a.kind = UKB_BACK; break;
    default:     a.kind = u < U_MODS ? UKB_TEXT : UKB_NONE; break;   /* ST's letter table ends with the modifiers */
    }
    return a;
}

char ukb_letter(uint8_t c) { return c >= 0x20 && c <= 0x7E ? (char)c : '\0'; }

void ukb_reset(ukb_t *k) { memset(k, 0, sizeof *k); }

unsigned ukb_report(ukb_t *k, const uint8_t keys[UKB_KEYS], uint8_t fresh[UKB_KEYS])
{
    unsigned n = 0;
    if (memchr(keys, U_ROLLOVER, UKB_KEYS))
        return 0;
    k->held = 0;
    for (unsigned i = 0; i < UKB_KEYS; i++) {
        k->held |= arrow(keys[i]);
        if (keys[i] && !memchr(k->prev, keys[i], UKB_KEYS))
            fresh[n++] = (uint8_t)i;
    }
    memcpy(k->prev, keys, UKB_KEYS);
    return n;
}

int ukb_put(ukb_t *k, ukb_act_t a)
{
    const uint8_t next = (uint8_t)((k->qh + 1u) % UKB_Q);
    if (next == k->qt)
        return 0;
    k->q[k->qh] = a;
    k->qh = next;
    return 1;
}

int ukb_take(ukb_t *k, ukb_act_t *a)
{
    if (k->qt == k->qh)
        return 0;
    *a = k->q[k->qt];
    k->qt = (uint8_t)((k->qt + 1u) % UKB_Q);
    return 1;
}

int ukb_wait(ukb_t *k, char c)
{
    if (k->n >= UKB_TEXT_MAX)
        return 0;
    k->text[k->n++] = c;
    return 1;
}

char ukb_next(ukb_t *k)
{
    if (k->n == 0)
        return 0;
    const char c = k->text[0];
    memmove(k->text, k->text + 1, --k->n);
    return c;
}
