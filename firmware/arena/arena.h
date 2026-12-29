/* SPDX-License-Identifier: GPL-3.0-or-later
 * The mode arena (roadmap 76): one fixed region of RAM shared by the modes
 * that need a large working set (FT8, FT4, WSPR, SSTV). One owner at
 * a time claims it, lays its working set out inside with arena_take (no
 * allocation), and releases it. A guard word at each end is checked on
 * release and on the next claim, so an overrun by the last owner is caught. */
#ifndef ARENA_H
#define ARENA_H
#include <stddef.h>
#include <stdint.h>

#define ARENA_GUARD      0x4D4F4445u   /* "MODE" */
#define ARENA_GUARD_SIZE 8u            /* bytes at each end: the word twice */

enum arena_owner {
    ARENA_FREE = 0, ARENA_FT8, ARENA_FT4, ARENA_WSPR, ARENA_FREEDV /* reserved: no FreeDV since freedv-out */, ARENA_SSTV, ARENA_JS8, ARENA_WEFAX, ARENA_OLIVIA, ARENA_FT2,
    ARENA_OWNERS
};

enum arena_rc {
    ARENA_OK = 0,
    ARENA_BUSY,        /* claim refused: another owner holds it */
    ARENA_NOT_OWNER,   /* release or take by someone who doesn't hold it */
    ARENA_GUARD_BROKEN,/* a guard word was overwritten: the owner overran */
    ARENA_TOO_SMALL,   /* the region can't hold the guards */
};

struct arena {
    uint8_t *base;     /* the whole region, guards included */
    size_t   size;     /* bytes between the guards */
    size_t   used;     /* the current owner's take so far */
    size_t   high;     /* high-water mark over every owner since init */
    size_t   high_by[ARENA_OWNERS];
    uint8_t  owner;
    uint16_t faults;   /* guard breaks seen */
};

/* mem should be 8-byte aligned; bytes includes the two guards */
enum arena_rc arena_init(struct arena *a, void *mem, size_t bytes);
/* claim the region for owner: ARENA_BUSY when someone holds it; a guard
 * broken since the last release is counted and repaired first */
enum arena_rc arena_claim(struct arena *a, uint8_t owner);
/* carve bytes (aligned to align, a power of two up to 8) from the claimed
 * region; NULL when the owner doesn't hold it or it doesn't fit */
void *arena_take(struct arena *a, uint8_t owner, size_t bytes, size_t align);
/* give the region back; ARENA_GUARD_BROKEN when a guard was overwritten
 * (the region is still released and the guards rewritten) */
enum arena_rc arena_release(struct arena *a, uint8_t owner);
/* bytes left for the current owner */
size_t arena_free(const struct arena *a);
#endif
