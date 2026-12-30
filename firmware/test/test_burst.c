/* SPDX-License-Identifier: GPL-3.0-or-later
 * vu-open: the tone burst's key (ui_driver.c's own text): where the BK4819 makes narrow FM nothing starts and the screen says so; where the radio's
 * own sound path makes the FM it starts as before; with the burst off, in another mode or in receive the key says nothing. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "txrefuse.h"
#define PMR171_BOARD 1
enum { TRX_MODE_RX, TRX_MODE_TX };
enum { DEMOD_USB, DEMOD_FM };
enum { FM_TONE_BURST_OFF, FM_TONE_BURST_1750_MODE };
#define FM_TONE_BURST_DURATION 100
static uint16_t pmr171_burst_time;
static struct { bool tune; uint8_t txrx_mode, dmod_mode, fm_tone_burst_mode; uint32_t sysclock, fm_tone_burst_timing; } ts;
static struct { struct { bool tone_burst_active; } fm_conf; } ads;
static bool filter_path_change;
static void UiDriver_DisplayFilter(void) { }
static void UiDriver_DisplayEncoderThreeMode(void) { }
static int by_chip;
static uint32_t asked;
static const char *note;
static int Pmr171TxCarrier_FmByChip(uint32_t hz) { asked = hz; return by_chip; }
static uint32_t RadioManagement_GetTXDialFrequency(void) { return 50200000u; }
static void Pmr171UiKeys_Note(const char *s) { note = s; }
#include BURST

int main(void)
{
    int fails = 0;
    for (unsigned i = 0; i < 32u; i++) {
        const bool tx = i & 1u, fm = i & 2u, on = i & 4u, tune = i & 16u;
        by_chip = (i & 8u) != 0u;
        memset(&ts, 0, sizeof ts); memset(&ads, 0, sizeof ads); note = NULL; asked = 0; filter_path_change = false;
        ts.tune = tune; ts.txrx_mode = tx ? TRX_MODE_TX : TRX_MODE_RX; ts.dmod_mode = fm ? DEMOD_FM : DEMOD_USB; ts.fm_tone_burst_mode = on; ts.sysclock = 1000u;
        pmr171_burst_time = (uint16_t)(50u + i * 8u);   /* stock-small M15: the length set, in 10 ms ticks */
        UiAction_ChangeRxFilterOrFmToneBurst();
        const bool key = tx && fm && on, starts = key && !by_chip;
        if (ads.fm_conf.tone_burst_active != starts || ts.fm_tone_burst_timing != (starts ? 1000u + pmr171_burst_time : 0u) || (note != NULL) != (key && by_chip)
            || (note && (strlen(note) > TXR_TEXT_MAX || strcmp(note, "No tone burst here in narrow FM"))) || (key && asked != 50200000u) || filter_path_change != (!tx && !tune)) {
            printf("FAIL: case %u: burst %d, note %s\n", i, ads.fm_conf.tone_burst_active, note ? note : "none");
            fails++;
        }
    }
    printf("burst: 32 cases, %d failed\n", fails);
    return fails != 0;
}
