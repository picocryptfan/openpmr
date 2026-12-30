/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — CAT command dispatch (reconstruction).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Rebuilt from the stock handler in the radio's own image (SWD backup, linked
 * at 0x08020000): the remap by data byte 0x080945e0, the 0x00-0x67 table at
 * 0x08057b28 and its epilogue 0x08058b02, whose three reply modes are kept:
 * a built reply, no reply, or the request echoed back.  The echo here is the
 * request with a fresh CRC and its own length (the stock sends the previous
 * reply's length, a bug not copied).  Older comments named 0x08068380 and
 * 0x0804C144: those are FW-NEW.bin's, unrelated code in this image.  Traces:
 * docs/reports/cat-trace.md, docs/reports/cat-fix.md.
 *
 * Every key or unkey goes through ops->set_ptt only, the one TX path, which
 * the radio side runs through the TX policy check.
 */
#include "cat_dispatch.h"

#include <string.h>

static void reply(struct cat_ctx *c, uint8_t cmd,
                  const uint8_t *data, size_t len)
{
    uint8_t f[CAT_MAX_FRAME];
    size_t n = cat_frame_build(f, cmd, data, len);
    if (n && c->send)
        c->send(c->active, f, n);
}

static void reply_ack(struct cat_ctx *c, uint8_t cmd, uint8_t v)
{
    reply(c, cmd, &v, 1);
}

/* the request frame back, fresh CRC, its own length */
static void echo(struct cat_ctx *c, const cat_frame_t *fr)
{
    reply(c, fr->cmd, fr->data, fr->data_len);
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

/* ---- 0x1D bands, keyed by board model ------------------------------------
 * Stock 0x08058054: data 1-11 select band 0-10 (160 m ... 6 m), 12 and up
 * select that band number, 0 wraps to 255.  Band 11 (26-28 MHz in the ITU plans) can't be reached.
 * 14 is 4 m, in region 2's list alone, 15 2200 m and 16 630 m in regions 1 to 3 (docs/reports/stock-cmp-d.md);
 * the other two lists' 14 to 16 aren't these bands: left alone.
 * Rows hold the bands the model's receive coverage has (0x080e6214 lists
 * 160 m to 70 cm, bands 0-10, 12, 13).  The image is shared by the family and
 * its handler doesn't read the model, so the TBR-119 and Q900 rows copy the
 * PMR-171's until a unit of each is traced. */
struct cat_band_row { uint8_t wire_lo, wire_hi; int8_t shift; uint8_t regions; };   /* regions: a bit each, 0x54's 0-4 */
#define BAND_ROWS { { 1, 11, -1, 0x1F }, { 12, 13, 0, 0x1F }, { 14, 14, 0, 1u << 2 }, { 15, 16, 0, 0x0E } }
static const struct cat_band_row band_rows[CAT_MODEL_COUNT][4] = {
    [CAT_MODEL_PMR171] = BAND_ROWS,
    [CAT_MODEL_TBR119] = BAND_ROWS,
    [CAT_MODEL_Q900]   = BAND_ROWS,
};

uint8_t cat_band_from_wire(enum cat_model m, uint8_t n, uint8_t region)
{
    if ((unsigned)m >= CAT_MODEL_COUNT || region > 4)
        return CAT_BAND_NONE;
    for (unsigned i = 0; i < 4; i++) {
        const struct cat_band_row *r = &band_rows[m][i];
        if (n >= r->wire_lo && n <= r->wire_hi && (r->regions >> region & 1u))
            return (uint8_t)(n + r->shift);
    }
    return CAT_BAND_NONE;
}

void cat_ctx_init(struct cat_ctx *c, const struct cat_radio_ops *ops,
                  void (*send)(enum cat_iface, const uint8_t *, size_t))
{
    memset(c, 0, sizeof(*c));
    c->ops = ops;
    c->send = send;
    c->board_model = CAT_MODEL_PMR171;
    c->model_id = CAT_MODEL_ID_DEFAULT;
    c->region = 3;                       /* stock setting id 34 default    */
    for (int i = 0; i < CAT_IF_COUNT; i++)
        cat_parser_init(&c->parser[i]);
}

int cat_mode_applies(uint8_t cat_mode, int fm_path)
{
    if (cat_mode == CAT_M_USB || cat_mode == CAT_M_LSB || cat_mode == CAT_M_AM)
        return 1;
    if (cat_mode == CAT_M_NFM)
        return fm_path != 0;
    return 1;   /* mode-hidden-cat: CW and DIGI, hidden from the Mode key or not */
}

int cat_rsel_from_cat(uint8_t m, struct cat_rsel *s)
{
    switch (m) {
    case CAT_M_USB:  s->mode = CAT_RM_USB;  return 1;
    case CAT_M_LSB:  s->mode = CAT_RM_LSB;  return 1;
    case CAT_M_CWR:  s->mode = CAT_RM_CW;   s->cw_lsb = 0; return 1;
    case CAT_M_CWL:  s->mode = CAT_RM_CW;   s->cw_lsb = 0; return 1;   /* CW has no side: CW-L is CW */
    case CAT_M_AM:   s->mode = CAT_RM_AM;   return 1;
    case CAT_M_NFM:  s->mode = CAT_RM_FM;   return 1;
    case CAT_M_DIGI: s->mode = CAT_RM_DIGI; return 1;
    default:         return 0;              /* WFM, PKT, DMR: no radio mode */
    }
}

int cat_rsel_from_link(uint8_t m, struct cat_rsel *s)
{
    static const uint8_t rm[8] = { CAT_RM_LSB, CAT_RM_USB, CAT_RM_CW, CAT_RM_CW,
                                   CAT_RM_AM, CAT_RM_FM, CAT_RM_DIGI, CAT_RM_DIGI };
    if (m > 7u)
        return 0;
    s->mode = rm[m];
    if (m == 2u || m == 3u) s->cw_lsb = 0;   /* CW has no side: CW-R is CW */
    if (m == 6u || m == 7u) s->digi_lsb = m == 6u;
    return 1;
}

uint8_t cat_rsel_to_cat(const struct cat_rsel *s)
{
    static const uint8_t m[CAT_RM_COUNT] = { CAT_M_LSB, CAT_M_USB, CAT_M_CWR, CAT_M_AM, CAT_M_NFM, CAT_M_DIGI };
    return s->mode < CAT_RM_COUNT ? m[s->mode] : CAT_M_USB;
}

uint8_t cat_rsel_to_link(const struct cat_rsel *s)
{
    static const uint8_t m[CAT_RM_COUNT] = { 0, 1, 2, 4, 5, 7 };
    if (s->mode == CAT_RM_DIGI && s->digi_lsb)
        return 6;
    return s->mode < CAT_RM_COUNT ? m[s->mode] : 1;
}

uint8_t cat_cw_answer(uint8_t told, uint8_t code)
{
    return code == CAT_M_CWR && told == CAT_M_CWL ? told : code;   /* the link's CW and CW reverse are 2 and 3 too */
}

int cat_rsel_set(struct cat_rsel *now, const struct cat_rsel *want, int fm_path)
{
    if (!cat_mode_applies(cat_rsel_to_cat(want), fm_path))
        return 0;
    if (want->mode == now->mode && want->cw_lsb == now->cw_lsb && want->digi_lsb == now->digi_lsb)
        return 0;
    *now = *want;
    return 1;
}

void cat_ctx_set_model(struct cat_ctx *c, enum cat_model board, uint8_t id)
{
    c->board_model = board;
    c->model_id = id;
}

static void key(struct cat_ctx *c, bool tx)
{
    c->cat_tx = tx;
    if (c->ops->set_ptt)
        c->ops->set_ptt(tx);
}

static bool in_tx(const struct cat_ctx *c)
{
    return c->ops->in_tx ? c->ops->in_tx() : c->cat_tx;
}

static void level(struct cat_ctx *c, uint8_t cmd, int32_t v)
{
    if (c->ops->set_level)
        c->ops->set_level(cmd, v);
}

/* Stock 0x080945e0: the handler a frame runs, by CMD and data[0]; CMD_NONE
 * for no reply.  Commands 1, 2, 5, 7, 8 are remapped before the LEN test.
 * Handler 2 has no code (echo); handler 7 is 0x08's speed and text. */
static uint8_t remap(const cat_frame_t *fr)
{
    const uint8_t d0 = fr->data_len ? fr->data[0] : 0xFF;
    switch (fr->cmd) {
    case 0x01: return d0 == 1 ? 2 : CAT_CMD_NONE;
    case 0x02: return d0 <= 2 ? (uint8_t)(3 + d0) : CAT_CMD_NONE;
    case 0x05: return d0 == 1 ? 6 : CAT_CMD_NONE;
    case 0x07: return d0 <= 1 ? d0 : CAT_CMD_NONE;
    case 0x08: return fr->data_len ? 7 : CAT_CMD_NONE;
    default:   return (fr->data_len + 3 > 0x69) ? CAT_CMD_NONE : fr->cmd;
    }
}

/* bt-cat-ask: by handler, as remap returns it (0 key, 1 unkey, 7 is 0x08's keyer speed and CW text) */
#define K_SET(a)  [a] = CAT_K_SET
#define K_READ(a) [a] = CAT_K_READ
#define K_ECHO(a) [a] = CAT_K_ECHO
#define K_GS(a)   [a] = CAT_K_GETSET
static const uint8_t kinds[CAT_CMD_MAX + 1] = {
    K_SET(0x00), [0x01] = CAT_K_UNKEY,
    K_ECHO(0x02), K_SET(0x03), K_SET(0x04), K_SET(0x05), K_ECHO(0x06), K_SET(0x07), K_SET(0x08),
    K_SET(CAT_SET_FREQ), K_SET(CAT_SET_MODE), K_READ(CAT_STATUS), K_SET(CAT_POWER),
    K_SET(CAT_SPK_VOL), K_SET(CAT_HP_VOL), K_SET(CAT_MIC_GAIN), K_SET(CAT_COMPRESSION),
    K_SET(CAT_BASS_EQ), K_SET(CAT_TREBLE_EQ), K_SET(CAT_RF_GAIN), K_SET(CAT_IF_GAIN),
    K_SET(CAT_SQUELCH), K_SET(CAT_AGC), K_SET(CAT_PREAMP), K_SET(CAT_FILTER),
    K_SET(CAT_NR), K_SET(CAT_NB), K_SET(CAT_VFO_AB), K_SET(CAT_SPLIT), K_SET(CAT_BAND),
    K_SET(CAT_NR_THRESH), K_SET(CAT_NB_THRESH), K_SET(CAT_PEAK_THRESH), [CAT_ATU] = CAT_K_TUNE,
    K_SET(CAT_SPAN), K_SET(CAT_REF_LEVEL), K_SET(CAT_SPEC_RATE), K_SET(CAT_SPEC_MODE), K_SET(CAT_CTCSS),
    K_READ(CAT_DEVICE_TYPE), K_SET(CAT_POWER_LEVEL), K_SET(CAT_RIT), K_SET(CAT_XIT), K_ECHO(CAT_PRE),
    K_SET(CAT_HPOWER), K_READ(CAT_METER), K_READ(CAT_PARAM_SYNC),
    K_SET(CAT_KEY_MODE), K_SET(CAT_SIDETONE_GAIN), K_SET(CAT_SIDETONE_HZ), K_SET(CAT_LTIME), K_SET(CAT_CW_33),
    K_SET(CAT_TRAINING), K_SET(CAT_CW_SPEED), K_SET(CAT_DECODE), K_SET(CAT_DECODE_THRESH),
    K_ECHO(0x38), K_READ(CAT_SPECTRUM_REQ),
    K_ECHO(0x3A), K_ECHO(0x3B), K_ECHO(0x3C), K_ECHO(0x3D), K_ECHO(0x3E), K_ECHO(0x3F),
    K_SET(CAT_CHAN_WRITE), K_READ(CAT_CHAN_READ), K_SET(0x42), K_ECHO(0x43), K_READ(0x44),
    K_ECHO(0x45), K_ECHO(0x46), K_ECHO(0x47), K_ECHO(0x48), K_SET(0x49),
    K_ECHO(0x4A), K_ECHO(0x4B), K_ECHO(0x4C), K_ECHO(0x4D), K_ECHO(0x4E), K_ECHO(0x4F),
    K_ECHO(0x50), K_ECHO(0x51), K_SET(0x52), K_READ(CAT_MODEL_INFO), K_GS(CAT_REGION),
    K_GS(0x55), K_GS(0x56), K_GS(0x57), K_GS(0x58), K_GS(0x59),
    K_ECHO(0x5A), K_ECHO(0x5B), K_ECHO(0x5C), K_ECHO(0x5D), K_ECHO(0x5E), K_ECHO(0x5F),
    K_GS(0x60), K_GS(0x61), K_GS(0x62), K_GS(0x63), K_GS(0x64),
    K_ECHO(0x65), K_READ(CAT_MODEL_TICK), K_SET(CAT_SET_MODEL),
};

enum cat_kind cat_kind_of(uint8_t h)
{
    return h <= CAT_CMD_MAX ? (enum cat_kind)kinds[h] : CAT_K_ECHO;   /* past the table: the echo, 0xF0 our identity */
}

/* bt-cat-ask: 1: this frame came from Bluetooth, would change something, and the owner hasn't allowed the
 * connection: it does nothing and gets no reply, as a refused 0x40 (cat-trace). Asking is bt_allowed's. */
static int held(const struct cat_ctx *c, uint8_t h, const cat_frame_t *fr)
{
    const struct cat_radio_ops *o = c->ops;
    if (c->active != CAT_IF_BT && c->active != CAT_IF_BLE)
        return 0;
    switch (cat_kind_of(h)) {
    case CAT_K_READ: case CAT_K_ECHO: case CAT_K_UNKEY:
        return 0;
    case CAT_K_GETSET:
        if (!fr->data_len || !fr->data[0]) return 0;
        break;
    case CAT_K_TUNE:
        if (o->tune_busy && o->tune_busy()) return 0;
        break;
    default:
        break;
    }
    return !(o->bt_allowed && o->bt_allowed());
}

/* one parsed command --------------------------------------------------------- */
static void handle(struct cat_ctx *c, const cat_frame_t *fr)
{
    const struct cat_radio_ops *o = c->ops;
    const uint8_t *d = fr->data;
    const uint8_t dl = fr->data_len;

    if (fr->cmd == 0x7E)                       /* spectrum stream frame in */
        return;
    if (!fr->crc_ok)                           /* stock: dropped, no reply */
        return;

    const uint8_t h = remap(fr);
    if (h == CAT_CMD_NONE)
        return;
    if (h == CAT_IDENTIFY) {                   /* ours: changes nothing     */
        static const uint8_t id[CAT_IDENT_LEN] = { 'O', 'P', 'M', 'R', CAT_IDENT_VERSION };
        reply(c, CAT_IDENTIFY, id, sizeof id);
        return;
    }
    if (h > CAT_CMD_MAX) {                     /* 0x68, 0x6A-0xFF: echo     */
        echo(c, fr);
        return;
    }
    if (held(c, h, fr))
        return;

    switch (h) {

    /* ---- session / PTT ------------------------------------------------- */
    case 0x00:                                 /* 0x00, 0x07 d0 0: key      */
        key(c, true);
        reply_ack(c, CAT_PTT, 0);
        return;
    case 0x01:                                 /* 0x07 d0 1: unkey          */
        key(c, false);                         /* stock echoes instead when */
        if (o->broadcast) o->broadcast(CAT_BC_CLOSE);   /* as the stock: an unkey closes the broadcast radio too */
        reply_ack(c, CAT_PTT, 1);              /* its session word is 1     */
        return;
    case 0x03:                                 /* 0x03, 0x02 d0 0: the broadcast radio opened, echo */
        if (o->broadcast) o->broadcast(CAT_BC_OPEN);
        echo(c, fr);
        return;
    case 0x04:                                 /* 0x04, 0x02 d0 1: seek up */
    case 0x05:                                 /* 0x02 d0 2: seek down. The reply, cmd 02 with the frequency, */
        if (o->broadcast)                      /* comes at the seek's end; none while the radio is closed */
            o->broadcast(h == 0x04 ? CAT_BC_UP : CAT_BC_DOWN);
        return;
    case 0x07:                                 /* 0x08: clamp 5..48, echo   */
        level(c, CAT_KEY_SPEED, clampi(d[0], 5, 48));
        if (dl > 1 && dl - 1u <= CAT_CW_TEXT_MAX && o->cw_text)
            o->cw_text(d + 1, (uint8_t)(dl - 1u));   /* cat-cwtext: the rest is CW text, once a frame; the stock takes a step a frame */
        echo(c, fr);
        return;

    /* ---- tuning ------------------------------------------------------- */
    case CAT_SET_FREQ:                         /* 0x09: A u32 BE, B u32 BE  */
        if (dl >= 8 && o->set_freq && !in_tx(c))   /* review-fixes: ignored in TX, */
            o->set_freq(be32(d), be32(d + 4));    /* as the link's STATE_SET; echo */
        echo(c, fr);
        return;
    case CAT_SET_MODE:                         /* 0x0A: A mode, B mode; */
        if (dl >= 2 && o->set_mode && !in_tx(c))   /* ignored in TX; echo   */
            o->set_mode(d[0], d[1]);
        echo(c, fr);
        return;
    case CAT_STATUS:                           /* 0x0B: build the big reply */
        cat_push_status(c);
        return;
    case CAT_POWER:                            /* 0x0C: the stock's sleep, never a power-off; 0 sleeps, 1 wakes (the */
        echo(c, fr);                           /* stock turns it over whatever d0 is: Hamlib's off and on do what they say here) */
        if (dl >= 1 && o->sleep) o->sleep(d[0] == 0);
        return;
    case CAT_VFO_AB:                           /* 0x1B: 0 A / 1 B / 2 A=B;  */
        if (dl >= 1 && !in_tx(c) && o->vfo_ab_busy && o->vfo_ab_busy(d[0]))
            return;                            /* recall-keyed-17: refused, no reply, as a refused 0x40 */
        echo(c, fr);                           /* cat-fill-2: the echo first */
        if (dl >= 1 && d[0] == 2 && o->vfo_copy && !in_tx(c))   /* stock 0x08057ff0 */
            o->vfo_copy();
        else if (dl >= 1 && d[0] != 2 && o->select_vfo && !in_tx(c))  /* ignored in TX; echo */
            o->select_vfo(d[0] == 1);
        return;
    case CAT_SPLIT:                            /* 0x1C: ignored in TX; echo */
        if (dl >= 1 && o->set_split && !in_tx(c)) o->set_split(d[0] != 0);
        echo(c, fr);
        return;
    case CAT_BAND: {                           /* 0x1D: ignored in TX; echo */
        const uint8_t rg = o->region ? (uint8_t)o->region(-1) : c->region;
        uint8_t b = dl ? cat_band_from_wire(c->board_model, d[0], rg) : CAT_BAND_NONE;
        if (b != CAT_BAND_NONE && !in_tx(c) && o->set_band) o->set_band(b);
        echo(c, fr);
        return;
    }

    /* ---- level setters: set, then echo ------------------------------- */
    /* 0x0D, 0x0E, 0x11-0x17, 0x1E-0x20: the wire byte; firmware/rxpanel holds
     * their offsets and clamps (rx-panels § CAT levels) */
    case CAT_SPK_VOL:        if (dl) level(c, h, d[0]);  break;
    case CAT_HP_VOL:         if (dl) level(c, h, d[0]);  break;
    case CAT_MIC_GAIN:       if (dl) level(c, h, clampi(d[0], 0, 100)); break;
    case CAT_COMPRESSION:    if (dl) level(c, h, clampi(d[0], 0, 14));  break;
    case CAT_BASS_EQ:
    case CAT_TREBLE_EQ:      if (dl) level(c, h, d[0]);  break;
    case CAT_RF_GAIN:        if (dl) level(c, h, d[0]); break;
    case CAT_IF_GAIN:        if (dl) level(c, h, d[0]);  break;
    case CAT_SQUELCH:        if (dl) level(c, h, d[0]);  break;
    case CAT_AGC:            if (dl) level(c, h, d[0]);   break;
    case CAT_PREAMP:         if (dl) level(c, h, d[0]);         break;
    case CAT_FILTER:         if (dl) level(c, h, clampi(d[0], 1, 87));  break;   /* stock 0-87; 0 as 1 */
    case CAT_NR:
    case CAT_NB:             if (dl) level(c, h, d[0] ? 1 : 0);         break;
    case CAT_NR_THRESH:      if (dl) level(c, h, d[0]); break;
    case CAT_NB_THRESH:      if (dl) level(c, h, d[0]);  break;
    case CAT_PEAK_THRESH:    if (dl) level(c, h, d[0]);  break;
    case CAT_ATU:            if (dl) level(c, h, clampi(d[0], 0, 2));   break;
    case CAT_SPAN:           if (dl) level(c, h, clampi(d[0], 0, 5));   break;
    case CAT_REF_LEVEL:      if (dl) level(c, h, clampi(d[0], 1, 20));  break;
    case CAT_SPEC_RATE:      /* 31 off (cat-fill-2); any other d0 the stock's clamp to 1-30 (r6-speed) */
        if (dl) level(c, h, d[0] == 31 ? 31 : clampi(d[0], 1, 30));
        break;
    case CAT_POWER_LEVEL:    if (dl) level(c, h, clampi(d[0], 0, 100)); break;
    case CAT_RIT:            /* 0x29: d0 - 60, as 0x2A (bw-cat-trace)       */
        if (dl) level(c, h, clampi(d[0], 0, 120) - 60);
        break;
    case CAT_XIT:            /* 0x2A: map(d0,0..120) - 60  (docs/13)        */
        if (dl) level(c, h, clampi(d[0], 0, 120) - 60);
        break;
    case CAT_HPOWER:         /* 0x2C: the wire byte; the radio steps its    */
        if (dl) level(c, h, d[0]);  /* range when it equals the current one */
        break;
    /* the CW_SET panel 0x2F-0x37: the wire byte, for firmware/rxpanel/cwpanel */
    case CAT_KEY_MODE:  case CAT_SIDETONE_GAIN: case CAT_SIDETONE_HZ:
    case CAT_LTIME:     case CAT_TRAINING:
    case CAT_CW_SPEED:  case CAT_DECODE:        case CAT_DECODE_THRESH:
        if (dl) level(c, h, d[0]);
        break;
    case CAT_CW_33:          /* 0x33: USB audio (0) or I/Q (1); the stock's other sources are left alone */
        if (dl && d[0] <= 1 && !in_tx(c)) level(c, h, d[0]);
        break;
    case CAT_CTCSS:          /* 0x26: tx idx, rx idx, tone burst            */
        if (dl >= 3) level(c, h, (d[0] & 0xFF) | (d[1] << 8) | (d[2] << 16));
        break;

    /* ---- queries ---------------------------------------------------- */
    case CAT_DEVICE_TYPE:                      /* 0x27: stock replies 27 00 */
        reply_ack(c, CAT_DEVICE_TYPE, 0);
        return;
    case CAT_PARAM_SYNC: {                     /* 0x2E: enum cat_param_pos  */
        uint8_t p[30];
        uint8_t n = o->fill_params ? o->fill_params(p) : 0;
        if (n) reply(c, CAT_PARAM_SYNC, p, n);
        return;
    }
    case CAT_METER: {                          /* 0x2D: 0x0B's d22, d23     */
        uint8_t m[2] = { 0, 0 };
        uint8_t s[27];
        if (o->fill_meter)
            o->fill_meter(m);
        else if (o->fill_status && o->fill_status(s) >= 24) {
            m[0] = s[22]; m[1] = s[23];
        }
        reply(c, CAT_METER, m, 2);
        return;
    }
    case CAT_SPECTRUM_REQ: {                   /* 0x39: one frame a request; */
        static uint8_t pts[CAT_SPEC_POINTS];   /* the stock checks only the  */
        static uint8_t spf[CAT_SPEC_USB_FRAME];/* port (0x0804d338), not TX; */
        if (!o->spectrum_read || !o->spectrum_read(pts) || !c->send)
            return;                            /* static: the USB send is    */
        c->send(c->active, spf,                /* asynchronous               */
                cat_spectrum_frame(c->active, pts, spf));
        return;
    }
    case CAT_MODEL_INFO:                       /* 0x53: the identity byte   */
        reply_ack(c, CAT_MODEL_INFO, c->model_id);
        return;
    case CAT_REGION: {                         /* 0x54: d0 0 query, else set */
        if (o->region)                         /* the menu's region setting  */
            c->region = (uint8_t)o->region(dl >= 2 && d[0] != 0 ? d[1] : -1);
        else if (dl >= 2 && d[0] != 0)         /* region byte, clamped 0-4   */
            c->region = (uint8_t)clampi(d[1], 0, 4);
        uint8_t r[2] = { (uint8_t)(dl && d[0] ? 1 : 0), c->region };
        reply(c, CAT_REGION, r, 2);
        return;
    }
    case CAT_MODEL_TICK: {                     /* 0x66: id, u32 BE          */
        uint32_t t = o->tick ? o->tick() : 0;
        uint8_t r[5] = { c->model_id, (uint8_t)(t >> 24), (uint8_t)(t >> 16),
                         (uint8_t)(t >> 8), (uint8_t)t };
        reply(c, CAT_MODEL_TICK, r, 5);
        return;
    }
    case CAT_SET_MODEL:                        /* 0x67: the reported byte   */
        if (dl) c->model_id = (uint8_t)clampi(d[0], 0, 7);  /* only; tables */
        echo(c, fr);                           /* keep the board's model    */
        return;

    /* ---- memory channels ------------------------------------------- */
    case CAT_CHAN_READ: {                      /* 0x41                     */
        if (dl < 2) return;
        uint16_t idx = ((uint16_t)d[0] << 8) | d[1];
        uint8_t rec[24];
        if (o->chan_read && o->chan_read(idx, rec) == 0) {
            uint8_t p[26];
            p[0] = idx >> 8; p[1] = idx & 0xFF;
            memcpy(&p[2], rec, 24);
            reply(c, CAT_CHAN_READ, p, 26);
        }
        return;
    }
    case CAT_CHAN_WRITE:                       /* 0x40: write, echo         */
        /* a refused write gets no reply, as the stock answers a bad frame (cat-trace) */
        if (dl >= 32 && o->chan_write && o->chan_write(((uint16_t)d[0] << 8) | d[1], d) != 0)
            return;
        break;

    /* 0x55-0x59, 0x60-0x64 (0x08058970, 0x08058a36): d0 0 gets, else sets d1
     * (0x60-0x62: d1 - 100); reply (d0 != 0), then on a get the value (0x60-0x62:
     * + 100), on a set the byte sent, not the clamped value (as the stock) */
    case 0x55: case 0x56: case 0x57: case 0x58: case 0x59:
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: {
        const int id = cat_cal_id(h);
        if (id < 0 || !dl || !o->cal_get) return;
        const int32_t off = cat_cal_offset(h);
        const bool set = d[0] && dl >= 2 && o->cal_set;
        if (set)
            o->cal_set((uint8_t)id, (int32_t)d[1] - off);
        uint8_t r[2] = { (uint8_t)(d[0] != 0),
                         set ? d[1] : (uint8_t)clampi(o->cal_get((uint8_t)id) + off, 0, 255) };
        reply(c, h, r, 2);
        return;
    }
    case 0x44: {                               /* 0x0804e0d4: n clamped 0-999 */
        if (dl < 2 || !o->chan_summary) return;
        uint16_t n = (uint16_t)clampi(((int32_t)d[0] << 8) | d[1], 0,
                                      CAT_CHAN_SUMMARY_MAX);
        uint8_t r[26];
        if (o->chan_summary(n, r) == 0)
            reply(c, 0x44, r, sizeof r);
        return;
    }
    case CAT_SPEC_MODE:                        /* cat25-regionx: stock 0x080582ee-0x08058316 */
        /* The stock sets its Spectrum Type to 3 - d0: 0 both, 1 scope, 2 waterfall, 3 off; above 3 it
         * sets stray bits (stock-377-5 § 3). Ours: 0-2 set the layout to match; ours has no off, so 3
         * and above do nothing. In TX too (the stock's range has no TX check). Echo. */
        if (dl >= 1 && d[0] <= 2 && o->spec_type)
            o->spec_type(d[0]);
        break;
    case 0x42:                                 /* cat-unknown: stock 0x080587c8 */
        /* VFO (0) or channel (1) mode: the stock runs its AF key's long press (0x08055c68,
         * the mode switch) when d0 differs from its mode flag (ts+0x22b); ours as BAND held.
         * Other values (the stock toggles on each) and TX: nothing. Echo. */
        if (dl >= 1 && d[0] <= 1 && o->chan_mode && !(o->in_tx && o->in_tx()))
            o->chan_mode(d[0]);
        break;
    case 0x49:                                 /* cat-hop: stock 0x08058810 */
        /* d0 nonzero: hopping on, zero: off (the stock's FHSS, 0x080560f8). Ours has no hop
         * count and no fields for d3, d4: d1-d4 ignored. On is refused in TX (ours starts a
         * set only in receive and refuses key-ups while Hop is on); off works keyed. Echo. */
        if (dl >= 1 && o->hop_set && !(d[0] && o->in_tx && o->in_tx()))
            o->hop_set(d[0] ? 1 : 0);
        break;
    case 0x50:                                 /* 0x50: stock sends none    */
        return;
    case 0x52:                                 /* clock set, then echo      */
        if (dl >= 6 && o->set_clock) {
            uint8_t t[6];
            cat_clock_clamp(d, t);
            o->set_clock(t);
        }
        break;

    /* 0x03 (session), 0x06, 0x2B, 0x38, 0x3A-0x3F, 0x43, 0x45-0x48, 0x4A-0x4F,
     * 0x51, 0x52, 0x5A-0x5F, 0x65 and every other value up to 0x67, the
     * handler-less 2 included: stock echoes. */
    default:
        break;
    }
    echo(c, fr);
}

size_t cat_spectrum_frame(enum cat_iface iface, const uint8_t v[CAT_SPEC_POINTS],
                          uint8_t out[CAT_SPEC_USB_FRAME])
{
    if (iface == CAT_IF_BT) {
        memset(out, CAT_SPEC_SYNC0, 4);
        for (uint32_t i = 0; i < CAT_SPEC_BT_POINTS; i++)
            out[4 + i] = v[i * CAT_SPEC_POINTS / CAT_SPEC_BT_POINTS];
        return CAT_SPEC_BT_FRAME;
    }
    memset(out, CAT_SYNC0, 4);
    out[4] = 0;
    out[5] = CAT_SPECTRUM_REQ;
    memcpy(&out[6], v, CAT_SPEC_POINTS);
    const uint16_t crc = cat_crc16(&out[4], 2 + CAT_SPEC_POINTS);
    out[6 + CAT_SPEC_POINTS] = (uint8_t)(crc >> 8);
    out[7 + CAT_SPEC_POINTS] = (uint8_t)crc;
    return CAT_SPEC_USB_FRAME;
}

static uint32_t wrap512(int32_t i)
{
    return (uint32_t)i & (CAT_SPEC_POINTS - 1u);
}

void cat_spectrum_centre(uint8_t v[CAT_SPEC_POINTS], int32_t carrier_bin,
                         int32_t dc_bin)
{
    uint8_t t[CAT_SPEC_POINTS];
    const int32_t shift = carrier_bin - (int32_t)(CAT_SPEC_POINTS / 2);
    for (int32_t i = 0; i < (int32_t)CAT_SPEC_POINTS; i++)
        t[i] = v[wrap512(i + shift)];
    const int32_t dc = (int32_t)wrap512(dc_bin - shift);
    const uint8_t fill = (uint8_t)(((uint32_t)t[wrap512(dc - 2)] +
                                    t[wrap512(dc + 2)] + 1u) / 2u);
    for (int32_t k = -1; k <= 1; k++)
        t[wrap512(dc + k)] = fill;
    memcpy(v, t, CAT_SPEC_POINTS);
}

uint32_t cat_span_hz(uint8_t code)
{
    return code < CAT_SPAN_CODES ? 48000u >> code : 0u;
}

uint8_t cat_power_scale(uint8_t range, uint8_t d0)
{
    return range ? (uint8_t)clampi(d0 / 10, 0, 10) : (uint8_t)clampi(d0 / 5, 0, 20);
}

uint8_t cat_power_percent(uint8_t range, uint8_t v)
{
    return range ? (uint8_t)clampi(v * 10, 0, 100) : (uint8_t)clampi(v * 5, 0, 100);
}

uint8_t cat_power_step(uint8_t range, uint8_t d0)
{
    const uint8_t v = cat_power_scale(range, d0);
    const unsigned w = range ? v * 25u / 10u : v * 25u / 20u;   /* power-steps-3: the step of the same drive, rounded down */
    const uint8_t s = (uint8_t)(w > 25u ? 25u : w);   /* range-1-hold: range 1 to 25 too (issue #15) */
    return s < 1u ? 1u : s;
}

uint8_t cat_po_bar(uint8_t range, float w)
{
    const float v = w * (range == 1 ? 70.0f : 16.0f);
    if (!(v > 0.0f)) return 0;
    return v >= 127.0f ? 127 : (uint8_t)v;   /* truncated, as the stock's vcvt.u32 */
}

uint8_t cat_po_bar_w(uint8_t range, float shown_w)
{
    return cat_po_bar(range, shown_w / (range == 1 ? 10.29f : 14.12f));   /* full at about 112 W or 18.7 W shown */
}

uint8_t cat_power_range_step(uint8_t range, uint8_t d0, uint8_t count)
{
    if (!count || d0 != range)
        return range;
    return (uint8_t)((range + 1u) % count);
}

int cat_cal_id(uint8_t cmd)
{
    switch (cmd) {
    case 0x55: return 8;  case 0x56: return 1;  case 0x57: return 9;
    case 0x58: return 2;  case 0x59: return 4;  case 0x60: return 3;
    case 0x61: return 7;  case 0x62: return 5;  case 0x63: return 6;
    case 0x64: return 10;
    default:   return -1;
    }
}

int32_t cat_cal_offset(uint8_t cmd)
{
    return (cmd >= 0x60 && cmd <= 0x62) ? 100 : 0;
}

void cat_rx(struct cat_ctx *c, enum cat_iface iface,
            const uint8_t *bytes, size_t n)
{
    if ((unsigned)iface >= CAT_IF_COUNT)
        return;
    c->active = iface;
    cat_frame_t fr;
    const bool timed = c->ops->now_ms != NULL;
    const uint32_t now = timed ? c->ops->now_ms() : 0;
    cat_parser_t *p = &c->parser[iface];
    for (size_t i = 0; i < n; i++) {
        bool got = timed ? cat_parser_feed_at(p, bytes[i], now, &fr)
                         : cat_parser_feed(p, bytes[i], &fr);
        while (got) {                          /* every frame the byte completed */
            handle(c, &fr);
            got = cat_parser_next(p, &fr);
        }
    }
}

void cat_push_status(struct cat_ctx *c)
{
    uint8_t p[27];
    uint8_t n = c->ops->fill_status ? c->ops->fill_status(p) : 0;
    if (n)
        reply(c, CAT_STATUS, p, n);
}

uint8_t cat_ctl_map(uint8_t cmd, int32_t v, struct cat_ctl_set out[3])
{
    switch (cmd) {
    case CAT_COMPRESSION: out[0] = (struct cat_ctl_set){ CAT_CTL_COMP, v - 1 };          return 1;
    case CAT_FILTER:      out[0] = (struct cat_ctl_set){ CAT_CTL_FILTER, v };            return 1;
    case CAT_NR:          out[0] = (struct cat_ctl_set){ CAT_CTL_NR, v != 0 };           return 1;
    case CAT_NB:          out[0] = (struct cat_ctl_set){ CAT_CTL_NB, v != 0 };           return 1;
    case CAT_SPEC_RATE:   out[0] = (struct cat_ctl_set){ CAT_CTL_SPEC_SPEED, cat_spec_speed(v) }; return 1;
    case CAT_XIT:         out[0] = (struct cat_ctl_set){ CAT_CTL_XIT, v };               return 1;
    case CAT_ATU:         out[0] = (struct cat_ctl_set){ CAT_CTL_TUNE, v >= 2 };         return 1;
    case CAT_CTCSS:
        out[0] = (struct cat_ctl_set){ CAT_CTL_TONE_TX, v & 0xFF };
        out[1] = (struct cat_ctl_set){ CAT_CTL_TONE_RX, (v >> 8) & 0xFF };
        out[2] = (struct cat_ctl_set){ CAT_CTL_TONE_BURST, (v >> 16) & 0xFF };
        return 3;
    default: return 0;
    }
}

int32_t cat_spec_speed(int32_t d)
{
    if (d == 31)
        return 0;                                /* ours: off */
    return 31 - (d < 1 ? 1 : d > 30 ? 30 : d);   /* the stock's 0x0805829c: 31 - clamp(d0, 1, 30) */
}

uint8_t cat_p_spec_speed(uint8_t speed)
{
    return speed <= 30 ? (uint8_t)(31 - speed) : 0;   /* the stock: 31 - stored; off (0) reads 31 */
}

uint8_t cat_ref_level(int32_t d)
{
    return (uint8_t)(d < 1 ? 1 : d > 20 ? 20 : d);
}

uint8_t cat_p_ref(uint8_t level)
{
    return level;   /* the stock stores 21 - d0 (0x08058266) and reports 21 - stored: d0 */
}

void cat_clock_clamp(const uint8_t d[6], uint8_t t[6])
{
    static const uint8_t lo[6] = { 0, 1, 1, 0, 0, 0 }, hi[6] = { 99, 12, 31, 23, 59, 59 };
    for (int i = 0; i < 6; i++)
        t[i] = d[i] < lo[i] ? lo[i] : d[i] > hi[i] ? hi[i] : d[i];
}
