/* SPDX-License-Identifier: GPL-3.0-or-later
 * The mode arena: see arena.h. */
#include "arena.h"
#include <string.h>

static void put_guards(struct arena *a)
{
    const uint32_t g[2] = { ARENA_GUARD, ARENA_GUARD };
    memcpy(a->base, g, sizeof g);
    memcpy(a->base + ARENA_GUARD_SIZE + a->size, g, sizeof g);
}

static int guards_ok(const struct arena *a)
{
    const uint32_t g[2] = { ARENA_GUARD, ARENA_GUARD };
    return memcmp(a->base, g, sizeof g) == 0
        && memcmp(a->base + ARENA_GUARD_SIZE + a->size, g, sizeof g) == 0;
}

enum arena_rc arena_init(struct arena *a, void *mem, size_t bytes)
{
    memset(a, 0, sizeof *a);
    if (!mem || bytes < 2 * ARENA_GUARD_SIZE + 8) return ARENA_TOO_SMALL;
    a->base = mem;
    a->size = (bytes - 2 * ARENA_GUARD_SIZE) & ~(size_t)7;
    put_guards(a);
    return ARENA_OK;
}

enum arena_rc arena_claim(struct arena *a, uint8_t owner)
{
    if (owner == ARENA_FREE || owner >= ARENA_OWNERS) return ARENA_NOT_OWNER;
    if (a->owner != ARENA_FREE) return ARENA_BUSY;
    if (!guards_ok(a)) { a->faults++; put_guards(a); }
    a->owner = owner;
    a->used = 0;
    return ARENA_OK;
}

void *arena_take(struct arena *a, uint8_t owner, size_t bytes, size_t align)
{
    if (owner == ARENA_FREE || a->owner != owner) return NULL;
    if (align < 1) align = 1;
    if (align > 8 || (align & (align - 1))) return NULL;
    size_t at = (a->used + align - 1) & ~(align - 1);
    if (at > a->size || bytes > a->size - at) return NULL;
    a->used = at + bytes;
    if (a->used > a->high) a->high = a->used;
    if (a->used > a->high_by[owner]) a->high_by[owner] = a->used;
    return a->base + ARENA_GUARD_SIZE + at;
}

enum arena_rc arena_release(struct arena *a, uint8_t owner)
{
    if (owner == ARENA_FREE || a->owner != owner) return ARENA_NOT_OWNER;
    a->owner = ARENA_FREE;
    a->used = 0;
    if (!guards_ok(a)) { a->faults++; put_guards(a); return ARENA_GUARD_BROKEN; }
    return ARENA_OK;
}

size_t arena_free(const struct arena *a)
{
    return a->owner == ARENA_FREE ? 0 : a->size - a->used;
}
