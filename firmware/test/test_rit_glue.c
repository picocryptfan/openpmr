/* SPDX-License-Identifier: GPL-3.0-or-later
 * rit-heard: RIT set with the dial standing still moves the receiver at once, by the key, the panel, CAT or the app, and
 * its way back too; in TX it asks for nothing. The glue's own text, cut out by the Makefile: rx_apply and
 * Pmr171UiKeys_SetRit (pmr171_uikeys_glue.c) and the main loop's question (ui_driver.c, STATE_UPDATE_FREQUENCY). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "uikeys.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL rit:%d %s\n", __LINE__, #c); } } while (0)

enum { TRX_MODE_RX, TRX_MODE_TX };
static struct { int16_t rit_value; uint8_t dial_moved, txrx_mode; uint32_t tune_freq, tune_freq_req; } ts;
static struct { uint32_t tune_new, tune_old; bool temp_factor_changed; } df;
static uk_state_t st;
static void init_once(void) {}
/* a mode's own shift, and RIT in receive only, as UHSDR's */
static uint32_t RadioManagement_Dial2TuneFrequency(const uint32_t dial, uint8_t mode)
{
    return dial + 12000u + (uint32_t)(mode == TRX_MODE_RX ? ts.rit_value * 20 : 0);
}
#include APPLY_FN
#include SET_FN

/* one pass of the main loop: where the oscillator is after it */
static uint32_t loop(void)
{
    if (df.tune_old != df.tune_new
#include LOOP_ASKS
    ) {
        ts.tune_freq = ts.tune_freq_req = RadioManagement_Dial2TuneFrequency(df.tune_new, ts.txrx_mode);
        df.tune_old = df.tune_new;
    }
    return ts.tune_freq;
}

int main(void)
{
    df.tune_new = 7100000u;
    const uint32_t home = loop();
    CHECK(home == 7112000u);
    static const int16_t to[] = { 20, 1, 0, -20, -60, 60, 0 };
    for (unsigned i = 0; i < sizeof to / sizeof to[0]; i++) {
        Pmr171UiKeys_SetRit(to[i]);
        CHECK(ts.rit_value == to[i]);
        CHECK(loop() == home + (uint32_t)(to[i] * 20));
        CHECK(loop() == home + (uint32_t)(to[i] * 20));
    }
    /* the R/X key: on with the offset kept, XIT, back, off */
    st.rx.rit = 400; st.rx.sel = UK_RX_RIT; rx_apply();
    CHECK(loop() == home + 400u);
    st.rx.xit = 200; st.rx.sel = UK_RX_XIT; rx_apply();
    CHECK(loop() == home);
    st.rx.sel = UK_RX_RIT; rx_apply();
    CHECK(loop() == home + 400u);
    st.rx.sel = UK_RX_OFF; rx_apply();
    CHECK(loop() == home);
    /* in TX nothing is asked for; the switch back to receive tunes with RIT in */
    ts.txrx_mode = TRX_MODE_TX;
    const uint32_t asked = ts.tune_freq_req;
    Pmr171UiKeys_SetRit(10);
    CHECK(ts.tune_freq_req == asked);
    CHECK(loop() == home);
    ts.txrx_mode = TRX_MODE_RX;
    ts.tune_freq = ts.tune_freq_req = RadioManagement_Dial2TuneFrequency(df.tune_new, ts.txrx_mode);
    CHECK(loop() == home + 200u);
    printf("rit glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
