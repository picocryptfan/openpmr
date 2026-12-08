/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's channel store glue (drivers/pmr171/pmr171_chan_glue.c)
 * over sectors 12-14 mapped at their real address. An unreadable flash word is a
 * 4 KB page with no access: a plain load of it faults (the case dies by SIGSEGV,
 * as the radio would), and the probe stubs report it without a load. Each case
 * runs in a child process. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "uhsdr_board.h"
#include GLUE_SRC

#define WIN 0x08180000u                      /* sectors 12-14 */
#define WIN_SIZE (3u * CHANSTORE_SECTOR_SIZE)
struct stub_ts ts;
static uint32_t bad;                         /* an unreadable flash word's address, 0: none */
static uint32_t faults;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("    line %d: %s\n", __LINE__, #c); fails++; return; } } while (0)

uint32_t HAL_GetTick(void) { return 0; }
uint32_t Pmr171Fault_BootFaults(void) { return faults; }
static uint32_t store_faults;
uint32_t Pmr171Fault_StoreFaults(void) { return store_faults; }
void Pmr171Fault_StoreBegin(void) {}
void Pmr171Fault_StoreEnd(void) {}
void Pmr171Fault_BootDone(void) {}
int Pmr171Flash_Readable(uint32_t addr, uint32_t len) { return !(bad && bad - addr < len); }
int Pmr171Flash_ChanReadable(uint32_t addr) { return Pmr171Flash_Readable(addr, 32); }
/* store-v2: no old settings page here */
int Pmr171Flash_V1Setting(uint16_t id, uint16_t* value) { (void)id; (void)value; return 0; }
int Pmr171Flash_V1Key(uint8_t slot, uint8_t rec[48]) { (void)slot; memset(rec, 0, 48); return -1; }
int Pmr171Flash_ChanErase(uint32_t sector)
{
    if (sector != 12 && sector != 13) return -1;
    memset((void*)(uintptr_t)(0x08000000u + sector * CHANSTORE_SECTOR_SIZE), 0xFF, CHANSTORE_SECTOR_SIZE);
    return 0;
}
int Pmr171Flash_ChanProgram(uint32_t addr, const uint32_t* words)
{
    uint8_t* p = (uint8_t*)(uintptr_t)addr;
    if (addr < WIN || addr >= 0x081C0000u || addr % 32) return -1;
    for (int i = 0; i < 32; i++) if (p[i] != 0xFF) return -1;
    memcpy(p, words, 32);
    return 0;
}

static void unreadable(uint32_t addr)
{
    bad = addr;
    mprotect((void*)(uintptr_t)(addr & ~0xFFFu), 4096, PROT_NONE);
}

static void rec_fill(chan_record_t* r, uint8_t v) { memset(r, v, sizeof *r); }

/* finding 2: a double ECC word in sector 14 means no block, not a fault */
static void case_import_unreadable(void)
{
    unreadable(CALIB_STORE_ADDR);
    Pmr171Chan_Init();
    CHECK(cs_open && import_skipped == 0);
    chan_record_t r, back;
    rec_fill(&r, 0x11); rec_fill(&back, 0);
    CHECK(Pmr171Chan_Backend()->store(3, &r) == 0);
    Pmr171Chan_Backend()->load(3, &back);
    CHECK(!memcmp(&r, &back, sizeof r));
}

/* note 7: the menu import keeps the waiting saves when it won't run */
static void case_menu_import_keeps(void)
{
    Pmr171Chan_Init();                       /* sector 14 blank: no stock block */
    CHECK(cs_open);
    chan_record_t r, back;
    rec_fill(&r, 0x22); rec_fill(&back, 0);
    CHECK(wait_save(5, &r) == 0 && n_waiting == 1);
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171Chan_ImportStock() == 0);
    CHECK(n_waiting == 1);
    Pmr171Chan_Backend()->load(5, &back);
    CHECK(!memcmp(&r, &back, sizeof r));
    unreadable(CALIB_STORE_ADDR + 0x1000u);  /* unreadable: refused before calib_parse reads it */
    CHECK(Pmr171Chan_ImportStock() == 0 && n_waiting == 1);
}

/* store-v2-fix 1: three boot faults outside the store's code leave it open; three in it close it, TX off */
static void case_boot_faults(void)
{
    faults = 3;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(7, 70) == 0);
}
static void case_store_faults(void)
{
    store_faults = 3;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Store_SetPut(7, 70) != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "TX OFF"));
}
static const struct { const char* name; void (*fn)(void); } cases[] = {
    { "import: an unreadable word in sector 14", case_import_unreadable },
    { "menu import: waiting saves kept when it won't run", case_menu_import_keeps },
    { "store-v2-fix 1: faults outside the store leave it open", case_boot_faults },
    { "store-v2-fix 1: faults in the store close it, TX off", case_store_faults },
};

int main(void)
{
    void* m = mmap((void*)(uintptr_t)WIN, WIN_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != (void*)(uintptr_t)WIN) { printf("chan glue: can't map sectors 12-14\n"); return 2; }
    memset(m, 0xFF, WIN_SIZE);
    int passed = 0, n = (int)(sizeof cases / sizeof cases[0]);
    for (int i = 0; i < n; i++) {
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) { alarm(60); cases[i].fn(); fflush(stdout); _exit(fails ? 1 : 0); }
        int st = 0;
        waitpid(pid, &st, 0);
        if (WIFEXITED(st) && WEXITSTATUS(st) == 0) passed++;
        else if (WIFSIGNALED(st)) printf("  FAIL %s (signal %d)\n", cases[i].name, WTERMSIG(st));
        else printf("  FAIL %s\n", cases[i].name);
    }
    printf("chan glue: %d/%d cases passed\n", passed, n);
    return passed == n ? 0 : 1;
}
