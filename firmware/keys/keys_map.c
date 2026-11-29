/* SPDX-License-Identifier: GPL-3.0-or-later
 * The PMR-171 key map, from the stock image's 6x6 key table and its USB keyboard
 * handler (which sends the same codes: F1 PA, F2 BAND, F3 BW, F4 RF, F6 MODE, F8 AF,
 * F9 / ENTER MENU, arrows). The line-to-code table is read from the stock image
 * (sure); the names carry their own confidence. Digits: the stock subtracts 19 to
 * get a digit, and long 20-23 are its ALT+F1-F4 auto-call keys (guess: code 19 + d
 * is digit d). Lines: 0 PD13, 1 PH6, 2 PB4, 3 PB3, 4 PE5, 5 PE4.
 */
#include "keys.h"

#define L KEYS_CONF_LIKELY
#define G KEYS_CONF_GUESS
#define U KEYS_CONF_UNKNOWN

const keys_matrix_key_t keys_pmr171_matrix[] = {
    {0, 1, 30, U, "?"},  {0, 2, 26, G, "7"},  {0, 3, 23, G, "4"},  {0, 4, 20, G, "1"},
    {0, 5, 29, U, "?"},
    {1, 0, 15, L, "MODE"}, {1, 2, 19, G, "0"}, {1, 3, 27, G, "8"}, {1, 4, 24, G, "5"},
    {1, 5, 21, G, "2"},
    {2, 0, 0, L, "RF"},  {2, 1, 28, G, "9"},  {2, 3, 25, G, "6"},  {2, 4, 22, G, "3"},
    {2, 5, 9, U, "?"},
    {3, 0, 4, L, "BW"},  {3, 1, 12, U, "?"},  {3, 2, 7, L, "LEFT"}, {3, 4, 8, L, "AF"},
    {3, 5, 2, U, "?"},
    {4, 1, 18, L, "DOWN"}, {4, 2, 6, L, "RIGHT"}, {4, 3, 17, L, "UP"}, {4, 5, 1, L, "PA"},
    {5, 1, 11, U, "?"},  {5, 2, 10, L, "MENU"}, {5, 3, 14, U, "?"}, {5, 4, 5, U, "?"},
};
const unsigned keys_pmr171_matrix_count = sizeof keys_pmr171_matrix / sizeof keys_pmr171_matrix[0];

/* PG9 shares code 10 (MENU) with PE4-PB4: one of the two is likely the encoder push. */
const keys_direct_key_t keys_pmr171_direct[KEYS_DIRECT] = {
    {0, 16, U, "? (PC8, power button candidate)"},
    {1, 3, L, "BAND"},
    {2, 10, L, "MENU or encoder push"},
};
