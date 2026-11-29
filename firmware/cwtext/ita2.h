/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: RTTY's encoder, text to ITA2 (Baudot) codes with the letters and figures
 * shifts, for the RTTY preset messages. Unshift on space is a setting: with it, the receiver goes
 * back to letters after each space, so a figure after a space needs FIGS again. Portable C11. */
#ifndef ITA2_H
#define ITA2_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ITA2_LF    0x02u
#define ITA2_SPACE 0x04u
#define ITA2_CR    0x08u
#define ITA2_FIGS  0x1Bu
#define ITA2_LTRS  0x1Fu

struct ita2_enc { uint8_t shift; bool usos; uint32_t skipped; }; /* shift: 0 letters, 1 figures, 2 not sent yet */

extern const char ita2_letters[32], ita2_figures[32]; /* by code, 0 for none */
void ita2_init(struct ita2_enc *e, bool usos);
/* Codes for the text, a new line as CR LF; characters ITA2 lacks are skipped and counted. Returns
 * the codes written; it stops before a character whose codes don't fit. */
size_t ita2_encode(struct ita2_enc *e, const char *text, uint8_t *out, size_t n);

#endif
