/* vubench: the real TX carrier glue (pmr171_txcarrier_glue.c, CARRIER) in test_txrxswitch.c's frame, in place of that
 * file's stand-ins, with what it needs: the BK4819's registers as last written, the Si5351's writes and the waits, each
 * a place SysTick may come before and after.  The BK4819's own gate on its transmitter is the real one. */
#include "bk4819.h"
#include "txcarrier.h"
#include "txcglue_stub/fm_subaudible_tone_table.h"

static uint16_t bk[128];             /* the BK4819's registers */
static int bk_n, bk_fail = -1;       /* a key-up's writes so far; the one that fails, from 0 */
static bool bk_dead;                 /* every write fails */
static int bk_lost;                  /* the n-th write from here fails, once */
static unsigned bk_writes, bk_late;  /* all writes; a key-up's begun with SysTick's cut already in */
static bool bk_tx(void) { return (bk[0x30] & BK4819_REG_30_TX_BITS) != 0u; }
int Pmr171Bk_WriteKeyed(uint8_t reg, uint16_t v, int keyed)
{
    if (keyed) bk_late += CARRIER_CUT();
    TXRX_IRQ();
    if (bk_dead || (bk_lost && --bk_lost == 0) || (keyed && bk_n++ == bk_fail)) { step("bk%02x:fail ", reg); return 1; }
    CHECK(!bk4819_write_is_tx(reg, v) || (keyed && bk4819_tx_value_is_stock(reg, v)), "0x%02x: %04x turns TX on and is not the stock's", reg, v);
#if PMR171_VU_BENCH
    CHECK(!keyed || bk4819_tx_value_is_stock(0x36, 0xFF80u) == (df.tune_new >= 118000000u), "0x36's gate for the gain knob, keyed at %u", (unsigned)df.tune_new);
#endif
    bk[reg & 127u] = v;
    bk_writes++;
    step("bk%02x=%04x ", reg, v);
    return 0;
}
static uint8_t si18; static unsigned si18_n;     /* CLK2's control as last written, and its own writes */
static int si_n, si_fail = -1;       /* a key-up's Si5351 writes so far; the one that fails, from 0 */
int Pmr171Si5351_Write(uint8_t reg, const uint8_t *val, size_t len)
{
    (void)len;
    TXRX_IRQ();
    if (si_n++ == si_fail) { step("si:fail "); return 1; }
    if (reg == 18u) { si18 = val[0]; si18_n++; }
    if (reg == 16u && len == 3u) si18 = val[2];      /* the receive state: CLK2 off */
    step("si%u ", reg);
    return 0;
}
static void HAL_Delay(uint32_t ms) { TXRX_IRQ(); step("hold%u ", (unsigned)ms); }

static int own_level = 5;            /* the band's own 0x36 level, -1 not held */
static int Pmr171EepromCal_FmPaLevel(uint8_t band) { (void)band; return own_level; }
static int Pmr171EepromCal_BkCal(int32_t *c) { *c = 0; return 0; }
static uint32_t unit_if = 58500000u;  /* made up; vub_osc.h sets the bench unit's */
static int Pmr171EepromCal_TxIf(uint32_t *hz) { *hz = unit_if; return 0; }
static float Pmr171EepromCal_LoopTargetW(float step_w, float max_w) { (void)max_w; return step_w; }
static uint8_t Pmr171EepromCal_LoopCapStep(uint8_t step_cap) { return step_cap; }
static int Pmr171EepromCal_LoopFit(void) { return 0; }
static uint8_t RadioManagement_PowerStep(void) { return RadioManagement_PowerStepSet(); }
#include "../../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_txcarrier_glue.h"      /* pmr171_vu_gives_t; the real header, as the glue has it */
#define PA_LEVEL_TUNE_KEEP_CURRENT 30
#define PMR171_POWER_STEPS 30u
#define IQ_INTERRUPT_FREQ 1500
static bool RadioManagement_Tuning(void) { return ts.tune; }
static uint8_t power_cap, level_held, watt_limit; static uint16_t vu_dw;     /* the holds, the watt limit and the watts set; 0 none */
static uint8_t RadioManagement_PowerCap(void) { return power_cap; }
int Pmr171TxProtect_LevelHeld(void) { return level_held; }
int Pmr171TxProtect_HeldFor(void) { return TXPR_PA_DUTY; }
uint8_t Pmr171TxProtect_WattLimit(uint32_t hz) { (void)hz; return watt_limit; }
static uint16_t Pmr171EepromCal_VuDw(uint32_t hz) { (void)hz; return vu_dw; }
static bool RadioManagement_IsTxAtZeroIF(uint8_t d, uint8_t g) { (void)d; (void)g; return false; }
extern volatile uint8_t pmr171_own_src;
static int aprs_sound;               /* a packet going out */
static unsigned amlin_n;
static void Pmr171AmLin_Power(void) { amlin_n++; }
#define __DMB() ((void)0)
int Pmr171Aprs_Sound(void) { return aprs_sound; }
int Pmr171Keyer_Sound(void) { return 0; }
int32_t AudioDriver_GetTranslateFreq(void) { return 0; }
void FreqShift(float *i, float *q, size_t n, int32_t s) { (void)i; (void)q; (void)n; (void)s; }

#include CARRIER
