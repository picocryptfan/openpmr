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
static uint32_t erased, erase_fail;   /* fix-123-1: erase_fail, a sector whose erase fails */
static unsigned erase_log[4], n_erase;  /* fix-123-1: the order of the erases */
uint32_t Pmr171Fault_StoreFaults(void) { return store_faults; }
void Pmr171Fault_StoreBegin(void) { mark = 1; begins++; }
void Pmr171Fault_StoreEnd(void) { mark = 0; }
void Pmr171Fault_StoreClear(void) { cleared++; store_faults = 0; }
void Pmr171Fault_BootDone(void) {}
uint32_t Pmr171Fault_Count(void) { return faults; }   /* store-asks 2: every boot fault */
int Pmr171Flash_Readable(uint32_t addr, uint32_t len) { if (!mark) unmarked++; return !(bad && bad - addr < len); }
int Pmr171Flash_ChanReadable(uint32_t addr) { return Pmr171Flash_Readable(addr, 32); }
/* store-v2: no old settings page here */
int Pmr171Flash_V1Setting(uint16_t id, uint16_t* value) { (void)id; (void)value; return 0; }
int Pmr171Flash_V1Key(uint8_t slot, uint8_t rec[48]) { (void)slot; memset(rec, 0, 48); return -1; }
int Pmr171Flash_ChanErase(uint32_t sector)
{
    if (sector != 12 && sector != 13) return -1;
    if (n_erase < 4) erase_log[n_erase++] = sector;
    if (erase_fail >> sector & 1u) return -1;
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
    faults = 2;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(7, 70) == 0 && Pmr171Chan_Closed() == 0);
}
/* store-asks 2: three boot faults in a row of any cause close it, Reset store offered */
static void case_any_faults(void)
{
    faults = 3;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Store_SetPut(7, 70) != 0 && Pmr171Chan_Closed() == 1);
    CHECK(Pmr171Chan_ResetOffer() == 1);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "TX OFF"));
    CHECK(strstr(n, "\nSWITCH OFF AND ON"));          /* fix-123-1 3: a power-off clears the count */
}
/* store-asks 1: one lost save names its setting on the note's second line, the Settings row's label;
 * an id with no row keeps the note as it was */
static void lost_one(uint16_t id)
{
    static struct chs2 t;
    const uint16_t v = 70, w = 71, id2 = (uint16_t)(id ^ 1u);
    CHECK(chs2_open(&t, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chs2_migrate(&t, NULL, true) == CHS_OK && chs2_set_put(&t, &id, &v, 1, true) == CHS_OK);
    const uint16_t at = t.next;
    CHECK(chs2_set_put(&t, &id, &w, 1, true) == CHS_OK && chs2_set_put(&t, &id2, &w, 1, true) == CHS_OK);
    uint8_t* e = (uint8_t*)(uintptr_t)(0x08000000u + t.sector[t.active] * CHANSTORE_SECTOR_SIZE + at * 32u);
    e[6] ^= 1;                                       /* the value's bit: the check fails, the id reads */
    uint16_t r = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(id, &r) == 1 && r == v);
}
static void case_lost_named(void)
{
    unsigned id = 0;
    for (unsigned i = 0; i < ST_ROWS && !id; i++)
        if (st_table[i].key > 0 && st_table[i].key < CHS2_SETTINGS && st_table[i].label[0]) id = st_table[i].key;
    CHECK(id != 0);
    lost_one((uint16_t)id);
    const char* n = Pmr171Chan_Note();
    char want[64];
    snprintf(want, sizeof want, "SAVE LOST: OLDER VALUE USED\n%s", st_table[st_find(id)].label);
    CHECK(n && strcmp(n, want) == 0);
}
static void case_lost_no_row(void)
{
    unsigned id = CHS2_SETTINGS - 2u;
    while (id > 0 && (st_find(id) >= 0 || st_find(id ^ 1u) >= 0)) id -= 2u;
    CHECK(id != 0);
    lost_one((uint16_t)id);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strcmp(n, "SAVE LOST: OLDER VALUE USED") == 0);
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
/* fix-123-1 1: not moved with no old store: no Reset store, a restart tries the move again */
static void case_reset_not_moved(void)
{
    prog_fail = 1;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 0 && Pmr171Chan_ResetOffer() == 0);
    erased = 0;
    CHECK(Pmr171Chan_ResetStore() == 0 && erased == 0 && cleared == 0);
}
/* fix-123-1: test.11's channels (a CHS1 store), then a move that fails: STORE NOT MOVED */
static void moved_v1(void)
{
    static struct chanstore c1;
    chan_record_t r;
    rec_fill(&r, 0x11);
    CHECK(chanstore_open(&c1, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chanstore_put(&c1, 0, (const uint8_t*)&r, true) == CHS_OK);
    prog_fail = 1;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 0 && cs.v1 >= 0 && cs.active < 0);
    prog_fail = 0;
}
/* fix-123-1 1: its own confirm (offer 3); the failed target erased first, and a failed erase stops
 * with test.11's channels whole */
static void case_reset_moved_v1(void)
{
    moved_v1();
    CHECK(!fails);
    const unsigned old = cs.sector[cs.v1], tgt = cs.sector[1 - cs.v1];
    const uint8_t* po = (const uint8_t*)(uintptr_t)(0x08000000u + old * CHANSTORE_SECTOR_SIZE);
    CHECK(Pmr171Chan_ResetOffer() == 3);
    erase_fail = 1u << tgt; erased = 0; n_erase = 0;   /* the boot's own erases not counted */
    CHECK(Pmr171Chan_ResetStore() == 0 && erased == 0 && po[0] != 0xFF && cleared == 0);
    CHECK(n_erase == 1 && erase_log[0] == tgt);
    erase_fail = 0; n_erase = 0;
    CHECK(Pmr171Chan_ResetStore() == 1 && n_erase == 2 && erase_log[0] == tgt && erase_log[1] == old && cleared == 1);
}
/* review of #123: two good CHS1 copies (test.11 failed to erase its older one) and the move fails. Both
 * sectors are good, but only the newer copy is in use: the older one, the move's target, is erased first,
 * and a failed erase there stops with the newer channels whole. The newer copy is in sector 12, so
 * erasing every good sector in sector order would take it first. */
static void case_reset_two_v1(void)
{
    static struct chanstore c1;
    chan_record_t r;
    rec_fill(&r, 0x22);
    CHECK(chanstore_open(&c1, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chanstore_put(&c1, 0, (const uint8_t*)&r, true) == CHS_OK);
    uint8_t* sa = (uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_A * CHANSTORE_SECTOR_SIZE);
    uint8_t* sb = (uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_B * CHANSTORE_SECTOR_SIZE);
    uint8_t* from = sa[0] != 0xFF ? sa : sb;
    memcpy(from == sa ? sb : sa, from, CHANSTORE_SECTOR_SIZE);   /* the same copy in both sectors */
    uint32_t g;
    memcpy(&g, sb + 4, 4); g -= 1; memcpy(sb + 4, &g, 4);        /* sector 13's is the older one */
    const uint32_t c = chanstore_crc32(sb, 28);
    memcpy(sb + 28, &c, 4);
    prog_fail = 1;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 0 && cs.v1 == 0 && cs.active < 0);
    prog_fail = 0;
    CHECK(chs2_good_sectors(&cs) == 3u && chs2_used_sector(&cs) == 1u && Pmr171Chan_ResetOffer() == 3);
    erase_fail = 1u << CHANSTORE_SECTOR_B; erased = 0; n_erase = 0;
    CHECK(Pmr171Chan_ResetStore() == 0 && n_erase == 1 && erase_log[0] == CHANSTORE_SECTOR_B && sa[0] != 0xFF);
    erase_fail = 0; n_erase = 0;
    CHECK(Pmr171Chan_ResetStore() == 1 && n_erase == 2 && erase_log[0] == CHANSTORE_SECTOR_B
          && erase_log[1] == CHANSTORE_SECTOR_A);
}
/* fix-123-1 2: a save that completes the move ends the offer */
static void case_reset_moved_then_saved(void)
{
    moved_v1();
    CHECK(!fails && Pmr171Chan_ResetOffer() == 3);
    CHECK(Pmr171Store_SetPut(7, 70) == 0 && chs2_in_use(&cs));
    erased = 0;
    CHECK(Pmr171Chan_ResetOffer() == 0 && Pmr171Chan_ResetStore() == 0 && erased == 0);
}
/* fix-123-1 4: an id that holds several settings (170) names none */
static void case_lost_shared_id(void)
{
    CHECK(st_find(170) >= 0);                       /* a row names it, but EEPROM_FLAGS1 holds 16 switches */
    lost_one(170);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strcmp(n, "SAVE LOST: OLDER VALUE USED") == 0);
}
/* store-v3-fix-3 2 (store-v3-review finding 2): a read-only store with no CHS2 copy (store-v2's 0x82
 * header) isn't up: the config store is ERROR, so TX is refused (17), and the note says TX is off */
static void other_header(void)
{
    uint8_t* h = (uint8_t*)(uintptr_t)WIN;
    const uint32_t m = CHANSTORE_MAGIC, gen = 1;
    memcpy(h, &m, 4); memcpy(h + 4, &gen, 4);
    h[8] = 1000 & 0xFF; h[9] = 1000 >> 8; h[10] = 116; h[11] = 0;
    h[12] = CHANSTORE_MODEL_PMR171; h[13] = CHANSTORE_EXT_SIZE; h[14] = 0x82;
    const uint32_t c = chanstore_crc32(h, 28);
    memcpy(h + 28, &c, 4);
}
static void case_readonly_no_copy(void)
{
    other_header();
    CHECK(Pmr171Store_Open() != 0 && chs2_readonly(&cs) && !chs2_in_use(&cs) && Pmr171Chan_IsChs2() == 0);
    CHECK(Pmr171Store_SetPut(7, 70) != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "READ ONLY") && strstr(n, "TX OFF"));
}
/* store-asks 3: STORE READ ONLY, TX OFF: Reset store offered, it erases the other build's store */
static void case_reset_readonly(void)
{
    uint8_t* h = (uint8_t*)(uintptr_t)WIN;
    other_header();
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 0 && Pmr171Chan_ResetOffer() == 2);
    erased = 0; ts.txrx_mode = TRX_MODE_TX;
    CHECK(Pmr171Chan_ResetStore() == 0 && erased == 0);   /* in TX: refused */
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171Chan_ResetStore() == 1 && erased == (1u << 12 | 1u << 13) && h[0] == 0xFF);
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
/* fix-6-2 4: Reset store on a damaged store erases only the damaged sector: the good copy beside stays */
static void case_reset_damaged(void)
{
    static struct chs2 t;
    const uint16_t id = 7, v = 70, w = 71;
    CHECK(chs2_open(&t, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chs2_migrate(&t, NULL, true) == CHS_OK && chs2_set_put(&t, &id, &v, 1, true) == CHS_OK);
    const unsigned a = t.sector[t.active], o = t.sector[1 - t.active];
    uint8_t* pa = (uint8_t*)(uintptr_t)(0x08000000u + a * CHANSTORE_SECTOR_SIZE);
    uint8_t* po = (uint8_t*)(uintptr_t)(0x08000000u + o * CHANSTORE_SECTOR_SIZE);
    memcpy(po, pa, CHANSTORE_SECTOR_SIZE);           /* a good copy beside */
    CHECK(chs2_set_put(&t, &id, &w, 1, true) == CHS_OK);
    pa[28] ^= 1;                                     /* the newest header fails its check, a save after it */
    erased = 0;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 1);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strcmp(n, "STORE DAMAGED, TX OFF") == 0);
    CHECK(Pmr171Chan_ResetStore() == 1 && erased == 1u << a && po[0] != 0xFF && pa[0] == 0xFF);
}
static const struct { const char* name; void (*fn)(void); } cases[] = {
    { "import: an unreadable word in sector 14", case_import_unreadable },
    { "menu import: waiting saves kept when it won't run", case_menu_import_keeps },
    { "store-v2-fix 1: two boot faults leave it open", case_boot_faults },
    { "store-v3-fix-3 2: read only with no CHS2 copy: not up, TX off", case_readonly_no_copy },
    { "store-v3-fix-3 2: a healthy CHS2 store is up", case_chs2_up },
    { "store-v2-fix 1: faults in the store close it, TX off", case_store_faults },
    { "store-v2-fix-3 1: not moved: TX off, a restart retries", case_not_moved },
    { "store-v2-fix-3 2: the mark over every store use", case_mark_whole },
    { "store-v2-fix-3 5: Reset store refused while open", case_reset_open },
    { "store-v2-fix-3 5: Reset store erases 12-13 only", case_reset_closed },
    { "store-v2-fix-5 6: Reset store refused in TX", case_reset_tx },
    { "fix-6-2 4: Reset store keeps a good copy beside a damaged one", case_reset_damaged },
    { "store-asks 2: three boot faults of any cause close it", case_any_faults },
    { "store-asks 1: a lost save names its setting", case_lost_named },
    { "store-asks 1: a lost save with no row: the note as before", case_lost_no_row },
    { "fix-123-1 1: not moved with no old store: no Reset store", case_reset_not_moved },
    { "fix-123-1 1: not moved: failed target first, test.11's channels kept", case_reset_moved_v1 },
    { "fix-123-1 2: a save after not moved ends the offer", case_reset_moved_then_saved },
    { "review of #123: two CHS1 copies, the one in use erased last", case_reset_two_v1 },
    { "fix-123-1 4: id 170 holds several settings: none named", case_lost_shared_id },
    { "store-asks 3: Reset store on another build's read-only store", case_reset_readonly },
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
