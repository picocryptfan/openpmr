/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/arena: claim, a second claim refused, take and
 * alignment, release, a guard overwrite at either end caught. */
#include "arena.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static uint64_t mem[1024 / 8];

int main(void)
{
    struct arena a;
    CHECK(arena_init(&a, mem, 8) == ARENA_TOO_SMALL);
    CHECK(arena_init(&a, mem, sizeof mem) == ARENA_OK);
    CHECK(a.size == sizeof mem - 2 * ARENA_GUARD_SIZE);
    CHECK(arena_take(&a, ARENA_FT8, 16, 4) == NULL);          /* not claimed */
    CHECK(arena_claim(&a, ARENA_FREE) == ARENA_NOT_OWNER);
    CHECK(arena_claim(&a, ARENA_FT8) == ARENA_OK);
    CHECK(arena_claim(&a, ARENA_FT4) == ARENA_BUSY);           /* a second claim refused */
    CHECK(arena_claim(&a, ARENA_FT8) == ARENA_BUSY);           /* even by the holder */
    CHECK(arena_take(&a, ARENA_FT4, 16, 4) == NULL);           /* not the owner */
    uint8_t *p = arena_take(&a, ARENA_FT8, 3, 1);
    uint8_t *q = arena_take(&a, ARENA_FT8, 8, 8);
    CHECK(p == (uint8_t *)mem + ARENA_GUARD_SIZE);
    CHECK(q && ((uintptr_t)q & 7) == 0 && q == p + 8);
    CHECK(arena_take(&a, ARENA_FT8, 8, 3) == NULL);            /* not a power of two */
    CHECK(arena_take(&a, ARENA_FT8, a.size, 1) == NULL);       /* doesn't fit */
    CHECK(arena_free(&a) == a.size - 16);
    uint8_t *r = arena_take(&a, ARENA_FT8, arena_free(&a), 1); /* exactly fills */
    CHECK(r != NULL && arena_free(&a) == 0);
    memset(r, 0xEE, a.size - 16);                              /* in bounds: guards intact */
    CHECK(a.high == a.size);
    CHECK(arena_release(&a, ARENA_FT4) == ARENA_NOT_OWNER);
    CHECK(arena_release(&a, ARENA_FT8) == ARENA_OK);
    CHECK(arena_release(&a, ARENA_FT8) == ARENA_NOT_OWNER);   /* twice */
    CHECK(a.faults == 0);

    /* the next owner: high-water kept per owner */
    CHECK(arena_claim(&a, ARENA_FT4) == ARENA_OK);
    uint8_t *s = arena_take(&a, ARENA_FT4, 100, 4);
    CHECK(s == (uint8_t *)mem + ARENA_GUARD_SIZE);
    CHECK(a.high_by[ARENA_FT4] == 100 && a.high_by[ARENA_FT8] == a.size);
    s[a.size] = 0;                                             /* overrun into the top guard */
    CHECK(arena_release(&a, ARENA_FT4) == ARENA_GUARD_BROKEN);
    CHECK(a.faults == 1 && a.owner == ARENA_FREE);
    /* repaired: the next claim and release are clean */
    CHECK(arena_claim(&a, ARENA_WSPR) == ARENA_OK);
    CHECK(arena_release(&a, ARENA_WSPR) == ARENA_OK);
    /* an underrun into the bottom guard */
    CHECK(arena_claim(&a, ARENA_SSTV) == ARENA_OK);
    s = arena_take(&a, ARENA_SSTV, 4, 4);
    s[-1] ^= 0xFF;
    CHECK(arena_release(&a, ARENA_SSTV) == ARENA_GUARD_BROKEN);
    CHECK(a.faults == 2);
    /* a break while free (a stray write) is counted at the next claim */
    ((uint8_t *)mem)[0] ^= 1;
    CHECK(arena_claim(&a, ARENA_FT8) == ARENA_OK);
    CHECK(a.faults == 3);
    CHECK(arena_release(&a, ARENA_FT8) == ARENA_OK);

    printf("arena: %s (%d failures)\n", fails ? "FAIL" : "all pass", fails);
    return fails != 0;
}
