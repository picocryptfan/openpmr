/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the RADIO app (see fmapp.h). */
#include <stdio.h>
#include <string.h>
#include "fmapp.h"
#include "uikeys.h"

int fa_preset_of_digit(unsigned d)
{
    return d == 0 ? (int)FA_PRESETS - 1 : d <= 9 ? (int)d - 1 : -1;
}

int fa_preset_set(uint16_t f)
{
    return f >= FA_FREQ_MIN && f <= FA_FREQ_MAX;
}

uint16_t fa_step(uint16_t f, int n)
{
    const int span = (int)((FA_FREQ_MAX - FA_FREQ_MIN) / FA_STEP) + 1;
    int c = fa_preset_set(f) ? (int)((f - FA_FREQ_MIN) / FA_STEP) : 0;
    c = ((c + n) % span + span) % span;
    return (uint16_t)(FA_FREQ_MIN + (unsigned)c * FA_STEP);
}

int fa_preset_of_freq(const fa_saved_t *s, uint16_t f)
{
    for (unsigned i = 0; i < FA_PRESETS; i++)
        if (fa_preset_set(s->preset[i]) && s->preset[i] == f)
            return (int)i;
    return -1;
}

fa_cmd_t fa_key(unsigned key, int is_long, int arg)
{
    fa_cmd_t c = { FA_OP_NONE, 0 };
    const int a = arg > 100 ? 100 : arg < -100 ? -100 : arg;
    switch (key) {
    case UK_TURN: if (a) { c.op = FA_OP_STEP; c.val = (int8_t)a; } break;
    case UK_UD:   if (a) { c.op = FA_OP_SEEK; c.val = a > 0 ? 1 : -1; } break;
    case UK_LR:   if (a) { c.op = FA_OP_VOL; c.val = (int8_t)a; } break;
    case UK_NUM: {
        const int p = arg >= 0 ? fa_preset_of_digit((unsigned)arg) : -1;
        if (p >= 0) { c.op = is_long ? FA_OP_STORE : FA_OP_RECALL; c.val = (int8_t)p; }
        break;
    }
    default: break;
    }
    return c;
}

int32_t fa_pack(fa_cmd_t c) { return (int32_t)c.op | ((int32_t)(uint8_t)c.val << 8); }
fa_cmd_t fa_unpack(int32_t a) { fa_cmd_t c = { (uint8_t)(a & 0xff), (int8_t)(uint8_t)((a >> 8) & 0xff) }; return c; }

void fa_freq_text(uint16_t f, char *buf, size_t n)
{
    snprintf(buf, n, "%u.%u MHz", f / 100u, f / 10u % 10u);
}

unsigned fa_apply(fa_saved_t *s, fa_cmd_t c, char *msg, size_t n)
{
    char f[16];
    const unsigned p = (unsigned)(uint8_t)c.val, key = (p + 1u) % 10u;
    switch (c.op) {
    case FA_OP_STEP:
        s->freq = fa_step(s->freq, c.val);
        return FA_DO_TUNE;
    case FA_OP_SEEK:
        return FA_DO_SEEK;
    case FA_OP_VOL: {
        const int v = (int)s->vol + c.val;
        const uint8_t nv = (uint8_t)(v < 0 ? 0 : v > (int)FA_VOL_MAX ? (int)FA_VOL_MAX : v);
        if (nv == s->vol) return 0;
        s->vol = nv;
        return FA_DO_VOL;
    }
    case FA_OP_RECALL:
        if (p >= FA_PRESETS) return 0;
        if (!fa_preset_set(s->preset[p])) {
            snprintf(msg, n, "Preset %u is empty: hold %u to store", key, key);
            return FA_DO_MSG;
        }
        s->freq = s->preset[p];
        fa_freq_text(s->freq, f, sizeof f);
        snprintf(msg, n, "Preset %u: %s", key, f);
        return FA_DO_TUNE | FA_DO_MSG;
    case FA_OP_STORE:
        if (p >= FA_PRESETS || !fa_preset_set(s->freq)) return 0;
        s->preset[p] = s->freq;
        fa_freq_text(s->freq, f, sizeof f);
        snprintf(msg, n, "%s stored in preset %u", f, key);
        return FA_DO_MSG;
    default:
        return 0;
    }
}

unsigned fa_rows(const fa_screen_t *in, fa_row_t *out)
{
    static const char *const err[] = { "", "Not on this model", "Not while transmitting", "No FM chip found",
                                       "Bus error: closed", "Closed: MUSIC took the audio",
                                       "Bus stuck: turn off to retry" };
    fa_row_t *r = out;
    r->label = "Station";
    fa_freq_text(in->freq, r->value, FA_VALUE);
    if (in->preset >= 0) {
        const size_t l = strlen(r->value);
        snprintf(r->value + l, FA_VALUE - l, "  P%u", ((unsigned)in->preset + 1u) % 10u);
    }
    r++;
    r->label = "State";
    if (!in->open)
        snprintf(r->value, FA_VALUE, "%s", in->err && in->err < sizeof err / sizeof *err ? err[in->err] : "Off");
    else
        snprintf(r->value, FA_VALUE, "%s", in->starting ? "Starting" : in->seeking ? "Seeking" : "Playing");
    r++;
    r->label = "Signal";
    if (in->open && !in->starting) snprintf(r->value, FA_VALUE, "RSSI %u of 127", (unsigned)in->rssi);
    else snprintf(r->value, FA_VALUE, "-");
    r++;
    r->label = "Audio";
    snprintf(r->value, FA_VALUE, "%s", in->open && !in->starting ? (in->stereo ? "Stereo" : "Mono") : "-");
    r++;
    r->label = "Volume";
    snprintf(r->value, FA_VALUE, "%u of %u", (unsigned)in->vol, FA_VOL_MAX);
    r++;
    return (unsigned)(r - out);
}

int fa_tx_handover(const fa_tx_ops_t *o)
{
    if (!o || !o->is_open || !o->close)
        return 1;
    if (!o->is_open(o->u))
        return 0;
    o->close(o->u);
    return o->is_open(o->u) ? 1 : 0;
}
