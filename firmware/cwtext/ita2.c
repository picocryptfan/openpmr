/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: RTTY's ITA2 encoder (ita2.h). */
#include "ita2.h"

const char ita2_letters[32] = {
    [0x01] = 'E', [0x03] = 'A', [0x05] = 'S', [0x06] = 'I', [0x07] = 'U', [0x09] = 'D', [0x0A] = 'R',
    [0x0B] = 'J', [0x0C] = 'N', [0x0D] = 'F', [0x0E] = 'C', [0x0F] = 'K', [0x10] = 'T', [0x11] = 'Z',
    [0x12] = 'L', [0x13] = 'W', [0x14] = 'H', [0x15] = 'Y', [0x16] = 'P', [0x17] = 'Q', [0x18] = 'O',
    [0x19] = 'B', [0x1A] = 'G', [0x1C] = 'M', [0x1D] = 'X', [0x1E] = 'V',
};
/* ITA2's figures; the places ITA2 leaves to each country (F, G, H) and WRU and bell are left out. */
const char ita2_figures[32] = {
    [0x01] = '3', [0x03] = '-', [0x05] = '\'', [0x06] = '8', [0x07] = '7', [0x0A] = '4', [0x0C] = ',',
    [0x0E] = ':', [0x0F] = '(', [0x10] = '5', [0x11] = '+', [0x12] = ')', [0x13] = '2', [0x15] = '6',
    [0x16] = '0', [0x17] = '1', [0x18] = '9', [0x19] = '?', [0x1C] = '.', [0x1D] = '/', [0x1E] = '=',
};

void ita2_init(struct ita2_enc *e, bool usos) { *e = (struct ita2_enc){ 2, usos, 0 }; }

static int find(const char *tbl, char c)
{
    for (int i = 1; i < 32; i++) if (tbl[i] == c) return i;
    return -1;
}

size_t ita2_encode(struct ita2_enc *e, const char *text, uint8_t *out, size_t n)
{
    size_t at = 0;
    for (const char *p = text; *p; p++) {
        char c = (*p >= 'a' && *p <= 'z') ? (char)(*p - 'a' + 'A') : *p;
        uint8_t codes[2]; size_t k = 0; uint8_t shift = e->shift;
        int l, f;
        if (c == ' ') { codes[k++] = ITA2_SPACE; if (e->usos) shift = 0; }
        else if (c == '\n') { codes[k++] = ITA2_CR; codes[k++] = ITA2_LF; }
        else if (c == '\r') continue;
        else if ((l = find(ita2_letters, c)) > 0) { if (shift != 0) codes[k++] = ITA2_LTRS; codes[k++] = (uint8_t)l; shift = 0; }
        else if ((f = find(ita2_figures, c)) > 0) { if (shift != 1) codes[k++] = ITA2_FIGS; codes[k++] = (uint8_t)f; shift = 1; }
        else { e->skipped++; continue; }
        if (at + k > n) break;
        for (size_t i = 0; i < k; i++) out[at++] = codes[i];
        e->shift = shift;
    }
    return at;
}
