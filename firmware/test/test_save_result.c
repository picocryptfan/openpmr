/* SPDX-License-Identifier: GPL-3.0-or-later
 * save-result: a settings save that failed never counts as saved. The radio's own code, cut out by
 * firmware/Makefile: the save (UiConfiguration_SaveEepromValues with its writers) and the settings hash
 * from ui_configuration.c, the autosave from ui_driver.c; under them the real store (uhsdr_flash.c) on
 * test_flash_store.c's model of the flash. The settings table here is a short one of every type. */
int flash_store_main(void);
#define main flash_store_main
#include "test_flash_store.c"
#undef main
#include "uitime.h"

/* ---- what the cut code uses ---- */
enum { ConfigEntry_Stop = 0, ConfigEntry_UInt8, ConfigEntry_UInt16, ConfigEntry_UInt32_16, ConfigEntry_Int32_16,
       ConfigEntry_Int16, ConfigEntry_Int32, ConfigEntry_UInt8x2, ConfigEntry_TypeMask = 0xFFFF };
typedef struct { int typeId; uint16_t id; volatile void *val_ptr; } ConfigEntryDescriptor;
typedef struct { uint32_t dial_value; uint8_t decod_mode, digital_mode; } VfoReg;
typedef struct { uint32_t band_mode; } BandInfo;
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { VFO_A, VFO_B };
#define MAX_BANDS 3u
#define FILTER_MODE_MAX 2
#define FILTER_PATH_MEM_MAX 2
#define OWN_FMEM(m, i) (ts.filter_path_mem[(m)][(i)])
#define CONFIGSTORE_IN_USE_I2C 0x00
#define CONFIGSTORE_IN_USE_FLASH 0xFF
#define CONFIGSTORE_IN_USE_ERROR 0x05
#undef MAX_VAR_ADDR
#define MAX_VAR_ADDR 994u   /* EEPROM_FIRST_UNUSED - 1 */
/* made-up ids, but for the region's */
#define EEPROM_BAND_MODE 1
#define EEPROM_FREQ_HIGH 2
#define EEPROM_FREQ_LOW 3
#define EEPROM_BAND0_MODE_A 10
#define EEPROM_BAND0_FREQ_HIGH_A 20
#define EEPROM_BAND0_FREQ_LOW_A 30
#define EEPROM_BAND0_MODE_B 40
#define EEPROM_BAND0_FREQ_HIGH_B 50
#define EEPROM_BAND0_FREQ_LOW_B 60
#define EEPROM_XVERTER_OFFSET_HIGH 146
#define EEPROM_XVERTER_OFFSET_LOW 148
#define EEPROM_XVERTER_OFFSET_TX_HIGH 428
#define EEPROM_XVERTER_OFFSET_TX_LOW 429
#define EEPROM_FILTER_PATH_MAP_BASE 200
#define ID_REGION 433
#define ID_LAST 436

static BandInfo bands[MAX_BANDS] = { { 0 }, { 1 }, { 2 } };
static struct
{
    uint16_t ee_init_stat;
    uint8_t txrx_mode, dmod_mode, configstore_in_use, cat_band_index, ptt_req, powering_down, lcd_blanking_flag;
    const BandInfo *band;
    uint32_t xverter_offset, xverter_offset_tx;
    uint16_t filter_path_mem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX];
} ts;
static struct { uint32_t tune_new; } df;
static struct { VfoReg band[MAX_BANDS]; } vfo[2];
static uint8_t region, s_u8;
static uint16_t s_u16, s_x2, s_last;
static int16_t s_i16;
static uint32_t s_u32;
static int32_t s_i32, s_wide;
static const ConfigEntryDescriptor ConfigEntryInfo[] =
{
    { ConfigEntry_UInt8, 100, &s_u8 }, { ConfigEntry_UInt16, 101, &s_u16 }, { ConfigEntry_UInt32_16, 102, &s_u32 },
    { ConfigEntry_Int32_16, 103, &s_i32 }, { ConfigEntry_Int16, 104, &s_i16 }, { ConfigEntry_UInt8x2, 105, &s_x2 },
    { ConfigEntry_Int32, 106, &s_wide }, { ConfigEntry_UInt8, ID_REGION, &region }, { ConfigEntry_UInt16, ID_LAST, &s_last },
    { ConfigEntry_Stop, 0, NULL },
};
static uint32_t now_ms;
static uint32_t HAL_GetTick(void) { return now_ms; }
static int get_active_vfo(void) { return VFO_A; }
static bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return false; }
void ConfigStorage_CopySerial2RAMCache() { }
static int Pmr171ModeKey_Now(void) { return 0; }

/* the store's writes; bad_id[] fail with bad_res[], bad_all fails every one */
static uint16_t bad_id[2], bad_all;
static uint16_t bad_res[2] = { HAL_BUSY, HAL_TIMEOUT };
static unsigned ptt_at;                  /* that try's PTT press */
static unsigned sr_tries, sr_writes;     /* writes that would change the store; those that landed */
uint16_t ConfigStorage_WriteVariable(uint16_t addr, uint16_t value)
{
    uint16_t v;
    if ((Flash_ReadVariable(addr, &v) == 0 && v == value) || pmr171_count_only) return Flash_UpdateVariable(addr, value);
    sr_tries++;
    if (ptt_at && sr_tries == ptt_at) ts.ptt_req = 1;   /* the PTT interrupt in the middle of a save */
    if (bad_all) return bad_all;
    for (int k = 0; k < 2; k++) if (bad_id[k] == addr) return bad_res[k];
    sr_writes++;
    return Flash_UpdateVariable(addr, value);
}

#include SR_SAVE_C                       /* ui_configuration.c's save and hash */

static uitime_note_t ui_note;
static unsigned notes, turn_notes;       /* "Settings are not being saved"; the turn-over's own note */
__attribute__((unused)) static void UiDriver_ShowTxProtect(const char *txt)
{
    (void)ui_note;
    if (strncmp(txt, "Saving settings", 15) == 0) turn_notes++; else notes++;
}
/* page-roll: the last key, knob turn or TX; the glue's word on the moment: 0 never now, 1 safe, 2 quiet */
__attribute__((unused)) static volatile uint32_t ui_input_ms;
static int moment = 2;
__attribute__((unused)) static int Pmr171Update_Moment(void) { return moment; }
static void UiDriver_LightForNote(void) { ts.lcd_blanking_flag = 0; }
/* radio_management.c's own: what is asked while the main loop stands still; the keys themselves are test_stopkeys's */
static unsigned pin_drops, cw_drops, cat_drops, key_drops;
static void Pmr171PttPin_Drop(void) { pin_drops++; }
static void CwGen_DropKeys(void) { cw_drops++; }
static void CatDriver_DropPtt(void) { cat_drops++; }
static void Pmr171Keys_Drop(void) { key_drops++; }
static int Pmr171Cat_RxEmpty(void) { return 1; }
#undef __disable_irq
#undef __enable_irq
#undef __get_IPSR
#define __disable_irq() ((void)0)
#define __enable_irq() ((void)0)
#define __get_IPSR() 0u
#define RadioManagement_TxStale() RadioManagement_TxStale(void)
#include SR_PTT_C
#undef RadioManagement_TxStale
#include SR_AUTO_C                       /* ui_driver.c's autosave */
/* uhsdr_main.c's start of the store */
static unsigned problems, lines, faults;
static char problem[64];
static bool line_up, in_start;
static unsigned off_said;
#define White 0
static void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint32_t c)
{
    line_up = false;
    CHECK(x == 8 && y >= 180 && y + h <= 224 && x + w <= 320 && c == 0x0841);   /* below the sixth check's row, above the link */
}
static void UiLcdHy28_PrintTextCentered(uint16_t x, uint16_t y, uint16_t w, const char *s, uint32_t f, uint32_t b, uint8_t n)
{
    (void)x; (void)y; (void)w; (void)f; (void)b; (void)n;
    if (!in_start) { off_said += strcmp(s, "Settings were not saved") == 0; return; }   /* power off, a restart */
    CHECK(strstr(s, "leave it on") != NULL);
    line_up = true; lines++;
}
static void UiDriver_StartupScreen_LogIfProblem(bool is, const char *s)
{
    problems += is;
    snprintf(problem, sizeof problem, "%s", s);
}
static uint32_t Pmr171Fault_BootFaults(void) { return faults; }
void ConfigStorage_Init()
{
    ts.ee_init_stat = Flash_Init();
    ts.configstore_in_use = ts.ee_init_stat == HAL_OK ? CONFIGSTORE_IN_USE_FLASH : CONFIGSTORE_IN_USE_ERROR;
}
#include SR_START_C
static void sr_restart(void) { dc_reset(); problems = lines = 0; problem[0] = 0; in_start = true; Main_SettingsStore(); in_start = false; CHECK(!line_up); }

/* Power off and the update's save (ui_driver.c), on the real save: the first off_bad runs lose a write */
enum { Black, Blue = 2, Blue2, Red, Green };
struct sr_lay { struct { int x, y, w, h; } full; };
static const struct sr_lay sr_lay;
static struct { const struct sr_lay *Slayout; } sd = { &sr_lay };
static unsigned off_bad, off_saves;
static uint16_t off_save(void)
{
    off_saves++;
    bad_all = off_bad ? HAL_ERROR : 0;
    if (off_bad) off_bad--;
    const uint16_t r = UiConfiguration_SaveEepromValues();
    bad_all = 0;
    return r;
}
static void UiSpectrum_Clear(void) { }
static void Codec_MuteDAC(bool on) { (void)on; }
static void Pmr171Tuner_PowerOff(void) { }
__attribute__((unused)) static void off_delay(uint32_t ms) { (void)ms; }
#define UiConfiguration_SaveEepromValues off_save
#define HAL_Delay off_delay
#include SR_OFF_C                        /* ui_driver.c's power off and SaveForRestart */
#undef HAL_Delay
#undef UiConfiguration_SaveEepromValues

/* ---- the cases ---- */
static void sr_values(uint16_t k)        /* every value a new one */
{
    df.tune_new = 0x70001u * k; ts.dmod_mode = (uint8_t)k;
    for (unsigned b = 0; b < MAX_BANDS; b++) for (int v = 0; v < 2; v++)
        vfo[v].band[b] = (VfoReg){ 0x30001u * k + 0x10000u * b, (uint8_t)k, (uint8_t)(k + 1u) };
    ts.xverter_offset = 0x20001u * k; ts.xverter_offset_tx = 0x50001u * k;
    for (int m = 0; m < FILTER_MODE_MAX; m++) for (int i = 0; i < FILTER_PATH_MEM_MAX; i++) ts.filter_path_mem[m][i] = k;
    s_u8 = (uint8_t)k; s_u16 = s_x2 = s_last = k; s_i16 = (int16_t)k; s_u32 = k; s_i32 = k; s_wide = 0x10001 * k;
    region = (uint8_t)k;
}
static bool sr_start(void)
{
    memset(&ts, 0, sizeof ts);
    ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH; ts.cat_band_index = 255; ts.band = &bands[1];
    flash_blank();
    if (Flash_Init() != HAL_OK) return false;
    sr_values(1);
    const bool ok = UiConfiguration_SaveEepromValues() == 0;
    sr_tries = sr_writes = 0;
    return ok;
}
static bool sr_region_is(uint16_t want) { uint16_t v = 0xFFFF; return Flash_ReadVariable(ID_REGION, &v) == 0 && v == want; }
static void sr_run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 500u) { now_ms += 500u; UiDriver_AutoSave(); } }

static void case_all_ok(void)
{
    CHECK(sr_start());
    sr_values(2);
    CHECK(UiConfiguration_SaveEepromValues() == 0 && sr_writes == sr_tries && sr_writes > 30u && sr_region_is(2));
    sr_tries = 0;
    CHECK(UiConfiguration_SaveEepromValues() == 0 && sr_tries == 0);
}
/* each value the save writes, failing alone: the save says so, the rest is saved, and the next save finishes it */
static void case_each_fails(void)
{
    static const uint16_t ids[] = { 1, 2, 3, 10, 20, 30, 12, 32, 40, 50, 60, 42, 62, 100, 101, 102, 103, 104, 105, 106, 107,
                                    ID_REGION, ID_LAST, 146, 148, 428, 429, 200, 203 };
    unsigned total = 0;
    CHECK(sr_start());
    sr_values(2);
    CHECK(UiConfiguration_SaveEepromValues() == 0);
    total = sr_writes;
    for (unsigned k = 0; k < sizeof ids / sizeof ids[0]; k++)
    {
        CHECK(sr_start());
        sr_values(2);
        bad_id[0] = ids[k];
        const uint16_t r = UiConfiguration_SaveEepromValues();
        if (r != HAL_BUSY) printf("    id %u failed, the save said %u\n", (unsigned)ids[k], (unsigned)r);
        CHECK(r == HAL_BUSY);
        CHECK(sr_writes >= total - 4u && sr_writes < total);   /* its own value's other parts wait with it */
        CHECK(sr_region_is(ids[k] == ID_REGION ? 1 : 2));
        bad_id[0] = 0;
        CHECK(UiConfiguration_SaveEepromValues() == 0 && sr_writes == total && sr_region_is(2));
    }
}
static void case_first_kept(void)
{
    CHECK(sr_start());
    sr_values(2);
    bad_id[0] = 101; bad_id[1] = 104;    /* the first gives HAL_BUSY, the second HAL_TIMEOUT and ends the save */
    CHECK(UiConfiguration_SaveEepromValues() == HAL_BUSY && sr_region_is(1));
    bad_id[0] = bad_id[1] = 0;
    CHECK(sr_start());
    sr_values(2);
    bad_all = HAL_ERROR;
    CHECK(UiConfiguration_SaveEepromValues() == HAL_ERROR && sr_tries == 2u);   /* a dead store: two writes tried, not one a value */
}
static void case_keyed(void)
{
    CHECK(sr_start());
    sr_run(1000);
    region = 4; ts.txrx_mode = TRX_MODE_TX;
    CHECK(UiConfiguration_SaveEepromValues() != 0);
    sr_run(120000);
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = 1;
    sr_run(120000);
    CHECK(sr_tries == 0 && sr_region_is(1));
    ts.ptt_req = 0;
    sr_run(1000);
    CHECK(sr_region_is(4));
}
/* 23 Dec 2026: the region set with the page as last read (3108 of 4094 slots used), the radio on for 13 more minutes in
 * RX, then its supply gone and a new start */
static void case_region(void)
{
    CHECK(sr_start());
    fill_to(2u + 3108u);
    CHECK(Pmr171Flash_FreeSlots() == 986u);
    sr_run(5000);
    region = 4;
    sr_run(20000);
    printf("    region, 986 slots free: autosave %u saved, %u failed, %u skipped after 20 s\n",
           (unsigned)pmr171_autosave[0], (unsigned)pmr171_autosave[1], (unsigned)pmr171_autosave[2]);
    sr_run(13u * 60000u);
    printf("    and %u saved, %u failed, %u skipped after 13 minutes\n",
           (unsigned)pmr171_autosave[0], (unsigned)pmr171_autosave[1], (unsigned)pmr171_autosave[2]);
    CHECK(Flash_Init() == HAL_OK && sr_region_is(4));
}
/* a store that fails, then works: tried again 60 s apart, told once, one a day after 5; a new change doesn't hurry it */
static void case_retry(void)
{
    CHECK(sr_start());
    sr_run(1000);
    bad_all = HAL_ERROR;
    region = 4;
    sr_run(20000);
    CHECK(pmr171_autosave[1] == 1 && pmr171_autosave[0] == 0 && notes == 0);
    s_u16 = 77;
    sr_run(30000);
    CHECK(pmr171_autosave[1] == 1);      /* a change 20 s after the failure: still 60 s apart */
    bad_all = 0;
    sr_run(60000);
    CHECK(pmr171_autosave[0] == 1 && sr_region_is(4) && notes == 0);
    bad_all = HAL_ERROR;
    region = 5;
    sr_run(600000);
    CHECK(pmr171_autosave[1] == 6 && notes == 1);
    const unsigned t = sr_tries;
    for (unsigned d = 0; d < 365u; d++)  /* a year with a dead store and a change a minute for an hour each day */
    {
        for (unsigned m = 0; m < 60u; m++) { s_u16++; sr_run(60000); }
        now_ms += 23u * 3600000u;
    }
    printf("    a dead store for a year: %u tries, %u writes tried, told %u times\n",
           (unsigned)pmr171_autosave[1], sr_tries, notes);
    CHECK(pmr171_autosave[1] <= 6u + 366u && sr_tries - t <= 2u * 366u && notes == 1);
    bad_all = 0;
    now_ms += 86400000u;
    sr_run(20000);
    CHECK(sr_region_is(5) && pmr171_autosave[0] == 2);
}
/* part of a failed save lands, then the user sets the value back: the store must follow */
static void case_set_back(void)
{
    CHECK(sr_start());
    sr_run(1000);
    s_u16 = 9; s_last = 9; bad_id[0] = ID_LAST;
    uint16_t v = 0;
    sr_run(11000);
    CHECK(pmr171_autosave[1] == 1 && Flash_ReadVariable(101, &v) == 0 && v == 9);
    s_u16 = 1; s_last = 1; bad_id[0] = 0;
    sr_run(90000);
    CHECK(Flash_ReadVariable(101, &v) == 0 && v == 1);
}
/* page-roll. The store as a radio in use has it: nearly every id written, so a turn-over carries them; then `free` free */
static bool sr_page_end(uint32_t free)
{
    if (!sr_start()) return false;
    for (uint16_t id = 500; id < 994u; id++) { if (Flash_WriteVariable(id, id) != HAL_OK) return false; model[id] = id; }
    fill_to(PMR171_SLOTS - free);
    sr_run(1000);
    return Pmr171Flash_FreeSlots() == free;
}
static uint32_t sr_until_saved(uint16_t want, uint32_t cap_ms)   /* ms until the region is in the store */
{
    const uint32_t t0 = now_ms;
    while (now_ms - t0 < cap_ms && !sr_region_is(want)) sr_run(500);
    return now_ms - t0;
}
/* no room for the autosave: the page turned over 30 s after the last key, one erase, the note once, all there after a cut */
static void case_no_room(void)
{
    CHECK(sr_page_end(10));
    const long e0 = erases_all();
    ui_input_ms = now_ms;
    sr_values(4);
    sr_run(29000);
    CHECK(sr_writes == 0 && erases_all() == e0 && turn_notes == 0);
    const uint32_t ms = 29000u + sr_until_saved(4, 3600000u);
    printf("    at a page's end: saved %u.%u s after the change\n", (unsigned)(ms / 1000u), (unsigned)(ms % 1000u / 100u));
    CHECK(ms <= 31000u && erases_all() == e0 + 1 && turn_notes == 1 && notes == 0 && pmr171_autosave[1] == 0);
    sr_run(3600000);
    CHECK(erases_all() == e0 + 1 && turn_notes == 1 && notes == 0);
    CHECK(Flash_Init() == HAL_OK && sr_region_is(4));
    uint16_t v;
    for (uint16_t id = 500; id < 994u; id++) CHECK(Flash_ReadVariable(id, &v) == 0 && v == (id < 700u ? id : model[id]));
}
/* never quiet: a key every 20 s, or a menu open: told once after 10 minutes, and after a day the next moment that is merely safe */
static void case_never_quiet(void)
{
    for (int menu = 0; menu < 2; menu++)
    {
        CHECK(sr_page_end(5));
        const long e0 = erases_all();
        moment = menu ? 1 : 2;
        notes = 0;
        sr_values((uint16_t)(6 + menu));
        for (uint32_t t = 0; t < 590000u; t += 20000u) { if (!menu) ui_input_ms = now_ms; sr_run(20000); }
        CHECK(sr_writes == 0 && erases_all() == e0 && notes == 0);
        moment = 0;                                        /* FT8, a tune, a sweep or an update: told once, never turned */
        sr_run(1800000);
        CHECK(sr_writes == 0 && erases_all() == e0 && notes == 1);
        moment = 1;                                        /* a decoder or an app at work: up to a day */
        sr_run(80000000);
        CHECK(sr_writes == 0 && erases_all() == e0 && notes == 1);
        moment = 0; sr_run(5000000); moment = 1;
        ts.txrx_mode = TRX_MODE_TX; sr_run(60000); ts.txrx_mode = TRX_MODE_RX;
        ts.ptt_req = 1; sr_run(5000); ts.ptt_req = 0;
        CHECK(sr_writes == 0 && erases_all() == e0);
        sr_run(29000);                                     /* a day gone, and never right after an unkey */
        CHECK(sr_writes == 0 && erases_all() == e0);
        sr_run(2000);
        CHECK(sr_region_is((uint16_t)(6 + menu)) && erases_all() == e0 + 1 && notes == 1);
        moment = 2;
        turn_notes = 0;
    }
}
/* between overs, or an app changing settings: no turn-over within 30 s of TX or of the last change */
static void case_quiet_restarts(void)
{
    CHECK(sr_page_end(5));
    const long e0 = erases_all();
    sr_values(4);
    for (int k = 0; k < 6; k++) { ts.txrx_mode = TRX_MODE_TX; sr_run(20000); ts.txrx_mode = TRX_MODE_RX; sr_run(25000); }
    CHECK(sr_writes == 0 && erases_all() == e0);
    for (int k = 0; k < 6; k++) { s_u16++; sr_run(25000); }
    CHECK(sr_writes == 0 && erases_all() == e0);
    CHECK(sr_until_saved(4, 60000u) <= 10000u && erases_all() == e0 + 1);
}
/* the changes fit in the last slots: saved at the quiet moment with no erase and no note; set back: nothing to do */
static void case_last_slots(void)
{
    CHECK(sr_page_end(10));
    const long e0 = erases_all();
    region = 4;
    CHECK(sr_until_saved(4, 60000u) <= 31000u);
    CHECK(sr_writes == 1 && erases_all() == e0 && turn_notes == 0 && Pmr171Flash_FreeSlots() == 9u);
    region = 5; sr_run(12000); region = 4; sr_run(3600000);
    CHECK(sr_writes == 1 && erases_all() == e0 && turn_notes == 0 && notes == 0);
}
/* a key-up asked in the middle: dropped when the save returns, with the lines, the keyer, CAT and the panel's keys */
static void case_ptt_in_turn(void)
{
    CHECK(sr_page_end(5));
    ts.txrx_mode = TRX_MODE_RX; turn_notes = 0;
    (void)RadioManagement_TxStale();
    pin_drops = cw_drops = cat_drops = key_drops = 0;
    sr_values(14u);
    ptt_at = sr_tries + 12u;
    sr_run(31000);
    CHECK(ts.ptt_req == 0 && sr_region_is(14u) && turn_notes == 1);
    CHECK(pin_drops == 1 && cw_drops == 1 && cat_drops == 1 && key_drops == 1);
    now_ms += 60u;
    CHECK(!RadioManagement_TxStale());
}
/* the supply cut at every step of the autosave's own turn-over: at the next start every value is the old or the new one */
static void case_cut_in_turn(void)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW];
    static uint16_t want[437], was[437];
    static bool in[437];
    CHECK(sr_page_end(5));
    memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW);
    for (uint16_t id = 0; id < 437u; id++) in[id] = Flash_ReadVariable(id, &was[id]) == 0;
    long steps = 0, runs = 0;
    for (int pass = -1; pass <= 6; pass++)                /* -1: whole, for the new values and the count of steps */
        for (long c = pass < 0 ? 1000000 : 0; pass < 0 || c < steps; c++)
        {
            pid_t p = 0;
            dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW);
            pmr171_tab_page = 0xFF;
            if (pass >= 0 && c < steps - 3 && (pass > 1 || c % 29 != 0)) continue;   /* test_flash_store cuts every step; the kinds differ only in the erase */
            if (pass >= 0) { fflush(stdout); p = fork(); } /* the autosave's own state starts fresh each time */
            if (p > 0)
            {
                int st = 0;
                waitpid(p, &st, 0);
                if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) printf("    erase kind %d, cut at step %ld of %ld\n", pass, c, steps);
                CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
                runs++;
                continue;
            }
            sr_values(4);
            torn = pass < 0 ? 0 : pass;
            volatile bool lost = false;
            budget = c;
            if (setjmp(cut) == 0) sr_run(31000); else lost = true;
            if (pass < 0)
            {
                steps = 1000000 - budget;
                budget = -1;
                CHECK(!lost && sr_region_is(4) && steps > 500);
                for (uint16_t id = 0; id < 437u; id++) if (in[id]) CHECK(Flash_ReadVariable(id, &want[id]) == 0);
                sr_values(1); sr_run(60000);
                break;
            }
            budget = -1;
            dc_reset();
            bool ok = lost && Flash_Init() == HAL_OK;
            uint16_t v;
            for (uint16_t id = 0; ok && id < 437u; id++)
                if (in[id]) ok = Flash_ReadVariable(id, &v) == 0 && (v == was[id] || v == want[id]);
            for (uint16_t id = 500; ok && id < 994u; id++) ok = Flash_ReadVariable(id, &v) == 0 && v == (id < 700u ? id : model[id]);
            _exit(ok ? 0 : 1);
        }
    printf("    the supply cut in the autosave's turn-over (%ld steps): %ld cuts, every value whole\n", steps, runs);
}
/* review-362 M1: told on a dark screen: lit, and told once more at the next key; not again after that, nor once saved */
static void case_told_in_the_dark(void)
{
    for (int fixed = 0; fixed < 2; fixed++)
    {
        CHECK(sr_page_end(2000));
        notes = 0;
        bad_all = HAL_ERROR;
        s_u16 = (uint16_t)(200 + fixed);                   /* neither pass's stored value */
        now_ms += 90000000u;                               /* past the limit's day from the pass before */
        ts.lcd_blanking_flag = 1;
        for (unsigned t = 0; t < 600u && notes == 0; t++) sr_run(1000);
        CHECK(notes == 1 && ts.lcd_blanking_flag == 0);
        ts.lcd_blanking_flag = 1;                          /* dark again, nobody there */
        sr_run(3600000);
        CHECK(notes == 1);
        if (fixed) { bad_all = 0; now_ms += 90000000u; sr_run(70000); }
        ts.lcd_blanking_flag = 0; ui_input_ms = now_ms;    /* a key wakes it */
        sr_run(1000);
        CHECK(notes == (fixed ? 1u : 2u));
        ui_input_ms = now_ms + 1u;
        sr_run(5000);
        CHECK(notes == (fixed ? 1u : 2u));
        bad_all = 0; now_ms += 90000000u; sr_run(70000);
        CHECK(sr_until_saved(1, 1000u) == 0);
    }
}
/* the store fails as the page is turned: the same limit as any failed save */
static void case_turn_fails(void)
{
    CHECK(sr_page_end(5));
    sr_values(4);
    bad_all = HAL_ERROR;
    for (unsigned d = 0; d < 30u; d++) sr_run(86400000u);
    printf("    a store that fails at the turn-over, 30 days: %u tries, told %u times\n", (unsigned)pmr171_autosave[1], notes);
    CHECK(pmr171_autosave[1] >= 5u && pmr171_autosave[1] <= 5u + 30u && notes == 1);
    bad_all = 0;
    sr_run(86400000u + 700000u);
    CHECK(sr_region_is(4));
}
/* how long until a change is safe with room in the page: the manual's figure */
static void case_safe_after(void)
{
    CHECK(sr_page_end(2000));
    region = 4;
    const uint32_t ms = sr_until_saved(4, 60000u);
    printf("    with room in the page: saved %u.%u s after the change\n", (unsigned)(ms / 1000u), (unsigned)(ms % 1000u / 100u));
    CHECK(ms <= 10500u);
}
/* page-roll: a year in a truck: 4 starts a day, each ended by its supply 45 s after the last change, never the power key;
 * 10 changes a day of the dial (up to 4 values) and a setting. No change is lost; the erases are the page fills. */
static void truck_year(bool start_turn)
{
    const uint32_t r0 = pmr171_autoroll[0];
    unsigned turned = 0;
    CHECK(sr_page_end(2000));
    const long e0 = erases_all();
    const unsigned w0 = sr_writes;
    unsigned lost = 0;
    for (unsigned d = 0; d < 365u; d++)
        for (unsigned st = 0; st < 4u; st++)
        {
            for (unsigned c = 0; c < (st < 2u ? 3u : 2u); c++)
            {
                df.tune_new += 0x10001u; vfo[0].band[1].dial_value = df.tune_new; s_u16++;
                sr_run(12000);
            }
            sr_run(33000);
            uint16_t v = 0, hi = 0, lo = 0;
            const bool up = Flash_Init() == HAL_OK;
            if (start_turn && Pmr171Flash_StartFull()) turned += Pmr171Flash_StartTurn() == 1;
            if (!up || Flash_ReadVariable(101, &v) != 0 || v != s_u16
                || Flash_ReadVariable(EEPROM_BAND0_FREQ_HIGH_A + 1, &hi) != 0 || Flash_ReadVariable(EEPROM_BAND0_FREQ_LOW_A + 1, &lo) != 0
                || (((uint32_t)hi << 16) | lo) != df.tune_new) lost++;   /* the dial too (review-366-3 L3) */
        }
    const long e = erases_all() - e0;
    printf("    a truck's year: %u values written, %ld erases, %u starts with a change lost\n", sr_writes - w0, e, lost);
    CHECK(lost == 0 && notes == 0 && pmr171_autosave[1] == 0);
    if (start_turn)   /* the page turned at the starts alone: no stop in use, all year */
    {
        printf("    turned over at %u starts, in use %u times\n", turned, (unsigned)(pmr171_autoroll[0] - r0));
        CHECK(turned >= 1 && turned == (unsigned)e && pmr171_autoroll[0] == r0);
        CHECK(e <= (long)((sr_writes - w0) / (4094u - 600u - 1024u)) + 2);
        return;
    }
    CHECK(e >= 1 && e <= (long)((sr_writes - w0) / (4094u - 600u - 16u)) + 2);
}
static void case_truck_year(void) { truck_year(false); }
/* review-366-2 M2: a start's turn that fails after its old page's erase began: the settings are read from the whole copy,
 * the screen says so, no save touches them, and the next start finishes it; that one may fail too */
static void case_start_turn_fails(void)
{
    for (int how = 0; how < 4; how++)   /* the erase takes the marks; the valid mark fails; the old page keeps its marks; the bank stays stuck */
    {
        CHECK(sr_page_end(500));
        s_u16 = (uint16_t)(0x4000 + how);
        CHECK(UiConfiguration_SaveEepromValues() == 0 && Pmr171Flash_StartFull());
        const uint16_t want = s_u16;
        uint16_t v = 0;
        const uint32_t n1 = pmr171_startroll[1];
        erase_err_front = how != 2; erase_err_stick = how == 3;
        erase_err_at = how == 1 ? -1 : 0; prog_err_arm = how == 1;
        sr_restart();
        erase_err_at = -1; prog_err_arm = false;
        CHECK(lines == 1 && problems == 1 && pmr171_startroll[1] == n1 + 1);
        if (how == 3)   /* nothing reads: on defaults, but said, and the store is off, so no save writes them */
        {
            CHECK(ts.configstore_in_use == CONFIGSTORE_IN_USE_ERROR && ts.ee_init_stat != HAL_OK && strstr(problem, "defaults"));
            s_u16 = 1;
            bank_stuck = false; stuck_till = 0;
            sr_run(30000);
        }
        else
        {
            CHECK(ts.configstore_in_use == CONFIGSTORE_IN_USE_FLASH && strstr(problem, "next start"));
            CHECK(Flash_ReadVariable(101, &v) == 0 && v == want && Flash_ReadVariable(600, &v) == 0 && v == 600);
            const unsigned told = notes;
            if (how != 2)
            {
                const long e0 = erases_all();
                s_u16 = 2;   /* not 1, sr_start's own value: the autosave would see nothing changed */
                sr_run(600000);                            /* a change now isn't kept: said, and no erase in use */
                CHECK(notes == told + 1 && erases_all() == e0);
            }
        }
        if (how == 0)
        {
            erase_err_at = 0;                              /* the next start's own finish fails */
            sr_restart();
            erase_err_at = -1;
            CHECK(problems == 1 && lines >= 1 && ts.configstore_in_use == CONFIGSTORE_IN_USE_FLASH);
            CHECK(Flash_ReadVariable(101, &v) == 0 && v == want);
        }
        autosave_cap = (uitime_cap_t){ 0 };
        sr_restart();
        CHECK(problems == 0 && lines >= 1 && ts.configstore_in_use == CONFIGSTORE_IN_USE_FLASH && !Pmr171Flash_StartFull());
        CHECK(Flash_ReadVariable(101, &v) == 0 && v == want && Flash_ReadVariable(600, &v) == 0 && v == 600);
        sr_restart();
        CHECK(problems == 0 && lines == 0);
    }
    CHECK(sr_page_end(500));                               /* after a crash: left alone, no line */
    faults = 1;
    sr_restart();
    CHECK(problems == 0 && lines == 0 && Pmr171Flash_StartFull());
}
static void case_truck_year_start(void) { truck_year(true); }
/* the radio left on for a year, a setting changed every 10 minutes: never a power-off save */
static void case_left_on_year(void)
{
    CHECK(sr_page_end(2000));
    const long e0 = erases_all();
    const unsigned w0 = sr_writes;
    for (unsigned k = 0; k < 365u * 144u; k++)
    {
        df.tune_new += 0x10001u; vfo[0].band[1].dial_value = df.tune_new; s_u16++;
        sr_run(12000);
        if (!sr_region_is(region) || autosave_roll.waits) sr_run(33000);   /* a page end: its quiet moment */
        now_ms += 555000u;
    }
    uint16_t v = 0;
    const long e = erases_all() - e0;
    printf("    left on for a year, a change every 10 minutes: %u values written, %ld erases (%ld a page of 10,000 rated)\n",
           sr_writes - w0, e, (e + 1) / 2);
    CHECK(Flash_ReadVariable(101, &v) == 0 && v == s_u16 && notes == 0 && e / 2 < 1000);
}
/* a year with nothing wrong: 40 changes a day and a power-off save each evening; the erases are the page fills, no more */
static void case_year(void)
{
    CHECK(sr_start());
    sr_run(1000);
    const long e0 = erases_all();
    for (unsigned d = 0; d < 365u; d++)
    {
        for (unsigned c = 0; c < 40u; c++)
        {
            df.tune_new += 1000u + 65536u * (c % 3u == 0u); s_u16++;
            sr_run(12000);
            now_ms += 600000u;
            sr_run(500);   /* the quiet 10 minutes are looked at before the next change, as in the radio */
        }
        CHECK(UiConfiguration_SaveEepromValues() == 0);
    }
    const long e = erases_all() - e0;
    printf("    a year: %u values written, %ld erases, autosave %u saved, %u failed, %u skipped, told %u times\n", sr_writes, e,
           (unsigned)pmr171_autosave[0], (unsigned)pmr171_autosave[1], (unsigned)pmr171_autosave[2], notes);
    /* a transfer carries the store's live values: under 100 ids here */
    CHECK(e >= 1 && e <= (long)(sr_writes / (4094u - 100u - 16u)) + 1 && pmr171_autosave[1] == 0);
    CHECK(notes == 0);   /* page-roll: at a page's end the autosave turns it over itself */
}

static uint32_t sr_u32(uint16_t hi, uint16_t lo)
{
    uint16_t h = 0, l = 0;
    return Flash_ReadVariable(hi, &h) == 0 && Flash_ReadVariable(lo, &l) == 0 ? (uint32_t)h << 16 | l : 0xFFFFFFFFu;
}
/* review-next-image M3: a save ends a CAT band, and power off and the update save two or three times: the CAT frequency
 * must never be stored as the VFO's own, nor as the one the radio starts on */
static void case_cat_band(void)
{
    const uint32_t own = 7100000u, cat = 7074000u;
    for (int off = 0; off < 2; off++) for (unsigned bad = 0; bad <= 2; bad++)
    {
        CHECK(sr_start());
        const uint32_t start = sr_u32(EEPROM_FREQ_HIGH, EEPROM_FREQ_LOW);
        vfo[VFO_A].band[1] = (VfoReg){ own, 2, 0 };
        df.tune_new = cat; ts.dmod_mode = 4; ts.cat_band_index = 1;
        off_bad = bad; off_saves = off_said = 0;
        if (off) UiDriver_PowerDownCleanup(true); else UiDriver_SaveForRestart();
        CHECK(off_saves == (bad ? 3u : 2u) && off_said == 0);
        CHECK(vfo[VFO_A].band[1].dial_value == own && vfo[VFO_A].band[1].decod_mode == 2);
        CHECK(sr_u32(EEPROM_BAND0_FREQ_HIGH_A + 1, EEPROM_BAND0_FREQ_LOW_A + 1) == own);
        CHECK(sr_u32(EEPROM_FREQ_HIGH, EEPROM_FREQ_LOW) == start);

        /* no CAT band: the dial is the VFO's own, and is stored */
        CHECK(sr_start());
        df.tune_new = cat; off_bad = bad;
        if (off) UiDriver_PowerDownCleanup(true); else UiDriver_SaveForRestart();
        CHECK(sr_u32(EEPROM_BAND0_FREQ_HIGH_A + 1, EEPROM_BAND0_FREQ_LOW_A + 1) == cat);
        CHECK(sr_u32(EEPROM_FREQ_HIGH, EEPROM_FREQ_LOW) == cat && ts.cat_band_index == 255);
    }
    CHECK(sr_start());
    ts.cat_band_index = 1; s_u16 = 77; off_bad = 3; off_said = 0;
    UiDriver_PowerDownCleanup(true);
    CHECK(off_said == 1);                /* every try failed: said */
}

static const struct { const char *name; void (*fn)(void); } sr_cases[] =
{
    { "a save that works says so, and writes nothing twice", case_all_ok },
    { "each value failing alone: said, the rest saved, the next save finishes", case_each_fails },
    { "the first failure is the one reported; a second ends the save", case_first_kept },
    { "keyed or a key-up asked for: nothing written; saved after", case_keyed },
    { "the region set with 986 slots free is saved (23 Dec 2026)", case_region },
    { "a failing store: tries 60 s apart, told once, then one a day until it works", case_retry },
    { "a value set back after a save that half landed is saved", case_set_back },
    { "page-roll: no room: the page turned over 30 s after the last key, one erase", case_no_room },
    { "page-roll: never quiet: told once after 10 minutes, turned over after a day at the next safe moment, never keyed or in a tune", case_never_quiet },
    { "page-roll: TX or a change starts the 30 s again", case_quiet_restarts },
    { "page-roll: changes that fit the last slots need no erase; set back, nothing to do", case_last_slots },
    { "page-roll: a PTT pressed in the turn-over is dropped with every key, and a new press is taken", case_ptt_in_turn },
    { "page-roll: the supply cut in the autosave's turn-over", case_cut_in_turn },
    { "page-roll: a store that fails at the turn-over keeps the limit", case_turn_fails },
    { "review-362: told on a dark screen: lit, and told again at the next key", case_told_in_the_dark },
    { "page-roll: a change is safe 10 s later with room in the page", case_safe_after },
    { "page-roll: a year in a truck, switched off by its supply: nothing lost", case_truck_year },
    { "the same year, the page turned over at the starts", case_truck_year_start },
    { "review-366-2: a start's turn that fails: said, the settings kept, done at the next start", case_start_turn_fails },
    { "page-roll: a year left on: erases against the rated 10,000", case_left_on_year },
    { "a year with nothing wrong: no erase but the page fills", case_year },
    { "power off and the update on a CAT band: the VFO keeps its own frequency", case_cat_band },
};
int main(void)
{
    flash = mmap((void*)(uintptr_t)WIN_BASE, WIN_SIZE, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (flash != (uint8_t*)(uintptr_t)WIN_BASE) { printf("save result: can't map the flash\n"); return 2; }
    int passed = 0, n = (int)(sizeof sr_cases / sizeof sr_cases[0]);
    for (int i = 0; i < n; i++)
    {
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) { alarm(300); sr_cases[i].fn(); fflush(stdout); _exit(fails ? 1 : 0); }
        int st = 0;
        waitpid(pid, &st, 0);
        if (WIFEXITED(st) && WEXITSTATUS(st) == 0) passed++;
        else printf("  FAIL %s (%s %d)\n", sr_cases[i].name, WIFSIGNALED(st) ? "signal" : "exit",
                    WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
    }
    printf("save result: %d/%d cases passed\n", passed, n);
    return passed == n ? 0 : 1;
}
