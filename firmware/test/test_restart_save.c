/* fix-358-2 (review-362 M2): RESTART's save on the real code: UiDriver_SaveForReset and UiDriver_SaveConfiguration
 * (ui_driver.c) over UiConfiguration_SaveEepromValues and its writers (ui_configuration.c), cut out by the Makefile. A
 * save ends a CAT band, so a second one after a failed first would store the CAT frequency as the VFO's own. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, what); fails++; } } while (0)

enum { HAL_OK = 0, HAL_ERROR = 1 };
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { VFO_A, VFO_B };
enum { Blue, Black, Green, Red };
enum { ConfigEntry_Stop = 0 };
typedef struct { int typeId; uint16_t id; volatile void *val_ptr; } ConfigEntryDescriptor;
typedef struct { uint32_t dial_value; uint8_t decod_mode, digital_mode; } VfoReg;
typedef struct { uint32_t band_mode; } BandInfo;
#define MAX_BANDS 3u
#define FILTER_MODE_MAX 2
#define FILTER_PATH_MEM_MAX 2
#define OWN_FMEM(m, i) (ts.filter_path_mem[(m)][(i)])
#define CONFIGSTORE_IN_USE_I2C 0x00
#define CONFIGSTORE_IN_USE_FLASH 0xFF
/* made-up ids */
#define EEPROM_BAND_MODE 1
#define EEPROM_FREQ_HIGH 2
#define EEPROM_FREQ_LOW 3
#define EEPROM_BAND0_MODE_A 10
#define EEPROM_BAND0_FREQ_HIGH_A 20
#define EEPROM_BAND0_FREQ_LOW_A 30
#define EEPROM_BAND0_MODE_B 40
#define EEPROM_BAND0_FREQ_HIGH_B 50
#define EEPROM_BAND0_FREQ_LOW_B 60
#define EEPROM_XVERTER_OFFSET_HIGH 70
#define EEPROM_XVERTER_OFFSET_LOW 71
#define EEPROM_XVERTER_OFFSET_TX_HIGH 72
#define EEPROM_XVERTER_OFFSET_TX_LOW 73
#define EEPROM_FILTER_PATH_MAP_BASE 80
enum { DEMOD_LSB = 0, DEMOD_MAX_MODE = 10, DigitalMode_None = 0, DigitalMode_Num_Modes = 5, BAND_MODE_80 = 0, AUDIO_FILTER_PATH_NUM = 50, XVERTER_OFFSET_MAX = 1019999999 };

static BandInfo bands[MAX_BANDS] = { { 0 }, { 1 }, { 2 } };
static struct {
    uint8_t txrx_mode, dmod_mode, configstore_in_use, cat_band_index;
    const BandInfo *band;
    uint32_t xverter_offset, xverter_offset_tx;
    uint16_t filter_path_mem[FILTER_MODE_MAX][FILTER_PATH_MEM_MAX];
} ts;
static struct { uint32_t tune_new; } df;
static struct { VfoReg band[MAX_BANDS]; } vfo[2];
struct lay { struct { int x, y, w, h; } full; };
static const struct lay lay;
static struct { const struct lay *Slayout; } sd = { &lay };
static void UiLcdHy28_PrintTextCentered(int x, int y, int w, const char *t, int fg, int bg, int font)
{
    (void)x; (void)y; (void)w; (void)t; (void)fg; (void)bg; (void)font;
}
static const ConfigEntryDescriptor ConfigEntryInfo[] = { { ConfigEntry_Stop, 0, NULL } };
static uint16_t UiConfiguration_WriteConfigEntryData(const ConfigEntryDescriptor *d) { (void)d; return HAL_OK; }
static int get_active_vfo(void) { return VFO_A; }
static bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return false; }
static void ConfigStorage_CopySerial2RAMCache(void) {}
static int Pmr171ModeKey_Now(void) { return 0; }
static void Pmr171Flash_SaveBegin(void) { }
static uint16_t Pmr171Flash_SaveEnd(void) { return 0; }   /* the batch itself: test_flash_store */
static int chan_ok, chan_flushes;
static int Pmr171Chan_PowerOff(void) { chan_flushes++; return chan_ok; }

static uint16_t store[128];
static int bad_writes;                   /* that many writes fail first */
static uint16_t ConfigStorage_WriteVariable(uint16_t addr, uint16_t value)
{
    if (bad_writes) { bad_writes--; return HAL_ERROR; }
    store[addr] = value;
    return HAL_OK;
}

static uint16_t ConfigStorage_ReadVariable(uint16_t addr, uint16_t *value) { *value = store[addr]; return 0; }
static uint8_t UiBandMode_Default(uint8_t i) { (void)i; return DEMOD_LSB; }
#define UiConfiguration_SaveEepromValues real_save
#define EEPROM_NUMBER_OF_ENTRIES 90                          /* count-freeze: the save's last write, test_stepback's */
static uint16_t number_of_entries_cur_fw = 1013;
static bool UiConfiguration_HasRecord(void) { return true; }
#include CFGSAVE
#undef UiConfiguration_SaveEepromValues
/* The real save, its result a failure for the first say_failed runs, as #362's tells a failed write */
static int saves, say_failed;
static uint16_t UiConfiguration_SaveEepromValues(void)
{
    const uint16_t r = real_save();
    saves++;
    if (say_failed) { say_failed--; return HAL_ERROR; }
    return r;
}
static int ended;                        /* 1 the tune ended, 2 then the channel left */
static void Pmr171Tuner_PowerOff(void) { if (ended == 0 && saves == 0) ended = 1; }
static void Pmr171ChanUi_PowerOff(void) { if (ended == 1 && saves == 0) ended = 2; }
#define PMR171_CAT
static void UiDriver_TellNotSaved(void) { }      /* 3 s to read it (#366); test_save_result has the real one */
#include UISAVE
#undef PMR171_CAT

#define OWN 7100000u
#define CAT 7074000u
static uint32_t slot(int hi, int lo) { return (uint32_t)store[hi] << 16 | store[lo]; }
static void fresh(bool cat)
{
    memset(&ts, 0, sizeof ts); memset(vfo, 0, sizeof vfo); memset(store, 0xEE, sizeof store);
    ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH; ts.band = &bands[1]; ts.dmod_mode = 4;
    ts.cat_band_index = cat ? 1 : 255;
    vfo[VFO_A].band[1] = (VfoReg){ OWN, 2, 0 };
    df.tune_new = CAT;
    chan_ok = 1; ended = chan_flushes = saves = say_failed = bad_writes = 0;
}

int main(void)
{
    for (int bad = 0; bad <= 1; bad++) {   /* the first save fine, then failed */
        fresh(true); say_failed = bad_writes = bad;
        CHECK(UiDriver_SaveForReset() && saves == 1 + bad && chan_flushes == 1, "CAT band: saved, a failed first save tried once more");
        CHECK(vfo[VFO_A].band[1].dial_value == OWN && vfo[VFO_A].band[1].decod_mode == 2, "CAT band: the VFO's own frequency and mode stay in RAM");
        CHECK(slot(EEPROM_BAND0_FREQ_HIGH_A + 1, EEPROM_BAND0_FREQ_LOW_A + 1) == OWN, "CAT band: the band's stored frequency is the VFO's own");
        CHECK(store[EEPROM_FREQ_HIGH] == 0xEEEE && store[EEPROM_FREQ_LOW] == 0xEEEE && store[EEPROM_BAND_MODE] == 0xEEEE, "CAT band: the CAT frequency is never stored as the dial's");
        CHECK(ts.cat_band_index == 1, "CAT band: it stays one, for a restart that doesn't happen");

        fresh(false); say_failed = bad_writes = bad;
        CHECK(UiDriver_SaveForReset() && saves == 1 + bad, "no CAT band: saved");
        CHECK(slot(EEPROM_FREQ_HIGH, EEPROM_FREQ_LOW) == CAT && slot(EEPROM_BAND0_FREQ_HIGH_A + 1, EEPROM_BAND0_FREQ_LOW_A + 1) == CAT
              && vfo[VFO_A].band[1].dial_value == CAT && ts.cat_band_index == 255, "no CAT band: the dial is stored");
    }
    fresh(true); say_failed = 9;
    CHECK(!UiDriver_SaveForReset() && saves == 2 && ts.cat_band_index == 1 && vfo[VFO_A].band[1].dial_value == OWN, "both saves fail: said, two tries at most, the radio as it was");
    CHECK(UiDriver_SaveForReset() == false && store[EEPROM_FREQ_HIGH] == 0xEEEE, "asked again: still never the CAT frequency");
    fresh(false); chan_ok = 0;
    CHECK(!UiDriver_SaveForReset(), "a lost channel save: said");
    fresh(false); ts.configstore_in_use = 7;
    CHECK(!UiDriver_SaveForReset() && saves == 0 && !UiDriver_SaveConfiguration(), "a store that failed at start: not saved, and said");
    /* review-next-image M3, L4: the update's save, two runs or three: the last one tells */
    for (int bad = 0; bad <= 3; bad++) {
        fresh(true); say_failed = bad_writes = bad;
        const bool ok = UiDriver_SaveForRestart();
        CHECK(ok == (bad < 3), "update: a save that works after two that failed is saved");
        CHECK(saves == (bad ? 3 : 2) && ended == 2 && chan_flushes == 1, "update: the tune ended, the channel left, then the saves");
        CHECK(vfo[VFO_A].band[1].dial_value == OWN && vfo[VFO_A].band[1].decod_mode == 2, "update, CAT band: the VFO's own frequency and mode stay");
        CHECK(slot(EEPROM_BAND0_FREQ_HIGH_A + 1, EEPROM_BAND0_FREQ_LOW_A + 1) == OWN, "update, CAT band: the stored one is the VFO's own");
        CHECK(store[EEPROM_FREQ_HIGH] == 0xEEEE && store[EEPROM_BAND_MODE] == 0xEEEE, "update, CAT band: its frequency is never the dial's");
        CHECK(UiDriver_SaveForRestart() && ts.cat_band_index == 1 && vfo[VFO_A].band[1].dial_value == OWN
              && slot(EEPROM_BAND0_FREQ_HIGH_A + 1, EEPROM_BAND0_FREQ_LOW_A + 1) == OWN && store[EEPROM_FREQ_HIGH] == 0xEEEE,
              "update, run twice on a CAT band: still the VFO's own");
    }
    fresh(false); chan_ok = 0;
    CHECK(!UiDriver_SaveForRestart(), "update: a lost channel save: said");
    fresh(false); ts.configstore_in_use = 7; say_failed = 9;
    CHECK(!UiDriver_SaveForRestart(), "update: no store: not saved");
    printf("restart save: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
