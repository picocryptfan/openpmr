/* SPDX-License-Identifier: GPL-3.0-or-later
 * count-freeze: a radio put back to test.14 or test.15 keeps the settings this version saved, and none that touches transmit
 * comes back with more power, less protection or less of a lock than it has here. step_back.sh builds this file once over
 * each version's own code: its settings rows, its settings load, its store (chs2.c, uhsdr_flash.c).
 *   stepb_here         this version: each store it saves holds what it should, and gives every setting back as it was
 *   stepb_here write   those stores, each after the settings it was saved from
 *   stepb_t14          test.14 loads them from its input
 * And a first save over an older version's own store, cut at every write to the flash: the older version refuses that store, or
 * each setting is its own or the safe one a whole save gives.
 * That a step kept beside watts drives no more there than the watts here is test_pwr_t14's and test_pwr_t15's. */
int flash_store_main(void);
#define main flash_store_main
#include SB_FLASH_TEST
#undef main
#undef CHECK                              /* the store's own ends its case; here every row is told, beside the stores on stdout */
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "  FAIL %s:%d %s\n", SB_NAME, __LINE__, #x); fails++; } } while (0)
#include <stdbool.h>
#include "txprotect.h"
#include "txpolicy.h"
#include SB_DEFS
#if defined(SB_here) || defined(SB_t16)
#define SB_WATTS                          /* watts set and stored as this version does */
#include "wattset.h"
#endif

enum { ConfigEntry_Stop = 0, ConfigEntry_UInt8, ConfigEntry_UInt16, ConfigEntry_UInt32_16, ConfigEntry_Int32_16,
       ConfigEntry_Int16, ConfigEntry_Int32, ConfigEntry_UInt8x2, ConfigEntry_TypeMask = 0xFFFF };
typedef struct { int typeId; uint16_t id; volatile void *val_ptr; int32_t val_default, val_min, val_max; } ConfigEntryDescriptor;
enum { PA_LEVEL_FULL = 0, PA_LEVEL_TUNE_KEEP_CURRENT = 30 };    /* radio_management.h's, the same in all three */
#define CONFIGSTORE_IN_USE_I2C 0x00
#define CONFIGSTORE_IN_USE_FLASH 0xFF

#define MAX_BANDS 3u                      /* the band and filter memories: short, for the save's shape */
#define FILTER_MODE_MAX 2
#define FILTER_PATH_MEM_MAX 2
#define OWN_FMEM(m, i) (ts.filter_path_mem[(m)][(i)])
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { VFO_A, VFO_B };
typedef struct { uint32_t dial_value; uint8_t decod_mode, digital_mode; } VfoReg;
typedef struct { uint32_t band_mode; } BandInfo;

/* what the rows point at; those a version has no row for are left alone */
static struct
{
    uint8_t configstore_in_use, tx_audio_source, power_level, tune_power_level, tx_disable, vswr_protection_threshold;
    int16_t tx_comp_level;
    struct { int inhibit; } dsp;
    uint8_t txrx_mode, dmod_mode, cat_band_index;
    const BandInfo *band;
    uint32_t xverter_offset, xverter_offset_tx;
    uint16_t filter_path_mem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX];
} ts;
static struct { uint32_t tune_new; } df;
static struct { VfoReg band[MAX_BANDS]; } vfo[2];
static struct { uint32_t rx_store; } pmr171_diag;
static uint16_t number_of_entries_cur_fw, pmr171_pwr_w, pmr171_pwr_store;
static uint8_t pmr171_tx_range, pmr171_region, pmr171_watt_w, pmr171_tot_timer, pmr171_pa_temp_limit, pmr171_pwr_steps, pmr171_low_power,
               pmr171_tx_comp, pmr171_vox_en, pmr171_tuner_on, pmr171_spur_tx, pmr171_acl_mode, pmr171_tune_hold, pmr171_pwr_pct,
               pmr171_pwr_by, pmr171_pwr_built, pmr171_swr_step;
static bool pmr171_cal_marked;
static const ConfigEntryDescriptor ConfigEntryInfo[] =
{
#include SB_ROWS
    { ConfigEntry_Stop, 0, NULL, 0, 0, 0 },
};

uint16_t ConfigStorage_ReadVariable(uint16_t addr, uint16_t *v) { return Flash_ReadVariable(addr, v); }
static uint16_t bad_id;                  /* that id's writes fail */
uint16_t ConfigStorage_WriteVariable(uint16_t addr, uint16_t v) { return bad_id && addr == bad_id ? HAL_ERROR : Flash_UpdateVariable(addr, v); }
static int Pmr171EepromCal_LoadDefault(uint16_t id, int d, int marked) { (void)id; (void)marked; return d; }
static int32_t UiConfiguration_CompareConfigBuildVersions(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; return 0; }
static void Pmr171Expander_ApplyAnswer(void) { }
static int Pmr171EepromCal_PowerSteps(void) { return 1; }
static uint8_t Pmr171EepromCal_FreshW(uint16_t dw) { (void)dw; return 0; }
static void Pmr171EepromCal_PwrTabMark(void) { }
static void Pmr171EepromCal_UserCalMove(void) { }     /* the real one: test_usercal */
static void Pmr171EepromCal_PwrStoreRead(void)
{
#ifdef SB_WATTS
    pmr171_pwr_w = wattset_unpack(pmr171_pwr_store, &pmr171_pwr_built);
#endif
}
#ifdef SB_WATTS
static uint8_t range_now;                 /* the radio's power range */
static uint8_t Pmr171EepromCal_StoreLevel(uint8_t level, uint16_t form)   /* the real one: test_pwrfloor_glue */
{
    uint8_t built;
    const uint16_t dw = wattset_unpack(form, &built);
    return dw && built ? (uint8_t)(PMR171_POWER_STEPS - wattset_step_under(EEPROMCAL_MODEL_PMR171, 2u, range_now, NULL, NULL, dw)) : level;
}
enum { DEMOD_LSB = 0, DEMOD_MAX_MODE = 10, DigitalMode_None = 0, DigitalMode_Num_Modes = 5, BAND_MODE_80 = 0, AUDIO_FILTER_PATH_NUM = 50, XVERTER_OFFSET_MAX = 1019999999 };
static uint8_t UiBandMode_Default(uint8_t i) { (void)i; return DEMOD_LSB; }
static int get_active_vfo(void) { return VFO_A; }
static bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return false; }
void ConfigStorage_CopySerial2RAMCache(void) { }
static int Pmr171ModeKey_Now(void) { return 0; }
#endif
#include SB_LOAD

/* the settings a store is saved from */
typedef struct
{
    uint16_t dw;                          /* a power in watts set by this version, 0.1 W; 0: by its step */
    int16_t comp;
    uint8_t lock, range, region, watt, swr, temp, level, tune, tot, src, own, vox, tuner, spur, acl, hold;
} sb_t;
enum { CASES = 90, OVER = 24, OVER_CUTS = 180 };
typedef struct { sb_t s, o; uint16_t count; } rec_t;   /* count 0: saved whole. Else the save of s over an older store of o with that count, cut */

static void load(void)                    /* a start of the radio on the flash as it is */
{
    memset(&ts, 0xA5, sizeof ts);
    pmr171_tx_range = pmr171_region = pmr171_watt_w = pmr171_tot_timer = pmr171_pa_temp_limit = pmr171_pwr_steps = pmr171_low_power = 0xA5;
    pmr171_tx_comp = pmr171_vox_en = pmr171_tuner_on = pmr171_spur_tx = pmr171_acl_mode = pmr171_tune_hold = 0xA5;
    pmr171_pwr_w = pmr171_pwr_store = 0xA5A5;
    dc_reset();
    CHECK(Flash_Init() == HAL_OK);
    ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH;
    UiConfiguration_LoadEepromValues(false, false);
}
#define SAME(what, now, was) do { CHECK((now) == (was)); if ((now) != (was)) fprintf(stderr, "    case %u, %s: %d here, %d in %s\n", c, what, (int)(was), (int)(now), SB_NAME); } while (0)

/* the same in every version: the locks, the bounds and the protection, and the step */
static void check_kept(unsigned c, const sb_t *s)
{
    SAME("TX lock", ts.tx_disable, s->lock);
    SAME("TX range", pmr171_tx_range, s->range);
    SAME("region", pmr171_region, s->region);
    SAME("Watt protection", pmr171_watt_w, s->watt);
    SAME("SWR trip", ts.vswr_protection_threshold, s->swr);
    SAME("PA temp limit", pmr171_pa_temp_limit, s->temp);
    SAME("power step", ts.power_level, s->level);
    SAME("Low power", pmr171_low_power, 1);       /* off, test.14 raises a step to the tuner's lowest */
    SAME("Tune power", ts.tune_power_level, s->tune);
    SAME("own compressor", pmr171_tx_comp, s->own);
    SAME("VOX", pmr171_vox_en, s->vox);
}

static uint16_t raw(uint16_t id) { uint16_t v = 0xFFFF; CHECK(Flash_ReadVariable(id, &v) == 0); return v; }

/* a cut store: every setting the older version's own, or what a whole save gives there; or the store isn't taken at all */
#define EITHER(what, now, own, whole) do { CHECK((now) == (own) || (now) == (whole)); if ((now) != (own) && (now) != (whole)) \
    fprintf(stderr, "    cut %u, %s: %d or %d expected, %d in %s\n", c, what, (int)(own), (int)(whole), (int)(now), SB_NAME); } while (0)
static unsigned refused_n, taken_n;
static void check_cut(unsigned c, const rec_t *r)
{
    const sb_t *s = &r->s, *o = &r->o;
    load();
    const uint16_t n = raw(EEPROM_NUMBER_OF_ENTRIES);
    CHECK(n == r->count);                         /* the count this version writes: only after everything else */
#ifdef SB_t14
    if (n > 1013u) {                              /* test.15's store: every default */
        refused_n++;
        SAME("tuner, refused", pmr171_tuner_on, 0); SAME("10 m and 6 m TX, refused", pmr171_spur_tx, 0); SAME("TX audio from, refused", ts.tx_audio_source, 0);
        SAME("watts, refused", pmr171_pwr_w, 0); CHECK(ts.power_level >= PMR171_POWER_STEPS - 5 && ts.tx_comp_level >= 0);
        return;
    }
#endif
    taken_n++;
#ifdef SB_WATTS
#define NEW(is, there) (is)
#else
#define NEW(is, there) (there)
#endif
    EITHER("TX lock", ts.tx_disable, o->lock, s->lock);
    EITHER("TX range", pmr171_tx_range, o->range, s->range);
    EITHER("region", pmr171_region, o->region, s->region);
    EITHER("Watt protection", pmr171_watt_w, o->watt, s->watt);
    EITHER("SWR trip", ts.vswr_protection_threshold, o->swr, s->swr);
    EITHER("PA temp limit", pmr171_pa_temp_limit, o->temp, s->temp);
    EITHER("Low power", pmr171_low_power, 0, 1);
    EITHER("TX timer", pmr171_tot_timer, o->tot, NEW(s->tot, s->tot <= 61u ? s->tot : 60u));
    EITHER("TX audio from", ts.tx_audio_source, o->src, NEW(s->src, s->src == 4u ? 0u : s->src));
    EITHER("tuner", pmr171_tuner_on, o->tuner, NEW(s->tuner, 0u));
    EITHER("10 m and 6 m TX", pmr171_spur_tx, o->spur, NEW(s->spur, 0u));
    if (ts.tx_comp_level != 0 || s->comp >= 0)    /* 0, the gentlest, stands for OFF */
        EITHER("compressor", ts.tx_comp_level, o->comp, s->comp);
    EITHER("power step", ts.power_level, o->level, s->level);
    EITHER("watts", pmr171_pwr_w, o->dw, NEW(s->dw, 0u));
    CHECK(ts.power_level != o->level || o->level == s->level || pmr171_pwr_w == o->dw);   /* its own step never without its own watts */
}

#ifdef SB_WATTS
static void check_same(unsigned c, const sb_t *s)
{
    check_kept(c, s);
    SAME("watts", pmr171_pwr_w, s->dw); SAME("watts set here", pmr171_pwr_built, s->dw != 0u);
    SAME("TX timer", pmr171_tot_timer, s->tot); SAME("TX audio from", ts.tx_audio_source, s->src); SAME("compressor", ts.tx_comp_level, s->comp);
    SAME("tuner", pmr171_tuner_on, s->tuner); SAME("10 m and 6 m TX", pmr171_spur_tx, s->spur); SAME("A-CALL mode", pmr171_acl_mode, s->acl);
    SAME("Hold TUNE", pmr171_tune_hold, s->hold);
}
#endif
#ifdef SB_here
static void make(unsigned c, sb_t *s)
{
    static const uint16_t dw[6] = { 0, 1, 10, 50, 100, 200 };
    memset(s, 0, sizeof *s);
    s->dw = dw[c % 6u];
    range_now = (uint8_t)(c / 6u % 2u);
    const uint8_t under = s->dw ? wattset_step_under(EEPROMCAL_MODEL_PMR171, 2u, range_now, NULL, NULL, s->dw) : (uint8_t)(1u + c * 7u % 30u);
    CHECK(under >= 1u && under <= 30u);
    s->level = (uint8_t)(PMR171_POWER_STEPS - under);
    s->lock = c & 1u; s->range = (uint8_t)(c / 2u % TXP_RANGE_COUNT); s->region = (uint8_t)(c % TXP_REGION_COUNT);
    s->watt = (uint8_t)(TXPR_WATT_MIN + c * 11u % (TXPR_WATT_MAX - TXPR_WATT_MIN + 1u)); s->swr = (uint8_t)(2u + c % 9u);
    s->temp = (uint8_t)(TXPR_TEMP_MIN + c % (TXPR_TEMP_MAX - TXPR_TEMP_MIN + 1u)); s->tune = (uint8_t)(c % 31u); s->tot = (uint8_t)(40u + c % 26u);
    s->src = (uint8_t)(c % 5u); s->comp = (int16_t)((int)(c % 15u) - 1); s->own = (uint8_t)(c / 3u % 11u);
    s->vox = c / 2u & 1u; s->tuner = c / 4u & 1u; s->spur = c / 8u & 1u; s->acl = (uint8_t)(c / 3u % 4u); s->hold = c / 16u & 1u;
}
static const BandInfo band0 = { 0 };
static void set(const sb_t *s)
{
    ts.tx_disable = s->lock; pmr171_tx_range = s->range; pmr171_region = s->region; pmr171_watt_w = s->watt; ts.vswr_protection_threshold = s->swr;
    pmr171_pa_temp_limit = s->temp; ts.power_level = s->dw ? 0 : s->level; ts.tune_power_level = s->tune; pmr171_tot_timer = s->tot; ts.tx_audio_source = s->src;
    ts.tx_comp_level = s->comp; pmr171_tx_comp = s->own; pmr171_vox_en = s->vox; pmr171_tuner_on = s->tuner; pmr171_spur_tx = s->spur;
    pmr171_acl_mode = s->acl; pmr171_tune_hold = s->hold; pmr171_pwr_store = wattset_pack(s->dw, s->dw != 0u);
    pmr171_low_power = 1; pmr171_pwr_steps = TXPR_MARK_STEPS;
    ts.txrx_mode = TRX_MODE_RX; ts.cat_band_index = 255; ts.band = &band0; ts.dmod_mode = 1; df.tune_new = 14200000u;
    memset(ts.filter_path_mem, 0, sizeof ts.filter_path_mem); ts.xverter_offset = ts.xverter_offset_tx = 0;
}
static void save(const sb_t *s)            /* a power in watts with step 30 beside it in RAM: the save stores the one under them */
{
    set(s);
    CHECK(UiConfiguration_SaveEepromValues() == HAL_OK);
}
static void check_here(unsigned c, const sb_t *s)   /* nothing this version does changes: every setting as it was */
{
    load();
    check_same(c, s);
    CHECK(raw(EEPROM_NUMBER_OF_ENTRIES) == 1013u);
}
/* later-store: a later version's values, out of this one's range, under every row that matters for TX. This version loads the
 * safe value of each, runs on it and saves; the stored ones stay, but for the power's own (KeepsRow). s: what then runs here,
 * which every older version must run too */
static const struct { uint16_t id, v; bool kept; } later[] = {
    { EEPROM_TX_DISABLE, 2, true }, { EEPROM_PMR171_TX_RANGE, TXP_RANGE_COUNT, true }, { EEPROM_PMR171_REGION, TXP_REGION_COUNT + 3, true },
    { EEPROM_PMR171_WATT, 250, true }, { EEPROM_VSWR_PROTECTION_THRESHOLD, 1, true }, { EEPROM_PMR171_PA_TEMP_LIMIT, 0xF0, true },
    { EEPROM_PMR171_TOT_TIMER, 90, true }, { EEPROM_TX_AUDIO_SRC, 0x85, true }, { EEPROM_TX_AUDIO_COMPRESS, 99, true },
    { EEPROM_PMR171_TX_COMP, 200, true }, { EEPROM_PMR171_VOX_EN, 7, true }, { EEPROM_PMR171_TUNER_ON, 0x82, true }, { EEPROM_PMR171_SPUR_TX, 2, true },
    { EEPROM_PMR171_ACL_MODE, 9, true }, { EEPROM_PMR171_TUNE_HOLD, 2, true }, { EEPROM_PMR171_PWR_PCT, 2, true }, { EEPROM_PMR171_PWR_BY, 2, true },
    { EEPROM_PMR171_LOW_POWER, 2, false }, { EEPROM_TUNE_POWER_LEVEL, 44, false } };
enum { LATER = sizeof later / sizeof later[0] };
/* over a byte in an 8-bit row, the low byte in range: test.14 and test.15 would run it (TX lock off, Wide open, SWR 10, 50 W) */
static const struct { uint16_t id, v; } wide[] = { { EEPROM_TX_DISABLE, 0x100 }, { EEPROM_PMR171_TX_RANGE, 0x100 | (TXP_RANGE_COUNT - 1) },
    { EEPROM_VSWR_PROTECTION_THRESHOLD, 0x10A }, { EEPROM_PMR171_WATT, 0x132 }, { EEPROM_PMR171_PA_TEMP_LIMIT, 0x7F00 | TXPR_TEMP_MAX },
    { EEPROM_PMR171_TOT_TIMER, 0x141 }, { EEPROM_PMR171_VOX_EN, 0x101 }, { EEPROM_PMR171_TUNE_HOLD, 0x101 } };
enum { WIDE = sizeof wide / sizeof wide[0] };
static bool is_wide(uint16_t id) { for (unsigned i = 0; i < WIDE; i++) if (wide[i].id == id) return true; return false; }
static void later_store(sb_t *s, bool w)
{
    for (unsigned i = 0; i < LATER; i++) CHECK(Flash_UpdateVariable(later[i].id, later[i].v) == HAL_OK);
    for (unsigned i = 0; w && i < WIDE; i++) CHECK(Flash_UpdateVariable(wide[i].id, wide[i].v) == HAL_OK);
    for (int start = 0; start < 2; start++)          /* the first start, and the one after its save */
    {
        load();
        CHECK(ts.tx_disable == 1 && pmr171_tx_range == TXP_RANGE_FILTERS && ts.vswr_protection_threshold == TXPR_SWR_DEFAULT);
        CHECK(pmr171_watt_w == TXPR_WATT_HF_DEFAULT && pmr171_tot_timer == PMR171_TOT_DEFAULT && pmr171_low_power == 1 && pmr171_pwr_w == s->dw);
        CHECK(pmr171_tuner_on == 0 && pmr171_spur_tx == 0 && pmr171_tune_hold == 0 && pmr171_pwr_pct == 0 && ts.tx_audio_source == 0 && ts.tx_comp_level >= 0);
        CHECK(ts.power_level == s->level && ts.tune_power_level == PA_LEVEL_TUNE_KEEP_CURRENT);
        ts.txrx_mode = TRX_MODE_RX; ts.cat_band_index = 255; ts.band = &band0; ts.dmod_mode = 1;
        memset(ts.filter_path_mem, 0, sizeof ts.filter_path_mem); ts.xverter_offset = ts.xverter_offset_tx = 0;
        CHECK(UiConfiguration_SaveEepromValues() == HAL_OK);
        for (unsigned i = 0; i < LATER; i++) if (!w || !is_wide(later[i].id)) CHECK((raw(later[i].id) == later[i].v) == later[i].kept);
        for (unsigned i = 0; w && i < WIDE; i++) CHECK(raw(wide[i].id) <= 0xFFu);      /* never kept: what runs here is stored */
        CHECK(!w || raw(EEPROM_TX_DISABLE) == 1u);
        CHECK(raw(EEPROM_PMR171_LOW_POWER) == 1u && raw(EEPROM_TUNE_POWER_LEVEL) == PA_LEVEL_TUNE_KEEP_CURRENT);
    }
    s->lock = ts.tx_disable; s->range = pmr171_tx_range; s->region = pmr171_region; s->watt = pmr171_watt_w; s->swr = ts.vswr_protection_threshold;
    s->temp = pmr171_pa_temp_limit; s->tune = ts.tune_power_level; s->tot = pmr171_tot_timer; s->src = 0; s->comp = ts.tx_comp_level;
    s->own = pmr171_tx_comp; s->vox = pmr171_vox_en; s->tuner = s->spur = s->acl = s->hold = 0;
}
/* the user's own changes over kept values, and Load defaults over them */
static void later_changed(void)
{
    sb_t s, n;
    flash_blank();
    load(); make(8, &s); save(&s); later_store(&s, false);
    load(); n = s;
    n.lock = 0; n.range = TXP_RANGE_FILTERS ? 0 : 1; n.swr = 5; n.watt = TXPR_WATT_MIN; n.tot = 45; n.src = 4; n.tuner = n.spur = 1; n.comp = -1;
    save(&n);
    check_here(200, &n);
    CHECK(raw(EEPROM_TX_DISABLE) == n.lock && raw(EEPROM_PMR171_TUNER_ON) == 0x81u && raw(EEPROM_TX_AUDIO_SRC) == 0x84u && raw(EEPROM_PMR171_COMP_OFF) == 1u);
    CHECK(raw(EEPROM_PMR171_ACL_MODE) == 9u);        /* not touched: still kept */
    /* a later version's watts, a form not known here: the step beside them runs, and the watts are gone at the first save,
     * so a step set here is never under a figure of theirs */
    make(12, &s);
    CHECK(s.dw == 0 && Flash_UpdateVariable(EEPROM_PMR171_PWR_W, 0xC032) == HAL_OK && Flash_UpdateVariable(EEPROM_PMR171_PWR_STEPS, TXPR_MARK_STEPS + 1) == HAL_OK);
    load();
    CHECK(pmr171_pwr_w == 0 && ts.power_level == PMR171_POWER_STEPS - 1);   /* steps numbered otherwise: step 1 */
    ts.txrx_mode = TRX_MODE_RX; ts.cat_band_index = 255; ts.band = &band0; ts.dmod_mode = 1;
    CHECK(UiConfiguration_SaveEepromValues() == HAL_OK && raw(EEPROM_PMR171_PWR_W) == 0u && raw(EEPROM_PMR171_PWR_STEPS) == TXPR_MARK_STEPS);
    for (unsigned i = 0; i < LATER; i++) CHECK(Flash_UpdateVariable(later[i].id, later[i].v) == HAL_OK);
    memset(&ts, 0xA5, sizeof ts); ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH;
    UiConfiguration_LoadEepromValues(false, true);   /* Load defaults */
    ts.txrx_mode = TRX_MODE_RX; ts.cat_band_index = 255; ts.band = &band0; ts.dmod_mode = 1;
    CHECK(UiConfiguration_SaveEepromValues() == HAL_OK);
    for (unsigned i = 0; i < LATER; i++) CHECK(raw(later[i].id) != later[i].v);
}
/* the store an older version left: its own plain values, the four that this version keeps from it switched on */
static void older(const sb_t *o, uint16_t count)
{
    sb_t p = *o;
    p.dw = 0;
    flash_blank();
    load();
    save(&p);
    const uint16_t id[] = { EEPROM_TX_AUDIO_SRC, EEPROM_PMR171_TUNER_ON, EEPROM_PMR171_SPUR_TX, EEPROM_TX_AUDIO_COMPRESS, EEPROM_PMR171_COMP_OFF,
                            EEPROM_PMR171_LOW_POWER, EEPROM_PMR171_PWR_W, EEPROM_NUMBER_OF_ENTRIES };
    const uint16_t v[] = { o->src, o->tuner, o->spur, (uint16_t)o->comp, 0, 0, o->dw, count };
    for (unsigned i = 0; i < sizeof id / sizeof id[0]; i++) CHECK(Flash_UpdateVariable(id[i], v[i]) == HAL_OK);
}
static bool save_cut(long at, int half)   /* true: the power went at write number at */
{
    budget = at; torn = half;
    if (setjmp(cut) != 0) { budget = -1; torn = 0; return true; }
    CHECK(UiConfiguration_SaveEepromValues() == HAL_OK);
    budget = -1; torn = 0;
    return false;
}
static unsigned cuts(bool write)          /* the first save here over that store, the power gone at each write in turn, before it and in its middle */
{
    unsigned done = 0;
    for (unsigned k = 0; k < OVER; k++) for (int half = 0; half < 2; half++) for (long at = 0; ; at++)
    {
        static rec_t r;
        memset(&r, 0, sizeof r);
        make(k * 13u + 5u, &r.o); make(k * 7u + 2u, &r.s);
        r.count = k & 1u ? 1013 : 1014;                                   /* test.14's, test.15's */
        r.o.src = 4; r.o.tuner = r.o.spur = 1; r.o.comp = -1; r.o.dw = (uint16_t)(k % 3u * 50u);
        r.o.level = (uint8_t)(k * 5u % 30u); r.o.tot = (uint8_t)(r.o.tot > 61u ? 60u : r.o.tot); r.o.acl %= 3u;
        if (k & 2u) { r.s.src = 4; r.s.tuner = r.s.spur = 1; r.s.comp = (k & 4u) ? -1 : 6; }
        older(&r.o, r.count);
        load();
        set(&r.s);
        if (!save_cut(at, half)) { CHECK(at >= 3 && raw(EEPROM_NUMBER_OF_ENTRIES) == 1013u); break; }
        done++;
        if (!write) check_cut(done, &r);
        else if (fwrite(&r, sizeof r, 1, stdout) != 1 || fwrite(flash, WIN_SIZE, 1, stdout) != 1) { CHECK(!"written"); return 0; }
    }
    CHECK(done >= OVER_CUTS);
    return done;
}
static void failed_row(void)              /* a write that fails: an older store keeps its count; a store with none gets one, or nothing saved is read */
{
    sb_t o, s;
    make(5, &o); make(8, &s);
    older(&o, 1014);
    load(); set(&s);
    bad_id = EEPROM_PMR171_TOT_TIMER;
    CHECK(UiConfiguration_SaveEepromValues() != HAL_OK && raw(EEPROM_NUMBER_OF_ENTRIES) == 1014u);
    flash_blank(); load(); set(&s);
    CHECK(UiConfiguration_SaveEepromValues() != HAL_OK && raw(EEPROM_NUMBER_OF_ENTRIES) == 1013u);
    bad_id = 0;
    CHECK(UiConfiguration_SaveEepromValues() == HAL_OK);
}
static void older_store(void)             /* an update: an older version's own values, as it stored them */
{
    const unsigned c = CASES;
    sb_t s;
    flash_blank();
    load();
    make(7, &s); save(&s);
    CHECK(Flash_UpdateVariable(EEPROM_TX_AUDIO_SRC, 4) == HAL_OK && Flash_UpdateVariable(EEPROM_PMR171_TUNER_ON, 1) == HAL_OK
          && Flash_UpdateVariable(EEPROM_PMR171_SPUR_TX, 1) == HAL_OK && Flash_UpdateVariable(EEPROM_TX_AUDIO_COMPRESS, 0xFFFF) == HAL_OK
          && Flash_UpdateVariable(EEPROM_PMR171_COMP_OFF, 0) == HAL_OK);
    load();
    SAME("TX audio from", ts.tx_audio_source, 4); SAME("tuner", pmr171_tuner_on, 1); SAME("10 m and 6 m TX", pmr171_spur_tx, 1); SAME("compressor", ts.tx_comp_level, -1);
    /* a level set in an older version over a mark of ours */
    CHECK(Flash_UpdateVariable(EEPROM_PMR171_COMP_OFF, 1) == HAL_OK && Flash_UpdateVariable(EEPROM_TX_AUDIO_COMPRESS, 5) == HAL_OK);
    load();
    SAME("compressor", ts.tx_comp_level, 5);
    CHECK(Flash_UpdateVariable(EEPROM_PMR171_TUNER_ON, 0x82) == HAL_OK && Flash_UpdateVariable(EEPROM_PMR171_SPUR_TX, 2) == HAL_OK);   /* no version's */
    load();
    SAME("tuner", pmr171_tuner_on, 0); SAME("10 m and 6 m TX", pmr171_spur_tx, 0);
}
#else
static void check_old(unsigned c, const sb_t *s)
{
    load();
#ifdef SB_t16
    check_same(c, s);
    return;
#endif
    check_kept(c, s);
    SAME("watts", pmr171_pwr_w, 0);               /* never read as a figure of its own: the step beside them */
    SAME("TX timer", pmr171_tot_timer, s->tot <= 61u ? s->tot : 60u);
    SAME("TX audio from", ts.tx_audio_source, s->src == 4u ? 0u : s->src);
    SAME("compressor", ts.tx_comp_level, s->comp < 0 ? 0 : s->comp);     /* never OFF, which has no limit in test.14 */
    SAME("tuner", pmr171_tuner_on, 0);
    SAME("10 m and 6 m TX", pmr171_spur_tx, 0);
    SAME("A-CALL mode", pmr171_acl_mode, s->acl == 3u ? 0u : s->acl);
#ifdef SB_t15
    SAME("Hold TUNE", pmr171_tune_hold, s->hold);
#endif
}
#endif

int main(int argc, char **argv)
{
    flash = mmap((void*)(uintptr_t)WIN_BASE, WIN_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (flash != (uint8_t*)(uintptr_t)WIN_BASE) { fprintf(stderr, "step back: can't map the flash\n"); return 2; }
    unsigned c = 0, cut_n = 0;
    sb_t s;
    static rec_t r;
#ifdef SB_here
    const bool write = argc > 1 && strcmp(argv[1], "write") == 0;
    for (; c < CASES; c++)
    {
        make(c, &s);
        if (c % 10u == 0) flash_blank();  /* else over the store before it, as a radio's */
        load();                           /* a radio loads before it saves: the count is one of the rows */
        save(&s);
        if (c % 3u == 2u) later_store(&s, c % 2u != 0);
        if (!write) check_here(c, &s);
        else if ((r.s = s, fwrite(&r, sizeof r, 1, stdout)) != 1 || fwrite(flash, WIN_SIZE, 1, stdout) != 1) return 1;
    }
    cut_n = cuts(write);
    if (write) return fails ? 1 : 0;
    older_store();
    failed_row();
    later_changed();
#else
    (void)argc; (void)argv;
    while (fread(&r, sizeof r, 1, stdin) == 1)
    {
        flash_blank();
        if (fread(flash, WIN_SIZE, 1, stdin) != 1) break;
        for (uint32_t i = 0; i < NFW; i++) for (uint32_t k = 0; k < FW; k++) if (flash[i * FW + k] != 0xFF) programmed[i] = 1;
        s = r.s;
        if (r.count) check_cut(cut_n++, &r); else check_old(c++, &s);
    }
    CHECK(c == CASES && cut_n >= OVER_CUTS);
#endif
    printf("step back, %s: %u stores of this version, and %u first saves cut (%u taken, %u refused), %d checks failed\n", SB_NAME, c, cut_n, taken_n, refused_n, fails);
    return fails ? 1 : 0;
}
