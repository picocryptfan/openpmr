/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: FreeDV 700D's codebooks out of their packed form (pmr171_fdv_cb.h).
 * Each value is a whole number of ten-thousandths: the float division gives the same float the compiler makes of the
 * plain table's decimals, bit for bit (firmware/test/test_fdv700.c checks all of them). */
#include <stdint.h>
#include <string.h>
#include "defines.h"            /* codec2's: struct lsp_codebook, newamp1vq_cb */
#include "pmr171_fdv_cb.h"
#include "pmr171_fdv_cb_data.h"

#define CB_K 20
#define CB_M 512

struct lsp_codebook newamp1vq_cb[3] = {
    { CB_K, 9, CB_M, NULL },
    { CB_K, 9, CB_M, NULL },
    { 0, 0, 0, NULL }
};

int Pmr171FdvCb_Unpack(float *out)
{
    static const uint32_t *const words[2] = { fdv_cb_words0, fdv_cb_words1 };
    uint32_t sum = 0;
    for (unsigned t = 0; t < 2u; t++)
    {
        const uint32_t *p = words[t];
        uint64_t acc = 0;
        unsigned have = 0;
        for (unsigned m = 0; m < CB_M; m++)
            for (unsigned k = 0; k < CB_K; k++)
            {
                const unsigned w = fdv_cb_width[t][k];
                if (have < w)
                {
                    acc |= (uint64_t)*p++ << have;
                    have += 32u;
                }
                const float v = (float)(fdv_cb_low[t][k] + (int32_t)((uint32_t)acc & ((1u << w) - 1u))) / 10000.0f;
                acc >>= w;
                have -= w;
                uint32_t b;
                memcpy(&b, &v, sizeof b);
                sum = (sum << 1 | sum >> 31) ^ b;
                *out++ = v;
            }
    }
    return sum == FDV_CB_SUM;
}

void Pmr171FdvCb_Set(const float *tables)
{
    /* the codec runs in PendSV, over the main loop: the floats are in place before the books point at them, and
     * book 1, which Pmr171FdvCb_IsSet looks at, is set last and cleared first */
    __asm__ volatile("" ::: "memory");
    if (!tables) newamp1vq_cb[1].cb = NULL;
    __asm__ volatile("" ::: "memory");
    newamp1vq_cb[0].cb = tables;
    __asm__ volatile("" ::: "memory");
    if (tables) newamp1vq_cb[1].cb = tables + CB_K * CB_M;
    __asm__ volatile("" ::: "memory");
}

int Pmr171FdvCb_IsSet(void)
{
    return *(const float *volatile *)&newamp1vq_cb[1].cb != NULL;
}
