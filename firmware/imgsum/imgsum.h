/* SPDX-License-Identifier: GPL-3.0-or-later
 * imgsum: a CRC-32 over the whole firmware image, put in it by tools/image_sum.py after the link and checked by the
 * radio in its main loop, a part per pass (drivers/pmr171/pmr171_imgsum_glue.c). It finds what the image's last word
 * (PMR171_IMAGE_LAST) can't: a file that was cut short over an older image, whose last word still stands, and a part that
 * was never written.
 *
 * The record sits right after the vector table, in the same sector as the code that starts, so a new image's start always
 * brings its own record. Its four addresses are the image's two pieces, bank 1's and bank 2's; the gap between them holds
 * nothing and isn't in the sum. The sum covers every byte of both pieces but the record's last two words. */
#ifndef IMGSUM_H
#define IMGSUM_H
#include <stdint.h>

#define IMGSUM_MAGIC0 0x494D504Fu   /* "OPMI" in memory order */
#define IMGSUM_MAGIC1 0x4D55534Du   /* "MSUM" */
#define IMGSUM_NOT_PUT 0x454E4F4Eu  /* "NONE": as the linker leaves it, an image the tool never saw (a bench build) */
#define IMGSUM_PUT     0x314D5553u  /* "SUM1": sum holds the CRC-32 */

typedef struct {
    uint32_t magic[2];
    const void *lo1, *end1, *lo2, *end2;
    uint32_t state, sum;            /* in this order, last: the two words the sum leaves out */
} imgsum_rec_t;

typedef struct { uintptr_t lo, end; } imgsum_run_t;         /* addresses (32 bits on the radio), both on 4 bytes */

enum { IMGSUM_BUSY = 0, IMGSUM_OK, IMGSUM_NONE, IMGSUM_WRONG };

/* Copies bytes (a multiple of 4, at most IMGSUM_PIECE) to RAM: 0 done, 1 not now (asked again later), -1 can't be read. */
#define IMGSUM_PIECE 64u
typedef int (*imgsum_read_t)(uint32_t *to, const void *from, uint32_t bytes);

typedef struct {
    uint32_t crc, want;
    uintptr_t at;                   /* the next byte of run, 0 before its first */
    uint8_t run, known, result;     /* all 0: not started */
    uint8_t again;                  /* 1: the first reading was wrong, this is the second */
} imgsum_t;

/* Reads up to bytes more (a multiple of 4) and returns the result so far; once it isn't IMGSUM_BUSY, it stays. A
 * wrong first reading is told to nobody: it starts over, whole, and only a second wrong one is IMGSUM_WRONG. */
int imgsum_step(imgsum_t *s, const imgsum_run_t *run, unsigned runs, const imgsum_rec_t *rec, imgsum_read_t rd, uint32_t bytes);

#endif
