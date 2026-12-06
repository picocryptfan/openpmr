/* SPDX-License-Identifier: GPL-3.0-or-later
 * JS8's air-format tables, generated at build time from the JS8Call
 * submodule (third_party/js8call) by tools/js8/gen_tables.py into the build
 * folder. These are only the declarations. */
#ifndef JS8_TABLES_H
#define JS8_TABLES_H
#include <stdint.h>

/* On the radio the word list (blob and both indexes, about 91 KB), the parity matrix and the Huffman codes (main loop only) sits in flash sectors 8-9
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
extern const char js8_jsc_blob[];
/* The word list's index: word i starts JS8_JSC_STEP-checkpoint i / JS8_JSC_STEP's offset, which is js8_jsc_ck[k]
 * (its low 16 bits) plus 64 KB for each js8_jsc_seg entry <= k, then i % JS8_JSC_STEP words on (word_of() in
 * js8_msg.c). 2.7 KB on the radio, where an offset per word took 43 KB. */
#define JS8_JSC_STEP 8
extern const uint16_t js8_jsc_ck[];
extern const uint32_t js8_jsc_seg[];
extern const uint32_t js8_jsc_nseg;
/* An index into the word list. The radio's list is capped (--words 10 800), so its sorted index is uint16_t (21.6 KB, not 43 KB);
 * host builds keep the full 262 144 words. gen_tables.py adds a static assert that the type is wide enough. */
#if defined(JS8_JSC_IDX16) || (defined(PMR171_BOARD) && defined(__arm__))
typedef uint16_t js8_jsc_idx_t;
#else
typedef uint32_t js8_jsc_idx_t;
#endif
extern const js8_jsc_idx_t js8_jsc_sorted[];    /* indices in byte order of their words */
extern const uint32_t js8_jsc_n, js8_jsc_maxlen, js8_jsc_blob_size;
#endif
