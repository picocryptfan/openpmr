/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the unit's calibration from the serial EEPROM, read only. */
#include <string.h>
#include "eepromcal.h"
#include "rfp_startup.h"

#define U8(id, lo, hi)  { id, EEPROMCAL_U8, lo, hi }
#define U16(id, lo, hi) { id, EEPROMCAL_U16, lo, hi }
#define S16(id, lo, hi) { id, EEPROMCAL_S16, lo, hi }
#define IQ(id)          S16(id, -128, 127)
#define CPL(id)         U8(id, EEPROMCAL_CPL_MIN, EEPROMCAL_CPL_MAX)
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

int eepromcal_import_id(const eepromcal_store_ids_t *ids, uint16_t id)
{
    if (ids == NULL || id == 0)
        return 0;
    if (id == ids->mark || (id >= ids->fwd && id < ids->fwd + EEPROMCAL_FWD_SLOTS)
        || (id >= ids->swr && id < ids->swr + EEPROMCAL_SWR_SLOTS)
        || (id >= ids->level && id < ids->level + EEPROMCAL_BIAS_SLOTS))
        return 1;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
        if (eepromcal_uhsdr_id(eepromcal_table[i].stock_id) == id)
            return 1;
    return 0;
}

int eepromcal_load_default(const eepromcal_store_ids_t *ids, uint16_t id, int load_default, int marked)
{
    if (load_default && marked && eepromcal_import_id(ids, id))
        return 0;   /* import-boot: the store's value, checked against the entry's range as any read */
    return load_default != 0;
}

size_t eepromcal_read(const softi2c_bus_t *bus, uint8_t *img, size_t len)
{
    return eepromcal_read_at(bus, 0u, img, len);
}

size_t eepromcal_read_at(const softi2c_bus_t *bus, uint16_t addr, uint8_t *img, size_t len)
{
    if (!bus || !img || len == 0 || (size_t)addr + len > 0x10000u)
        return 0;
    size_t off = 0;
    while (off < len) {
        size_t n = len - off < SOFTI2C_MAX_LEN ? len - off : SOFTI2C_MAX_LEN;
        const size_t at = addr + off;
        const uint8_t a[2] = { (uint8_t)(at >> 8), (uint8_t)at };
        if (softi2c_write_read(bus, EEPROMCAL_ADDR7, a, 2, img + off, n) != SOFTI2C_OK)
            break;
        off += n;
    }
    return off;
}

static int type_usable(uint8_t t) { return t == 13u || (t >= 15u && t <= 19u); }

static eepromcal_status_t header_check(const uint8_t *img)
{
    if (!type_usable(img[0]))
        return EEPROMCAL_BAD_TYPE;
    if (img[1] != EEPROMCAL_IN_USE)
        return EEPROMCAL_NOT_IN_USE;
    return EEPROMCAL_OK;
}

eepromcal_status_t eepromcal_check(const uint8_t *img, size_t len)
{
    if (!img)
        return EEPROMCAL_BADARG;
    if (len < EEPROMCAL_IMAGE_LEN)
        return EEPROMCAL_SHORT;
    return header_check(img);
}

/* A blank type byte's type: the chip type fixed per model id and board variant A in the
 * start-up table (rfp_startup.c), never probed. */
uint8_t eepromcal_blank_type(uint8_t model, uint8_t variant)
{
    return rfp_su_eeprom_type(model, variant);
}

/* The blank-type rule (bytes 0-1 read): a blank type byte with byte 1 in use takes the table's type for
 * (model, variant); EEPROMCAL_TYPE_UNKNOWN for another header or a board the table has no usable type for. */
static uint8_t blank_rule(const uint8_t *img, uint8_t model, uint8_t variant)
{
    if (img[0] != EEPROMCAL_TYPE_BLANK || img[1] != EEPROMCAL_IN_USE)
        return EEPROMCAL_TYPE_UNKNOWN;
    const uint8_t t = eepromcal_blank_type(model, variant);
    return type_usable(t) ? t : EEPROMCAL_TYPE_UNKNOWN;
}

eepromcal_status_t eepromcal_check_board(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                         uint8_t *type)
{
    eepromcal_status_t st = eepromcal_check(img, len);
    if (type)
        *type = img && len ? img[0] : EEPROMCAL_TYPE_UNKNOWN;
    /* BAD_TYPE: len covers the whole image */
    if (st != EEPROMCAL_BAD_TYPE)
        return st;
    const uint8_t t = blank_rule(img, model, variant);
    if (t == EEPROMCAL_TYPE_UNKNOWN)
        return EEPROMCAL_BAD_TYPE;
    if (type)
        *type = t;
    return EEPROMCAL_OK;
}

static uint8_t model_value(const uint8_t *img)
{
    uint16_t v = (uint16_t)((img[2u * EEPROMCAL_ID_MODEL] << 8) | img[2u * EEPROMCAL_ID_MODEL + 1u]);
    return v < EEPROMCAL_MODEL_COUNT ? (uint8_t)v : EEPROMCAL_MODEL_NONE;
}

uint8_t eepromcal_saved_model(const uint8_t *img, size_t len)
{
    if (!img || len < EEPROMCAL_MODEL_READ_LEN || header_check(img) != EEPROMCAL_OK)
        return EEPROMCAL_MODEL_NONE;
    return model_value(img);
}

uint8_t eepromcal_saved_model_board(const uint8_t *img, size_t len, uint8_t model, uint8_t variant)
{
    if (!img || len < EEPROMCAL_MODEL_READ_LEN)
        return EEPROMCAL_MODEL_NONE;
    if (header_check(img) != EEPROMCAL_OK && blank_rule(img, model, variant) == EEPROMCAL_TYPE_UNKNOWN)
        return EEPROMCAL_MODEL_NONE;
    return model_value(img);
}

static int in_range(const eepromcal_desc_t *d, uint16_t raw)
{
    int32_t v = d->kind == EEPROMCAL_S16 ? (int32_t)(raw >= 0x8000u ? (int32_t)raw - 0x10000 : (int32_t)raw)
                                         : (int32_t)raw;
    if (d->kind == EEPROMCAL_U8 && raw > 0xFFu)
        return 0;
    return v >= d->min && v <= d->max;
}

/* The table's values when ok; returns the misses, *first_bad (when not NULL and 0)
 * the first one's stock id. */
static unsigned extract_values(const uint8_t *img, size_t len, int ok,
                               eepromcal_value_t out[EEPROMCAL_COUNT], uint16_t *first_bad)
{
    unsigned bad = 0;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++) {
        const eepromcal_desc_t *d = &eepromcal_table[i];
        eepromcal_value_t *o = &out[i];
        o->id = eepromcal_uhsdr_id(d->stock_id), o->raw = 0, o->ok = 0;
        if (ok && o->id != 0 && 2u * d->stock_id + 1u < len) {
            uint16_t raw = (uint16_t)(img[2u * d->stock_id] << 8 | img[2u * d->stock_id + 1u]);
            if (in_range(d, raw))
                o->raw = raw, o->ok = 1;
        }
        if (!o->ok) {
            bad++;
            if (first_bad && !*first_bad)
                *first_bad = d->stock_id;
        }
    }
    return bad;
}

eepromcal_status_t eepromcal_extract(const uint8_t *img, size_t len,
                                     eepromcal_value_t out[EEPROMCAL_COUNT], unsigned *flagged)
{
    if (!out || !flagged)
        return EEPROMCAL_BADARG;
    eepromcal_status_t st = eepromcal_check(img, len);
    *flagged = extract_values(img, len, st == EEPROMCAL_OK, out, NULL);
    return st;
}

/* ---- Per-band trims and TX level ---- */
const uint16_t eepromcal_fwd_ids[EEPROMCAL_FWD_SLOTS] = {
    499, 500, 501, 502, 503, 504, 505, 506, 507, 508, 509, 527, 528, 529, 530, 531
};
const uint16_t eepromcal_swr_ids[EEPROMCAL_SWR_SLOTS] = {
    45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 496, 497, 498
};
const uint16_t eepromcal_bias_ids[EEPROMCAL_BIAS_SLOTS] = {
    547, 548, 549, 550, 551, 552, 553, 554, 555, 556, 557, 558, 559, 560, 561, 562
};

void eepromcal_bands_default(eepromcal_bands_t *b)
{
    for (unsigned k = 0; k < EEPROMCAL_FWD_SLOTS; k++)
        b->fwd[k] = EEPROMCAL_TRIM_X1;
    for (unsigned k = 0; k < EEPROMCAL_SWR_SLOTS; k++)
        b->swr[k] = EEPROMCAL_TRIM_X1;
    for (unsigned k = 0; k < EEPROMCAL_BIAS_SLOTS; k++)
        b->bias[k] = EEPROMCAL_BIAS_UNSET;
}

/* stock-cpl: by the stock's band index, 160 m ... 6 m */
const uint16_t eepromcal_cpl_ids[EEPROMCAL_CPL_BANDS] = { 311, 93, 58, 94, 57, 95, 56, 96, 91, 92, 312 };
/* Each band's top is the middle of the gap to the next ham band. The stock takes the factor of the band its region's
 * list gives: with an ITU list there is none between the ham bands, with region ALL its bands meet (60 m from
 * 5.3515 MHz, 10 m from 28 MHz), so between ham bands it can use the other neighbour's. */
static const uint32_t cpl_upper[EEPROMCAL_CPL_BANDS] = {
    2750000u, 4625000u, 6225000u, 8700000u, 12075000u, 16209000u, 19584000u, 23170000u, 26495000u,
    39850000u, 60000000u };

uint8_t eepromcal_cpl_band(uint32_t freq_hz)
{
    for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++)
        if (freq_hz < cpl_upper[k])
            return k;
    return EEPROMCAL_CPL_NONE;
}

/* fix-406: straight from the chip's image, as eepromcal_bk_cal and eepromcal_fm_pa_levels: never through the import's
 * table, whose values go to the settings store (56-58 are UHSDR's frequency words there) */
int eepromcal_cpl_held(const uint8_t *img, size_t len, uint8_t model, uint8_t variant, uint8_t cpl_band, uint8_t *raw)
{
    if (cpl_band >= EEPROMCAL_CPL_BANDS || eepromcal_check_board(img, len, model, variant, NULL) != EEPROMCAL_OK)
        return 0;
    const uint16_t id = eepromcal_cpl_ids[cpl_band];   /* the check guarantees len covers id 588 */
    const uint16_t v = (uint16_t)(img[2u * id] << 8 | img[2u * id + 1u]);
    if (v < EEPROMCAL_CPL_MIN || v > EEPROMCAL_CPL_MAX)
        return 0;
    if (raw)
        *raw = (uint8_t)v;
    return 1;
}

uint8_t eepromcal_cpl_factor(uint32_t tx_hz, const uint8_t calc[EEPROMCAL_CPL_BANDS], uint8_t dflt)
{
    const uint8_t k = eepromcal_cpl_band(tx_hz);
    return k < EEPROMCAL_CPL_BANDS && calc ? calc[k] : dflt;
}

uint16_t eepromcal_cpl_take(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                            uint8_t calc[EEPROMCAL_CPL_BANDS])
{
    uint16_t held = 0;
    for (uint8_t k = 0; k < EEPROMCAL_CPL_BANDS; k++) {
        uint8_t raw;
        if (eepromcal_cpl_held(img, len, model, variant, k, &raw) && raw >= EEPROMCAL_CPL_USE_MIN && raw <= EEPROMCAL_CPL_USE_MAX) {
            held |= (uint16_t)(1u << k);
            if (calc)
                calc[k] = raw;
        }
    }
    return held;
}

/* One group: each id's u16, kept when it is at most max. Returns the misses. */
static unsigned take(const uint8_t *img, int ok, const uint16_t *ids, unsigned n,
                     unsigned max, uint8_t *dst, uint16_t *first_bad)
{
    unsigned bad = 0;
    for (unsigned k = 0; k < n; k++) {
        uint16_t raw = ok ? (uint16_t)(img[2u * ids[k]] << 8 | img[2u * ids[k] + 1u]) : 0xFFFFu;
        if (raw <= max)
            dst[k] = (uint8_t)raw;
        else {
            bad++;
            if (first_bad && !*first_bad)
                *first_bad = ids[k];
        }
    }
    return bad;
}

eepromcal_status_t eepromcal_extract_bands(const uint8_t *img, size_t len,
                                           eepromcal_bands_t *out, unsigned *flagged)
{
    if (!out || !flagged)
        return EEPROMCAL_BADARG;
    eepromcal_status_t st = eepromcal_check(img, len);
    int ok = st == EEPROMCAL_OK; /* the check guarantees len covers id 588 */
    eepromcal_bands_default(out);
    *flagged = take(img, ok, eepromcal_fwd_ids, EEPROMCAL_FWD_SLOTS, EEPROMCAL_TRIM_MAX, out->fwd, NULL)
             + take(img, ok, eepromcal_swr_ids, EEPROMCAL_SWR_SLOTS, EEPROMCAL_TRIM_MAX, out->swr, NULL)
             + take(img, ok, eepromcal_bias_ids, EEPROMCAL_BIAS_SLOTS, EEPROMCAL_BIAS_MAX, out->bias, NULL);
    return st;
}

eepromcal_status_t eepromcal_import(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                    eepromcal_value_t out[EEPROMCAL_COUNT], eepromcal_bands_t *bands,
                                    unsigned *flagged, uint16_t *bad_id)
{
    if (!out || !bands || !flagged || !bad_id)
        return EEPROMCAL_BADARG;
    *bad_id = 0;
    eepromcal_status_t st = eepromcal_check_board(img, len, model, variant, NULL);
    int ok = st == EEPROMCAL_OK; /* the check guarantees len covers id 588 */
    uint16_t first = 0;
    eepromcal_bands_default(bands);
    unsigned bad = extract_values(img, len, ok, out, &first)
                 + take(img, ok, eepromcal_fwd_ids, EEPROMCAL_FWD_SLOTS, EEPROMCAL_TRIM_MAX, bands->fwd, &first)
                 + take(img, ok, eepromcal_swr_ids, EEPROMCAL_SWR_SLOTS, EEPROMCAL_TRIM_MAX, bands->swr, &first)
                 + take(img, ok, eepromcal_bias_ids, EEPROMCAL_BIAS_SLOTS, EEPROMCAL_BIAS_MAX, bands->bias, &first);
    if (ok && img[0] == EEPROMCAL_TYPE_BLANK && bad) {
        for (unsigned i = 0; i < EEPROMCAL_COUNT; i++)
            out[i].raw = 0, out[i].ok = 0;
        eepromcal_bands_default(bands);
        *bad_id = first;
        *flagged = EEPROMCAL_COUNT + EEPROMCAL_BAND_IDS;
        return EEPROMCAL_OUT_OF_RANGE;
    }
    *flagged = bad;
    return st;
}

static int is_cpl(uint16_t id)
{
    for (unsigned k = 0; k < EEPROMCAL_CPL_BANDS; k++)
        if (eepromcal_cpl_ids[k] == id)
            return 1;
    return 0;
}

eepromcal_status_t eepromcal_tx_levels(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                       eepromcal_bands_t *bands)
{
    if (!bands)
        return EEPROMCAL_BADARG;
    eepromcal_status_t st = eepromcal_check_board(img, len, model, variant, NULL);
    int ok = st == EEPROMCAL_OK; /* the check guarantees len covers id 588 */
    eepromcal_bands_default(bands);
    unsigned bad = take(img, ok, eepromcal_fwd_ids, EEPROMCAL_FWD_SLOTS, EEPROMCAL_TRIM_MAX, bands->fwd, NULL)
                 + take(img, ok, eepromcal_swr_ids, EEPROMCAL_SWR_SLOTS, EEPROMCAL_TRIM_MAX, bands->swr, NULL)
                 + take(img, ok, eepromcal_bias_ids, EEPROMCAL_BIAS_SLOTS, EEPROMCAL_BIAS_MAX, bands->bias, NULL);
    if (!ok || img[0] != EEPROMCAL_TYPE_BLANK)
        return st;
    for (unsigned i = 0; i < EEPROMCAL_COUNT; i++) {
        const uint16_t id = eepromcal_table[i].stock_id;
        if (!is_cpl(id) && !in_range(&eepromcal_table[i], (uint16_t)(img[2u * id] << 8 | img[2u * id + 1u])))
            bad++;
    }
    if (bad) {
        eepromcal_bands_default(bands);
        return EEPROMCAL_OUT_OF_RANGE;
    }
    return st;
}

typedef struct { uint32_t lo, hi; } band_edge_t; /* Hz, both inclusive; lo > hi: none */
#define HZ100(x) ((uint32_t)(x) * 100u) /* x in units of 100 Hz */
#define B(a, b) { HZ100(a), HZ100(b) }
#define B1(a, b) { HZ100(a), HZ100(b) - 1u } /* upper edge 1 Hz below the next start */
#define ITU_COMMON(b0, b1, b3, b14) /* edges in 100 Hz */                                                    \
    { b0, b1, B(53320, 54050), b3, B(101000, 101500), B(140000, 143500), B(180680, 181680),  \
      B(210000, 214500), B(248900, 249900), B(280000, 297000), B(500000, 540000), B(260000, 280000), B(1180000, 2250000), \
      B(3000000, 5200000), b14, B(1357, 1378), B(4720, 4790) }

/* setup-trace-4 § 1: the start-up values of the stock's 17-band lists. */
static const band_edge_t stock_plans[EEPROMCAL_PLAN_COUNT][17] = {
    [EEPROMCAL_PLAN_ALL] = { B1(10000, 35000), B1(35000, 53515), B1(53515, 70000), B1(70000, 101000),
        B1(101000, 140000), B1(140000, 180680), B1(180680, 210000), B1(210000, 248900), B1(248900, 280000),
        B1(280000, 500000), B1(500000, 740000), B1(740000, 1180000), B1(1180000, 2300000), B(4000000, 5200000), B1(2300000, 3300000),
        B1(3300000, 4000000), B(4720, 4790) },
    [EEPROMCAL_PLAN_ITU1] = ITU_COMMON(B(18100, 20000), B(35000, 38000), B(70000, 72000), B(2100000, 2100000)),
    [EEPROMCAL_PLAN_ITU2] = ITU_COMMON(B(18000, 20000), B(35000, 40000), B(70000, 73000), B(700000, 740000)),
    [EEPROMCAL_PLAN_ITU3] = ITU_COMMON(B(18000, 20000), B(35000, 39000), B(70000, 72000), B(2100000, 2100000)),
};

typedef struct {
    uint8_t model, variant;
    const band_edge_t (*plans)[17]; /* indexed by eepromcal_plan_t */
} band_row_t;

/* Keyed by model id and board variant; TBR-119 and Q900 have no row yet. */
static const band_row_t band_rows[] = {
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, stock_plans },
};

static const band_row_t *band_row(uint8_t model, uint8_t variant)
{
    const band_row_t *any = NULL;
    for (size_t i = 0; i < sizeof band_rows / sizeof band_rows[0]; i++) {
        if (band_rows[i].model != model)
            continue;
        if (band_rows[i].variant == variant)
            return &band_rows[i];
        if (band_rows[i].variant == EEPROMCAL_ANY_VARIANT)
            any = &band_rows[i];
    }
    return any;
}

uint8_t eepromcal_band_index(uint8_t model, uint8_t variant, uint8_t plan, uint32_t freq_hz)
{
    const band_row_t *r = band_row(model, variant);
    if (!r || plan >= EEPROMCAL_PLAN_COUNT)
        return EEPROMCAL_NO_BAND;
    for (uint8_t k = 0; k < 17u; k++)
        if (freq_hz >= r->plans[plan][k].lo && freq_hz <= r->plans[plan][k].hi)
            return k;
    return EEPROMCAL_NO_BAND;
}

uint8_t eepromcal_band_index_tx(uint8_t model, uint8_t variant, uint8_t plan, uint32_t freq_hz, uint8_t *other)
{
    const uint8_t k = eepromcal_band_index(model, variant, plan, freq_hz);
    if (other)
        *other = EEPROMCAL_NO_BAND;
    if (k == EEPROMCAL_NO_BAND && plan == EEPROMCAL_PLAN_ITU1 && freq_hz >= 70000000u && freq_hz <= 70500000u) {
        /* band-4m: the stock's ITU 1 list has no 70 MHz slot (its "4m" is 26-28 MHz).  The slot its ALL list uses
         * there, and as the other its ITU 2 list's, so the drive takes the lower of the two */
        if (other)
            *other = eepromcal_band_index(model, variant, EEPROMCAL_PLAN_ITU2, freq_hz);
        return eepromcal_band_index(model, variant, EEPROMCAL_PLAN_ALL, freq_hz);
    }
    if (k != EEPROMCAL_NO_BAND || freq_hz >= 60000000u)
        return k;
    const band_row_t *r = band_row(model, variant);
    if (!r || plan >= EEPROMCAL_PLAN_COUNT)
        return EEPROMCAL_NO_BAND;
    uint8_t below = EEPROMCAL_NO_BAND, above = EEPROMCAL_NO_BAND;
    uint32_t db = 0, da = 0;
    for (uint8_t i = 0; i < 17u; i++) {
        const band_edge_t e = r->plans[plan][i];
        if (e.lo > e.hi || e.lo >= 60000000u)
            continue;
        if (e.hi < freq_hz && (below == EEPROMCAL_NO_BAND || freq_hz - e.hi < db)) {
            below = i;
            db = freq_hz - e.hi;
        } else if (e.lo > freq_hz && (above == EEPROMCAL_NO_BAND || e.lo - freq_hz < da)) {
            above = i;
            da = e.lo - freq_hz;
        }
    }
    const int take_below = below != EEPROMCAL_NO_BAND && (above == EEPROMCAL_NO_BAND || db <= da);
    if (other)
        *other = take_below ? above : below;
    return take_below ? below : above;
}

uint16_t eepromcal_fwd_trim(const eepromcal_bands_t *b, uint8_t band_index)
{
    if (!b || band_index >= EEPROMCAL_FWD_SLOTS || b->fwd[band_index] > EEPROMCAL_TRIM_MAX)
        return EEPROMCAL_TRIM_X1;
    return b->fwd[band_index];
}

void eepromcal_fwd_trims_tx(uint8_t model, uint8_t variant, uint8_t plan, const eepromcal_bands_t *b,
                            uint32_t freq_hz, uint16_t *drive, uint16_t *other)
{
    uint8_t o;
    const uint8_t k = eepromcal_band_index_tx(model, variant, plan, freq_hz, &o);
    *drive = eepromcal_fwd_trim(b, k);
    *other = o != EEPROMCAL_NO_BAND ? eepromcal_fwd_trim(b, o) : *drive;
}

uint16_t eepromcal_swr_trim(const eepromcal_bands_t *b, uint8_t band_index)
{
    if (!b || band_index >= EEPROMCAL_SWR_SLOTS || b->swr[band_index] > EEPROMCAL_TRIM_MAX)
        return EEPROMCAL_TRIM_X1;
    return b->swr[band_index];
}

float eepromcal_swr_trimmed(float swr, uint16_t trim, uint8_t band_index)
{
    if (!(swr >= 1.0f))
        return swr;
    float t = swr * (float)trim / 100.0f;
    if ((swr <= 8.0f || band_index <= 1u) && t < swr)
        swr = t;
    return swr < 1.0f ? 1.0f : swr;
}

int eepromcal_bias_dac(uint8_t model, uint8_t variant, uint8_t plan, const eepromcal_bands_t *b,
                       uint8_t band_index, uint8_t *channel, uint8_t *value)
{
    if (!b || !channel || !value || !band_row(model, variant) || plan >= EEPROMCAL_PLAN_COUNT
        || band_index >= EEPROMCAL_BIAS_SLOTS || b->bias[band_index] > EEPROMCAL_BIAS_MAX)
        return 0;
    int vuhf = plan == EEPROMCAL_PLAN_ALL ? band_index >= 11u && band_index <= 15u
                                          : band_index >= 12u && band_index <= 13u;
    unsigned v = 2u * b->bias[band_index];
    *channel = vuhf ? 2u : 1u;
    *value = (uint8_t)(v > 250u ? 250u : v);
    return 1;
}

typedef struct {
    uint8_t model, variant;
    uint16_t range_id;                  /* ts+0x128 */
    uint16_t power_id[2];               /* ts+0x23 by range (0x0805482c's start-up) */
    uint8_t power_max[2];
    uint16_t trim_first[2], trim_next[2]; /* band index 0's id; index 1-16 from trim_next on */
    uint16_t vu_id;                     /* ts+0x27 (descriptor table 0x080e6464) */
    uint8_t vu_min, vu_max;
} txcal_row_t;

static const txcal_row_t txcal_rows[] = {
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 12u, { 479u, 478u }, { 50u, 30u }, { 131u, 113u }, { 115u, 97u }, 59u, 33u, 38u },
};
#define TXCAL_TRIM_MAX 220u

static uint16_t txcal_id(const uint8_t *img, uint16_t id) { return (uint16_t)(img[2u * id] << 8 | img[2u * id + 1u]); }

eepromcal_status_t eepromcal_extract_txcal(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                           eepromcal_txcal_t *out)
{
    if (!out)
        return EEPROMCAL_BADARG;
    *out = (eepromcal_txcal_t){ 0 };
    const eepromcal_status_t st = eepromcal_check_board(img, len, model, variant, NULL);
    if (st != EEPROMCAL_OK)
        return st;                      /* the check guarantees len covers id 588 */
    const txcal_row_t *t = NULL;
    for (size_t i = 0; i < sizeof txcal_rows / sizeof txcal_rows[0]; i++)
        if (txcal_rows[i].model == model
                && (txcal_rows[i].variant == EEPROMCAL_ANY_VARIANT || txcal_rows[i].variant == variant))
            t = &txcal_rows[i];
    if (t == NULL)
        return st;                      /* a model not traced: not known */
    const uint16_t range = txcal_id(img, t->range_id);
    if (range > 1u)
        return st;                      /* 2: the start-up leaves ts+0x23 as it was (not known) */
    const uint16_t power = txcal_id(img, t->power_id[range]);
    if (power > t->power_max[range])
        return st;
    eepromcal_txcal_t v = { .ok = 1u, .range = (uint8_t)range, .hf_power = (uint8_t)power };
    for (unsigned k = 0; k < EEPROMCAL_TX_SLOTS; k++) {
        const uint16_t x = txcal_id(img, k == 0u ? t->trim_first[range] : (uint16_t)(t->trim_next[range] + k - 1u));
        if (x > TXCAL_TRIM_MAX)
            return st;
        v.trim[k] = (uint8_t)x;
    }
    const uint16_t vu = txcal_id(img, t->vu_id);
    if (vu >= t->vu_min && vu <= t->vu_max) {
        v.vu_ok = 1u;
        v.vu_power = (uint8_t)vu;
    }
    *out = v;
    return st;
}

/* ---- The HF power factor (eepromcal.h) ---- */
float eepromcal_hfp_move(float keyed, int ret, float at_new)
{
    if (ret < 0)
        return 0.0f;
    return ret > 0 && at_new < keyed ? at_new : keyed;
}

const uint16_t eepromcal_hfp_row_ids[EEPROMCAL_HFP_SLOTS] = {
    510u, 511u, 512u, 513u, 514u, 515u, 516u, 517u, 518u, 519u, 520u, 524u, 0u, 0u, 525u, 526u, 0u };

/* How the step sets the drive, by model and a range of variant A (a range: EEPROMCAL_ANY_VARIANT is 0,
 * a real A). HFP_ROW_STEP: row / 100 x 0.55 x step / 25; HFP_COLUMN: B's column at the stock's S. */
enum { HFP_ROW_STEP = 1, HFP_COLUMN = 2 };
typedef struct { uint8_t model, a_lo, a_hi, rule; } hfp_row_t;
static const hfp_row_t hfp_rows[] = {
    /* the PMR-171's stock image (hf-power). A 0-2: the stock scales by S on A 2 alone; variant-drive
     * (power-path-review H1) scales A 0 and 1 too, so a step cap acts there: below the stock's drive at
     * every step under 25, the same at 25, never above it */
    { EEPROMCAL_MODEL_PMR171, 0u, 2u, HFP_ROW_STEP },
    { EEPROMCAL_MODEL_PMR171, 3u, 0xFFu, HFP_COLUMN },
};

/* the rule for (model, variant), 0 for a model not traced */
static uint8_t hfp_rule(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof hfp_rows / sizeof hfp_rows[0]; i++)
        if (hfp_rows[i].model == model && variant >= hfp_rows[i].a_lo && variant <= hfp_rows[i].a_hi)
            return hfp_rows[i].rule;
    return 0u;
}

static int hfp_traced(uint8_t model, uint8_t variant)
{
    return hfp_rule(model, variant) != 0u;
}

eepromcal_status_t eepromcal_extract_hfp(const uint8_t *img, size_t len, const uint8_t *blk, size_t blk_len,
                                         uint8_t model, uint8_t variant, eepromcal_hfp_t *out)
{
    if (!out)
        return EEPROMCAL_BADARG;
    memset(out, 0, sizeof *out);
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        out->row[i] = EEPROMCAL_HFP_UNSET;
    const eepromcal_status_t st = eepromcal_check_board(img, len, model, variant, NULL);
    if (st != EEPROMCAL_OK || !hfp_traced(model, variant))
        return st;                      /* the check guarantees len covers id 588 */
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++) {
        const uint16_t id = eepromcal_hfp_row_ids[i];
        const uint16_t v = id ? txcal_id(img, id) : EEPROMCAL_HFP_UNSET;
        out->row[i] = v <= EEPROMCAL_HFP_ROW_MAX ? v : EEPROMCAL_HFP_UNSET;
    }
    out->row_ok = 1u;
    if (!blk || blk_len != EEPROMCAL_BLOCK_LEN)
        return st;
    for (unsigned i = 0; i < EEPROMCAL_HFP_SLOTS; i++)
        for (unsigned k = 0; k < EEPROMCAL_HFP_STEPS; k++) {
            const uint8_t v = blk[EEPROMCAL_BLOCK_B + EEPROMCAL_HFP_STEPS * i + k];
            if (v > EEPROMCAL_HFP_B_MAX) {
                memset(out->b, 0, sizeof out->b);
                return st;
            }
            out->b[i][k] = v;
        }
    out->b_ok = 1u;
    return st;
}

uint8_t eepromcal_hfp_smax(uint8_t range)
{
    return range == 0u ? 20u : range == 1u ? 5u : 0u;  /* S0 0-20 (id 585), S1 0-5 (id 584) */
}

int eepromcal_hfp_path(int board_known, uint8_t board_model, uint8_t row_model, int hf)
{
    if (!hf)
        return 0;
    if (board_known)
        return board_model == EEPROMCAL_MODEL_PMR171 ? 1 : 0;
    return row_model == EEPROMCAL_MODEL_PMR171 ? -1 : 0;
}

uint8_t eepromcal_hfp_sdiv(uint8_t range)
{
    return range == 0u ? 20u : range == 1u ? 10u : 0u;
}

uint8_t eepromcal_hfp_stepmax(uint8_t range)
{
    return range <= 1u ? EEPROMCAL_POWER_STEPS : 0u;   /* range-1-hold: range 1 to 25 too, the stock's S1 to 10 of /10 */
}

int eepromcal_power_steps(uint8_t model)
{
    static const uint8_t steps[EEPROMCAL_MODEL_COUNT] = { 1, 1, 1, 1, 1, 1, 1, 1 };   /* 6 the PMR-171 */
    return model < EEPROMCAL_MODEL_COUNT ? steps[model] : 1;   /* not read: the family's steps */
}

uint8_t eepromcal_hfp_step(uint8_t step, uint8_t range)
{
    const uint8_t top = eepromcal_hfp_stepmax(range);
    if (top == 0u)
        return 0u;
    return step < 1u ? 1u : step > top ? top : step;
}

/* steps-30-fix (L2): the steps by model and variant, first match wins. The PMR-171's A 2 rule (row / 100 x 0.55
 * x step / 25, capped at 0.55) goes on to 30; A 0 and 1 take the same rule (#313) and A 3 and up B's columns, which end
 * at the stock's 25. The Q900 (model 0): not known, so at the stock top. The TBR-119: its model id is not known
 * (RFP_SU_MODEL_NOT_KNOWN), so no row: the family's, at the stock top. These are reached by the saved model of
 * a radio run at its own risk (rfp_board_steps_model, steps-30-fix-3): its tables are the PMR-171's row, model 6,
 * but its steps are its saved model's, so every saved model but 6 stays at 25. */
static const eepromcal_steps_t steps_rows[] = {
    { EEPROMCAL_MODEL_PMR171, 2u, EEPROMCAL_POWER_STEPS, EEPROMCAL_STEPS_TOP },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, EEPROMCAL_POWER_STEPS, EEPROMCAL_POWER_STEPS },
    { 0u, EEPROMCAL_ANY_VARIANT, EEPROMCAL_POWER_STEPS, EEPROMCAL_POWER_STEPS },   /* Q900: not known */
};
static const eepromcal_steps_t steps_family = { EEPROMCAL_MODEL_NONE, EEPROMCAL_ANY_VARIANT,
                                                EEPROMCAL_POWER_STEPS, EEPROMCAL_POWER_STEPS };

const eepromcal_steps_t *eepromcal_steps(uint8_t model, uint8_t variant)
{
    for (size_t i = 0; i < sizeof steps_rows / sizeof steps_rows[0]; i++)
        if (steps_rows[i].model == model
                && (steps_rows[i].variant == EEPROMCAL_ANY_VARIANT || steps_rows[i].variant == variant))
            return &steps_rows[i];
    return &steps_family;
}

uint8_t eepromcal_step_top(uint8_t model, uint8_t variant, int fm)
{
    const eepromcal_steps_t *r = eepromcal_steps(model, variant);
    return fm ? r->stock : r->top;
}

uint8_t eepromcal_hfp_top(uint8_t model, uint8_t range, uint8_t variant)
{
    if (eepromcal_hfp_stepmax(range) == 0u)
        return 0u;
    return eepromcal_steps(model, variant)->top;
}

uint8_t eepromcal_hfp_step_v(uint8_t step, uint8_t model, uint8_t range, uint8_t variant)
{
    const uint8_t top = eepromcal_hfp_top(model, range, variant);
    if (top == 0u)
        return 0u;
    return step < 1u ? 1u : step > top ? top : step;
}

uint8_t eepromcal_step_in_effect(uint8_t step, uint8_t model, uint8_t range, uint8_t variant, int fm)
{
    const uint8_t s = eepromcal_hfp_step_v(step, model, range, variant);
    const uint8_t top = eepromcal_step_top(model, variant, fm);   /* FM: the stock's top */
    return s > top ? top : s;
}

int eepromcal_hfp_factor(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t band_index,
                         uint8_t range, uint8_t s, float *f)
{
    const uint8_t top = eepromcal_hfp_top(model, range, variant);   /* steps-30: 30 on A 2, 25 on the others */
    const uint8_t rule = hfp_rule(model, variant);
    if (!t || !f || rule == 0u || top == 0u || s == 0u || s > EEPROMCAL_STEPS_TOP
            || band_index >= EEPROMCAL_HFP_SLOTS)
        return 0;
    if (s > top)
        s = top;                        /* power-steps: never past the range's top */
    float v;
    if (rule == HFP_ROW_STEP) {
        const uint16_t r = t->row[band_index];
        if (!t->row_ok || r > EEPROMCAL_HFP_ROW_MAX)
            return 0;
        v = (float)r / 100.0f * EEPROMCAL_HFP_CAP;
        v = v * (float)s / (float)EEPROMCAL_POWER_STEPS;  /* step / 25 of the stock's top (power-steps-3, variant-drive) */
    } else {
        if (!t->b_ok)
            return 0;
        const uint8_t k = (uint8_t)(s * eepromcal_hfp_sdiv(range) / EEPROMCAL_POWER_STEPS);   /* the stock's S, never above the step's */
        v = (float)t->b[band_index][k > 0u ? k - 1u : 0u] / 100.0f * EEPROMCAL_HFP_CAP;
    }
    *f = v > EEPROMCAL_HFP_CAP ? EEPROMCAL_HFP_CAP : v;
    return 1;
}

eepromcal_status_t eepromcal_bk_cal(const uint8_t *img, size_t len, int32_t *c)
{
    if (img == NULL || c == NULL)
    {
        return EEPROMCAL_BADARG;
    }
    if (len < EEPROMCAL_IMAGE_LEN)
    {
        return EEPROMCAL_SHORT;
    }
    const uint16_t raw = txcal_id(img, EEPROMCAL_BK_CAL_ID);
    const int32_t v = (int16_t)raw;
    if (raw == 0xFFFFu || v < -EEPROMCAL_BK_CAL_MAX || v > EEPROMCAL_BK_CAL_MAX)
    {
        return EEPROMCAL_OUT_OF_RANGE;
    }
    *c = v;
    return EEPROMCAL_OK;
}

eepromcal_status_t eepromcal_tx_if(const uint8_t *img, size_t len, uint32_t *raw, uint32_t *hz)
{
    if (img == NULL || hz == NULL)
    {
        return EEPROMCAL_BADARG;
    }
    if (len < EEPROMCAL_IMAGE_LEN)
    {
        return EEPROMCAL_SHORT;
    }
    const uint32_t v = (uint32_t)txcal_id(img, EEPROMCAL_TX_IF_ID_HI) << 16 | txcal_id(img, EEPROMCAL_TX_IF_ID_LO);
    if (raw != NULL)
    {
        *raw = v;
    }
    if (v < EEPROMCAL_TX_IF_MIN || v > EEPROMCAL_TX_IF_MAX)
    {
        return EEPROMCAL_OUT_OF_RANGE;
    }
    *hz = v;
    return EEPROMCAL_OK;
}

eepromcal_status_t eepromcal_iq_trim(const uint8_t *img, size_t len, int16_t *t)
{
    if (img == NULL || t == NULL)
    {
        return EEPROMCAL_BADARG;
    }
    *t = 0;
    if (len < EEPROMCAL_IMAGE_LEN)
    {
        return EEPROMCAL_SHORT;
    }
    const uint16_t raw = txcal_id(img, EEPROMCAL_IQ_TRIM_ID);
    const int16_t v = (int16_t)raw;
    if (raw == 0xFFFFu || v < -EEPROMCAL_IQ_TRIM_MAX || v > EEPROMCAL_IQ_TRIM_MAX)
    {
        return EEPROMCAL_OUT_OF_RANGE;
    }
    *t = v == -EEPROMCAL_IQ_TRIM_MAX || v == EEPROMCAL_IQ_TRIM_MAX ? 0 : v;   /* the stock takes the low byte, signed: 128 is its -128 */
    return EEPROMCAL_OK;
}

const uint16_t eepromcal_fm_pa_ids[EEPROMCAL_FM_PA_SLOTS] = {
    521, 522, 523, 532, 533, 534, 535, 536, 537, 538, 539, 540, 541, 542, 543, 544 };

eepromcal_status_t eepromcal_fm_pa_levels(const uint8_t *img, size_t len, uint8_t lvl[EEPROMCAL_FM_PA_SLOTS])
{
    if (lvl == NULL)
    {
        return EEPROMCAL_BADARG;
    }
    memset(lvl, EEPROMCAL_FM_PA_UNSET, EEPROMCAL_FM_PA_SLOTS);
    if (img == NULL)
    {
        return EEPROMCAL_BADARG;
    }
    if (len < EEPROMCAL_IMAGE_LEN)
    {
        return EEPROMCAL_SHORT;
    }
    for (unsigned k = 0; k < EEPROMCAL_FM_PA_SLOTS; k++)
    {
        const uint16_t raw = txcal_id(img, eepromcal_fm_pa_ids[k]);
        if (raw <= EEPROMCAL_FM_PA_MAX)
        {
            lvl[k] = (uint8_t)raw;
        }
    }
    return EEPROMCAL_OK;
}

/* vu-pra: by model, variant (EEPROMCAL_ANY_VARIANT: the unit's variant A was not read with these), band index and the
 * mode read in (fix-333: NFM, the only mode read).  2 m (index 12): ts+0x44 0.0005-0.0100 over the settings, which value
 * at which setting not reported, and the output 11.31-11.34 W at every setting: the lowest at every step.  70 cm
 * (index 13): 0.020 (high, 1) to 0.400 (high, 20); 0.040 at low, 1. */
static const struct { uint8_t model, variant, band_index, mode; float lo, hi; } vup_rows[] = {
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 12u, EEPROMCAL_VUP_FM, 0.0005f, 0.0005f },
    { EEPROMCAL_MODEL_PMR171, EEPROMCAL_ANY_VARIANT, 13u, EEPROMCAL_VUP_FM, 0.020f, 0.400f },
};

int eepromcal_vup_factor(uint8_t model, uint8_t variant, uint8_t band_index, uint8_t range, uint8_t mode, uint8_t step,
                         float *f)
{
    if (f == NULL)
        return 0;
    const uint8_t s = eepromcal_hfp_step(step, range), sdiv = eepromcal_hfp_sdiv(range);
    if (s == 0u || sdiv == 0u)
        return 0;                       /* fix-333: a range not 0 or 1, as the HF rule */
    for (size_t i = 0; i < sizeof vup_rows / sizeof vup_rows[0]; i++) {
        if (vup_rows[i].model != model || vup_rows[i].band_index != band_index || vup_rows[i].mode != mode
                || (vup_rows[i].variant != EEPROMCAL_ANY_VARIANT && vup_rows[i].variant != variant))
            continue;
        const float lo = vup_rows[i].lo, hi = vup_rows[i].hi;
        float v = lo + (hi - lo) * (float)(s - 1u) / (float)(EEPROMCAL_POWER_STEPS - 1u);
        /* fix-333: never above the stock's rule as inferred from those reads, hi x S / sdiv with S = s x sdiv / 25 rounded
         * down, 1 at least; that ceiling never below lo */
        const unsigned st = (unsigned)s * sdiv / EEPROMCAL_POWER_STEPS;
        float rule = hi * (float)(st < 1u ? 1u : st) / (float)sdiv;
        if (rule < lo)
            rule = lo;
        if (v > rule)
            v = rule;
        if (v > hi)
            v = hi;
        if (v < lo)
            v = lo;
        *f = v > EEPROMCAL_HFP_CAP ? EEPROMCAL_HFP_CAP : v;
        return 1;
    }
    return 0;
}

eepromcal_status_t eepromcal_volt_dbm(const uint8_t *img, size_t len, uint16_t *volt, int16_t *dbm)
{
    if (!img || !volt || !dbm)
        return EEPROMCAL_BADARG;
    if (len < 2u * 379u + 2u)
        return EEPROMCAL_SHORT;
    const uint16_t v = (uint16_t)(img[2u * 178u] << 8 | img[2u * 178u + 1u]);
    const int16_t d = (int16_t)(uint16_t)(img[2u * 379u] << 8 | img[2u * 379u + 1u]);
    if (v > 200u || d < -100 || d > 100)
        return EEPROMCAL_OUT_OF_RANGE;
    *volt = v;
    *dbm = d;
    return EEPROMCAL_OK;
}
