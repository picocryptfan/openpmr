/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the sum over the whole firmware image: imgsum/imgsum.c and the fork's drivers/pmr171/pmr171_imgsum_glue.c,
 * over a made-up flash of the real one's size (sectors 1-7, 8-10), read-only while the code runs. */
#define _GNU_SOURCE
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "uhsdr_board.h"
#include "imgsum.h"

#define SECTOR 0x20000u
#define LEN1 (6u * SECTOR + 0xD63Cu)          /* bank 1's piece ends inside sector 7, bank 2's inside sector 10 */
#define LEN2 (2u * SECTOR + 0x1C694u)
#define REC_AT 0x298u
static uint8_t flash1[7u * SECTOR] __attribute__((aligned(4096))), flash2[3u * SECTOR] __attribute__((aligned(4096)));
#define PMR171_IMGSUM_LO1  flash1
#define PMR171_IMGSUM_END1 (flash1 + LEN1)
#define PMR171_IMGSUM_LO2  flash2
#define PMR171_IMGSUM_END2 (flash2 + LEN2)
#define PMR171_IMGSUM_REC  ((const imgsum_rec_t *)(const void *)(flash1 + REC_AT))
#include GLUE_SRC

stub_flash_t stub_flash;
stub_scb_t stub_scb;
stub_dwt_t stub_dwt;
uint32_t HAL_GetTick(void) { return 77u; }
static unsigned masks, n_checks, fails;
static volatile unsigned masked;           /* volatile: a signal handler reads it */
static volatile uint32_t cfsr;             /* the fault status itself (the stub's header says how it is written) */
unsigned stub_settle(void)
{
    if (!(stub_scb.slot[0] & STUB_READ_MARK)) cfsr &= ~stub_scb.slot[0];
    stub_scb.slot[0] = cfsr | STUB_READ_MARK;
    return 0;
}
static uint8_t *bad_page;                  /* t_unreadable's: this page answers its next bad_left reads with a bus fault */
static volatile unsigned bad_left;
void stub_mask(int on)
{
    masks += on != 0; masked = on != 0;
    (void)stub_settle();
    if (!on && bad_left) mprotect(bad_page, 4096, PROT_NONE);
}
#define CHECK(c) do { n_checks++; if (!(c)) { fails++; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

/* zlib's CRC-32, a bit at a time: not the code under test */
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    c = ~c;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c >> 1) ^ ((c & 1u) ? 0xEDB88320u : 0u); }
    return ~c;
}
static imgsum_rec_t *rec(void) { return (imgsum_rec_t *)(void *)(flash1 + REC_AT); }
static void lock(int on);
static uint8_t *stale;                     /* a byte the cache holds wrong: right again once its line is dropped */
static unsigned drops;
void SCB_InvalidateDCache_by_Addr(uint32_t *addr, int32_t bytes)
{   /* as CMSIS's: a line of 32 bytes at addr, addr + 32, ... */
    drops++;
    for (uintptr_t a = (uintptr_t)addr; bytes > 0; a += 32u, bytes -= 32)
        if (stale && a / 32u == (uintptr_t)stale / 32u) { lock(0); *stale ^= 0x10u; stale = NULL; lock(1); }
}
static void lock(int on)
{
    const int p = on ? PROT_READ : PROT_READ | PROT_WRITE;
    if (mprotect(flash1, sizeof flash1, p) || mprotect(flash2, sizeof flash2, p)) { puts("mprotect"); fails++; }
}
static void fill(uint32_t seed)
{
    uint32_t x = seed;
    lock(0);
    memset(flash1, 0xFF, sizeof flash1); memset(flash2, 0xFF, sizeof flash2);
    for (uint32_t i = 0; i < LEN1; i++) { x = x * 1664525u + 1013904223u; flash1[i] = (uint8_t)(x >> 24); }
    for (uint32_t i = 0; i < LEN2; i++) { x = x * 1664525u + 1013904223u; flash2[i] = (uint8_t)(x >> 24); }
    *rec() = pmr171_image_sum;               /* as the linker leaves it */
}
static void put(void)
{
    const size_t hole = (size_t)((uint8_t *)&rec()->state - flash1);
    uint32_t c = crc(0, flash1, hole);
    c = crc(c, flash1 + hole + 8u, LEN1 - hole - 8u);
    rec()->sum = crc(c, flash2, LEN2);
    rec()->state = IMGSUM_PUT;
}
static void start(void)
{
    memset(&sum, 0, sizeof sum); memset((void *)pmr171_imgsum_diag, 0, sizeof pmr171_imgsum_diag);
    memset(&stub_scb, 0, sizeof stub_scb); stub_flash.SR2 = 0; masks = drops = 0; cfsr = 0;
    lock(1);
}
#define TOTAL (LEN1 + LEN2 - 8u)
#define PASSES ((TOTAL + PMR171_IMGSUM_PASS - 1u) / PMR171_IMGSUM_PASS)
#define TWICE ((2u * TOTAL + PMR171_IMGSUM_PASS - 1u) / PMR171_IMGSUM_PASS)   /* the passes of two readings */
/* the main loop: passes until the sum is known (0: it never was) */
static unsigned loop(void)
{
    for (unsigned i = 1; i <= TWICE + 5u; i++) { Pmr171ImgSum_Step(); if (sum.result != IMGSUM_BUSY) return i; }
    return 0;
}

static void t_right(void)
{
    fill(1); put(); start();
    unsigned most = 0, early = 0;
    for (unsigned i = 0; i + 1u < PASSES; i++)
    {
        const unsigned m = masks;
        Pmr171ImgSum_Step();
        if (masks - m > most) most = masks - m;
        early += (unsigned)Pmr171ImgSum_Wrong() + (sum.result != IMGSUM_BUSY);
    }
    CHECK(early == 0);                                              /* not known, and not said to be wrong, before the end */
    CHECK(most * IMGSUM_PIECE <= PMR171_IMGSUM_PASS + 3u * IMGSUM_PIECE);   /* a pass reads its share, no more */
    Pmr171ImgSum_Step();
    CHECK(sum.result == IMGSUM_OK && !Pmr171ImgSum_Wrong() && !Pmr171ImgSum_Finish());
    CHECK(pmr171_imgsum_diag[0] == IMGSUM_OK && pmr171_imgsum_diag[1] == PASSES && pmr171_imgsum_diag[3] == 77u);
    const unsigned m = masks;
    Pmr171ImgSum_Step(); (void)Pmr171ImgSum_Finish();
    CHECK(masks == m && pmr171_imgsum_diag[1] == PASSES && !drops);   /* read once a start, through the cache */
}
static void t_key_up_first(void)
{
    fill(2); put(); start();
    CHECK(Pmr171ImgSum_Finish() == 0 && sum.result == IMGSUM_OK);   /* before any pass */
    CHECK(masks >= TOTAL / IMGSUM_PIECE && !masked);                /* interrupts let in after each piece */
    start(); Pmr171ImgSum_Step(); Pmr171ImgSum_Step();
    CHECK(sum.result == IMGSUM_BUSY && Pmr171ImgSum_Finish() == 0 && sum.result == IMGSUM_OK);
    lock(0); flash2[LEN2 - 1u] ^= 1u; start();
    CHECK(Pmr171ImgSum_Finish() == 1 && Pmr171ImgSum_Wrong());
}
static void t_a_byte(void)     /* one byte in each sector, the record's own words, and the pieces' first and last */
{
    uint8_t *at[24]; unsigned n = 0;
    for (unsigned s = 0; s < 7u; s++) at[n++] = flash1 + s * SECTOR + (s < 6u ? 0x1ABCDu : 0xD000u);
    for (unsigned s = 0; s < 3u; s++) at[n++] = flash2 + s * SECTOR + 0x12345u;
    at[n++] = flash1; at[n++] = flash1 + LEN1 - 1u; at[n++] = flash2; at[n++] = flash2 + LEN2 - 1u;
    at[n++] = (uint8_t *)&rec()->state - 1; at[n++] = (uint8_t *)&rec()->state; at[n++] = (uint8_t *)&rec()->sum;
    at[n++] = (uint8_t *)(rec() + 1);
    fill(3); put();
    for (unsigned i = 0; i < n; i++)
    {
        lock(0); *at[i] ^= 0x10u; start();
        CHECK(loop() != 0 && Pmr171ImgSum_Wrong() && Pmr171ImgSum_Finish() == 1);
        lock(0); *at[i] ^= 0x10u;
    }
    start(); CHECK(loop() == PASSES && Pmr171ImgSum_Finish() == 0);
    lock(0); flash1[LEN1] ^= 1u; flash2[LEN2] ^= 1u; start();       /* past the pieces: not the image's */
    CHECK(loop() == PASSES && Pmr171ImgSum_Finish() == 0);
}
static void t_older_tail(void)     /* a file cut short over an older image: from each sector on, the older one's bytes */
{
    static uint8_t old1[sizeof flash1], old2[sizeof flash2];
    fill(4); put(); memcpy(old1, flash1, sizeof old1); memcpy(old2, flash2, sizeof old2);
    memcpy(old2 + LEN2 - 4u, "\xEF\xBE\xAD\xDE", 4);                /* its last word stands: refusal 78's old check passes */
    for (unsigned s = 1; s < 10u; s++)
    {
        fill(5); memcpy(flash2 + LEN2 - 4u, "\xEF\xBE\xAD\xDE", 4); put();
        if (s < 7u) memcpy(flash1 + s * SECTOR, old1 + s * SECTOR, sizeof old1 - s * SECTOR);
        const unsigned b = s < 7u ? 0u : s - 7u;
        memcpy(flash2 + b * SECTOR, old2 + b * SECTOR, sizeof old2 - b * SECTOR);
        start();
        CHECK(loop() == TWICE && Pmr171ImgSum_Wrong() && Pmr171ImgSum_Finish() == 1);
    }
    fill(5); put(); memset(flash2 + SECTOR, 0xFF, SECTOR); start(); /* a sector never written */
    CHECK(loop() == TWICE && Pmr171ImgSum_Finish() == 1);
}
static void t_no_sum(void)
{
    fill(6); start();                                               /* as linked: a bench build */
    CHECK(loop() == 1u && sum.result == IMGSUM_NONE && !Pmr171ImgSum_Wrong() && Pmr171ImgSum_Finish() == 0 && masks == 1u);
    CHECK(imgsum_step(&sum, NULL, 0, PMR171_IMGSUM_REC, flash_read, 4u) == IMGSUM_NONE && masks == 1u);   /* known: nothing is read again */
    fill(6); put(); rec()->state = 0xFFFFFFFFu; start();            /* neither: not taken for "no sum" */
    CHECK(loop() == 1u && Pmr171ImgSum_Wrong() && Pmr171ImgSum_Finish() == 1);
}
static void t_store_busy(void)     /* bank 2 writing: nothing is read, and a key-up is refused for now, not for good */
{
    static const uint32_t busy[3] = { FLASH_SR_BSY, FLASH_SR_WBNE, FLASH_SR_QW };
    fill(7); put();
    for (unsigned i = 0; i < 3u; i++)
    {
        start(); stub_flash.SR2 = busy[i]; Pmr171ImgSum_Step();
        CHECK(Pmr171ImgSum_Finish() == PMR171_SUM_BUSY && !Pmr171ImgSum_Wrong() && masks == 0);
        stub_flash.SR2 = 0; Pmr171ImgSum_Step(); stub_flash.SR2 = busy[i];
        CHECK(Pmr171ImgSum_Finish() == PMR171_SUM_BUSY && !Pmr171ImgSum_Wrong());
        stub_flash.SR2 = 0;
        CHECK(Pmr171ImgSum_Finish() == 0 && sum.result == IMGSUM_OK);
    }
}

/* A flash word the power cut's write left with two bad bits: a load of it is a bus fault, ignored only with BFHFNMIGN set.
 * The bytes it then gives are the right ones here, so only the fault status can tell. */
static sigjmp_buf bad_jb;
static void bad_read(int sig, siginfo_t *si, void *c)
{
    (void)c;
    if ((uint8_t *)si->si_addr < bad_page || (uint8_t *)si->si_addr >= bad_page + 4096) { signal(sig, SIG_DFL); return; }
    if (!(stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk) || !masked) siglongjmp(bad_jb, 1);
    cfsr |= 0x8200u;
    bad_left--;
    mprotect(bad_page, 4096, PROT_READ);
}
/* One wrong reading: the image is read once more, whole, from the flash itself, before anything is said of it. */
static void t_once_wrong(void)
{
    fill(9); put();
    uint8_t *const at[6] = { flash1, (uint8_t *)&rec()->state, (uint8_t *)&rec()->sum, (uint8_t *)(rec() + 1) + 10u * 64u + 60u,   /* the third line a piece reaches */
                             flash1 + 3u * SECTOR + 77u, flash2 + LEN2 - 1u };
    for (unsigned i = 0; i < 12u; i++)
    {
        lock(0); stale = at[i / 2u]; *stale ^= 0x10u; start();
        unsigned said = 0, n = 0;
        if (i & 1u) said = Pmr171ImgSum_Finish() != 0;              /* a key-up waits for the second one too */
        else while (sum.result == IMGSUM_BUSY && ++n < TWICE + 5u) { Pmr171ImgSum_Step(); said += (unsigned)Pmr171ImgSum_Wrong(); }
        CHECK(sum.result == IMGSUM_OK && sum.again && !said && !stale);
        if (stale) { lock(0); *stale ^= 0x10u; stale = NULL; }
    }
}
static void t_unreadable(void)
{
    struct sigaction sa = { .sa_sigaction = bad_read, .sa_flags = SA_SIGINFO }, was;
    uint8_t *const pages[3] = { flash1, flash1 + 3u * SECTOR, flash2 + 2u * SECTOR };
    fill(8); put();
    sigaction(SIGSEGV, &sa, &was);
    for (unsigned i = 0; i < 3u; i++)
    {
        start(); bad_page = pages[i]; bad_left = 2; mprotect(bad_page, 4096, PROT_NONE);
        cfsr = 0x02000000u;                                         /* another fault's bit: not this code's to clear */
        volatile int faulted = 0;
        if (sigsetjmp(bad_jb, 1)) faulted = 1; else (void)loop();
        mprotect(bad_page, 4096, PROT_READ);
        CHECK(!faulted && Pmr171ImgSum_Wrong() && Pmr171ImgSum_Finish() == 1 && !masked);
        CHECK(!(stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk));
        CHECK(!bad_left && stub_settle() == 0 && cfsr == 0x02000000u);   /* the bus fault it ignored is not left for anyone to find */
        start(); bad_left = 1; mprotect(bad_page, 4096, PROT_NONE); faulted = 0;    /* once only: the second reading is right */
        if (sigsetjmp(bad_jb, 1)) faulted = 1; else (void)loop();
        CHECK(!faulted && sum.again && sum.result == IMGSUM_OK && Pmr171ImgSum_Finish() == 0);
        bad_left = 0; mprotect(bad_page, 4096, PROT_READ);
    }
    start(); cfsr = 0x02008200u;           /* a bus fault from before, the start-up's RAM probe say: not this read's */
    CHECK(loop() == PASSES && sum.result == IMGSUM_OK && !sum.again && cfsr == 0x02000000u);
    sigaction(SIGSEGV, &was, NULL);
}

int main(void)
{
    CHECK(crc(0, (const uint8_t *)"123456789", 9) == 0xCBF43926u);
    CHECK(!memcmp(&pmr171_image_sum, "OPMIMSUM", 8) && pmr171_image_sum.state == IMGSUM_NOT_PUT);   /* what image_sum.py looks for */
    t_right(); t_key_up_first(); t_a_byte(); t_older_tail(); t_no_sum(); t_store_busy(); t_once_wrong(); t_unreadable();
    printf("imgsum: %u checks, %u failed\n", n_checks, fails);
    return fails != 0;
}
