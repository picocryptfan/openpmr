/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — 0x0B status / 0x2E parameter codecs.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "cat_status.h"

#include <string.h>

static void wr_be32(uint8_t *p, uint32_t v)
{
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}
static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}
static uint8_t clip7(int v) { return (uint8_t)(v < 0 ? 0 : v > 0x7F ? 0x7F : v); }

void cat_status_live(cat_status_t *s, const cat_live_t *l)
{
    s->xit        = (int8_t)(l->xit < -60 ? -60 : l->xit > 60 ? 60 : l->xit);
    s->nr_nb      = l->nr ? 1 : l->nb ? 2 : 0;
    s->filter_bw  = (uint8_t)l->filter_path;
    s->span       = l->span_code <= 5 ? (uint8_t)(5 - l->span_code) : 0;
    s->voltage_mv = (uint16_t)(l->volt_10mv > 6553u ? 65530u : l->volt_10mv * 10u);
    s->utc_h = l->h; s->utc_m = l->m; s->utc_s = l->s;
    s->meter_is_po = l->tx;
    s->s_or_po  = l->top & 0x7F;
    s->saa_type = l->meter_kind & 3;
    s->saa      = l->btm & 0x3F;
}

uint8_t cat_status_encode(const cat_status_t *s, uint8_t out[27])
{
    memset(out, 0, 27);
    out[0]  = s->tx ? 1 : 0;
    out[1]  = s->mode_a;
    out[2]  = s->mode_b;
    wr_be32(&out[3],  s->freq_a);
    wr_be32(&out[7],  s->freq_b);
    out[11] = s->vfo_b ? 1 : 0;
    out[12] = s->nr_nb;
    out[13] = (uint8_t)(s->rit + 60);
    out[14] = (uint8_t)(s->xit + 60);
    out[15] = s->filter_bw;
    out[16] = s->span;
    out[17] = (uint8_t)(s->voltage_mv / 100);  /* truncated, as the stock */
    out[18] = s->utc_h;
    out[19] = s->utc_m;
    out[20] = s->utc_s;
    out[21] = (uint8_t)((s->bt ? 1 : 0) | (s->gps << 1) | (s->lora << 2) |
                        (s->ecompass << 3) | (s->sidetone << 4) |
                        (s->high_power << 5) | (s->tuner_on << 6));
    out[22] = (uint8_t)((s->meter_is_po ? 0x80 : 0) | (s->s_or_po & 0x7F));
    out[23] = (uint8_t)(((s->saa_type & 3) << 6) | (s->saa & 0x3F));
    return 24;                       /* stock LEN is 0x1B -> 24 data bytes */
}

bool cat_status_decode(const uint8_t *d, uint8_t n, cat_status_t *s)
{
    if (n < 24)
        return false;
    memset(s, 0, sizeof(*s));
    s->tx        = d[0] == 1;
    s->mode_a    = d[1];
    s->mode_b    = d[2];
    s->freq_a    = rd_be32(&d[3]);
    s->freq_b    = rd_be32(&d[7]);
    s->vfo_b = d[11] != 0;
    s->nr_nb     = d[12];
    s->rit       = (int8_t)(d[13] - 60);
    s->xit       = (int8_t)(d[14] - 60);
    s->filter_bw = d[15];
    s->span      = d[16];
    s->voltage_mv = (uint16_t)d[17] * 100;
    s->utc_h = d[18]; s->utc_m = d[19]; s->utc_s = d[20];
    s->bt        = d[21] & 1;
    s->gps       = d[21] & 2;
    s->lora      = d[21] & 4;
    s->ecompass  = d[21] & 8;
    s->sidetone  = d[21] & 16;
    s->high_power = d[21] & 32;
    s->tuner_on  = d[21] & 64;
    s->meter_is_po = d[22] & 0x80;
    s->s_or_po   = d[22] & 0x7F;
    s->saa_type  = d[23] >> 6;
    s->saa       = d[23] & 0x3F;
    return true;
}

/* -------------------------------------------------- 0x2E parameters ------ */
uint8_t cat_params_encode(const cat_params_t *p, uint8_t out[30])
{
    out[0]  = p->spk_vol;
    out[1]  = (uint8_t)(p->hp_vol + 0x32);
    out[2]  = p->mic;
    out[3]  = (uint8_t)(p->compression + 1);
    out[4]  = (uint8_t)(p->bass + 0x14);
    out[5]  = (uint8_t)(p->treble + 0x14);
    out[6]  = p->rf_gain;
    out[7]  = (uint8_t)(p->if_gain + 0x14);
    out[8]  = p->squelch;
    out[9]  = (uint8_t)(p->agc + 1);
    out[10] = p->preamp;
    out[11] = p->nr;
    out[12] = p->nb;
    out[13] = (uint8_t)(p->peak * 10);
    out[14] = p->span;
    out[15] = clip7(0x15 - p->ref_level);
    out[16] = clip7(0x1F - p->spec_speed);
    out[17] = p->tx_ctcss;
    out[18] = p->rx_ctcss;
    out[19] = p->l_voice;
    out[20] = p->l_time;
    out[21] = p->key_mode;
    out[22] = p->tx_rx;
    out[23] = p->training;
    out[24] = p->stf;
    out[25] = p->stg;
    out[26] = p->key_speed;
    out[27] = p->decode;
    out[28] = p->threshold;
    out[29] = p->data_format;
    return 30;                       /* stock LEN is 0x21 -> 30 data bytes */
}

bool cat_params_decode(const uint8_t *d, uint8_t n, cat_params_t *p)
{
    if (n < 26)                      /* the app only trusts d0..d25 (docs/12) */
        return false;
    memset(p, 0, sizeof(*p));
    p->spk_vol     = d[0];
    p->hp_vol      = (uint8_t)(d[1] - 0x32);
    p->mic         = d[2];
    p->compression = (uint8_t)(d[3] - 1);
    p->bass        = (uint8_t)(d[4] - 0x14);
    p->treble      = (uint8_t)(d[5] - 0x14);
    p->rf_gain     = d[6];
    p->if_gain     = (uint8_t)(d[7] - 0x14);
    p->squelch     = d[8];
    p->agc         = (uint8_t)(d[9] - 1);
    p->preamp      = d[10];
    p->nr          = d[11];
    p->nb          = d[12];
    p->peak        = (uint8_t)(d[13] / 10);
    p->span        = d[14];
    p->ref_level   = (uint8_t)(0x15 - d[15]);
    p->spec_speed  = (uint8_t)(0x1F - d[16]);
    p->tx_ctcss    = d[17];
    p->rx_ctcss    = d[18];
    p->l_voice     = d[19];
    p->l_time      = d[20];
    p->key_mode    = d[21];
    p->tx_rx       = d[22];
    p->training    = d[23];
    p->stf         = d[24];
    p->stg         = d[25];
    if (n >= 30) {
        p->key_speed   = d[26];
        p->decode      = d[27];
        p->threshold   = d[28];
        p->data_format = d[29];
    }
    return true;
}
