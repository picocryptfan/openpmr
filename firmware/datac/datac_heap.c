/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "datac_heap.h"
#include <string.h>

#define HDR 16u /* keeps malloc's 16-byte alignment */
void *__real_malloc(size_t n);
void *__real_realloc(void *p, size_t n);
void __real_free(void *p);
void *__wrap_malloc(size_t n);
void *__wrap_calloc(size_t k, size_t n);
void *__wrap_realloc(void *p, size_t n);
void __wrap_free(void *p);

struct datac_heap datac_heap;

void datac_heap_mark(void) { datac_heap.peak = datac_heap.cur; }

static void *note(unsigned char *b, size_t n)
{
    if (!b) return NULL;
    memcpy(b, &n, sizeof n);
    datac_heap.cur += n;
    datac_heap.calls++;
    if (datac_heap.cur > datac_heap.peak) datac_heap.peak = datac_heap.cur;
    return b + HDR;
}

void *__wrap_malloc(size_t n) { return note(__real_malloc(n + HDR), n); }

void *__wrap_calloc(size_t k, size_t n)
{
    if (n && k > ((size_t)-1 - HDR) / n) return NULL;
    void *p = __wrap_malloc(k * n);
    if (p) memset(p, 0, k * n);
    return p;
}

void __wrap_free(void *p)
{
    if (!p) return;
    unsigned char *b = (unsigned char *)p - HDR;
    size_t n;
    memcpy(&n, b, sizeof n);
    datac_heap.cur -= n;
    __real_free(b);
}

void *__wrap_realloc(void *p, size_t n)
{
    if (!p) return __wrap_malloc(n);
    unsigned char *b = (unsigned char *)p - HDR;
    size_t old;
    memcpy(&old, b, sizeof old);
    unsigned char *nb = __real_realloc(b, n + HDR);
    if (!nb) return NULL;
    datac_heap.cur -= old;
    return note(nb, n);
}
