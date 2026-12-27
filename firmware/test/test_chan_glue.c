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
static char shown[16];
static void UiDriver_ShowTrip(const char* s) { (void)s; strcpy(shown, "until a key"); }
static void UiDriver_ShowNote(const char* s) { (void)s; strcpy(shown, "a second"); }
#include NOTESRC      /* UiDriver_StoreNote, cut from ui_driver.c */

#define WIN 0x08180000u                      /* sectors 12-14 */
#define WIN_SIZE (3u * CHANSTORE_SECTOR_SIZE)
struct stub_ts ts;
static uint32_t bad;                         /* an unreadable flash word's address, 0: none */
static uint32_t faults;
static int prog_fails;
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
static uint32_t stuck_n, stuck_step;   /* the bank's waits that ran out: one more at each look when stuck_step is 1 */
static uint16_t v1_id = 0xFFFF, v1_val;
static int v1_part;
static uint32_t image_end = 0x08130000u;       /* the image's end in bank 2 */
uint32_t Pmr171Flash_ImageEnd(void) { return image_end; }
int Pmr171Flash_V1Begin(void) { return v1_id != 0xFFFF; }
int Pmr171Flash_V1Whole(void) { return !v1_part; }
uint32_t Pmr171Flash_Stuck(void) { return stuck_n += stuck_step; }
int Pmr171Flash_V1Setting(uint16_t id, uint16_t* value) { if (id != v1_id) return 0; *value = v1_val; return 1; }
static uint8_t v1_keys[4][48];   /* the old page's slots: byte 0 not 0, a key */
int Pmr171Flash_V1Key(uint8_t slot, uint8_t rec[48]) { memcpy(rec, v1_keys[slot], 48); return rec[0] ? 1 : 0; }
static int no_keys;              /* Reset store's word to the next start, kept over a restart */
void Pmr171Fault_NoKeysSet(int on) { no_keys = on != 0; }
int Pmr171Fault_NoKeys(void) { return no_keys; }
int Pmr171Flash_ChanErase(uint32_t sector)
{
    if (sector != 12 && sector != 13) return -1;
    if (n_erase < 4) erase_log[n_erase++] = sector;
    if (erase_fail >> sector & 1u) return -1;
    erased |= 1u << sector;
    memset((void*)(uintptr_t)(0x08000000u + sector * CHANSTORE_SECTOR_SIZE), 0xFF, CHANSTORE_SECTOR_SIZE);
    return 0;
}
static long n_prog, fail_at[2] = { -1, -1 };   /* store-next-4: the writes asked for; those of them that fail */
int Pmr171Flash_ChanProgram(uint32_t addr, const uint32_t* words)
{
    uint8_t* p = (uint8_t*)(uintptr_t)addr;
    const long n = n_prog++;
    if (n == fail_at[0] || n == fail_at[1]) { memset(p, 0, 16); return -1; }   /* the word is used up */
    if (prog_fails || prog_fail) return -1;
    if (addr < WIN || addr >= 0x081C0000u || addr % 32) return -1;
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

/* review-358 L7: the power-off and restart saves hear of a waiting save that is lost */
static void case_poweroff_says(void)
{
    chan_record_t r;
    rec_fill(&r, 0x33);
    CHECK(Pmr171Chan_PowerOff() == 1);       /* no store: nothing waits */
    Pmr171Chan_Init();
    CHECK(cs_open && Pmr171Chan_PowerOff() == 1);
    CHECK(wait_save(5, &r) == 0 && Pmr171Chan_PowerOff() == 1 && n_waiting == 0);
    CHECK(wait_save(6, &r) == 0);
    prog_fails = 1;
    CHECK(Pmr171Chan_PowerOff() == 0);
}

/* store-v2-fix 1: start-up faults under PMR171_FAULTS_CLOSE leave it open, inside the store's code or not */
static void case_boot_faults(void)
{
    faults = store_faults = PMR171_FAULTS_CLOSE - 1u;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(7, 70) == 0 && Pmr171Chan_Closed() == 0);
}
/* store-asks 2: PMR171_FAULTS_CLOSE start-up faults in a row of any cause close it, Reset store offered; the move and
 * the store's words are not touched (the second fault may be the store's own, on its way into a crash loop) */
static void case_any_faults(void)
{
    faults = PMR171_FAULTS_CLOSE; v1_id = 33; v1_val = 333; erased = 0;
    CHECK(Pmr171Store_MoveDue() == 0 && Pmr171Store_StartFull() == 0 && erased == 0 && begins == 0);
    CHECK(Pmr171Store_Open() != 0 && Pmr171Store_SetPut(7, 70) != 0 && Pmr171Chan_Closed() == 1);
    CHECK(Pmr171Chan_ResetOffer() == 1);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "TX OFF"));
    CHECK(strstr(n, "\nSWITCH OFF AND ON"));          /* fix-123-1 3: a power-off clears the count */
    CHECK(Pmr171Chan_NewStore() == 0);               /* store-next-7: closed, but the sectors hold nothing of ours, */
    static struct chs2 t;
    CHECK(chs2_open(&t, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chs2_migrate(&t, NULL, true) == CHS_OK);
    CHECK(Pmr171Chan_NewStore() == 1 && Pmr171Chan_IsChs2() == 0 && Pmr171Chan_ResetOffer() == 1);   /* or they do */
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
    store_faults = PMR171_FAULTS_CLOSE;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Store_SetPut(7, 70) != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "TX OFF"));
}
/* the start after this one: what the glue holds in RAM gone, the flash as it is */
static void next_boot(void)
{
    cs_open = cs_closed = looked = moved = move_due = first_start = false;
    note = NULL; n_waiting = 0; erased = 0;
    memset(&cs, 0, sizeof cs);
}
/* store-v2-fix-3 1: the migration's copy fails: the note says TX is off and a restart tries again */
static void case_not_moved(void)
{
    prog_fail = 1;
    CHECK(Pmr171Store_Open() != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "NOT MOVED") && strstr(n, "TX OFF") && strstr(n, "RESTART"));
}
/* store-next-4 (review-store-next L2): one failed write in the move, the first, one inside or the header: tried once
 * more at the same start and all of it is in, no note. A write failing in each try: the note, and the old store whole.
 * The stock's channels, one out of range: counted once. */
static void case_move_twice(void)
{
    uint8_t* s14 = (uint8_t*)(uintptr_t)CALIB_STORE_ADDR;
    const uint32_t hz = 145500000u;
    memset(s14, 0, CALIB_STORE_SIZE);
    s14[0] = 1;
    for (unsigned c = 0; c < 3u; c++) memcpy(s14 + CALIB_CHANNEL_BASE + c * CALIB_CHANNEL_SIZE + 0x18, &hz, 4);
    s14[CALIB_CHANNEL_BASE + CALIB_CHANNEL_SIZE + 0x21] = CAT_M_DMR + 1u;      /* channel 1: no such mode */
    v1_id = 33; v1_val = 333;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_ImportSkipped() == 1u);
    const long all = n_prog - 1;                     /* the move's writes, the header last; the generation word after it */
    const long at[4] = { 0, 1, all / 2, all - 1 };
    CHECK(all > 70);
    for (unsigned i = 0; i < 8u; i++) {
        uint16_t v = 0;
        memset((void*)(uintptr_t)WIN, 0xFF, 2u * CHANSTORE_SECTOR_SIZE);
        next_boot();
        n_prog = 0; fail_at[0] = at[i & 3u]; fail_at[1] = i < 4u ? -1 : at[i & 3u] + 1 + at[2];
        const int up = Pmr171Store_Open();
        const char* n = Pmr171Chan_Note();
        if (i < 4u) {
            CHECK(up == 0 && n == NULL && Pmr171Store_SetGet(33, &v) == 1 && v == 333);
            CHECK(chs2_get(&cs, 0) && !chs2_get(&cs, 1) && chs2_get(&cs, 2) && Pmr171Chan_ImportSkipped() == 1u);
            continue;
        }
        CHECK(up != 0 && n && strstr(n, "NOT MOVED") && !chs2_in_use(&cs));
        next_boot();                                 /* the next start: all in */
        CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(33, &v) == 1 && v == 333);
    }
    /* store-next-5: the generation word's write fails: the move is in all the same, no note, and none later */
    memset((void*)(uintptr_t)WIN, 0xFF, 2u * CHANSTORE_SECTOR_SIZE);
    next_boot();
    n_prog = 0; fail_at[0] = all; fail_at[1] = -1;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL && n_prog == all + 1 && Pmr171Store_SetPut(33, 334) == 0);
    next_boot();
    fail_at[0] = fail_at[1] = -1;
    uint16_t w = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL && Pmr171Store_SetGet(33, &w) == 1 && w == 334);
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
/* layout-11: something was written over test.13's settings (a bigger file by USB stick, ours or the stock's): its channels
 * move, its settings are gone, and the start says so, once, whatever this image's size (k 0 and 2). No note where the
 * settings came over, or no OpenPMR was there. */
static void case_old_settings_lost(void)
{
    static struct chanstore c1;
    chan_record_t r;
    rec_fill(&r, 0x11);
    for (int k = 0; k < 4; k++)
    {
        memset((void*)(uintptr_t)WIN, 0xFF, 2u * CHANSTORE_SECTOR_SIZE);
        next_boot();
        v1_id = k == 1 ? 33 : 0xFFFF; v1_val = 333; image_end = k == 2 ? 0x08140000u : 0x08140001u;
        CHECK(chanstore_open(&c1, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
        CHECK(k == 3 || chanstore_put(&c1, 0, (const uint8_t*)&r, true) == CHS_OK);
        CHECK(Pmr171Store_Open() == 0 && (chs2_get(&cs, 0) != NULL) == (k != 3));
        const char* n = Pmr171Chan_Note();
        CHECK(k == 0 || k == 2 ? n && strcmp(n, UK_ALERT_LOST) == 0 : n == NULL);
        shown[0] = 0;
        if (n) UiDriver_StoreNote(n);
        CHECK(!strcmp(shown, n ? "until a key" : ""));                       /* the others: a second */
        UiDriver_StoreNote("CH NOT SAVED");
        CHECK(!strcmp(shown, "a second"));
        next_boot();
        CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL);          /* the next start: nothing */
    }
    image_end = 0x08130000u;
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
/* stock-back: the copy in use goes last, so a failed erase of the other leaves it whole; the store is closed after
 * either, so no save lands in an erased sector */
static void case_erase_for_stock(void)
{
    const uint16_t id = 63, v = 6;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPutN(&id, &v, 1) == 0);
    CHECK(Pmr171Store_Turn() == 0);              /* the other sector now holds the copy in use */
    const unsigned used = chs2_used_sector(&cs);
    CHECK(used == 1u || used == 2u);
    const unsigned last = used == 1u ? CHANSTORE_SECTOR_A : CHANSTORE_SECTOR_B, first = used == 1u ? CHANSTORE_SECTOR_B : CHANSTORE_SECTOR_A;
    const uint8_t* p = (const uint8_t*)(uintptr_t)(0x08000000u + last * CHANSTORE_SECTOR_SIZE);
    ts.txrx_mode = TRX_MODE_TX; n_erase = 0;
    CHECK(Pmr171Chan_EraseForStock() != 0 && n_erase == 0 && Pmr171Store_Up());   /* never in TX, and the store stays open */
    ts.txrx_mode = TRX_MODE_RX;
    erase_fail = 1u << first; n_erase = 0;
    CHECK(Pmr171Chan_EraseForStock() != 0 && n_erase == 1 && erase_log[0] == first && p[0] != 0xFF);
    CHECK(!Pmr171Store_Up() && Pmr171Store_SetPutN(&id, &v, 1) != 0);
    erase_fail = 0; n_erase = 0;
    CHECK(Pmr171Chan_EraseForStock() == 0 && n_erase == 2 && erase_log[0] == first && erase_log[1] == last);
    n_prog = 0;
    CHECK(!Pmr171Store_Up() && Pmr171Store_SetPutN(&id, &v, 1) != 0 && Pmr171Chan_PowerOff() == 1 && n_prog == 0);
    for (uint32_t i = 0; i < CHANSTORE_SECTOR_SIZE; i++) if (p[i] != 0xFF) { CHECK(0); break; }
}
/* going back with the store kept, then OpenPMR again: sectors 12-13 as they were left, the stock's channels in 14
 * changed meanwhile and something else in the old settings page. The start finds its settings and channel as saved,
 * takes nothing from either and erases nothing. */
static void case_back_from_stock(void)
{
    chan_record_t r;
    rec_fill(&r, 0x33);
    const uint16_t id = 63, v = 6;
    uint16_t w = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPutN(&id, &v, 1) == 0);
    CHECK(wait_save(5, &r) == 0 && Pmr171Chan_PowerOff() == 1 && n_waiting == 0);      /* the yes's save */
    static uint8_t was[2u * CHANSTORE_SECTOR_SIZE];
    const uint8_t* const s12 = (const uint8_t*)(uintptr_t)WIN;
    memcpy(was, s12, sizeof was);
    uint8_t* s14 = (uint8_t*)(uintptr_t)CALIB_STORE_ADDR;
    const uint32_t hz = 145500000u;
    s14[0] = 1; memcpy(s14 + CALIB_CHANNEL_BASE + 0x18, &hz, 4);
    v1_id = 63; v1_val = 999;
    next_boot(); n_erase = 0; n_prog = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL && Pmr171Chan_NewStore() == 1);
    CHECK(Pmr171Store_SetGet(63, &w) == 1 && w == 6 && chs2_get(&cs, 5) && !chs2_get(&cs, 0) && n_erase == 0 && n_prog == 0 && !memcmp(was, s12, sizeof was));
}
/* stock-back-4 (review 2, finding 4): the stock firmware erased or wrote over one of the two sectors meanwhile. OpenPMR
 * opens the other, says in one line that it may be old, and makes the second copy again, so it is said once. With the
 * copy the yes makes, the one left has all that was saved; without it (the USB stick) it is the older one. */
static const uint8_t *sec_at(unsigned sec) { return (const uint8_t*)(uintptr_t)(0x08000000u + sec * CHANSTORE_SECTOR_SIZE); }
static void hurt(unsigned sec, int how)
{
    uint8_t* p = (uint8_t*)(uintptr_t)(0x08000000u + sec * CHANSTORE_SECTOR_SIZE);
    if (how == 0) memset(p, 0xFF, CHANSTORE_SECTOR_SIZE);
    else for (unsigned i = 0; i < (how == 1 ? 4096u : (unsigned)CHANSTORE_SECTOR_SIZE); i++) p[i] = (uint8_t)(i * 7u + 1u);
}
static void case_back_one_gone(void)
{
    for (int k = 0; k < 12; k++) {
        const int how = k % 3, in_use = k / 3 % 2, stick = k >= 6;   /* erased, its first 4 KB or all of it written over */
        const uint16_t want = stick && in_use ? 6 : 7;
        uint16_t v = 0;
        memset((void*)(uintptr_t)WIN, 0xFF, 2u * CHANSTORE_SECTOR_SIZE);
        next_boot();
        CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL && Pmr171Store_StartFull() == 0);   /* one copy, never two: nothing to say */
        CHECK(Pmr171Store_SetPut(63, 6) == 0 && Pmr171Store_Turn() == 0);
        if (stick) CHECK(Pmr171Store_Turn() == 0);           /* the very first copy left alone looks like a new store: not told */
        CHECK(Pmr171Store_SetPut(63, 7) == 0);
        if (!stick) CHECK(Pmr171Store_Turn() == 0);          /* the yes's */
        next_boot();
        CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL && Pmr171Store_StartFull() == 0);   /* both there: found as it was */
        hurt(cs.sector[in_use ? cs.active : 1 - cs.active], how);
        next_boot();
        CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(63, &v) == 1 && v == want);
        const char* n = Pmr171Chan_Note();
        CHECK(n && strstr(n, "MAY BE OLD") && !strchr(n, '\n') && strlen(n) <= 32);
        CHECK(Pmr171Store_StartFull() == 1 && Pmr171Store_Turn() == 0 && Pmr171Store_StartFull() == 0);
        if (fails) { printf("  case %d\n", k); return; }
        next_boot();
        CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Note() == NULL && Pmr171Store_StartFull() == 0 && Pmr171Store_SetGet(63, &v) == 1 && v == want);
    }
    /* written over with the header left: not trusted at all */
    uint8_t* p = (uint8_t*)(uintptr_t)sec_at(cs.sector[cs.active]);
    memset(p + 64, 0x5A, 1024);
    next_boot();
    CHECK(Pmr171Store_Open() != 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "DAMAGED") && strstr(n, "TX OFF"));
}
/* review of #123: two good CHS1 copies (test.11 failed to erase its older one) and the move fails. Both
 * sectors are good, but only the newer copy is in use: the older one, the move's target, is erased first,
 * and a failed erase there stops with the newer channels whole. The newer copy is in sector 12, so
 * erasing every good sector in sector order would take it first. */
static void two_v1(void)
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
}
/* the same store on the way back to the stock, the erase asked for: the copy in use last here too */
static void case_erase_for_stock_v1(void)
{
    two_v1();
    const uint8_t* const sa = (const uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_A * CHANSTORE_SECTOR_SIZE);
    erase_fail = 1u << CHANSTORE_SECTOR_B; n_erase = 0;
    CHECK(Pmr171Chan_EraseForStock() != 0 && n_erase == 1 && erase_log[0] == CHANSTORE_SECTOR_B && sa[0] != 0xFF);
    erase_fail = 0; n_erase = 0;
    CHECK(Pmr171Chan_EraseForStock() == 0 && n_erase == 2 && erase_log[0] == CHANSTORE_SECTOR_B
          && erase_log[1] == CHANSTORE_SECTOR_A);
}
static void case_reset_two_v1(void)
{
    two_v1();
    const uint8_t* const sa = (const uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_A * CHANSTORE_SECTOR_SIZE);
    erase_fail = 1u << CHANSTORE_SECTOR_B; erased = 0; n_erase = 0;
    CHECK(Pmr171Chan_ResetStore() == 0 && n_erase == 1 && erase_log[0] == CHANSTORE_SECTOR_B && sa[0] != 0xFF);
    erase_fail = 0; n_erase = 0;
    CHECK(Pmr171Chan_ResetStore() == 1 && n_erase == 2 && erase_log[0] == CHANSTORE_SECTOR_B
          && erase_log[1] == CHANSTORE_SECTOR_A);
}
/* store-next-3: an older build's copy with a cut header beside the copy it was made from: the start moves
 * the good one in with no note and the store open, and the serial diagnostics name the sector once */
static void case_old_cut_copy(void)
{
    static struct chanstore c1;
    chan_record_t r, back;
    rec_fill(&r, 0x22); rec_fill(&back, 0);
    v1_id = 33; v1_val = 333;                        /* and its settings page, as every such build has: without one the start says they are lost */
    CHECK(chanstore_open(&c1, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chanstore_put(&c1, 0, (const uint8_t*)&r, true) == CHS_OK);
    uint8_t* sa = (uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_A * CHANSTORE_SECTOR_SIZE);
    uint8_t* sb = (uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_B * CHANSTORE_SECTOR_SIZE);
    uint8_t* from = sa[0] != 0xFF ? sa : sb;
    uint8_t* to = from == sa ? sb : sa;
    memcpy(to, from, CHANSTORE_SECTOR_SIZE);
    memset(to + 16, 0xFF, 16);                       /* half its header landed */
    const uint32_t cut = to == sa ? CHANSTORE_SECTOR_A : CHANSTORE_SECTOR_B;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Closed() == 0 && Pmr171Chan_ResetOffer() == 0);
    CHECK(Pmr171Chan_Note() == NULL && chs2_in_use(&cs));
    Pmr171Chan_Backend()->load(0, &back);
    CHECK(!memcmp(&r, &back, sizeof r));
    uint32_t sector, used, all;
    Pmr171Store_Diag(&sector, &used, &all);
    CHECK(sector == (cut | cut << 8));               /* the move wrote over the cut copy's sector */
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
    CHECK(Pmr171Store_Open() != 0 && chs2_readonly(&cs) && !chs2_in_use(&cs) && Pmr171Chan_IsChs2() == 0 && Pmr171Chan_NewStore() == 1);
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
    CHECK(Pmr171Store_Open() == 0 && begins == 2);   /* store-next: the look, then the move */
    CHECK(Pmr171Store_SetPut(7, 70) == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == 70);
    memset(k, 0x5A, sizeof k);
    CHECK(Pmr171Store_KeyPut(1, k) == 0 && Pmr171Store_KeyGet(1, k) == 1);
    CHECK(Pmr171Chan_Backend()->store(3, &r) == 0);
    Pmr171Chan_Backend()->load(3, &r);
    Pmr171Chan_Poll();
    Pmr171Chan_PowerOff();
    CHECK(begins == 10 && mark == 0 && unmarked == 0);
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
    const unsigned o = t.sector[t.active], a = t.sector[1 - t.active];
    uint8_t* pa = (uint8_t*)(uintptr_t)(0x08000000u + a * CHANSTORE_SECTOR_SIZE);
    uint8_t* po = (uint8_t*)(uintptr_t)(0x08000000u + o * CHANSTORE_SECTOR_SIZE);
    CHECK(chs2_turn(&t, true) == CHS_OK && t.sector[t.active] == a);   /* a good copy beside, as the firmware makes one */
    CHECK(chs2_set_put(&t, &id, &w, 1, true) == CHS_OK);
    pa[28] ^= 1;                                     /* the newest header fails its check, a save after it */
    erased = 0;
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 1);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strcmp(n, "STORE DAMAGED, TX OFF") == 0);
    CHECK(Pmr171Chan_ResetOffer() == 4);             /* store-next-4: its confirm says the good copy is kept */
    CHECK(Pmr171Chan_ResetStore() == 1 && erased == 1u << a && po[0] != 0xFF && pa[0] == 0xFF);
}
/* the way back to the stock over a damaged store: the good copy beside, in sector 12, is erased last */
static void case_erase_for_stock_damaged(void)
{
    static struct chs2 t;
    const uint16_t id = 63, v = 5;
    CHECK(Pmr171Store_Open() == 0);
    while (cs.sector[cs.active] != CHANSTORE_SECTOR_A && !fails) CHECK(Pmr171Store_Turn() == 0);
    CHECK(chs2_open(&t, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    CHECK(chs2_turn(&t, true) == CHS_OK && t.sector[t.active] == CHANSTORE_SECTOR_B && chs2_set_put(&t, &id, &v, 1, true) == CHS_OK);
    ((uint8_t*)(uintptr_t)(0x08000000u + CHANSTORE_SECTOR_B * CHANSTORE_SECTOR_SIZE))[28] ^= 1;
    next_boot();
    CHECK(Pmr171Store_Open() != 0 && chs2_used_sector(&cs) == 0u && chs2_good_sectors(&cs) == 1u);
    n_erase = 0;
    CHECK(Pmr171Chan_EraseForStock() == 0 && n_erase == 2 && erase_log[0] == CHANSTORE_SECTOR_B && erase_log[1] == CHANSTORE_SECTOR_A);
}
/* store-next-5 (review-store-fixes F1): the good copy beside is the older build's, as on every updated radio until our first
 * copy: Reset store keeps it, but goes back to before the move, so the confirm says so (offer 5) */
static void case_reset_damaged_older(void)
{
    static struct chanstore c1;
    chan_record_t r;
    uint16_t v = 0;
    CHECK(chanstore_open(&c1, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
    rec_fill(&r, 0x31);
    CHECK(chanstore_put(&c1, 3, (const uint8_t*)&r, true) == CHS_OK);
    v1_id = 7; v1_val = 100;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Backend()->store(4, &r) == 0 && Pmr171Store_SetPut(7, 400) == 0);
    const unsigned a = cs.sector[cs.active];
    ((uint8_t*)(uintptr_t)(0x08000000u + a * CHANSTORE_SECTOR_SIZE))[28] ^= 1;
    next_boot();
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 1 && strcmp(Pmr171Chan_Note(), "STORE DAMAGED, TX OFF") == 0);
    CHECK(Pmr171Chan_ResetOffer() == 5 && Pmr171Chan_IsChs2() == 0 && Pmr171Chan_NewStore() == 1);   /* store-next-7 */
    CHECK(Pmr171Chan_ResetStore() == 1 && erased == 1u << a);
    next_boot();
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == 100);
    CHECK(chs2_get(&cs, 3) != NULL && chs2_get(&cs, 4) == NULL);
}
/* review of #414: a key cleared after the move stays cleared over Reset store, though the old page still holds it, and
 * so do the others: damaged with the older build's copy beside, damaged alone, and closed after faults.  The settings
 * come back as they were at the move; the start after takes the slots as the store has them. */
static void keys_after_reset(int offer)
{
    static struct chanstore c1;
    chan_record_t r;
    uint16_t v = 0;
    uint8_t k[48];
    for (unsigned s = 0; s < 4u; s++) memset(v1_keys[s], (int)(0x51u + s), 48);
    v1_id = 7; v1_val = 100;
    rec_fill(&r, 0x31);
    if (offer == 5) {
        CHECK(chanstore_open(&c1, &flash_ops, CHANSTORE_SECTOR_A, CHANSTORE_SECTOR_B, CHANSTORE_MODEL_PMR171) == CHS_OK);
        CHECK(chanstore_put(&c1, 3, (const uint8_t*)&r, true) == CHS_OK);
    }
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_KeyGet(1, k) == 1 && k[5] == 0x52);   /* the first move brings all four */
    CHECK(Pmr171Store_KeyPut(1, NULL) == 0 && Pmr171Store_KeyGet(1, k) == 0 && Pmr171Store_SetPut(7, 400) == 0);
    if (offer == 1)
        store_faults = 3;
    else
        ((uint8_t*)(uintptr_t)(0x08000000u + cs.sector[cs.active] * CHANSTORE_SECTOR_SIZE))[28] ^= 1;
    next_boot();
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_ResetOffer() == offer && no_keys == 0);
    CHECK(Pmr171Chan_ResetStore() == 1 && no_keys == 1);
    next_boot();
    prog_fail = 1;                                   /* the move fails: the slots read empty then too, and the word stays */
    CHECK(Pmr171Store_Open() != 0 && no_keys == 1);
    prog_fail = 0;
    next_boot();
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == 100 && no_keys == 0);
    for (uint8_t s = 0; s < 4u; s++) CHECK(Pmr171Store_KeyGet(s, k) == 0);
    CHECK(Pmr171Store_KeyPut(2, v1_keys[0]) == 0);
    next_boot();
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_KeyGet(2, k) == 1 && k[5] == 0x51 && Pmr171Store_KeyGet(1, k) == 0);
}
static void case_reset_keys_damaged(void) { keys_after_reset(5); }
static void case_reset_keys_closed(void) { keys_after_reset(1); }
/* and never moved (offer 3): its confirm says the keys are kept, and they are; a failed erase leaves no word behind */
static void case_reset_keys_kept(void)
{
    uint8_t k[48];
    memset(v1_keys[1], 0x52, 48);
    moved_v1();
    CHECK(!fails && Pmr171Chan_ResetOffer() == 3 && Pmr171Chan_ResetStore() == 1 && no_keys == 0);
    next_boot();
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_KeyGet(1, k) == 1 && k[5] == 0x52);
    store_faults = 3;
    next_boot();
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_ResetOffer() == 1);
    erase_fail = 3u << CHANSTORE_SECTOR_A;
    CHECK(Pmr171Chan_ResetStore() == 0 && no_keys == 0);
    erase_fail = 0; store_faults = 0;
    next_boot();
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_KeyGet(1, k) == 1);   /* switched off and on instead: all there */
}
/* review of #414, L2: closed before it was opened: the headers say which copy is the newer one, erased last in either sector */
static void case_reset_closed_order(void)
{
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(7, 70) == 0);
    for (unsigned turn = 0; turn < 2u; turn++) {
        CHECK(Pmr171Store_Turn() == 0);              /* a good older copy beside */
        const unsigned now = cs.sector[cs.active], was = cs.sector[1 - cs.active];
        store_faults = 3;
        next_boot();
        CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_ResetOffer() == 1);
        erase_fail = 1u << was; n_erase = 0;
        CHECK(Pmr171Chan_ResetStore() == 0 && n_erase == 1 && erase_log[0] == was);
        erase_fail = 1u << now; n_erase = 0;
        if (turn == 1u) {
            CHECK(Pmr171Chan_ResetStore() == 0 && n_erase == 2 && erase_log[0] == was && erase_log[1] == now);
        }
        erase_fail = 0; store_faults = 0;
        next_boot();
        CHECK(Pmr171Store_Open() == 0);
    }
}
/* store-next-4: damaged with nothing good beside: both sectors go, so the confirm says the same (offer 5) */
static void case_reset_damaged_alone(void)
{
    const uint16_t id = 7, v = 70;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(id, v) == 0);
    ((uint8_t*)(uintptr_t)(0x08000000u + cs.sector[cs.active] * CHANSTORE_SECTOR_SIZE))[28] ^= 1;
    next_boot();
    CHECK(Pmr171Store_Open() != 0 && Pmr171Chan_Closed() == 1 && Pmr171Chan_ResetOffer() == 5 && Pmr171Chan_NewStore() == 1);
    CHECK(Pmr171Chan_ResetStore() == 1 && erased == 3u << CHANSTORE_SECTOR_A);
}
/* store-next-4 (review-store-next M1): the erase of the older copy cut, its front at zero, some of its log left: the
 * store opens on the good copy with no note, TX on, and the serial diagnostics name the sector */
static void case_old_erase_cut(void)
{
    chan_record_t r, back;
    uint16_t v = 0;
    uint32_t sector, used, all;
    rec_fill(&r, 0x44); rec_fill(&back, 0);
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Backend()->store(3, &r) == 0 && Pmr171Store_SetPut(7, 200) == 0);
    CHECK(Pmr171Store_Turn() == 0 && Pmr171Store_SetPut(7, 300) == 0);
    const uint32_t in_use = cs.sector[cs.active], old = cs.sector[1 - cs.active];
    memset((void*)(uintptr_t)(0x08000000u + old * CHANSTORE_SECTOR_SIZE), 0, 40u * 32u);
    next_boot();
    CHECK(Pmr171Store_Open() == 0 && Pmr171Chan_Closed() == 0 && Pmr171Chan_ResetOffer() == 0 && Pmr171Chan_Note() == NULL);
    CHECK(Pmr171Store_SetGet(7, &v) == 1 && v == 300);
    Pmr171Chan_Backend()->load(3, &back);
    CHECK(!memcmp(&r, &back, sizeof r));
    Pmr171Store_Diag(&sector, &used, &all);
    CHECK(sector == (in_use | old << 8));
    CHECK(Pmr171Store_StartFull() == 1 && Pmr171Store_Turn() == 0 && Pmr171Store_StartFull() == 0);   /* stock-back-4: two copies again */
}
/* store-next (review-366 L4): a wait for the bank that ran out during the open looks like no store: not opened, nothing
 * moved over it, no Reset store */
static void case_not_read(void)
{
    uint16_t v = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetPut(7, 70) == 0);
    looked = moved = cs_open = false; erased = 0; stuck_step = 1;
    CHECK(Pmr171Store_MoveDue() == 0 && Pmr171Store_Open() != 0 && Pmr171Store_Up() == 0 && Pmr171Store_SetRoom() == 0);
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "NOT READ") && strstr(n, "TX OFF") && Pmr171Chan_Closed() == 0 && Pmr171Chan_ResetOffer() == 0 && Pmr171Chan_ResetStore() == 0 && erased == 0);
    CHECK(Pmr171Store_SetPut(8, 80) != 0);
    looked = moved = false; stuck_step = 0;       /* the next start: all there */
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == 70);
}
/* and one that ran out while the old settings were read: no header lands, the next start moves them */
static void case_move_not_whole(void)
{
    uint16_t v = 0;
    v1_id = 33; v1_val = 333; v1_part = 1;
    CHECK(Pmr171Store_MoveDue() == 1 && Pmr171Store_Open() != 0 && !chs2_in_use(&cs));
    const char* n = Pmr171Chan_Note();
    CHECK(n && strstr(n, "NOT MOVED"));
    CHECK(Pmr171Store_SetPut(8, 80) != 0 && !chs2_in_use(&cs));   /* nor by a later save's own try */
    looked = moved = cs_open = false; v1_part = 0;
    CHECK(Pmr171Store_MoveDue() == 1 && Pmr171Store_Open() == 0 && Pmr171Store_SetGet(33, &v) == 1 && v == 333);
    CHECK(Pmr171Store_MoveDue() == 0);
}
/* page-roll on this store: a nearly full log is copied at a start; a failed copy leaves the one in use */
static void case_start_turn(void)
{
    uint16_t v = 0;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_StartFull() == 0);
    uint16_t k = 0;
    while (Pmr171Store_StartFull() == 0 && k < 5000u) { k++; if (Pmr171Store_SetPut(7, k) != 0) break; }
    CHECK(Pmr171Store_SetRoom() == (CHS2_START_FREE - 1u) * 6u);
    prog_fail = 1;
    CHECK(Pmr171Store_Turn() != 0 && Pmr171Store_Up() == 1 && Pmr171Store_SetGet(7, &v) == 1 && v == k);
    prog_fail = 0; ts.txrx_mode = TRX_MODE_TX; erased = 0;
    CHECK(Pmr171Store_Turn() != 0 && erased == 0);
    ts.txrx_mode = TRX_MODE_RX;
    CHECK(Pmr171Store_Turn() == 0 && Pmr171Store_StartFull() == 0 && Pmr171Store_SetRoom() > 3000u * 6u);
    looked = moved = cs_open = false;
    CHECK(Pmr171Store_Open() == 0 && Pmr171Store_SetGet(7, &v) == 1 && v == k);
    chan_record_t r;                               /* every channel in use: a fresh log is short, and not turned at every start */
    for (uint16_t c = 0; c < 1000u; c++) { rec_fill(&r, (uint8_t)(c + 1u)); CHECK(Pmr171Chan_Backend()->store(c, &r) == 0); }
    CHECK(Pmr171Store_Turn() == 0 && Pmr171Store_StartFull() == 0 && Pmr171Store_SetRoom() < 500u * 6u);
}
static const struct { const char* name; void (*fn)(void); } cases[] = {
    { "store-next: a store that can't be read is left alone", case_not_read },
    { "store-next: a move that didn't read all is not kept", case_move_not_whole },
    { "store-next: the start's turn-over", case_start_turn },
    { "power-off: a waiting save that is lost is said", case_poweroff_says },
    { "import: an unreadable word in sector 14", case_import_unreadable },
    { "menu import: waiting saves kept when it won't run", case_menu_import_keeps },
    { "store-v2-fix 1: one start-up fault leaves it open", case_boot_faults },
    { "store-v3-fix-3 2: read only with no CHS2 copy: not up, TX off", case_readonly_no_copy },
    { "store-v3-fix-3 2: a healthy CHS2 store is up", case_chs2_up },
    { "store-v2-fix 1: faults in the store close it, TX off", case_store_faults },
    { "store-v2-fix-3 1: not moved: TX off, a restart retries", case_not_moved },
    { "store-next-4: a failed write in the move: tried once more", case_move_twice },
    { "store-v2-fix-3 2: the mark over every store use", case_mark_whole },
    { "store-v2-fix-3 5: Reset store refused while open", case_reset_open },
    { "store-v2-fix-3 5: Reset store erases 12-13 only", case_reset_closed },
    { "store-v2-fix-5 6: Reset store refused in TX", case_reset_tx },
    { "fix-6-2 4: Reset store keeps a good copy beside a damaged one", case_reset_damaged },
    { "store-next-5: kept, the older build's copy: the confirm says before the move", case_reset_damaged_older },
    { "store-next-4: the older copy's erase cut: the good one used, no note", case_old_erase_cut },
    { "store-next-4: a damaged store with no good copy: both erased", case_reset_damaged_alone },
    { "store-asks 2: two start-up faults of any cause close it", case_any_faults },
    { "store-asks 1: a lost save names its setting", case_lost_named },
    { "store-asks 1: a lost save with no row: the note as before", case_lost_no_row },
    { "fix-123-1 1: not moved with no old store: no Reset store", case_reset_not_moved },
    { "fix-123-1 1: not moved: failed target first, test.11's channels kept", case_reset_moved_v1 },
    { "fix-123-1 2: a save after not moved ends the offer", case_reset_moved_then_saved },
    { "review of #123: two CHS1 copies, the one in use erased last", case_reset_two_v1 },
    { "back to the stock: the store erased, the copy in use last, then closed", case_erase_for_stock },
    { "back to the stock over a damaged store: the good copy erased last", case_erase_for_stock_damaged },
    { "back to the stock over two CHS1 copies: the one in use erased last", case_erase_for_stock_v1 },
    { "back from the stock with the store kept: found as it was", case_back_from_stock },
    { "back from the stock, one of the two copies gone: said once, and made again", case_back_one_gone },
    { "store-next-3: an older build's cut copy passed over, no note", case_old_cut_copy },
    { "layout-11: old settings gone under the image: said once", case_old_settings_lost },
    { "fix-123-1 4: id 170 holds several settings: none named", case_lost_shared_id },
    { "store-asks 3: Reset store on another build's read-only store", case_reset_readonly },
    { "review of #414: a damaged store reset: no key comes back", case_reset_keys_damaged },
    { "review of #414: a closed store reset: no key comes back", case_reset_keys_closed },
    { "review of #414: never moved: the keys are kept", case_reset_keys_kept },
    { "review of #414 L2: closed: the newer copy erased last", case_reset_closed_order },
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
