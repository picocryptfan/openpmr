/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8's air-format tables, generated at build time from the JS8Call
 * submodule (third_party/js8call) by tools/js8/gen_tables.py into the build
 * folder. These are only the declarations. */
#ifndef JS8_TABLES_H
#define JS8_TABLES_H
#include <stdint.h>
extern const uint8_t js8_gen[87][11];      /* parity bit i = row i AND the 87 message bits, MSB first */
extern const uint8_t js8_mn[174][3];       /* the checks of each codeword bit */
extern const uint8_t js8_nm_n[87];
extern const uint8_t js8_nm[87][7];        /* the bits of each check */
extern const uint8_t js8_costas[2][3][7];  /* [original, modified][start, middle, end] */
extern const char js8_a64[];               /* the air alphabet: 6 bits a character */
extern const char js8_an[];                /* callsign and grid alphabet */
enum { JS8_CF_AUTO = 1, JS8_CF_BUFFERED = 2, JS8_CF_SNR = 4 };
struct js8_cmd { const char *key; int value; uint8_t flags; };
extern const struct js8_cmd js8_cmds[];
extern const int js8_ncmds;
struct js8_huff { uint8_t ch; uint32_t code; uint8_t len; };
extern const struct js8_huff js8_huff[];
extern const int js8_nhuff;
struct js8_basecall { const char *name; uint32_t off; };   /* the value is NBASECALL + off */
extern const struct js8_basecall js8_basecalls[];
extern const int js8_nbasecalls;
extern const char *const js8_cqs[8];
extern const char *const js8_hbs[8];
extern const char js8_jsc_blob[];
extern const uint32_t js8_jsc_off[];
extern const uint32_t js8_jsc_sorted[];    /* indices in byte order of their words */
extern const uint32_t js8_jsc_n, js8_jsc_maxlen, js8_jsc_blob_size;
#endif
