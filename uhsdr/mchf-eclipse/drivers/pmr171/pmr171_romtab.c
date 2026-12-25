/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: constant tables built at start from the part of them that can't be worked out (pmr171_romtab.h).
 * Whole words are copied, never computed, so each table comes out bit for bit as in its plain source
 * (firmware/test/test_romtab.c checks every word). */
#include <stddef.h>
#include "pmr171_romtab.h"

/* ITCM, which nothing else in the image uses and no DMA reads: read with no wait states and outside the caches, so
 * never slower than the flash. The update writer's copy goes over it once the interrupts are off (pmr171_fwprog.c). */
#ifdef __arm__
#define ROMTAB_RAM __attribute__((section(".romtab"), aligned(8)))
#define ROMTAB_B2 __attribute__((section(".bank2_ro.romtab")))   /* sectors 8-11: read once, at start (build, below) */
#else
#define ROMTAB_RAM __attribute__((section("romtab"), aligned(8)))   /* the linker names its ends, as the radio's script does */
#define ROMTAB_B2
#define _sromtab __start_romtab
#define _eromtab __stop_romtab
#endif
extern uint64_t _sromtab[], _eromtab[];

/* the readers' const tables; the object is built without LTO, so only the names meet */
#define X(name, n) uint32_t name[n] ROMTAB_RAM;
ROMTAB_ALL(X)
#undef X

#include "pmr171_romtab_data.h"

extern const uint32_t i_rx_FREEDV_700D_coeffs[ROMTAB_TAPS], i_rx_new_coeffs[ROMTAB_TAPS_HI];

#define TOP 0x80000000u

/* sin(2 pi k / 512) from the quarter wave q[0..128] */
static uint32_t sine(const uint32_t *q, uint32_t k)
{
    k &= 511u;
    const uint32_t h = k & 255u, v = q[h <= 128u ? h : 256u - h];
    return k > 256u ? v ^ TOP : v;
}

/* cosine and sine in turn, n pairs once around */
static void twiddle(uint32_t *to, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        to[2 * i] = sine(romtab_quarter_tw, i * (512u / n) + 128u);
        to[2 * i + 1] = sine(romtab_quarter_tw, i * (512u / n));
    }
    to[n + n / 2u] = TOP;                                        /* the library's cosine of 270 degrees is minus zero */
}

static void reversed(uint32_t *to, const uint32_t *from, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) to[i] = from[n - 1u - i];
}

static void build(void)
{
    static const struct { uint32_t *to; uint16_t n, odd; } mirror[] = {
#define X(name, n) { name, n, 0 },
        ROMTAB_MIRROR(X)
#undef X
#define X(name, n) { name, n, 1 },
        ROMTAB_ODD(X)
#undef X
#define X(name, n) { name, 1, 0 }, { name + 1, n - 1, 0 },
        ROMTAB_MIRROR1(X)
#undef X
#define X(name, n) { name, n, 0 },
        ROMTAB_MIRROR_B2(X)
#undef X
    };
    const uint32_t *from = romtab_half;
    for (size_t t = 0; t < sizeof mirror / sizeof mirror[0]; t++) {
        if (mirror[t].to == von_Hann_512) from = romtab_half_b2;       /* the first of ROMTAB_MIRROR_B2 */
        for (uint32_t i = 0; i < (mirror[t].n + 1u) / 2u; i++) {
            mirror[t].to[mirror[t].n - 1u - i] = mirror[t].odd ? *from ^ TOP : *from;
            mirror[t].to[i] = *from++;                             /* last: the middle word keeps its sign */
        }
    }

    reversed(q_rx_FREEDV_700D_coeffs, i_rx_FREEDV_700D_coeffs, ROMTAB_TAPS);
    reversed(q_rx_new_coeffs, i_rx_new_coeffs, ROMTAB_TAPS_HI);

    twiddle(twiddleCoef_512, 512);
    twiddle(twiddleCoef_256, 256);
    twiddle(twiddleCoef_128, 128);
    for (uint32_t i = 0; i < 256u; i++) {
        twiddleCoef_rfft_512[2 * i] = sine(romtab_quarter_tw, i);
        twiddleCoef_rfft_512[2 * i + 1] = sine(romtab_quarter_tw, i + 128u);
    }
    for (uint32_t k = 0; k < 512u; k++) sinTable_f32[k] = sine(romtab_quarter_sin, k);
    sinTable_f32[512] = TOP;                                     /* the plain table ends in minus zero */
}

/* ITCM's error-correcting bits are not set after power-on, so it is first cleared in its own width, 64 bits. */
void Pmr171RomTab_Start(void)
{
    for (volatile uint64_t *p = _sromtab; p < (volatile uint64_t *)_eromtab; p++) *p = 0;
    build();
#ifdef __arm__
    __asm__ volatile ("dsb" : : : "memory");
#endif
}
