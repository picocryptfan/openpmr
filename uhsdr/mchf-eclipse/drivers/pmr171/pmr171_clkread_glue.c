/* SPDX-License-Identifier: GPL-3.0-or-later
 * clk-read, a test image's part (pmr171_clkread_glue.h): the record and its hooks. */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "clkread.h"
#include "pmr171_clkread_glue.h"
#include "pmr171_expander_glue.h"
#include "pmr171_osc_glue.h"
#include "pmr171_fault.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_txpolicy_glue.h"

clkread_t pmr171_clkread __attribute__((used));   /* read, and its req word written, over SWD by symbol */
uint8_t pmr171_clkraw[2][CLKREAD_RAW_N][CLKREAD_RAW_LEN] __attribute__((used));   /* before our start, and with copy 1 */
uint32_t pmr171_clkraw_bad[2] __attribute__((used));                             /* reads not answered; bit 31: taken */

static softi2c_status_t clk_rd(void *ctx, uint8_t addr7, uint8_t reg, uint8_t *val, size_t len)
{
    (void)ctx;
    return Pmr171I2c_ChipRead(addr7, reg, val, len);
}

static void clk_wait(void *ctx, unsigned ms)
{
    (void)ctx;
    Pmr171Expander_WaitMs(ms);
}

static uint32_t clk_now(void *ctx)
{
    (void)ctx;
    return HAL_GetTick();
}

static void clk_kick(void *ctx)
{
    (void)ctx;
    Pmr171Fault_WdgKick();
}

static const clkread_io_t clk_io = { clk_rd, clk_wait, clk_now, clk_kick, NULL };

static void clk_raw(unsigned n)
{
    pmr171_clkraw_bad[n] = 0x80000000u | clkread_raw(&clk_io, pmr171_clkraw[n]);
}

void Pmr171ClkRead_First(void)
{
    clkread_first(&clk_io, &pmr171_clkread);
    clk_raw(0);
}

void Pmr171ClkRead_Loop(void)
{
    static uint32_t t0;
    static uint8_t seen;
    if (pmr171_clkread.c[1].done && pmr171_clkread.req == 0) { return; }
    if (!seen) { seen = 1; t0 = HAL_GetTick(); }
    txp_settings_t s;
    Pmr171TxPolicy_GetSettings(&s);
    const clkread_radio_t now = {
        .keyed = ts.txrx_mode != TRX_MODE_RX || ts.ptt_req,
        .tx_lock = s.tx_lock,
        .tune = ts.tune || Pmr171Tuner_Busy() || Pmr171SwrSweep_Running(),
    };
    const uint8_t had = pmr171_clkread.c[1].done;
    (void)clkread_loop(&clk_io, &pmr171_clkread, &now, HAL_GetTick() - t0, Pmr171Osc_WriteAll);
    if (!had && pmr171_clkread.c[1].done) { clk_raw(1); }
}
