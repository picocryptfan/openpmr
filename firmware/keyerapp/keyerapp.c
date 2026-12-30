/* SPDX-License-Identifier: GPL-3.0-or-later
 * keyerapp: the KEYER app's logic (keyerapp.h). */
#include <stdio.h>
#include <string.h>
#include "keyerapp.h"
#include "uikeys.h"

ka_cmd_t ka_key(unsigned key, int is_long, int arg)
{
    ka_cmd_t c = { KA_OP_NONE, 0 };
    const int a = arg > 0 ? 1 : arg < 0 ? -1 : 0;
    switch (key) {
    case UK_TURN:
    case UK_UD:  if (a) { c.op = KA_OP_SEL; c.val = (int8_t)a; } break;
    case UK_LR:  if (a) { c.op = KA_OP_SET; c.val = (int8_t)a; } break;
    case UK_ENC: if (!is_long) c.op = KA_OP_PLAY; break;
    case UK_NUM:
        if (!is_long && arg >= 1 && arg <= 4)
            c.op = (uint8_t)(arg == 1 ? KA_OP_REC : arg == 2 ? KA_OP_PLAY : arg == 3 ? KA_OP_SEND : KA_OP_LOOP);
        break;
    default: break;
    }
    /* any other key still counts: while something runs it stops it (ka_step) */
    if (c.op == KA_OP_NONE) c.val = 1;
    return c;
}

int32_t ka_pack(ka_cmd_t c) { return (int32_t)((uint32_t)c.op << 8 | (uint8_t)c.val); }
ka_cmd_t ka_unpack(int32_t a) { ka_cmd_t c = { (uint8_t)((uint32_t)a >> 8), (int8_t)(uint8_t)a }; return c; }

void ka_init(ka_state_t *s)
{
    s->row = 0;
    s->sends = KEYER_LOOP_SENDS_DEF;
    s->gap_ms = KEYER_LOOP_GAP_MS_DEF;
}

static unsigned refuse(uint8_t *r, unsigned why) { if (r) *r = (uint8_t)why; return KA_DO_REFUSE; }

unsigned ka_step(ka_state_t *s, ka_cmd_t c, int busy, const ka_slot_t slot[KA_SLOTS], uint8_t *r)
{
    if (r) *r = KA_RF_NONE;
    if (busy) return (c.op != KA_OP_NONE || c.val) ? KA_DO_STOP : KA_DO_NONE;   /* any key stops it */
    switch (c.op) {
    case KA_OP_SEL:
        s->row = (uint8_t)((s->row + KA_SEL_ROWS + (c.val > 0 ? 1u : KA_SEL_ROWS - 1u)) % KA_SEL_ROWS);
        return KA_DO_DRAW;
    case KA_OP_SET:
        if (s->row == KA_R_SENDS) {
            const int n = (int)s->sends + c.val;
            s->sends = (uint8_t)(n < (int)KEYER_LOOP_SENDS_MIN ? KEYER_LOOP_SENDS_MIN : n > (int)KEYER_LOOP_SENDS_MAX ? KEYER_LOOP_SENDS_MAX : (unsigned)n);
            return KA_DO_LOOPSET;
        }
        if (s->row == KA_R_GAP) {
            const int64_t g = (int64_t)s->gap_ms + (int64_t)c.val * KA_GAP_STEP_MS;
            s->gap_ms = g < (int64_t)KEYER_LOOP_GAP_MS_MIN ? KEYER_LOOP_GAP_MS_MIN
                      : g > (int64_t)KEYER_LOOP_GAP_MS_MAX ? KEYER_LOOP_GAP_MS_MAX : (uint32_t)g;
            return KA_DO_LOOPSET;
        }
        return KA_DO_NONE;
    case KA_OP_REC: case KA_OP_PLAY: case KA_OP_SEND: case KA_OP_LOOP:
        if (s->row >= KA_SLOTS) return refuse(r, KA_RF_PICK);
        if (c.op == KA_OP_REC) return KA_DO_REC;
        if (!slot || !slot[s->row].ms || slot[s->row].src == KA_SRC_NONE) return refuse(r, KA_RF_EMPTY);
        if (c.op == KA_OP_PLAY) return KA_DO_PLAY;
        if (slot[s->row].src == KA_SRC_RX) return refuse(r, KA_RF_LISTEN);   /* received audio: never sent */
        return c.op == KA_OP_SEND ? KA_DO_SEND : KA_DO_LOOP;
    default:
        return KA_DO_NONE;
    }
}

const char *ka_refuse_text(unsigned r)
{
    switch (r) {
    case KA_RF_PICK:   return "Pick a slot first";
    case KA_RF_EMPTY:  return "The slot is empty";
    case KA_RF_LISTEN: return "Received audio: listen only";
    default:           return "";
    }
}

const char *ka_why_text(unsigned why)
{
    switch (why) {
    case KEYER_WHY_DONE:     return "sent";
    case KEYER_WHY_KEY:      return "stopped by a key";
    case KEYER_WHY_PTT:      return "stopped by the PTT";
    case KEYER_WHY_REFUSED:  return "TX refused";
    case KEYER_WHY_TX_TIMER: return "the TX timer";
    case KEYER_WHY_CAP:      return "loop done";
    case KEYER_WHY_OTHER:    return "another TX";
    case KEYER_WHY_LIMIT:    return "the key-up's limit";
    case KEYER_WHY_LINK:     return "stopped by the app";
    default:                 return "none";
    }
}

static void tenths(char *b, size_t n, uint32_t ms)
{
    snprintf(b, n, "%lu.%lu s", (unsigned long)(ms / 1000u), (unsigned long)(ms % 1000u / 100u));
}

static const char *const slot_label[KA_SLOTS] = { "SLOT 1", "SLOT 2", "SLOT 3", "SLOT 4" };

unsigned ka_rows(const ka_screen_t *in, ka_row_t *out)
{
    char t[16];
    for (unsigned i = 0; i < KA_SLOTS; i++) {
        ka_row_t *o = &out[i];
        o->label = slot_label[i];
        o->sel = in->row == i;
        if (in->recording && in->row == i) {
            tenths(t, sizeof t, in->rec_ms);
            snprintf(o->value, KA_VALUE, "REC %s", t);
        } else if (!in->slot[i].ms || in->slot[i].src == KA_SRC_NONE)
            snprintf(o->value, KA_VALUE, "empty");
        else {
            tenths(t, sizeof t, in->slot[i].ms);
            snprintf(o->value, KA_VALUE, "%s %s", t, in->slot[i].src == KA_SRC_RX ? "RX, listen only" : "can send");
        }
    }
    out[KA_R_SENDS].label = "LOOP SENDS";
    out[KA_R_SENDS].sel = in->row == KA_R_SENDS;
    snprintf(out[KA_R_SENDS].value, KA_VALUE, "%u", (unsigned)in->sends);
    out[KA_R_GAP].label = "LOOP GAP";
    out[KA_R_GAP].sel = in->row == KA_R_GAP;
    snprintf(out[KA_R_GAP].value, KA_VALUE, "%lu s", (unsigned long)(in->gap_ms / 1000u));
    ka_row_t *st = &out[KA_SEL_ROWS];
    st->sel = 0;
    st->label = "STATUS";
    if (in->state == KEYER_PLAYING)
        snprintf(st->value, KA_VALUE, "sending %u", (unsigned)in->sent);
    else if (in->state == KEYER_GAP)
        snprintf(st->value, KA_VALUE, "gap after %u", (unsigned)in->sent);
    else if (in->playing)
        snprintf(st->value, KA_VALUE, "playing");
    else if (in->recording)
        snprintf(st->value, KA_VALUE, "recording");
    else if (in->note && in->note[0])
        snprintf(st->value, KA_VALUE, "%s", in->note);
    else {
        st->label = "LAST STOP";
        snprintf(st->value, KA_VALUE, "%s", ka_why_text(in->why));
    }
    return KA_ROWS;
}
