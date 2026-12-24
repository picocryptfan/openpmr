/* SPDX-License-Identifier: GPL-3.0-or-later
 * small-fixes-1: the S-meter's search of S_Meter_Cal_dbm, cut from ui_driver.c (SMT_LOOP)
 * with the table (SMT_TAB), run against a copy of the table that ends at a guard page, so
 * a read one past its end stops the run. Every dBm gives the s_count of the reference. */
#define _DEFAULT_SOURCE
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include SMT_TAB

static struct { float dbm; uint32_t s_count; } sm;
static sigjmp_buf jb;

static void on_segv(int sig)
{
    (void)sig;
    siglongjmp(jb, 1);
}

static uint32_t search(const float *S_Meter_Cal_Ptr)
{
    uint32_t s_count = 0;
#include SMT_LOOP
    return s_count;
}

/* the first step whose level is above dbm, or the last one */
static uint32_t reference(const float *t, float dbm)
{
    uint32_t s = 1;
    while (s < S_Meter_Cal_Size && dbm >= t[s])
    {
        s++;
    }
    return s;
}

int main(void)
{
    const long pg = sysconf(_SC_PAGESIZE);
    uint8_t *base = mmap(NULL, 2u * (size_t)pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED || mprotect(base + pg, (size_t)pg, PROT_NONE) != 0)
    {
        printf("smeter loop: no guard page\n");
        return 1;
    }
    float *t = (float *)(base + pg - sizeof S_Meter_Cal_dbm);
    memcpy(t, S_Meter_Cal_dbm, sizeof S_Meter_Cal_dbm);
    signal(SIGSEGV, on_segv);

    unsigned fails = 0, runs = 0;
    for (int i = 0; i < 2 * (int)S_Meter_Cal_Size + 1201; i++)
    {
        /* every table level and the levels between, then -200 to +100 dBm in 0.25 steps */
        float d = i < 2 * (int)S_Meter_Cal_Size
                      ? (i & 1 ? t[i / 2] + 0.5f : t[i / 2])
                      : -200.0f + 0.25f * (float)(i - 2 * (int)S_Meter_Cal_Size);
        sm.dbm = d;
        if (sigsetjmp(jb, 1) != 0)
        {
            printf("FAIL: dbm %.2f read past the table's end\n", (double)d);
            fails++;
            continue;
        }
        uint32_t got = search(t);
        runs++;
        if (got != reference(t, d))
        {
            printf("FAIL: dbm %.2f s_count %u, want %u\n", (double)d, (unsigned)got, (unsigned)reference(t, d));
            fails++;
        }
    }
    printf("smeter loop: %u runs, %u fails\n", runs, fails);
    return fails != 0;
}
