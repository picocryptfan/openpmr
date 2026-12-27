/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the unit's calibration, read once from the stock's serial
 * EEPROM (7-bit 0x54 on the soft I2C bus) and checked before it is used. Portable C11.
 *
 * The stock keeps UHSDR's config store on that chip: byte 0 the chip type, byte 1
 * the "in use" signature (0x00), then setting id n as a big-endian u16 at byte 2n,
 * ids 1-588, 0x49A bytes in all (docs/reports/eeprom-import.md). This module only
 * reads: every bus call is softi2c_write_read with two address bytes, which the bus
 * always follows with a repeated start, never a stop, so no write cycle can start.
 */
#ifndef EEPROMCAL_H
#define EEPROMCAL_H
#include <stddef.h>
#include <stdint.h>
#include "softi2c.h"

#define EEPROMCAL_ADDR7     0x54u
#define EEPROMCAL_STOCK_IDS 588u
#define EEPROMCAL_IMAGE_LEN (2u * EEPROMCAL_STOCK_IDS + 2u) /* 0x49A, the stock's cache */
#define EEPROMCAL_IN_USE    0x00u                          /* byte 1 of a chip in use */
#define EEPROMCAL_COUNT     73u                            /* ids in eepromcal_table */

typedef enum {
    EEPROMCAL_OK = 0,
    EEPROMCAL_SHORT,      /* fewer than EEPROMCAL_IMAGE_LEN bytes: nothing imported */
    EEPROMCAL_BAD_TYPE,   /* byte 0 is not a chip type the stock runs from */
    EEPROMCAL_NOT_IN_USE, /* byte 1 is not 0x00: the stock never filled the chip */
    EEPROMCAL_BADARG,
    EEPROMCAL_OUT_OF_RANGE /* a blank type byte and a value outside its range: nothing imported */
} eepromcal_status_t;

typedef enum { EEPROMCAL_U8, EEPROMCAL_U16, EEPROMCAL_S16 } eepromcal_kind_t;

typedef struct {
    uint16_t stock_id; /* the id in the stock's image */
    uint8_t kind;      /* how the u16 is read: unsigned, or signed 16-bit */
    int32_t min, max;  /* the stock's range for it (upstream UHSDR's, PA bias 0-70) */
} eepromcal_desc_t;

typedef struct {
    uint16_t id;  /* UHSDR's id to store it under (power ids mapped by band) */
    uint16_t raw; /* the value as stored, valid only when ok */
    uint8_t ok;   /* 0: missing or out of range, UHSDR's default stays (flagged) */
} eepromcal_value_t;

extern const eepromcal_desc_t eepromcal_table[EEPROMCAL_COUNT];

/* Reads len bytes from EEPROM address 0 in chunks of SOFTI2C_MAX_LEN, each a
 * write-then-read with a two-byte address. Returns the bytes read before the
 * first failed chunk (len when all were read; 0 for a bad argument). */
size_t eepromcal_read(const softi2c_bus_t *bus, uint8_t *img, size_t len);

/* The signature: len, the type byte (13 or 15-19, the types the stock's table
 * marks usable) and the in-use byte. */
eepromcal_status_t eepromcal_check(const uint8_t *img, size_t len);

/* ---- A blank type byte ----
 * Byte 0 can read 0xFF (blank) with byte 1 in use (0x00): the stock works the type out
 * itself and keeps it only in RAM (7 Dec 2026, on a PMR-171). The type then comes from a
 * table keyed by model id and board variant A; a board it doesn't know keeps the refusal
 * (EEPROMCAL_BAD_TYPE). Nothing is ever written to the chip. */
#define EEPROMCAL_TYPE_BLANK   0xFFu
#define EEPROMCAL_TYPE_UNKNOWN 0u
/* The type for a blank byte 0 on (model, variant), EEPROMCAL_TYPE_UNKNOWN for none. */
uint8_t eepromcal_blank_type(uint8_t model, uint8_t variant);
/* eepromcal_check, with a blank type byte taken from eepromcal_blank_type. *type (may be
 * NULL) gets the type used: byte 0, or the table's for a blank one. */
eepromcal_status_t eepromcal_check_board(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                         uint8_t *type);

/* ---- The stock's saved model (setting 63, docs/hardware-reference.md) ----
 * The model identity the stock presents (0 Q900 ... 6 PMR-171 ... 7 MX-1000, enum
 * cat_model), a big-endian u16 at byte 126 of the store. Its menu and CAT 0x67 change
 * it, so it proves nothing about the board: ours only uses it to refuse TX. */
#define EEPROMCAL_ID_MODEL       63u
#define EEPROMCAL_MODEL_READ_LEN (2u * EEPROMCAL_ID_MODEL + 2u) /* 128: bytes 0-127 hold it */
#define EEPROMCAL_MODEL_COUNT    8u
#define EEPROMCAL_MODEL_NONE     0xFFu /* not readable */
/* From the first len bytes of the store (len >= EEPROMCAL_MODEL_READ_LEN): the saved
 * model 0-7, or EEPROMCAL_MODEL_NONE for a failed or short read (len too small), a
 * bad header (the type or in-use byte eepromcal_check refuses) or a value above 7. */
uint8_t eepromcal_saved_model(const uint8_t *img, size_t len);
/* Stock mode's read (the serial update to a stock file, serupd.h): eepromcal_saved_model, except that a blank
 * type byte with byte 1 in use passes by eepromcal_check_board's rule, on the board (model, variant) start-up
 * identifies with no saved model: the test unit's ff 00 on a PMR-171 {6, 2}. Any other board: NONE. */
uint8_t eepromcal_saved_model_board(const uint8_t *img, size_t len, uint8_t model, uint8_t variant);

/* UHSDR's id for a stock id: the same id, except that the power ids 97-113 and
 * 115-131 go through the stock's band slots to UHSDR's band order. 0: none. */
uint16_t eepromcal_uhsdr_id(uint16_t stock_id);

/* import-boot: the store's ids for what the import writes besides the table's: the bases of
 * the forward trims, the SWR trims and the TX levels, and the import's mark (ui_configuration.h). */
typedef struct { uint16_t fwd, swr, level, mark; } eepromcal_store_ids_t;
/* 1: the import writes id (a table id as UHSDR's, a trim, a TX level or the mark), else 0. */
int eepromcal_import_id(const eepromcal_store_ids_t *ids, uint16_t id);
/* A settings load: 1 gives id its default. A defaults load (a store without our record, as on
 * the start that imports, or defaults asked for) still reads an id the import writes from the
 * store while the store holds the mark (marked), so RAM holds the unit's calibration and no
 * save writes defaults over it. Every other id: load_default as given. */
int eepromcal_load_default(const eepromcal_store_ids_t *ids, uint16_t id, int load_default, int marked);

/* Fills out[] in table order. Anything but EEPROMCAL_OK imports nothing: every
 * entry has ok 0. *flagged gets the number of entries with ok 0. */
eepromcal_status_t eepromcal_extract(const uint8_t *img, size_t len,
                                     eepromcal_value_t out[EEPROMCAL_COUNT], unsigned *flagged);

/* ---- The per-band trims and TX level (docs/reports/setup-trace-3.md, -4.md) ----
 * Slot k is the stock's band index k (ts+0xab): forward trim ids 499-509 then
 * 527-531 (index 0-15), SWR trim ids 45-55 then 496-498 (index 0-13), TX level,
 * likely a PA bias, ids 547-562 (index 0-15). Ids 563-578 are left out. */
#define EEPROMCAL_FWD_SLOTS  16u
#define EEPROMCAL_SWR_SLOTS  14u
#define EEPROMCAL_BIAS_SLOTS 16u
#define EEPROMCAL_BAND_IDS   (EEPROMCAL_FWD_SLOTS + EEPROMCAL_SWR_SLOTS + EEPROMCAL_BIAS_SLOTS)
#define EEPROMCAL_TRIM_X1    100u /* trims: x1, ours when never imported (the stock's: 40 forward, 100 SWR) */
#define EEPROMCAL_TRIM_MAX   200u
#define EEPROMCAL_BIAS_MAX   100u
#define EEPROMCAL_BIAS_UNSET 101u /* no TX level held (the stock's default is 70) */
#define EEPROMCAL_NO_BAND    17u  /* the stock's index for a frequency in no band */
#define EEPROMCAL_MODEL_PMR171 6u /* model identity (rfp_tune.c, firmware/meters) */
#define EEPROMCAL_ANY_VARIANT  0u

typedef struct {
    uint8_t fwd[EEPROMCAL_FWD_SLOTS];   /* 0-200: forward W x v/100 */
    uint8_t swr[EEPROMCAL_SWR_SLOTS];   /* 0-200: SWR x v/100, lowering only */
    uint8_t bias[EEPROMCAL_BIAS_SLOTS]; /* 0-100, or EEPROMCAL_BIAS_UNSET */
} eepromcal_bands_t;

extern const uint16_t eepromcal_fwd_ids[EEPROMCAL_FWD_SLOTS];
extern const uint16_t eepromcal_swr_ids[EEPROMCAL_SWR_SLOTS];
extern const uint16_t eepromcal_bias_ids[EEPROMCAL_BIAS_SLOTS];

/* tx-vu-2: the meter's coupling factor (reflected power, dB x10 + 100). stock-cpl: the stock keeps
 * one per band index (0-10, 160 m ... 6 m; its meter reads the byte at 0x240185d8 + 0x2c + index),
 * not UHSDR's 8: ids 311, 93, 58, 94, 57, 95, 56, 96, 91, 92, 312 (91 and 92, UHSDR's 2200 m and
 * 630 m, hold its 12 m and 10 m; docs/reports/stock-cpl.md). The table ends at 60 MHz. */
#define EEPROMCAL_CPL_BANDS 11u
#define EEPROMCAL_CPL_NONE  0xFFu
extern const uint16_t eepromcal_cpl_ids[EEPROMCAL_CPL_BANDS];
/* The coupling band for freq_hz: the stock's HF band index 0-10, the nearest band between bands,
 * EEPROMCAL_CPL_NONE from 60 MHz. */
uint8_t eepromcal_cpl_band(uint32_t freq_hz);
/* The stock's range for a factor (each a u16 in the image). */
#define EEPROMCAL_CPL_MIN 1u
#define EEPROMCAL_CPL_MAX 250u
/* 1 and *raw when the chip's image passes eepromcal_check_board and holds the band's factor in the stock's
 * range; 0 otherwise. A key-up where the band's factor isn't the unit's own is refused (TXR_PWR_CAL_UNKNOWN). */
int eepromcal_cpl_held(const uint8_t *img, size_t len, uint8_t model, uint8_t variant, uint8_t cpl_band, uint8_t *raw);
/* The factors the meter may take: UHSDR's own range (SWR_COUPLING_MIN/MAX); below 50 the meter
 * would read reflected power low and loosen the SWR trip. */
#define EEPROMCAL_CPL_USE_MIN 50u
#define EEPROMCAL_CPL_USE_MAX 150u
/* The meter's coupling factor for a key-up at tx_hz, the TX dial: calc[] of the band refusal 59
 * checks (eepromcal_cpl_band of the same frequency), dflt from 60 MHz. */
uint8_t eepromcal_cpl_factor(uint32_t tx_hz, const uint8_t calc[EEPROMCAL_CPL_BANDS], uint8_t dflt);
/* Each band whose factor the image holds in 50-150: its bit in the result and its factor in calc[band];
 * every other band's calc[] is left as it was and its bit clear. */
uint16_t eepromcal_cpl_take(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                            uint8_t calc[EEPROMCAL_CPL_BANDS]);
/* The trims and TX levels for the start-up's TX load, with eepromcal_import's checks but one: on a chip with a
 * blank type byte a coupling factor out of range doesn't refuse the load (its own band is refused, 59). */
eepromcal_status_t eepromcal_tx_levels(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                       eepromcal_bands_t *bands);
/* Every slot at its default: trims x1, no TX level. */
void eepromcal_bands_default(eepromcal_bands_t *b);
/* Fills *out from a checked image; a value outside its range keeps the default
 * and counts in *flagged. A failed check gives all defaults, all 46 flagged. */
eepromcal_status_t eepromcal_extract_bands(const uint8_t *img, size_t len,
                                           eepromcal_bands_t *out, unsigned *flagged);

/* The stock's band lists, picked by its region setting. AIR is not traced. */
typedef enum { EEPROMCAL_PLAN_ALL, EEPROMCAL_PLAN_ITU1, EEPROMCAL_PLAN_ITU2, EEPROMCAL_PLAN_ITU3,
               EEPROMCAL_PLAN_COUNT } eepromcal_plan_t;
/* The stock's band index for freq_hz on (model, variant): the first band with
 * start <= f <= end, from index 0. EEPROMCAL_NO_BAND for none, an unknown model
 * (TBR-119, Q900: not traced) or plan. */
uint8_t eepromcal_band_index(uint8_t model, uint8_t variant, uint8_t plan, uint32_t freq_hz);
/* The band index the key-up's TX values come from (the drive's level and trim, the HF power row,
 * the move check): the band freq_hz is in; below 60 MHz in no band, the nearest band of the plan
 * (by its edge; the lower one on a tie), and *other (when not NULL) the band on the other side,
 * else EEPROMCAL_NO_BAND. From 60 MHz, eepromcal_band_index's, but for 70-70.5 MHz on ITU 1: the ALL list's
 * slot, *other the ITU 2 list's (band-4m). */
uint8_t eepromcal_band_index_tx(uint8_t model, uint8_t variant, uint8_t plan, uint32_t freq_hz, uint8_t *other);
/* The band's trims; EEPROMCAL_TRIM_X1 for an index with no slot (17 too). */
uint16_t eepromcal_fwd_trim(const eepromcal_bands_t *b, uint8_t band_index);
uint16_t eepromcal_swr_trim(const eepromcal_bands_t *b, uint8_t band_index);
/* tx-vu-4: the meter's forward trims at freq_hz for the trips: *drive the band the drive comes from
 * (eepromcal_band_index_tx), *other the band on the other side between bands (its trim; x1 for a band
 * with no slot, 630 m), else *drive. The meter works out both, and each trip takes the more cautious. */
void eepromcal_fwd_trims_tx(uint8_t model, uint8_t variant, uint8_t plan, const eepromcal_bands_t *b,
                            uint32_t freq_hz, uint16_t *drive, uint16_t *other);
/* The stock's trimmed SWR: swr x trim/100 taken only when smaller, and above
 * SWR 8 only on index 0-1; never below 1. An SWR under 1 or NaN comes back as is. */
float eepromcal_swr_trimmed(float swr, uint16_t trim, uint8_t band_index);
/* The TX level for the band, for the job that drives TX: DAC1 channel 2 on the
 * V/UHF group (index 11-15 on ALL, 12-13 on ITU 1-3), channel 1 on HF, value
 * 2 x level capped at 250. 0 (nothing to set): unknown model, no slot, unset. */
int eepromcal_bias_dac(uint8_t model, uint8_t variant, uint8_t plan, const eepromcal_bands_t *b,
                       uint8_t band_index, uint8_t *channel, uint8_t *value);

/* The import's extraction: eepromcal_extract and eepromcal_extract_bands after
 * eepromcal_check_board. With a blank type byte nothing vouches for the data, so every
 * value (the 73 ids and the 46 band ids) must be in its range: the first one out gives
 * EEPROMCAL_OUT_OF_RANGE, *bad_id its stock id, and nothing imported (every ok 0, the
 * bands at their defaults, all flagged). A typed chip keeps the per-id rule. *bad_id is
 * 0 otherwise. */
eepromcal_status_t eepromcal_import(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                    eepromcal_value_t out[EEPROMCAL_COUNT], eepromcal_bands_t *bands,
                                    unsigned *flagged, uint16_t *bad_id);

/* ---- The HF drive's inputs (docs/reports/tx-cal.md) ----
 * Where the stock loads them at every start-up, per model (the PMR-171's ids; other models
 * not traced, ok 0): the power range ts+0x128 id 12 (0-2); ts+0x23 from id 479 with range 0
 * and id 478 with range 1 (0x080548fe-0x08054926, after the store's load); the power table
 * ts+0x16d + i (range 0) ids 131 then 115-130, ts+0x17f + i (range 1) ids 113 then 97-112,
 * each 0-220 (the descriptors at 0x080e6464). ok 0 for a range of 2 (ts+0x23 not loaded) or
 * any id outside the stock's range. Read only. */
#define EEPROMCAL_TX_SLOTS 17u   /* power-table entries: band index 0-16 */
typedef struct {
    uint8_t ok;                        /* 1: every field below loaded, in its range */
    uint8_t range;                     /* 0 or 1 */
    uint8_t hf_power;                  /* ts+0x23 */
    uint8_t trim[EEPROMCAL_TX_SLOTS];  /* the range's power table, by band index */
    uint8_t vu_ok;                     /* 1: vu_power loaded (tx-cal-2); 0 leaves the rest as it is */
    uint8_t vu_power;                  /* ts+0x27, VHF/UHF: id 59 (33-38) */
} eepromcal_txcal_t;
/* After eepromcal_check_board: its status (*out ok 0 unless EEPROMCAL_OK), EEPROMCAL_BADARG for no out. */
eepromcal_status_t eepromcal_extract_txcal(const uint8_t *img, size_t len, uint8_t model, uint8_t variant,
                                           eepromcal_txcal_t *out);

/* ---- The HF power factor (docs/reports/tx-hfpower.md, docs/reports/hf-power.md) ----
 * The stock (0x08045978, its HF branch 0x08045cd6) sets UHSDR's tx_power_factor from the band
 * index i and the power step S (saved 0-20 with range 0, id 585; 0-5 with range 1, id 584; the
 * range, id 12, allows 0-2: on A 2 range 2 gives the stock no drive, ours refuses), by variant A (ts+0x5cf,
 * which our rfp_board a reads from the same pins as the same numbers):
 *   A 0-2:      f = row[i] / 100 x 0.55, and on A 2 also x S / 20 (range 0) or S / 10 (range 1);
 *   A 3 and up: f = B[i][max(S - 1, 0)] / 100 x 0.55;
 * (ours, variant-drive: A 0 and 1 also x step / 25 as A 2, never above the stock's drive; the rule
 * per model and variant is the table hfp_rows in eepromcal.c)
 * then f = min(f, 0.55). row: the u16 at 0x24017014 + 0x286 + 2i, store ids 510-520, 524, none,
 * none, 525, 526, none (the descriptors at 0x080e6464: 0-250; defaults 50 for 510-519, 100 for
 * 520, 524, 525 and 526; ours uses no default, a value not loaded refuses). B: the byte at 0x154 + 20i + k of
 * the 0x2a8-byte block the stock reads from chip address 0x1000 (0x0804a394). Read only. */
/* tx-carrier-2: the BK4819's reference calibration c, 0.1 ppm (stock id 546, its descriptor at
 * 0x080e6464 + 24 x 19: ts+0x5dc, Int32_16, -1499..1499, the calibration flag; 0x0805f580 reads
 * it). EEPROMCAL_OK and *c in range; EEPROMCAL_OUT_OF_RANGE outside it or 0xFFFF (never
 * written); EEPROMCAL_SHORT for a short image. Nothing else read. */
#define EEPROMCAL_BK_CAL_ID   546u
#define EEPROMCAL_BK_CAL_MAX  1499
eepromcal_status_t eepromcal_bk_cal(const uint8_t *img, size_t len, int32_t *c);
/* txif-import: the TX IF, settings +0x4c, in Hz. Not a descriptor row: the stock's load (0x0804a370) reads it
 * with 0x08049a4e as id 74 (high 16 bits) and id 73 (low 16 bits). Valid: the stock's menu clamp. raw gets the
 * value as read (any status but BADARG and SHORT); hz only when OK. Out of range or 0xFFFFFFFF (never written):
 * EEPROMCAL_OUT_OF_RANGE, and every key-up that uses the IF is refused (never the stock's 45 MHz default). */
#define EEPROMCAL_TX_IF_ID_LO 73u
#define EEPROMCAL_TX_IF_ID_HI 74u
#define EEPROMCAL_TX_IF_MIN   45000000u
#define EEPROMCAL_TX_IF_MAX   200000000u
eepromcal_status_t eepromcal_tx_if(const uint8_t *img, size_t len, uint32_t *raw, uint32_t *hz);
/* txc-fm-digi: the BK4819 PA level by band for FM from 28 MHz, store +0x2a8 + k (setup-trace: slot k 0-2 ids
 * 521-523, 3-15 ids 532-544; 0-7, default 7), read by 0x0805f2e8 at 0x0804591c's band index. lvl[k]: 0-7, or
 * EEPROMCAL_FM_PA_UNSET above 7 (0xFFFF: never written). BADARG and SHORT as eepromcal_tx_if (every slot
 * unset), else EEPROMCAL_OK. Read only. */
#define EEPROMCAL_FM_PA_SLOTS 16u
#define EEPROMCAL_FM_PA_MAX   7u
#define EEPROMCAL_FM_PA_UNSET 0xFFu
extern const uint16_t eepromcal_fm_pa_ids[EEPROMCAL_FM_PA_SLOTS];
eepromcal_status_t eepromcal_fm_pa_levels(const uint8_t *img, size_t len, uint8_t lvl[EEPROMCAL_FM_PA_SLOTS]);
#define EEPROMCAL_HFP_SLOTS   17u     /* band index 0-16 */
#define EEPROMCAL_HFP_STEPS   20u     /* B's k: 0-19 */
#define EEPROMCAL_HFP_ROW_MAX 250u    /* the descriptors' range */
#define EEPROMCAL_HFP_B_MAX   100u    /* ours: more would ask past the cap; a blank chip reads 0xFF */
#define EEPROMCAL_HFP_UNSET   0xFFFFu /* a row slot with no id, or out of range */
#define EEPROMCAL_BLOCK_ADDR  0x1000u
#define EEPROMCAL_BLOCK_LEN   0x2A8u
#define EEPROMCAL_BLOCK_B     0x154u
#define EEPROMCAL_HFP_CAP     0.55f
typedef struct {
    uint8_t  row_ok;                    /* 1: the row read on a traced model */
    uint8_t  b_ok;                      /* 1: B read whole on a traced model, every entry 0-100 */
    uint16_t row[EEPROMCAL_HFP_SLOTS];  /* 0-250, or EEPROMCAL_HFP_UNSET */
    uint8_t  b[EEPROMCAL_HFP_SLOTS][EEPROMCAL_HFP_STEPS];
} eepromcal_hfp_t;
/* The row's store ids by band index, 0 for none (the PMR-171's; other models not traced). */
extern const uint16_t eepromcal_hfp_row_ids[EEPROMCAL_HFP_SLOTS];
/* eepromcal_read from chip address addr: the bytes read (addr + len at most 0x10000). */
size_t eepromcal_read_at(const softi2c_bus_t *bus, uint16_t addr, uint8_t *buf, size_t len);
/* The row from a checked image (eepromcal_check_board), B from the block read at
 * EEPROMCAL_BLOCK_ADDR (blk_len EEPROMCAL_BLOCK_LEN or it's not loaded). A model not traced
 * loads neither. Returns the board check's status; *out all unset unless EEPROMCAL_OK. */
eepromcal_status_t eepromcal_extract_hfp(const uint8_t *img, size_t len, const uint8_t *blk, size_t blk_len,
                                         uint8_t model, uint8_t variant, eepromcal_hfp_t *out);
/* The stock's top saved step for the power range, its descriptors' own (S0, id 585: 0-20;
 * S1, id 584: 0-5): 20 for 0, 5 for 1, 0 for any other (range 2 is refused). */
uint8_t eepromcal_hfp_smax(uint8_t range);
/* Whether the stock's HF rule decides the drive. hf: the TX frequency is on the HF path of the
 * row in use (the board's model when known, else the TX switch's row model). 1: the board is
 * known and the PMR-171, take eepromcal_hfp_factor; -1 (TX values not known, refuse): the board
 * isn't known and the TX row's model is the PMR-171, never UHSDR's factor; 0: not this path
 * (other models, VHF/UHF), UHSDR's factor. */
int eepromcal_hfp_path(int board_known, uint8_t board_model, uint8_t row_model, int hf);
/* The stock's divisor of S for the range: 20 for 0, 10 for 1, 0 for any other. */
uint8_t eepromcal_hfp_sdiv(uint8_t range);
/* power-steps-3: on the PMR-171 family the power setting is a step 1-25 (25 the most, the stock's
 * top drive), never watts (the owner, 9 Dec 2026: "Do one to 25"). */
#define EEPROMCAL_POWER_STEPS 25u
/* steps-30 (the owner, 21 Dec 2026): the steps a user picks, 1-30; above EEPROMCAL_POWER_STEPS (the stock's top)
 * only where the variant's rule goes on (eepromcal_hfp_top), else held at 25 */
#define EEPROMCAL_STEPS_TOP 30u
/* steps-30-fix (L2, L3): the power steps by the model id and board variant A, as the receive filters are.
 * stock: the stock's top drive (a step above it is drawn red); top: the highest step that raises the drive
 * above the step below it, where the step picker stops. The store keeps every step as level
 * EEPROMCAL_STEPS_TOP - step on every row (TXPR_POWER_STEPS, PMR171_POWER_STEPS), so no row's top is above
 * EEPROMCAL_STEPS_TOP and a store moves between boards unchanged. */
typedef struct { uint8_t model, variant, stock, top; } eepromcal_steps_t;
/* The row for the model and variant (a row's variant EEPROMCAL_ANY_VARIANT takes any); never NULL: a model
 * with no row gets the family's, stock and top at EEPROMCAL_POWER_STEPS. */
const eepromcal_steps_t *eepromcal_steps(uint8_t model, uint8_t variant);
/* The step picker's top: the row's top, its stock top in FM (the FM drive ends at 25 on every variant:
 * txcarrier's fmpl_step_held). */
uint8_t eepromcal_step_top(uint8_t model, uint8_t variant, int fm);
/* steps-30: the highest step the range takes on variant A. A 2's rule (row / 100 x 0.55 x step / 25, capped
 * at 0.55) goes on to 30; A 0 and 1 have the same rule since variant-drive and end at 25, the stock's drive, and A 3 and up B's columns, which end at the
 * stock's top S: 25 there. 0 for a range not 0 or 1. */
uint8_t eepromcal_hfp_top(uint8_t model, uint8_t range, uint8_t variant);   /* steps-30-fix: the steps table's top */
/* steps-30: the step in effect, as eepromcal_hfp_step but held to eepromcal_hfp_top */
uint8_t eepromcal_hfp_step_v(uint8_t step, uint8_t model, uint8_t range, uint8_t variant);
/* steps-30-fix-3 (#214 review point 1): the step the drive uses, eepromcal_hfp_step_v also held to
 * eepromcal_step_top(model, variant, fm), so FM at a kept step above FM's top drives at that top; 0 as
 * eepromcal_hfp_step_v. The step saved is not changed. */
uint8_t eepromcal_step_in_effect(uint8_t step, uint8_t model, uint8_t range, uint8_t variant, int fm);
/* The highest step the range takes: 25 for 0 and 1, 0 for any other. range-1-hold (issue #15): the
 * stock's range 1 runs S1 to 10 of /10 (CAT 0x28 at 0x08058416 clamps d0 / 10 to 0-10), so S1 10 gives
 * row x 0.55, as S0 20 on range 0: on variants 0-2 step 25 is that top on both ranges. On variant 3
 * and up the drive is B's column S (eepromcal_hfp_factor), so step 25 gives B[i][9] on range 1
 * (S1 10) and B[i][19] on range 0 (S0 20), each range's own top, not the same drive. */
uint8_t eepromcal_hfp_stepmax(uint8_t range);
/* power-steps-3: 1 when the model's power is a step 1-25, 0 for UHSDR's five watt levels; by the
 * model id 0-7, EEPROMCAL_MODEL_NONE (not read) as the family's. Every model this firmware is built
 * for (the PMR-171 family) takes steps; the table lets a model opt out. */
int     eepromcal_power_steps(uint8_t model);
/* The step in effect: the step kept within 1 and eepromcal_hfp_stepmax(range); 0 for a range not
 * 0 or 1. */
uint8_t eepromcal_hfp_step(uint8_t step, uint8_t range);
/* 1 and *f from the rule above with s our step 1-25 (A 0-2: row / 100 x 0.55 x step / 25, the step
 * first held to eepromcal_hfp_stepmax; A 3 and up: B at the stock's S = step x sdiv / 25 rounded
 * down, 1 at least); 0 (TX values not known) for a model not traced, a range not 0 or 1, a step 0
 * or past 25, a band index with no slot, or the slot's value not loaded. The factor is then
 * scaled by eepromcal_drive_cap (cap-80m). */
/* tx-vu-4: the power factor after a move while keyed: never above what a key-up at the new frequency
 * gets. ret and at_new are the HF rule's answer there (1 with its factor, -1 not known: 0, no drive;
 * 0 not that rule: keyed as it is); the lower of keyed and at_new, never raised. */
float eepromcal_hfp_move(float keyed, int ret, float at_new);
int eepromcal_hfp_factor(uint8_t model, uint8_t variant, const eepromcal_hfp_t *t, uint8_t band_index,
                         uint8_t range, uint8_t s, float *f);
/* cap-80m: the per-band drive cap, keyed by the model id and board variant as the filters' tables are:
 * eepromcal_hfp_factor's answer, after its 0.55 ceiling, times this scale, on every mode and step. 1 (no
 * cap) for every band, model and variant not in the table; never above 1 and never below 0, so the cap
 * can only lower the drive. The PMR-171's one entry: band index 1, the 80 m slot of every plan (in the
 * ALL plan that slot runs 3.5-5.3515 MHz), sized for the strongest mode: sqrt(20 / 27) x 0.875 / 1.037.
 * Step 25 gave 27 W on 80 m FM (docs/reports/power-run-16dec.md); SSB, the digital modes and TUNE peak
 * at 1.037 against FM's 0.875 at the ALC knee (docs/reports/tx-power-b.md, +1.48 dB), so about 20 W
 * there and about 14 W on FM, taking power as the square of the drive (an assumption, not measured: the
 * radio rows in docs/reports/cap-80m.md check it). Held until photos show this unit's HF finals (the
 * owner, 16 Dec 2026; docs/reports/pa-safety.md). */
#define EEPROMCAL_BI_80M      1u
#define EEPROMCAL_CAP_80M     0.7262f   /* sqrt(20 / 27) x 0.875 / 1.037 = 0.72621 (fix-cap-80m) */
float eepromcal_drive_cap(uint8_t model, uint8_t variant, uint8_t band_index);
/* vu-pra: the V/UHF drive at our power step 1-25 (0 taken as 1): the stock's I/Q factor ts+0x44 as keyed on one unit
 * (docs/reports/vuhf-stock-readings.md), its lowest read at step 1, its highest at step 25, straight between: step 1 never
 * above the stock's lowest read drive, no step above its highest.  fix-333: no step above the stock's rule as inferred
 * from those reads (the highest read x S / sdiv, S as eepromcal_hfp_factor's table B; the lowest read at least), and only in
 * the mode the row was read in (mode: EEPROMCAL_VUP_FM for an FM key-up, else EEPROMCAL_VUP_OTHER).  1 with *f; 0 for
 * a model, variant, band index or mode with no row, or a range not 0 or 1 (no drive). */
#define EEPROMCAL_VUP_OTHER 0u
#define EEPROMCAL_VUP_FM    1u
int eepromcal_vup_factor(uint8_t model, uint8_t variant, uint8_t band_index, uint8_t range, uint8_t mode, uint8_t step,
                         float *f);

#endif
