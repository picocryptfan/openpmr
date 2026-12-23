/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171 key map, from the stock image's 6x6 key table and its USB keyboard
 * handler (which sends the same codes: F1 PA, F2 BAND, F3 BW, F4 RF, F6 MODE, F8 AF,
 * F9 / ENTER MENU, arrows). The line-to-code table is read from the stock image
 * (sure); the names carry their own confidence. Digits: the stock subtracts 19 to
 * get a digit, and long 20-23 are its ALT+F1-F4 auto-call keys (guess: code 19 + d
 * is digit d). Lines: 0 PD13, 1 PH6, 2 PB4, 3 PB3, 4 PE5, 5 PE4. DSP, SPLIT, R/X, A/B and .
 * are named from the owner's taps read with key-code (1 Dec 2026, likely).
 */
#include "keys.h"

#define L KEYS_CONF_LIKELY
#define G KEYS_CONF_GUESS
#define U KEYS_CONF_UNKNOWN

const keys_matrix_key_t keys_pmr171_matrix[] = {
    {0, 1, 30, L, "PTT"}, {0, 2, 26, G, "7"},  {0, 3, 23, G, "4"},  {0, 4, 20, G, "1"},
    {0, 5, 29, L, "."},
    {1, 0, 15, L, "MODE"}, {1, 2, 19, G, "0"}, {1, 3, 27, G, "8"}, {1, 4, 24, G, "5"},
    {1, 5, 21, G, "2"},
    {2, 0, 0, L, "RF"},  {2, 1, 28, G, "9"},  {2, 3, 25, G, "6"},  {2, 4, 22, G, "3"},
    {2, 5, 9, L, "SPLIT"},
    {3, 0, 4, L, "BW"},  {3, 1, 12, L, "A/B"},  {3, 2, 7, L, "LEFT"}, {3, 4, 8, L, "AF"},
    {3, 5, 2, L, "DSP"},
    {4, 1, 18, L, "DOWN"}, {4, 2, 6, L, "RIGHT"}, {4, 3, 17, L, "UP"}, {4, 5, 1, L, "PA"},
    {5, 1, 11, U, "?"},  {5, 2, 10, L, "MENU"}, {5, 3, 14, U, "?"}, {5, 4, 5, L, "R/X"},
};
const unsigned keys_pmr171_matrix_count = sizeof keys_pmr171_matrix / sizeof keys_pmr171_matrix[0];

/* PG9 is the knob press (hardware-reference.md, read 30 Nov 2026: a tap took PG9 low, a MENU
 * hold did not). The stock gives it MENU's code 10; ours gives it KEY_KNOB, so MENU (PE4-PB4)
 * has its own action. */
const keys_direct_key_t keys_pmr171_direct[KEYS_DIRECT] = {
    {0, 16, U, "? (PC8, power button candidate)"},
    {1, 3, L, "BAND"},
    {2, KEY_KNOB, L, "knob press"},
};

/* Hand mic: the stock's level bands and its mic-to-panel table (high); names likely. */
const keys_mic_key_t keys_pmr171_mic[KEYS_MIC_KEYS] = {
    {20, L, "1"}, {21, L, "2"}, {22, L, "3"}, {3, L, "A (BAND)"},
    {23, L, "4"}, {24, L, "5"}, {25, L, "6"}, {15, L, "B (MODE)"},
    {26, L, "7"}, {27, L, "8"}, {28, L, "9"}, {8, L, "C (AF)"},
    {14, L, "* (TUNE)"}, {19, L, "0"}, {11, L, "# (NR)"}, {0, L, "D (RF)"},
    {4, L, "P1 (BW)"}, {10, L, "P2 (MENU)"}, {7, L, "P3 (LEFT)"}, {6, L, "P4 (RIGHT)"},
    {17, L, "UP"}, {18, L, "DWN"},
};

static const uint16_t mic_row_top[5] = {300, 1000, 2000, 3000, 4000}; /* input 7, below each */
static const uint16_t mic_col_top[4] = {1000, 1800, 3000, 4050};      /* input 10, from 500 */

unsigned keys_mic_decode(uint16_t in7, uint16_t in10)
{
    if (in10 < 500) {
        if (in7 > 600 && in7 < 1000) return 21;
        if (in7 > 1400 && in7 < 1800) return 22;
        return KEYS_MIC_NONE;
    }
    unsigned row = 0, col = 0;
    while (row < 5 && in7 >= mic_row_top[row]) row++;
    while (col < 4 && in10 >= mic_col_top[col]) col++;
    if (row > 4 || col > 3) return KEYS_MIC_NONE;
    return row * 4u + col + 1u;
}

uint32_t keys_mic_raw(uint16_t in7, uint16_t in10)
{
    unsigned m = keys_mic_decode(in7, in10);
    return m == KEYS_MIC_NONE ? 0u : 1u << keys_pmr171_mic[m - 1].code;
}
