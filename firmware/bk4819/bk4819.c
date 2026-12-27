/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the BK4819 receive side (see bk4819.h).
 */
#include "bk4819.h"

const bk4819_band_t bk4819_bands[BK4819_BANDS] = {
    { 18000000u, 660000000u },
    { 840000000u, 1300000000u },
};

typedef struct { uint8_t reg; uint16_t value; } bk4819_w_t;

/* The stock's start-up after the soft reset, in its order (docs/reports/bk4819.md).
 * Its PA write (0x36) comes after 0x37 there; it is left out here, and refused. */
static const bk4819_w_t startup_seq[] = {
    { 0x37, 0x1D0F },
    /* AGC set 0 */
    { 0x13, 0x03BE }, { 0x12, 0x037B }, { 0x11, 0x027B }, { 0x10, 0x007A },
    { 0x14, 0x0019 }, { 0x49, 0x2A38 }, { 0x7B, 0x8420 },
    { 0x10, 0x03FF }, { 0x7D, 0xE95F }, { 0x48, 0xB3BF },
    { 0x1F, 0x5454 }, { 0x3E, 0xA037 }, { 0x19, 0x8000 }, { 0x29, 0x0310 },
    { 0x50, 0xBB20 },
};

static const bk4819_w_t rx_on_seq[] = {
    { 0x37, 0x1F0F }, { 0x30, 0x0000 }, { 0x30, 0xBFF1 },
};

void bk4819_frame(uint8_t reg, uint16_t value, uint8_t frame[3])
{
    frame[0] = reg;
    frame[1] = (uint8_t)(value >> 8);
    frame[2] = (uint8_t)(value & 0xFFu);
}

int bk4819_write_is_tx(uint8_t reg, uint16_t value)
{
    if (reg == 0x30)
    {
        return (value & BK4819_REG_30_TX_BITS) != 0;
    }
    if (reg == 0x36)
    {
        return value != 0;
    }
    return 0;
}

#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
static uint8_t vub_gain;        /* the bench image's gain knob may set 0x36, on either path: a V/UHF key-up's check and its step 8 only */
void bk4819_vub_gain(int open)
{
    vub_gain = open != 0;
}
#endif

int bk4819_tx_value_is_stock(uint8_t reg, uint16_t value)
{
    if (reg == 0x30)
    {
        return value == 0xC0FAu || value == 0xC1FEu;
    }
    if (reg == 0x36)
    {
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        if (vub_gain)
        {
            return (value & 0x00C0u) == 0x0080u;    /* vub_pa36, vub_bias: any gain bits and any bias, none over the stock's most, 0xFFBF */
        }
#endif
        return (value & 0xFFF8u) == 0xFFB8u || (value & 0xFFF8u) == 0xFF90u;
    }
    return 0;
}

bk4819_status_t bk4819_write_keyed(const bk4819_t *bk, uint8_t reg, uint16_t value, int keyed)
{
    uint8_t f[3];
    if (bk4819_write_is_tx(reg, value) && !(keyed && bk4819_tx_value_is_stock(reg, value)))
    {
        return BK4819_REFUSED_TX;
    }
    bk4819_frame(reg, value, f);
    bk->send(bk->ctx, f);
    return BK4819_OK;
}

bk4819_status_t bk4819_write(const bk4819_t *bk, uint8_t reg, uint16_t value)
{
    uint8_t f[3];
    if (bk4819_write_is_tx(reg, value))
    {
        return BK4819_REFUSED_TX;
    }
    bk4819_frame(reg, value, f);
    bk->send(bk->ctx, f);
    return BK4819_OK;
}

static bk4819_status_t send_seq(const bk4819_t *bk, const bk4819_w_t *s, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
    {
        bk4819_status_t r = bk4819_write(bk, s[i].reg, s[i].value);
        if (r != BK4819_OK)
        {
            return r;
        }
    }
    return BK4819_OK;
}

bk4819_status_t bk4819_rx_on(const bk4819_t *bk)
{
    return send_seq(bk, rx_on_seq, sizeof rx_on_seq / sizeof rx_on_seq[0]);
}

bk4819_status_t bk4819_startup(const bk4819_t *bk)
{
    bk4819_status_t r;
    (void)bk4819_write(bk, 0x00, 0x8000);  /* soft reset */
    if (bk->wait_ms)
    {
        bk->wait_ms(bk->ctx, 10);
    }
    (void)bk4819_write(bk, 0x00, 0x0000);
    r = send_seq(bk, startup_seq, sizeof startup_seq / sizeof startup_seq[0]);
    return r != BK4819_OK ? r : bk4819_rx_on(bk);
}

bk4819_status_t bk4819_freq_words(uint32_t hz, int32_t c, uint16_t *r38, uint16_t *r39)
{
    int in_band = 0;
    for (unsigned i = 0; i < BK4819_BANDS; i++)
    {
        in_band |= hz >= bk4819_bands[i].lo_hz && hz <= bk4819_bands[i].hi_hz;
    }
    if (!in_band || c > BK4819_FREQ_CAL_MAX || c < -BK4819_FREQ_CAL_MAX)
    {
        return BK4819_BAD_FREQ;
    }
    uint64_t f = (uint64_t)hz * (uint64_t)(10000000 + c) / 10000000u; /* truncated, as the stock's cast */
    uint32_t w = (uint32_t)(f / 10u);
    *r38 = (uint16_t)(w & 0xFFFFu);
    *r39 = (uint16_t)(w >> 16);
    return BK4819_OK;
}

bk4819_status_t bk4819_set_freq(const bk4819_t *bk, uint32_t hz, int32_t c)
{
    uint16_t lo, hi;
    bk4819_status_t r = bk4819_freq_words(hz, c, &lo, &hi);
    if (r != BK4819_OK)
    {
        return r;
    }
    (void)bk4819_write(bk, 0x38, lo);
    (void)bk4819_write(bk, 0x39, hi);
    return BK4819_OK;
}
