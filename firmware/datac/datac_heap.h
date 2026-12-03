/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host only: a counting allocator. Linked with -Wl,--wrap=malloc,--wrap=calloc,
 * --wrap=realloc,--wrap=free it sees every allocation codec2 and datac make,
 * and keeps the bytes held now and the high-water mark. */
#ifndef DATAC_HEAP_H
#define DATAC_HEAP_H
#include <stddef.h>
struct datac_heap { size_t cur, peak, calls; };
extern struct datac_heap datac_heap;
/* start a new high-water mark from the bytes held now */
void datac_heap_mark(void);
#endif
