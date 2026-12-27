/* vubench: the I/Q factor in test_txrxswitch.c's frame: the calibration glue's own rule for V/UHF (FACTOR, cut out by the
 * Makefile) and a power call that sets the factor by it, as RadioManagement_SetBandPowerFactor does. */
static struct { float iq_phase_balance_tx[2]; } ads;
#if PMR171_VU_BENCH
int  Pmr171TxCarrier_VuFactor(uint32_t hz, float *pf);
int  Pmr171VuBench_Known(uint32_t hz);
int  Pmr171VuBench_If(uint32_t hz, vub_ifset_t *s);
void Pmr171VuBench_UsedIq(uint16_t iq);
#endif
int Pmr171TxCarrier_VuFactor(uint32_t hz, float *pf);
int Pmr171EepromCal_VuFactor(uint32_t hz, uint8_t step, float *pf);
#include FACTOR
static int factor_stuck;        /* 1: the power call never comes; 2: something raises the factor after it */
static bool RadioManagement_SetPowerLevel(const BandInfo *b, uint8_t l)
{
    float f = 0.0f;
    (void)b; (void)l; (void)ads;
    if (factor_stuck == 1) return true;
    const int v = Pmr171EepromCal_VuFactor(df.tune_new, set_step, &f);
    ts.tx_power_factor = v > 0 ? f : v < 0 ? 0.0f : 0.2f;    /* 0.2: HF's, made up */
    if (factor_stuck == 2) ts.tx_power_factor *= 2.0f;
    return true;
}
