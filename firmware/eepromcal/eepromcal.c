/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the unit's calibration from the serial EEPROM, read only. */
#include "eepromcal.h"

#define U8(id, lo, hi)  { id, EEPROMCAL_U8, lo, hi }
#define U16(id, lo, hi) { id, EEPROMCAL_U16, lo, hi }
#define S16(id, lo, hi) { id, EEPROMCAL_S16, lo, hi }
#define IQ(id)          S16(id, -128, 127)
#define CPL(id)         U8(id, 1, 250)
#define PWR(id)         U8(id, 0, 220)

/* The ids the stock marks as calibration that mean the same in UHSDR, with the
 * stock's ranges (docs/reports/eeprom-import.md lists the ones left out). */
const eepromcal_desc_t eepromcal_table[EEPROMCAL_COUNT] = {
    U8(7, 0, 70), U8(153, 0, 70),           /* PA bias, PA CW bias */
    S16(75, -1499, 1499),                   /* frequency */
    U8(143, 75, 125),                       /* SWR sensor null */
    U16(178, 0, 200),                       /* voltmeter */
    S16(379, -100, 100),                    /* dBm (S-meter) */
    S16(382, -487, 488),                    /* RTC */
    IQ(17), IQ(18), IQ(19), IQ(20), IQ(139), IQ(140), IQ(141), IQ(142), IQ(168),
    IQ(300), IQ(301), IQ(358), IQ(414), IQ(415), IQ(416), IQ(417), IQ(418), IQ(419),
    IQ(420), IQ(421), IQ(422), IQ(423), IQ(424), IQ(425),
    CPL(91), CPL(92), CPL(93), CPL(94), CPL(95), CPL(96), CPL(311), CPL(312),
    PWR(97), PWR(98), PWR(99), PWR(100), PWR(101), PWR(102), PWR(103), PWR(104),
    PWR(105), PWR(106), PWR(107), PWR(108), PWR(109), PWR(110), PWR(111), PWR(112),
    PWR(113),
    PWR(115), PWR(116), PWR(117), PWR(118), PWR(119), PWR(120), PWR(121), PWR(122),
    PWR(123), PWR(124), PWR(125), PWR(126), PWR(127), PWR(128), PWR(129), PWR(130),
    PWR(131),
};

#define PWR_5W   97u  /* UHSDR: id 97 + band, bands 0-16 (80 m ... 630 m, 160 m) */
#define PWR_FULL 115u
#define BANDS    17u

/* The stock keeps each power row as 18 bytes: slot 0 unused, slot 1 160 m, slots
 * 2-17 UHSDR's bands 0-15 (80 m ... 630 m), as its band list starts at 160 m. Its
 * descriptors point id base+k at slot k+2 and id base+16 at slot 1. */
static unsigned stock_slot(unsigned k) { return k == 16u ? 1u : k + 2u; }
static const int8_t uhsdr_band_of_slot[18] = {
    -1, 16, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

uint16_t eepromcal_uhsdr_id(uint16_t stock_id)
{
    if (stock_id == 0 || stock_id > EEPROMCAL_STOCK_IDS)
        return 0;
    unsigned base;
    if (stock_id >= PWR_5W && stock_id < PWR_5W + BANDS)
        base = PWR_5W;
    else if (stock_id >= PWR_FULL && stock_id < PWR_FULL + BANDS)
        base = PWR_FULL;
    else if (stock_id == PWR_5W + BANDS || stock_id == PWR_FULL + BANDS)
        return 0; /* band 17: no descriptor in the stock */
    else
        return stock_id;
    int band = uhsdr_band_of_slot[stock_slot(stock_id - base)];
    return band < 0 ? 0 : (uint16_t)(base + (unsigned)band);
}

size_t eepromcal_read(const softi2c_bus_t *bus, uint8_t *img, size_t len)
{
    if (!bus || !img || len == 0 || len > 0x10000u)
        return 0;
    size_t off = 0;
    while (off < len) {
        size_t n = len - off < SOFTI2C_MAX_LEN ? len - off : SOFTI2C_MAX_LEN;
        const uint8_t a[2] = { (uint8_t)(off >> 8), (uint8_t)off };
        if (softi2c_write_read(bus, EEPROMCAL_ADDR7, a, 2, img + off, n) != SOFTI2C_OK)
            break;
        off += n;
    }
    return off;
}

eepromcal_status_t eepromcal_check(const uint8_t *img, size_t len)
{
    if (!img)
        return EEPROMCAL_BADARG;
    if (len < EEPROMCAL_IMAGE_LEN)
        return EEPROMCAL_SHORT;
    if (img[0] != 13u && (img[0] < 15u || img[0] > 19u))
        return EEPROMCAL_BAD_TYPE;
    if (img[1] != EEPROMCAL_IN_USE)
        return EEPROMCAL_NOT_IN_USE;
    return EEPROMCAL_OK;
}

static int in_range(const eepromcal_desc_t *d, uint16_t raw)
{
    int32_t v = d->kind == EEPROMCAL_S16 ? (int32_t)(raw >= 0x8000u ? (int32_t)raw - 0x10000 : (int32_t)raw)
                                         : (int32_t)raw;
    if (d->kind == EEPROMCAL_U8 && raw > 0xFFu)
        return 0;
    return v >= d->min && v <= d->max;
}

eepromcal_status_t eepromcal_extract(const uint8_t *img, size_t len,
                                     eepromcal_value_t out[EEPROMCAL_COUNT], unsigned *flagged)
{
    if (!out || !flagged)
        return EEPROMCAL_BADARG;
    eepromcal_status_t st = eepromcal_check(img, len);
    unsigned bad = 0;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++) {
        const eepromcal_desc_t *d = &eepromcal_table[i];
        eepromcal_value_t *o = &out[i];
        o->id = eepromcal_uhsdr_id(d->stock_id), o->raw = 0, o->ok = 0;
        if (st == EEPROMCAL_OK && o->id != 0 && 2u * d->stock_id + 1u < len) {
            uint16_t raw = (uint16_t)(img[2u * d->stock_id] << 8 | img[2u * d->stock_id + 1u]);
            if (in_range(d, raw))
                o->raw = raw, o->ok = 1;
        }
        bad += !o->ok;
    }
    *flagged = bad;
    return st;
}
