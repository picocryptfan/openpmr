/* The writer program's own flash driver (fw_flash_hw_erase and fw_flash_hw_program, cut from fwprog_main.c by the
 * Makefile), run on the host with memory mapped at the chip's own addresses: the flash's 2 MB and the flash
 * controller's registers. Called past the core's guard, in every mode: sectors 0 and 12-15 (the stock bootloader, our
 * store, the stock's own channels and the unit's calibration) are never erased or programmed, whatever asks. Take a
 * check out of the driver and this fails. */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "fwwriter.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 20) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } } while (0)

#define __DSB() ((void)0)
#define __ISB() ((void)0)
static uint32_t fp_now_ms(void);
static void fp_service(void) { }
int fw_flash_hw_wait(uint32_t bank, uint32_t limit_ms);
#include DRIVER

#define FLASH_AT 0x08000000u
#define FLASH_LEN 0x200000u
static uint8_t *const flash = (uint8_t *)(uintptr_t)FLASH_AT;
static int started;            /* the sector an erase was started on, -1 none (the wait after START reads the time) */
static uint32_t fp_now_ms(void)
{
    for (uint32_t b = 0; b < 2; b++)
        if ((FL_CR(b) & (CR_SER | CR_START)) == (CR_SER | CR_START)) started = (int)(b * 8u + (FL_CR(b) >> 8 & 7u));
    return 0;
}
static void fresh(void) { started = -1; FL_CR(0) = 0; FL_CR(1) = 0; }

static fw_t W;
/* one mode: every sector number, and a word at each sector's ends; top the last sector it may reach */
static void mode(const char *name, void *ctx, uint32_t top)
{
    static const uint32_t odd[] = { 16u, 17u, 25u, 256u + 1u, 0x80000001u, 0xFFFFFFFFu };
    uint8_t w[32];
    memset(w, 0x5A, sizeof w);
    for (uint32_t n = 0; n < 16u; n++) {
        const int may = n >= 1u && n <= top;
        fresh();
        const int r = fw_flash_hw_erase(ctx, n);
        CHECK(may ? r == 0 && started == (int)n : r != 0 && started == -1, "%s: erase of sector %u: %d, started %d", name, (unsigned)n, r, started);
        for (unsigned e = 0; e < 2; e++) {
            const uint32_t a = FLASH_AT + n * FW_SECTOR_SIZE + (e ? FW_SECTOR_SIZE - 32u : 0u);
            memset(flash + (a - FLASH_AT), 0xFF, 32);
            fresh();
            const int p = fw_flash_hw_program(ctx, a, w), wrote = memcmp(flash + (a - FLASH_AT), w, 32) == 0;
            CHECK(may ? p == 0 && wrote : p != 0 && flash[a - FLASH_AT] == 0xFF, "%s: a word at 0x%08x: %d, written %d", name, (unsigned)a, p, wrote);
        }
    }
    for (unsigned i = 0; i < sizeof odd / sizeof odd[0]; i++) {
        fresh();
        CHECK(fw_flash_hw_erase(ctx, odd[i]) != 0 && started == -1, "%s: erase of sector %u refused", name, (unsigned)odd[i]);
    }
    fresh();
    CHECK(fw_flash_hw_program(ctx, FW_APP_BASE + 16u, w) != 0, "%s: a word not on 32 bytes refused", name);
    FL_OPTCR = OPTCR_SWAP_BANK;                      /* the banks swapped: the sector numbers name other addresses */
    fresh();
    CHECK(fw_flash_hw_erase(ctx, 1) != 0 && started == -1 && fw_flash_hw_program(ctx, FW_APP_BASE, w) != 0, "%s: banks swapped: refused", name);
    FL_OPTCR = 0;
}

int main(void)
{
    if (mmap(flash, FLASH_LEN, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)flash
        || mmap((void *)(uintptr_t)FL_BASE, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0)
           != (void *)(uintptr_t)FL_BASE) {
        printf("test_fwprog_flash: FAIL, the chip's addresses can't be mapped here\n");
        return 1;
    }
    memset(flash, 0xFF, FLASH_LEN);
    mode("OpenPMR image", &W, 11);
    mode("no context", NULL, 11);
    W.stock = fw_layout(FW_MODEL_PMR171);
    CHECK(W.stock != NULL, "the PMR-171's row");
    mode("stock, PMR-171", &W, 11);
    /* a row gone wrong reaches nothing at all */
    for (uint32_t last = 0; last < 40u; last++) {
        fw_layout_t bad = *fw_layout(FW_MODEL_PMR171);
        bad.stock_last = (uint8_t)last;
        W.stock = &bad;
        mode("stock, a made-up row", &W, last >= 9u && last <= 11u ? last : 0u);
    }
    for (uint32_t i = 0; i < FW_SECTOR_SIZE; i++)
        if (flash[i] != 0xFF) { CHECK(0, "sector 0 changed at %u", (unsigned)i); break; }
    for (uint32_t i = 12u * FW_SECTOR_SIZE; i < FLASH_LEN; i++)
        if (flash[i] != 0xFF) { CHECK(0, "sectors 12-15 changed at %u", (unsigned)i); break; }
    printf("test_fwprog_flash: %s, %d checks, %d failed\n", fails ? "FAIL" : "ok", checks, fails);
    return fails != 0;
}
