/* SPDX-License-Identifier: GPL-3.0-or-later
 * t9 with the radio words only (acall-2): the radio images link this in place of t9_english.c, whose 49,201 B
 * of English (t9-text-2) would leave bank 1 under its 65,536 B floor. Predictive mode offers the radio words
 * (t9_words.c); multi-tap and digits are whole. Host tests of t9 itself still link the English list.
 */
#include "t9.h"
const uint8_t t9_en[1] = { 0 };
const unsigned t9_en_count = 0u;
const t9_merge_t t9_merge[1] = { { 0u, 0u } };
const unsigned t9_merge_count = 0u;
