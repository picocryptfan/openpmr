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
static uint32_t store_faults;
static int mark, begins, unmarked, cleared, prog_fail;
static uint32_t erased;
uint32_t Pmr171Fault_StoreFaults(void) { return store_faults; }
void Pmr171Fault_StoreBegin(void) { mark = 1; begins++; }
void Pmr171Fault_StoreEnd(void) { mark = 0; }
void Pmr171Fault_StoreClear(void) { cleared++; store_faults = 0; }
void Pmr171Fault_BootDone(void) {}
int Pmr171Flash_Readable(uint32_t addr, uint32_t len) { if (!mark) unmarked++; return !(bad && bad - addr < len); }
int Pmr171Flash_ChanReadable(uint32_t addr) { return Pmr171Flash_Readable(addr, 32); }
/* store-v2: no old settings page here */
int Pmr171Flash_V1Setting(uint16_t id, uint16_t* value) { (void)id; (void)value; return 0; }
int Pmr171Flash_V1Key(uint8_t slot, uint8_t rec[48]) { (void)slot; memset(rec, 0, 48); return -1; }
int Pmr171Flash_ChanErase(uint32_t sector)
{
    if (sector != 12 && sector != 13) return -1;
    erased |= 1u << sector;
    memset((void*)(uintptr_t)(0x08000000u + sector * CHANSTORE_SECTOR_SIZE), 0xFF, CHANSTORE_SECTOR_SIZE);
    return 0;
}
int Pmr171Flash_ChanProgram(uint32_t addr, const uint32_t* words)
{
    uint8_t* p = (uint8_t*)(uintptr_t)addr;
    if (addr < WIN || addr >= 0x081C0000u || addr % 32 || prog_fail) return -1;
    if (!mark) unmarked++;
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
/* store-v2-fix-3 1: the migration's copy fails: the note says TX is off and a restart tries again */
static void case_not_moved(void)
{
    prog_fail = 1;
    CHECK(Pmr171Store_Open() != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "NOT MOVED") && strstr(n, "TX OFF") && strstr(n, "RESTART"));
}
/* store-v3-fix-3 2 (store-v3-review finding 2): a read-only store with no CHS2 copy (store-v2's 0x82
 * header) isn't up: the config store is ERROR, so TX is refused (17), and the note says TX is off */
static void case_readonly_no_copy(void)
{
    uint8_t* h = (uint8_t*)(uintptr_t)WIN;
    const uint32_t m = CHANSTORE_MAGIC, gen = 1;
    memcpy(h, &m, 4); memcpy(h + 4, &gen, 4);
    h[8] = 1000 & 0xFF; h[9] = 1000 >> 8; h[10] = 116; h[11] = 0;
    h[12] = CHANSTORE_MODEL_PMR171; h[13] = CHANSTORE_EXT_SIZE; h[14] = 0x82;
    const uint32_t c = chanstore_crc32(h, 28);
    memcpy(h + 28, &c, 4);
    CHECK(Pmr171Store_Open() != 0 && chs2_readonly(&cs) && !chs2_in_use(&cs) && Pmr171Chan_IsChs2() == 0);
    CHECK(Pmr171Store_SetPut(7, 70) != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "READ ONLY") && strstr(n, "TX OFF"));
}
/* and a healthy CHS2 store is up (config store FLASH: never 17), its note not TX OFF */
static void case_chs2_up(void)
{
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_IsChs2() == 1 && !chs2_readonly(&cs));
    const char* n = Pmr171Chan_Note();
    CHECK(!n || !strstr(n, "TX OFF"));
}
/* store-v2-fix-3 2: every use of the store is inside the fault path's store mark, once each */
static void case_mark_whole(void)
{
    uint16_t v = 0;
    uint8_t k[48];
    chan_record_t r;
    rec_fill(&r, 0x21);
    CHECK(Pmr171Store_Open() == 0 && begins == 1);
    CHECK(Pmr171Store_SetPut(7, 70) == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == 70);
    memset(k, 0x5A, sizeof k);
    CHECK(Pmr171Store_KeyPut(1, k) == 0 && Pmr171Store_KeyGet(1, k) == 1);
    CHECK(Pmr171Chan_Backend()->store(3, &r) == 0);
    Pmr171Chan_Backend()->load(3, &r);
    Pmr171Chan_Poll();
    Pmr171Chan_PowerOff();
    CHECK(begins == 9 && mark == 0 && unmarked == 0);
}
/* store-v2-fix-3 5: Reset store does nothing to an open store */
static void case_reset_open(void)
{
    uint16_t v = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(7, 70) == 0);
    erased = 0;
    CHECK(Pmr171Chan_Closed() == 0 && Pmr171Chan_ResetStore() == 0);
    CHECK(erased == 0 && cleared == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == 70);
}
/* store-v2-fix-3 5: on a closed store it erases 12 and 13 only and clears the fault count */
static void case_reset_closed(void)
{
    uint8_t* s12 = (uint8_t*)(uintptr_t)WIN;
    uint8_t* s14 = s12 + 2u * CHANSTORE_SECTOR_SIZE;
    memset(s12, 0x00, 64); memset(s12 + CHANSTORE_SECTOR_SIZE, 0x00, 64); s14[100] = 0x42;
    store_faults = 3;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 1);
    CHECK(Pmr171Chan_ResetStore() == 1);
    CHECK(erased == (1u << 12 | 1u << 13) && cleared == 1 && store_faults == 0);
    CHECK(s12[0] == 0xFF && s12[63] == 0xFF && s12[CHANSTORE_SECTOR_SIZE] == 0xFF && s14[100] == 0x42);
}
void NVIC_SystemReset(void) { }   /* Pmr171Chan_Restart: not called by these cases */
/* store-v2-fix-5 6: in TX, Reset store erases nothing and keeps the count (its only TX guard) */
static void case_reset_tx(void)
{
    uint8_t* s12 = (uint8_t*)(uintptr_t)WIN;
    memset(s12, 0x00, 64); memset(s12 + CHANSTORE_SECTOR_SIZE, 0x00, 64);
    store_faults = 3;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 1);
    erased = 0; cleared = 0; ts.txrx_mode = TRX_MODE_TX;
    const int r = Pmr171Chan_ResetStore();
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(r == 0 && erased == 0 && cleared == 0 && store_faults == 3 && s12[0] == 0x00);
}
static const struct { const char* name; void (*fn)(void); } cases[] = {
    { "import: an unreadable word in sector 14", case_import_unreadable },
    { "menu import: waiting saves kept when it won't run", case_menu_import_keeps },
    { "store-v2-fix 1: faults outside the store leave it open", case_boot_faults },
    { "store-v3-fix-3 2: read only with no CHS2 copy: not up, TX off", case_readonly_no_copy },
    { "store-v3-fix-3 2: a healthy CHS2 store is up", case_chs2_up },
    { "store-v2-fix 1: faults in the store close it, TX off", case_store_faults },
    { "store-v2-fix-3 1: not moved: TX off, a restart retries", case_not_moved },
    { "store-v2-fix-3 2: the mark over every store use", case_mark_whole },
    { "store-v2-fix-3 5: Reset store refused while open", case_reset_open },
    { "store-v2-fix-3 5: Reset store erases 12-13 only", case_reset_closed },
    { "store-v2-fix-5 6: Reset store refused in TX", case_reset_tx },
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
