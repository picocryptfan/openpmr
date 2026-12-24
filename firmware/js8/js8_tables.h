/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8's air-format tables, generated at build time from the JS8Call
 * submodule (third_party/js8call) by tools/js8/gen_tables.py into the build
 * folder. These are only the declarations. */
#ifndef JS8_TABLES_H
#define JS8_TABLES_H
#include <stdint.h>

/* On the radio the word list (about 64 KB), the parity matrix and the Huffman codes (main loop only) sits in flash sectors 8-9
 * (bank 2, 0x08100000), not in bank 1 with the code: the PMR-171 linker script's .bank2_ro
 * and its rule (read only from the main loop). Elsewhere it is plain const data. */
#if defined(PMR171_BOARD) && defined(__arm__)
#define JS8_BANK2 __attribute__((section(".bank2_ro.js8")))
#else
#define JS8_BANK2
#endif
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
/* The word list: any set of JS8Call's 262,144 words without its grids, which go by the rule below. The words are in
 * byte order, packed first bit highest, JS8_JSC_STEP to a group and each group from a byte's start: a Huffman code for
 * the letters a word shares with the one before it (none in a group's first), then one a letter. A letter's code is
 * in the table js8_jsc_ctx gives for the letter before it; its symbol is the letter, 0 at the word's end, or 1 with
 * 8 bits after it for any other character. The shared counts have the last table. 3 bytes of padding. */
#define JS8_JSC_WMAX 26   /* the longest word, in characters */
#define JS8_JSC_STEP 30
#define JS8_JSC_CTX 5     /* the letters' tables */
#define JS8_JSC_SYMS 28   /* symbols to a table */
#define JS8_JSC_LMAX 15   /* the longest code, in bits */
extern const uint8_t js8_jsc_blob[];
extern const uint16_t js8_jsc_ck[];        /* group k's byte offset: its low 16 bits, plus 64 KB for each js8_jsc_seg entry <= k */
extern const uint32_t js8_jsc_seg[];
extern const uint32_t js8_jsc_nseg;
extern const uint16_t js8_jsc_lim[JS8_JSC_CTX + 1][JS8_JSC_LMAX + 1];   /* the codes of n bits or fewer are those below lim[n], as JS8_JSC_LMAX bits */
extern const uint8_t js8_jsc_cum[JS8_JSC_CTX + 1][JS8_JSC_LMAX + 1];    /* how many they are */
extern const uint8_t js8_jsc_sym[JS8_JSC_CTX + 1][JS8_JSC_SYMS];        /* the symbols in code order */
extern const uint8_t js8_jsc_ctx[27];      /* a letter's table by the one before it: A to Z, then any other and a word's start */
/* Each word's index in JS8Call's list, beside it in the same order: its low 8 bits, and the js8_jsc_hbits above them
 * packed with 3 bytes of padding. Apart, so a received index is looked for sixteen words at a time. */
extern const uint8_t js8_jsc_lo[], js8_jsc_hi[];
extern const uint32_t js8_jsc_hbits;
extern const uint32_t js8_jsc_n, js8_jsc_maxlen;
extern const uint8_t js8_jsc_ok[];         /* 32 bytes: bit c % 8 of byte c / 8 is set when JS8 has a code for character c */
/* The grids in JS8Call's list: 100 squares to a field from JS8_GRID0 on, the fields the bits of js8_grid_f (a word a
 * first letter, bit 0 for the second letter A) in A to Z order. The 32 places from JS8_GRID_HOLE on, where BO60 to
 * BO91 would be, hold accented letters, kept as words. RR73 is a word of its own. */
#define JS8_GRID0 10144u
#define JS8_GRID_HOLE 10704u
#define JS8_GRID_HOLES 32u
extern const uint32_t js8_grid_f[];
#endif
