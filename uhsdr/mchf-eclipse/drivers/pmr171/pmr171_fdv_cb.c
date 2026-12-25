/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: FreeDV 700D's codebooks out of their packed form (pmr171_fdv_cb.h).
 * Each value is a whole number of ten-thousandths: the float division gives the same float the compiler makes of the
 * plain table's decimals, bit for bit (firmware/test/test_fdv700.c checks all of them). */
#include <stdint.h>
#include <string.h>
#include "defines.h"            /* codec2's: struct lsp_codebook, newamp1vq_cb */
#include "pmr171_fdv_cb.h"
/* On the radio in flash sectors 8-11 (.bank2_ro, layout check 5): read only by Pmr171FdvCb_Unpack, in the main loop
 * (Pmr171Fdv700_Tick); the audio interrupt reads the unpacked books in RAM. */
#if defined(PMR171_BOARD) && defined(__arm__)
#define FDV_CB_BANK2 __attribute__((section(".bank2_ro.fdvcb")))
#else
#define FDV_CB_BANK2
#endif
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
    const uint32_t *p = fdv_cb_words;
    uint32_t sum = 0;
    uint64_t acc = 0;
    unsigned have = 0;
    for (unsigned t = 0; t < 2u; t++)
        for (unsigned m = 0; m < CB_M; m++)
        {
            int32_t v1 = 0, v2 = 0;                              /* the last value of the row and the one before it */
            for (unsigned k = 0; k < CB_K; k++)
            {
                if (have < 32u)
                {
                    acc |= (uint64_t)*p++ << have;
                    have += 32u;
                }
                /* Rice code (tools/freedv/pack_newamp1.py): q zeros and a one, then the low bits; 32 at most in all */
                const unsigned low = fdv_cb_col[t][k].k, q = (unsigned)__builtin_ctz((uint32_t)acc);
                const uint32_t u = q << low | ((uint32_t)(acc >> (q + 1u)) & ((1u << low) - 1u));
                acc >>= q + 1u + low;
                have -= q + 1u + low;
                const int32_t n = fdv_cb_col[t][k].mid + ((fdv_cb_col[t][k].a * v1 + fdv_cb_col[t][k].b * v2) >> 5)
                                + (int32_t)(u >> 1 ^ (0u - (u & 1u)));
                v2 = v1;
                v1 = n;
                const float v = (float)n / 10000.0f;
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
