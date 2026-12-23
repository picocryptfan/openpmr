/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: a small image for the negative tests of tools/devpeek-secrets.py, built by devpeek-negtest.sh with
 * the firmware's own linker script and -flto. Without a -D it is the positive case. */
#include "devpeek.h"

struct inner { uint8_t key[32]; };
struct secret { int n; struct inner in[2]; };       /* the names file has "type inner" */
extern const dpk_no_t dpk_no_all[];
volatile uint32_t in, sink;

#ifndef NO_ENTRY_TYPE
#define HIDE_TYPE(v) DPK_NO(v)
#else
#define HIDE_TYPE(v) _Static_assert(1, "")
#endif
#ifndef NO_ENTRY_BYTES
#define HIDE_BYTES(v) DPK_NO(v)
#else
#define HIDE_BYTES(v) _Static_assert(1, "")
#endif

static struct secret held;
HIDE_TYPE(held);
#ifdef NEW_TYPED
static struct secret fresh;                         /* a new static of a secret's type, with no DPK_NO */
#endif
#ifdef NEW_BYTES
static char passphrase[24];                         /* a new buffer in a file whose buffers are all looked at */
#endif
#ifdef NEW_GRID
static volatile uint8_t slots[4][8];
#endif
#ifdef NEW_PIXELS
static uint16_t pixels[4][8];                       /* no bytes, so only its own line in the names file finds it */
#endif
static uint8_t spectrum[64];                        /* named open */
static struct { struct secret *p; uint8_t few[15]; } fine;   /* a pointer to a secret, and 15 bytes: neither is one */
#ifdef PART
static uint32_t words[8];
__attribute__((used, section(".dpk_no"), aligned(4))) static const dpk_no_t dpk_no_words = { words, 16 };
#endif

__attribute__((noinline)) static uint32_t seal(uint32_t x)
{
    static uint8_t plain[32];                       /* inside a function, as the seal's own buffer is */
    HIDE_BYTES(plain);
    plain[x & 31u] = (uint8_t)x;
    return plain[(x >> 5) & 31u];
}

__attribute__((used, section(".dpk_no_end"), aligned(4))) static const dpk_no_t dpk_no_end = DPK_NO_END;

__attribute__((used, noreturn)) void Reset_Handler(void)
{
    for (;;) {
        const uint32_t x = in;
        held.in[x & 1u].key[x & 31u] = (uint8_t)x;
        spectrum[x & 63u] = (uint8_t)x;
        fine.p = &held;
        fine.few[x & 7u] = (uint8_t)x;
#ifdef NEW_TYPED
        fresh.in[1].key[x & 31u] = (uint8_t)x; sink = fresh.in[1].key[in & 31u];
#endif
#ifdef NEW_BYTES
        passphrase[x & 15u] = (char)x; sink = (uint32_t)passphrase[in & 15u];
#endif
#ifdef NEW_GRID
        slots[x & 3u][1] = (uint8_t)x; sink = slots[in & 3u][1];
#endif
#ifdef NEW_PIXELS
        pixels[x & 3u][1] = (uint16_t)x; sink = pixels[in & 3u][1];
#endif
#ifdef PART
        words[x & 7u] = x; sink = words[in & 7u];
#endif
        sink = seal(x) + held.in[0].key[in & 31u] + spectrum[in & 63u] + fine.few[in & 7u] + (uint32_t)(fine.p == &held);
        for (const volatile dpk_no_t *p = dpk_no_all; p->n; p++) sink = p->n;
    }
}
