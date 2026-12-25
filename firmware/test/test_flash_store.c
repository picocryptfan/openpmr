/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of the fork's settings store (uhsdr misc/v_eprom/uhsdr_flash.c,
 * built with -DSTM32H7 -DPMR171_BOARD) against a model of the H7's flash:
 * sectors 10-13 are mapped at their real address; an erase sets a whole
 * sector to 0xFF; a program must be one aligned 32-byte flash word that is
 * still erased, or it fails; any erase or program outside sectors 10-13 is
 * refused and counted. A power loss is modelled before, or in the middle of,
 * any chosen erase or program. Each case runs in a child process, so a fault
 * in the code under test fails that case only. */
#define _GNU_SOURCE
#include <setjmp.h>
#include <signal.h>
#include <sys/time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
static unsigned image_end = 0x08130000u;       /* layout-11: the image's end */
#define PMR171_IMAGE_END image_end
#include "flash_hal_stub.h"
static uint32_t fl_us;                          /* review-362 M3: the flash's own clock: 1 us a look at SR2 */
uint32_t stub_tick(void) { return fl_us / 1000u; }
#include FLASH_SRC
#include "chs2.h"
#define STOREDUMP_LIB
#include "../../tools/swd/storedump.c"

/* store-v2: the glue's part (pmr171_chan_glue.c), the combined store over sectors 12-13 */
static struct chs2 tcs;
static int tcs_open;
static const uint8_t* t_map(void* c, unsigned sec) { (void)c; return (const uint8_t*)(uintptr_t)(0x08000000u + sec * 0x20000u); }
static int t_prog(void* c, unsigned sec, uint32_t off, const uint8_t w[32])
{
    (void)c;
    uint32_t words[8];
    memcpy(words, w, sizeof words);
    return Pmr171Flash_ChanProgram(0x08000000u + sec * 0x20000u + off, words);
}
static int t_erase(void* c, unsigned sec) { (void)c; return Pmr171Flash_ChanErase(sec); }
static int t_read(void* c, unsigned sec, uint32_t off) { (void)c; return Pmr171Flash_ChanReadable(0x08000000u + sec * 0x20000u + off); }
static const struct chanstore_flash t_ops = { NULL, t_map, t_prog, t_erase, t_read };
static bool t_v1set(void* c, uint16_t id, uint16_t* v) { (void)c; return Pmr171Flash_V1Setting(id, v) == 1; }
static int t_v1key(void* c, uint8_t slot, uint8_t rec[48]) { (void)c; return Pmr171Flash_V1Key(slot, rec); }
static bool t_whole(void* c) { (void)c; return Pmr171Flash_V1Whole() != 0; }
static const struct chs2_v1 t_src = { NULL, t_v1set, t_v1key, NULL, NULL, t_whole };
int Pmr171Store_Open(void)
{
    const uint32_t stuck = Pmr171Flash_Stuck();
    tcs_open = chs2_open(&tcs, &t_ops, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK && Pmr171Flash_Stuck() == stuck;
    if (tcs_open && chs2_needs_migration(&tcs) && (Pmr171Flash_V1Begin(), true))
        (void)chs2_migrate(&tcs, &t_src, true);
    if (tcs_open)
        (void)chs2_service(&tcs, true);
    return tcs_open && !chs2_needs_migration(&tcs) ? 0 : -1;
}
int Pmr171Store_SetGet(uint16_t id, uint16_t* v) { return tcs_open && chs2_set_get(&tcs, id, v) ? 1 : 0; }
int Pmr171Store_SetPut(uint16_t id, uint16_t v) { return tcs_open && chs2_set_put(&tcs, &id, &v, 1, true) == CHS_OK ? 0 : -1; }
int Pmr171Store_SetPutN(const uint16_t* ids, const uint16_t* v, uint32_t n) { return tcs_open && chs2_set_put(&tcs, ids, v, n, true) == CHS_OK ? 0 : -1; }
int Pmr171Store_KeyGet(uint8_t slot, uint8_t rec[48]) { if (!tcs_open) { memset(rec, 0, 48); return -1; } return chs2_key_get(&tcs, slot, rec); }
int Pmr171Store_KeyPut(uint8_t slot, const uint8_t rec[48]) { return tcs_open && chs2_key_put(&tcs, slot, rec, true) == CHS_OK ? 0 : -1; }
int Pmr171Store_Up(void) { return tcs_open && chs2_in_use(&tcs); }
uint32_t Pmr171Store_SetRoom(void) { return Pmr171Store_Up() && !chs2_readonly(&tcs) ? chs2_log_room(&tcs) * CHS2_SET_PAIRS : 0u; }
int Pmr171Store_MoveDue(void) { return 0; }   /* the glue's own: test_chan_glue */
int Pmr171Store_StartFull(void) { return Pmr171Store_Up() && chs2_start_full(&tcs); }
int Pmr171Store_Turn(void) { return Pmr171Store_Up() && chs2_turn(&tcs, true) == CHS_OK ? 0 : -1; }
void Pmr171Store_Diag(uint32_t* sector, uint32_t* used, uint32_t* all)
{
    *sector = Pmr171Store_Up() ? tcs.sector[tcs.active] : 0xFFu;
    *all = CHANSTORE_WORDS;
    *used = Pmr171Store_Up() ? CHANSTORE_WORDS - chs2_free_words(&tcs) : 0u;
}

#define WIN_BASE   0x08140000u                 /* sector 10 */
#define SECT       0x20000u
#define WIN_SIZE   (4 * SECT)                  /* sectors 10-13 */
#define FW         32u
#define NFW        (WIN_SIZE / FW)

stub_flash_regs_t stub_flash_regs;
stub_scb_t stub_scb;
int stub_faultmask;
static uint32_t ecc_on_read;                   /* the ECC flags the probe's next read raises */

/* An unreadable flash word (a double ECC error, a word torn by a power cut) is a
 * 4 KB page with no access: a plain load of it faults, and the case dies by
 * SIGSEGV as the radio would at every boot; a load made while BFHFNMIGN is set
 * sets SR2's double-error flag and reads on, and the page shuts again at the
 * next barrier with BFHFNMIGN clear. An erase of its sector clears it. */
static uintptr_t bad_pg;
static int bad_open;
static void on_segv(int sig, siginfo_t* si, void* uc)
{
    (void)sig; (void)uc;
    const uintptr_t a = (uintptr_t)si->si_addr;
    if (bad_pg && a - bad_pg < 4096u && (stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk))
    {
        mprotect((void*)bad_pg, 4096, PROT_READ | PROT_WRITE);
        bad_open = 1;
        stub_flash_regs.SR2 |= FLASH_SR_DBECCERR;
        return;
    }
    signal(SIGSEGV, SIG_DFL);                  /* a plain load: the fault is taken */
}
static void bad_set(uint32_t addr)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    bad_pg = addr & ~(uintptr_t)0xFFFu;
    mprotect((void*)bad_pg, 4096, PROT_NONE);
}
static void bad_erased(const uint8_t* s)
{
    if (bad_pg && bad_pg - (uintptr_t)s < SECT)
    {
        mprotect((void*)bad_pg, 4096, PROT_READ | PROT_WRITE);
        bad_pg = 0;
        bad_open = 0;
    }
}

/* rx-readback: after_program_n programs each end with the next guarded read flagged
 * (a double ECC error, as a status bit), the first read after image K's program; with
 * land_wrong set a program lands with word 3 changed */
static int after_program_n, land_wrong;

/* store-13: every late_period-th program is held, unseen by SR2 and by reads, for late_reads
 * guarded reads, then lands; with late_eop it sets EOP as it lands (it ended after the HAL's
 * wait: image O), without it the HAL saw EOP and cleared it and only the reads were stale.
 * A held program also lands at the next HAL call or the lock. */
static long late_period, late_reads, late_left;
static int late_eop;
static uint8_t* late_dst;
static uint8_t late_buf[32];
static void late_land(void)
{
    if (!late_dst) return;
    memcpy(late_dst, late_buf, sizeof late_buf);
    if (late_eop) stub_flash_regs.SR2 |= FLASH_SR_EOP;
    late_dst = NULL;
    late_left = 0;
}
/* store-15, image Y: the D-cache as FAULTMASK leaves it. With the MPU off at priority -1 a
 * guarded load of bank 2 is cacheable (the default map), so each line it covers is kept as
 * read; a later erase or program reaches the flash but not the line, and a load of the line
 * reads it until it's invalidated. Only the guarded loads allocate: the store reads bank 2
 * no other way. A stale line is put in the window for the loads and taken out at the next
 * barrier; a power cut's reboot starts with the cache empty. */
static uint8_t* flash;
static uint8_t dc_valid[NFW], dc_line[NFW][FW], dc_true[NFW][FW];
static uint32_t dc_swap[NFW], dc_nswap;
static void dc_unswap(void)
{
    while (dc_nswap > 0)
    {
        const uint32_t l = dc_swap[--dc_nswap];
        memcpy(flash + l * FW, dc_true[l], FW);
    }
}
static void dc_reset(void)
{
    dc_unswap();
    memset(dc_valid, 0, sizeof dc_valid);
}
static uint32_t dc_count(void)
{
    uint32_t n = 0;
    for (uint32_t l = 0; l < NFW; l++) n += dc_valid[l];
    return n;
}
static long fw_reads;                          /* flash words read */
void stub_dcache_loads(uint32_t addr, uint32_t nfw)
{
    fw_reads += nfw;
    for (uint32_t f = 0; f < nfw; f++)
    {
        const uint32_t a = addr + f * FW;
        if (a < WIN_BASE || a - WIN_BASE >= WIN_SIZE) continue;
        const uint32_t l = (a - WIN_BASE) / FW;
        uint8_t* w = flash + l * FW;
        if (!dc_valid[l])
        {
            memcpy(dc_line[l], w, FW);
            dc_valid[l] = 1;
        }
        else if (memcmp(dc_line[l], w, FW) != 0)
        {
            memcpy(dc_true[l], w, FW);
            memcpy(w, dc_line[l], FW);
            dc_swap[dc_nswap++] = l;
        }
    }
}
void SCB_InvalidateDCache_by_Addr(uint32_t* addr, int32_t dsize)
{
    dc_unswap();
    const uintptr_t a = (uintptr_t)addr;
    for (uintptr_t x = a & ~(uintptr_t)(FW - 1); dsize > 0 && x < a + (uintptr_t)dsize; x += FW)
    {
        if (x >= WIN_BASE && x - WIN_BASE < WIN_SIZE) dc_valid[(x - WIN_BASE) / FW] = 0;
    }
}

/* At each barrier: a write to CCR2 clears those SR2 flags (write-one-to-clear), and
 * a read made while BFHFNMIGN is set raises the flags armed in ecc_on_read. */
void stub_sync(void)
{
    dc_unswap();
    stub_flash_regs.SR2 &= ~stub_flash_regs.CCR2;
    stub_flash_regs.CCR2 = 0;
    if ((stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk) && ecc_on_read)
    {
        stub_flash_regs.SR2 |= ecc_on_read;
        ecc_on_read = 0;
    }
    if (bad_open && !(stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk))
    {
        mprotect((void*)bad_pg, 4096, PROT_NONE);
        bad_open = 0;
    }
    if (late_dst && (stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk) && --late_left <= 0) late_land();
}
static uint8_t* flash;
static uint8_t programmed[NFW];
static long refused, erases[16], programs;
static long kicks, unkicked;                   /* watchdog-1: IWDG refreshes; flash steps with none just before */
static bool kicked;
void Pmr171Fault_WdgKick(void) { kicks++; kicked = true; }
static long budget = -1;                       /* flash operations left before the power goes */
static int torn;                               /* the cut lands in the middle of that operation */
static jmp_buf cut;

/* HAL 1.2.0's wait needed BSY, QW and WBNE all set, so its erase and program returned with
 * the flash still at work: here each is left running (QW set) and ends only when the store
 * polls SR2, or at the next HAL call or the lock; a read before then sees the flash as it
 * was. A HAL call while one runs is refused with PGSERR (a guess at what the H7 does). */
FLASH_ProcessTypeDef pFlash;
volatile uint32_t pmr171_hal_sr2;              /* the real HAL's: SR2 as its program wait ended */
static int run_kind;                           /* 0 idle, 1 program, 2 erase */
static uint8_t* run_dst;
static uint8_t run_buf[32];
static uint32_t run_sector, run_err;           /* run_err: SR2 error bits when it ends */
static void run_end(void)
{
    if (run_kind == 1 && land_wrong) run_buf[12] ^= 0x01;
    if (run_kind == 1) memcpy(run_dst, run_buf, sizeof run_buf);
    if (run_kind == 1 && after_program_n > 0) { after_program_n--; ecc_on_read = FLASH_SR_DBECCERR; }
    if (run_kind == 2) memset(run_dst, 0xFF, 0x20000u);
    if (run_kind) stub_flash_regs.SR2 = (stub_flash_regs.SR2 & ~(FLASH_SR_QW | FLASH_SR_BSY)) | run_err;
    run_kind = 0;
    run_err = 0;
    (void)run_sector;
}
/* store-16: test.9's first start over the stock (9 Dec 2026, twice): the format's second program
 * failed, PGSERR2 seen by the HAL, the word left erased; a restart's single program of the same word
 * passed. RM0433 4.7.3: a write that reaches bank 2 before PG2 is rejected and changes nothing. Here,
 * with pg_race on, every program of a start but its first reaches the flash before the HAL's own set
 * of PG2, unless the store read PG2 set in CR2 before the call. */
static int pg_race, pg_race_n;
static bool pg_seen;
uint32_t stub_cr2_read(void)
{
    const uint32_t v = stub_flash_regs.CR2;
    if (v & FLASH_CR_PG) pg_seen = true;
    return v;
}
static bool bank_stuck;
static uint32_t stuck_till;                    /* when it lets go (fl_us), 0 never */
uint32_t stub_sr2_read(void)
{
    fl_us++;
    if (stuck_till != 0 && fl_us >= stuck_till) bank_stuck = false;
    if (bank_stuck) return stub_flash_regs.SR2 | FLASH_SR_BSY;
    uint32_t v = stub_flash_regs.SR2;
    run_end();
    return v;
}
static void run_start(int kind, uint8_t* dst, const uint8_t* src)
{
    run_kind = kind;
    run_dst = dst;
    if (src) memcpy(run_buf, src, sizeof run_buf);
    stub_flash_regs.SR2 |= FLASH_SR_QW | FLASH_SR_BSY;
}
static long erase_err_at = -1;
/* what that erase leaves: the sector's second half gone, or its first with the marks; then the bank may stay stuck */
static bool erase_err_front, erase_err_stick;
static bool prog_err_arm, prog_err_now;   /* the first program after the next erase fails, nothing written: the valid mark */
static bool run_busy(void)
{
    if (!run_kind) return false;
    run_end();
    pFlash.ErrorCode = HAL_FLASH_ERROR_PGS_BANK2;
    return true;
}

/* the locks, each bank's own: HAL 1.2.0's HAL_FLASH_Unlock unlocks only when both banks are
 * locked, HAL_FLASH_Lock locks both. A locked bank 2 erases nothing and the HAL says OK; a
 * program there writes nothing and raises PGSERR, which the HAL's wait doesn't see in time. */
static int unlock_fails;
HAL_StatusTypeDef HAL_FLASH_Unlock(void)
{
    if (!(stub_flash_regs.CR1 & FLASH_CR_LOCK) || !(stub_flash_regs.CR2 & FLASH_CR_LOCK)) return HAL_ERROR;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = 0;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Lock(void) { late_land(); run_end(); stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK; return HAL_OK; }
HAL_StatusTypeDef HAL_FLASHEx_Unlock_Bank2(void)
{
    if (unlock_fails) return HAL_ERROR;
    stub_flash_regs.CR2 = 0;
    return HAL_OK;
}
static bool bank2_locked(void) { return stub_flash_regs.CR2 & FLASH_CR_LOCK; }
static long program_err_at = -1;               /* that program ends with OPERR */
static long drop_period;                       /* store-12: every drop_period-th program is dropped */

static bool power_goes(void)
{
    if (budget == 0) return true;
    if (budget > 0) budget--;
    return false;
}

HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef* e, uint32_t* sectorError)
{
    uint32_t sector = (e->Banks == FLASH_BANK_2 ? 8u : 0u) + e->Sector;
    *sectorError = 0;
    if (!kicked) unkicked++;
    kicked = false;
    late_land();
    if (run_busy()) return HAL_ERROR;
    if (bank2_locked()) return HAL_OK;
    if (e->TypeErase != FLASH_TYPEERASE_SECTORS || e->NbSectors != 1 || sector < 10 || sector > 13)
    {
        refused++;
        return HAL_ERROR;
    }
    uint8_t* s = flash + (sector - 10) * SECT;
    bad_erased(s);
    if (power_goes())
    {
        /* page-roll: what a cut erase leaves is any part of the sector. 1: the header half survives; 2: only the valid
         * mark is gone; 3: only the receive mark is left; 4: the header half is gone; 5: only the receive mark is gone;
         * 6: the valid mark and the upper half are gone, so the newest values with them */
        switch (torn)
        {
        case 1: memset(s + SECT / 2, 0xFF, SECT / 2); break;
        case 2: memset(s + FW, 0xFF, FW); break;
        case 3: memset(s + FW, 0xFF, SECT - FW); break;
        case 4: memset(s, 0xFF, SECT / 2); break;
        case 5: memset(s, 0xFF, FW); break;
        case 6: memset(s + FW, 0xFF, FW); memset(s + SECT / 2, 0xFF, SECT / 2); break;
        default: break;
        }
        if (torn) memset(programmed + (sector - 10) * (SECT / FW), 1, SECT / FW);   /* no program before a whole erase */
        longjmp(cut, 1);
    }
    erases[sector]++;
    if (erase_err_at >= 0 && erase_err_at-- == 0)
    {
        memset(erase_err_front ? s : s + SECT / 2, 0xFF, SECT / 2);
        bank_stuck = bank_stuck || erase_err_stick;
        stub_flash_regs.SR2 |= FLASH_SR_OPERR;
        pFlash.ErrorCode = HAL_FLASH_ERROR_PGS_BANK2;
        return HAL_ERROR;
    }
    prog_err_now = prog_err_arm;
    prog_err_arm = false;
    run_start(2, s, NULL);
    run_sector = sector;
    memset(programmed + (sector - 10) * (SECT / FW), 0, SECT / FW);
    return HAL_OK;
}

static uint32_t prog_addr[4], prog_w[4][8];   /* the first programs: address and words */
static long prog_n;
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data)
{
    late_land();
    if (!kicked) unkicked++;
    kicked = false;
    stub_flash_regs.SR2 &= ~FLASH_SR_EOP;          /* the HAL clears EOP first */
    if (run_busy()) return HAL_ERROR;
    if (prog_err_now)
    {
        prog_err_now = false;
        pFlash.ErrorCode = HAL_FLASH_ERROR_PGS_BANK2;
        return HAL_ERROR;
    }
    if (bank2_locked())
    {
        stub_flash_regs.SR2 |= FLASH_SR_PGSERR;
        return HAL_OK;
    }
    const bool pg_early = pg_seen;
    pg_seen = false;
    stub_flash_regs.CR2 &= ~FLASH_CR_PG;       /* the HAL clears PG2 as it ends */
    if (pg_race && pg_race_n++ > 0 && !pg_early)
    {
        pFlash.ErrorCode = HAL_FLASH_ERROR_PGS_BANK2;   /* the wait saw PGSERR2 and cleared it */
        return HAL_ERROR;
    }
    if (type != FLASH_TYPEPROGRAM_FLASHWORD || addr % FW != 0 || addr < WIN_BASE
        || addr - WIN_BASE > WIN_SIZE - FW || programmed[(addr - WIN_BASE) / FW])
    {
        refused++;
        return HAL_ERROR;
    }
    uint8_t* d = flash + (addr - WIN_BASE);
    const uint8_t* src = (const uint8_t*)(uintptr_t)data;
    if (prog_n < 4) { prog_addr[prog_n] = addr; memcpy(prog_w[prog_n], src, FW); }
    prog_n++;
    if (power_goes())
    {
        if (torn)                              /* half landed; even a half of all ones may leave ECC cells changed (RM0433 p161): */
        {                                      /* the word is never taken as erased (store-v2-fix 4) */
            memcpy(d, src, FW / 2);
            programmed[(addr - WIN_BASE) / FW] = 1;
        }
        longjmp(cut, 1);
    }
    if (drop_period && programs % drop_period == drop_period - 1)
    {
        programs++;                            /* the HAL's OK, no error bit, the word left erased */
        pmr171_hal_sr2 = 0;                    /* and no EOP in its wait */
        return HAL_OK;
    }
    if (late_period && programs % late_period == late_period - 1)
    {
        programs++;
        late_dst = d;
        memcpy(late_buf, src, sizeof late_buf);
        late_left = 3 * late_reads + 1;        /* three barriers with BFHFNMIGN set per guarded read */
        programmed[(addr - WIN_BASE) / FW] = 1;
        pmr171_hal_sr2 = late_eop ? 0 : FLASH_SR_EOP;   /* without late_eop the HAL saw it end */
        return HAL_OK;
    }
    if (programs++ == program_err_at) run_err = FLASH_SR_OPERR;
    pmr171_hal_sr2 = run_err ? run_err : FLASH_SR_EOP;
    run_start(1, d, src);
    programmed[(addr - WIN_BASE) / FW] = 1;
    return HAL_OK;
}

static long copies;                            /* saves that took a copy of the store (more than one program) */
static uint32_t v1_next[2];                    /* each v1 page's next slot */
static uint8_t kmodel[4][48];                  /* the keys the store must hold */
static int khas[4];
static uint8_t snap_v1[2 * SECT], snap_v1prog[2 * (SECT / FW)];
/* ---- helpers ---------------------------------------------------------- */
static uint16_t model[NB_OF_VAR];
static bool has[NB_OF_VAR];
static int fails;
#define CHECK(c) do { if (!(c)) { printf("    line %d: %s\n", __LINE__, #c); fails++; return; } } while (0)

static void flash_blank(void)
{
    memset(flash, 0xFF, WIN_SIZE);
    dc_reset();
    memset(programmed, 0, sizeof programmed);
    memset(has, 0, sizeof has);
    refused = programs = 0;
    late_period = late_reads = late_left = 0;
    late_eop = 0;
    pmr171_hal_sr2 = 0;
    late_dst = NULL;
    memset(erases, 0, sizeof erases);
    prog_n = 0; copies = 0; v1_next[0] = v1_next[1] = 0;
    memset(khas, 0, sizeof khas); memset(kmodel, 0, sizeof kmodel);
}

static bool page_blank(int page)
{
    for (uint32_t i = 0; i < SECT; i++) if (flash[page * SECT + i] != 0xFF) return false;
    return true;
}

/* stock code left in a page: pseudo-random words, some of which look like
 * old-format variables (virtual addresses 0xAA01 and up), header halfword set;
 * over_data leaves the first 64 bytes blank instead */
static void fill_stock(int page, uint16_t header, bool over_data)
{
    uint32_t x = 0x12345678u + (uint32_t)page;
    uint8_t* p = flash + page * SECT;
    for (uint32_t i = 0; i < SECT; i += 4)
    {
        x = x * 1664525u + 1013904223u;
        uint32_t w = (i % 64 == 8) ? (0xAA01u + (x >> 24)) << 16 | (x & 0xFFFF) : x;
        memcpy(p + i, &w, 4);
    }
    if (over_data) memset(p, 0xFF, 64);
    else memcpy(p, &header, 2);
    memset(programmed + page * (SECT / FW), 1, SECT / FW);
}

static void read_all(void)
{
    for (uint16_t id = 0; id < NB_OF_VAR; id++)
    {
        uint16_t v = 0xDEAD;
        uint16_t r = Flash_ReadVariable(id, &v);
        CHECK(has[id] ? (r == 0 && v == model[id]) : r == 1);
    }
}

static void put(uint16_t id, uint16_t v)
{
    const long p = programs;
    CHECK(Flash_WriteVariable(id, v) == HAL_OK);
    if (programs - p > 1) copies++;
    model[id] = v; has[id] = true;
}

/* ---- cases -------------------------------------------------------------- */
/* store-v2: settings and keys live in the combined store (CHS2) in sectors 12-13. Sectors 10-11
 * hold the v1 page store, read once by the migration (pmr171_v1_page, the table, the key
 * finder) and never written. The v1 cases build each page state Flash_InitA handled as raw
 * sector images; the read-back, watchdog and lock cases run on the saves in 12-13. */
static long erases_all(void) { return erases[10] + erases[11] + erases[12] + erases[13]; }
static bool in_store(int i) { return prog_n > i && prog_addr[i] >= 0x08180000u && prog_addr[i] < 0x081C0000u; }
static uint32_t where_of(int i) { return ((prog_addr[i] - WIN_BASE) / FW & 0x3FFFu) << 8; }
static void tab_forget(void) { (void)Pmr171Flash_V1Begin(); }   /* a power-up */
static void key_rec(uint8_t* rec, uint8_t v) { memset(rec, v, 48); rec[0] = 1; }

static void v1_word(uint8_t page, uint32_t slot, const uint32_t w[PMR171_FW_WORDS])
{
    const uint32_t off = page * SECT + slot * FW;
    memcpy(flash + off, w, FW);
    programmed[off / FW] = 1;
}
/* the receive mark, then: valid 1 the valid mark, 2 a valid mark the cut left unfinished (a DONE page), 0 none */
static void v1_page_marks(uint8_t page, int valid)
{
    v1_word(page, 0, pmr171_mark_receive);
    if (valid == 1) v1_word(page, 1, pmr171_mark_valid);
    if (valid == 2)
    {
        uint32_t w[PMR171_FW_WORDS];
        memcpy(w, pmr171_mark_valid, FW);
        w[7] |= 1u;                            /* its last bit left erased */
        v1_word(page, 1, w);
    }
    if (v1_next[page] < PMR171_SLOT_FIRST) v1_next[page] = PMR171_SLOT_FIRST;
}
/* one record; expect: the migration must bring this value */
static void v1_var(uint8_t page, uint16_t id, uint16_t v, bool expect)
{
    uint32_t w[PMR171_FW_WORDS] = { 0 };
    w[0] = (uint32_t)Flash_GetVirtAddrForId(id) << 16 | v;
    w[1] = ~w[0];
    v1_word(page, v1_next[page]++, w);
    if (expect) { model[id] = v; has[id] = true; }
}
/* a record the power cut tore: its check word never programmed, skipped */
static void v1_torn(uint8_t page, uint16_t id, uint16_t v)
{
    uint32_t w[PMR171_FW_WORDS] = { 0 };
    w[0] = (uint32_t)Flash_GetVirtAddrForId(id) << 16 | v;
    w[1] = 0xFFFFFFFFu;
    v1_word(page, v1_next[page]++, w);
}
/* a key record (rec NULL: cleared); parts 1: its second word never written */
static void v1_key_n(uint8_t page, uint8_t slot, const uint8_t* rec, int parts, bool expect)
{
    for (int part = 0; part < (rec ? parts : 1); part++)
    {
        uint32_t w[PMR171_FW_WORDS] = { 0 };
        w[0] = PMR171_KEY_TAG | (uint32_t)slot << 8 | (uint32_t)part;
        if (rec) memcpy(&w[2], rec + 24 * part, 24);
        w[1] = pmr171_key_check(w);
        v1_word(page, v1_next[page]++, w);
    }
    if (expect)
    {
        khas[slot] = rec != NULL;
        memset(kmodel[slot], 0, 48);
        if (rec) memcpy(kmodel[slot], rec, 48);
    }
}
static void v1_key(uint8_t page, uint8_t slot, const uint8_t* rec, bool expect) { v1_key_n(page, slot, rec, 2, expect); }
/* every id once, a newer copy of every 7th, two torn records */
static void v1_full(uint8_t page, uint16_t salt, bool expect)
{
    for (uint16_t id = 0; id < NB_OF_VAR; id++) v1_var(page, id, (uint16_t)(id * 7u + salt), expect);
    for (uint16_t id = 0; id < NB_OF_VAR; id += 7) v1_var(page, id, (uint16_t)(0x8000u | (id + salt)), expect);
    v1_torn(page, 14, 0x1414);
    v1_torn(page, 1000, 0x1000);
}
/* slot 0 set, then a record cut after its first word; 1 set then cleared; 2 set twice; 3 never */
static void v1_keys(uint8_t page, uint8_t salt, bool expect)
{
    uint8_t rec[48];
    key_rec(rec, (uint8_t)(0x11 + salt)); v1_key(page, 0, rec, expect);
    key_rec(rec, (uint8_t)(0x22 + salt)); v1_key(page, 1, rec, expect);
    v1_key(page, 1, NULL, expect);
    key_rec(rec, (uint8_t)(0x33 + salt)); v1_key(page, 2, rec, expect);
    key_rec(rec, (uint8_t)(0x44 + salt)); v1_key(page, 2, rec, expect);
    key_rec(rec, (uint8_t)(0x55 + salt)); v1_key_n(page, 0, rec, 1, false);
}
static void keys_all(void)
{
    for (uint8_t k = 0; k < 4; k++)
    {
        uint8_t got[48];
        memset(got, 0xA5, sizeof got);
        const int r = Pmr171Flash_KeyGet(k, got);
        CHECK(memcmp(got, kmodel[k], 48) == 0 && r == (khas[k] ? 1 : 0));
    }
}
static void v1_snap(bool bytes) { if (bytes) memcpy(snap_v1, flash, sizeof snap_v1); memcpy(snap_v1prog, programmed, sizeof snap_v1prog); }
/* sectors 10-11 as the image left them: never erased, no word programmed; bytes: compared too
 * (not over an unreadable page) */
static void v1_kept(bool bytes)
{
    CHECK(erases[10] == 0 && erases[11] == 0 && memcmp(snap_v1prog, programmed, sizeof snap_v1prog) == 0);
    if (bytes) CHECK(memcmp(snap_v1, flash, sizeof snap_v1) == 0);
}
/* the boot that migrates the image and the next: every setting and key the picked page holds,
 * nothing else, migrated once, 10-11 untouched, then a save */
static void migrate_check(uint16_t want_page, bool bytes)
{
    tab_forget();
    CHECK((Pmr171Flash_V1Begin(), pmr171_v1_page) == want_page);
    v1_snap(bytes);
    CHECK(Flash_Init() == HAL_OK && tcs_open && !chs2_needs_migration(&tcs) && refused == 0);
    v1_kept(bytes);
    if (fails) return;
    read_all();
    if (fails) return;
    keys_all();
    if (fails) return;
    const long p = programs, e = erases_all();
    tab_forget();
    CHECK(Flash_Init() == HAL_OK && programs == p && erases_all() == e);
    read_all();
    if (fails) return;
    keys_all();
    if (fails) return;
    put(7, 0x0707);
    read_all();
    if (fails) return;
    v1_kept(bytes);
}
/* saves until one takes a copy of the store into the other sector */
static void copy_now(void)
{
    const long c = copies;
    for (uint32_t n = 0; copies == c && n < 20000 && !fails; n++) put((uint16_t)(n % 5), (uint16_t)n);
    CHECK(copies == c + 1);
}

/* ---- the v1 page reader and the migration (each state Flash_InitA handled) ---- */
static void case_blank(void)
{
    flash_blank();
    migrate_check(NO_VALID_PAGE, true);
    CHECK(page_blank(0) && page_blank(1) && erases_all() == 1);
    CHECK(Flash_Init() == HAL_OK);              /* the boot after keeps the save */
    read_all();
    CHECK(refused == 0);
}

static void stock(uint16_t header, bool over_data, bool page1_stock)
{
    flash_blank();
    fill_stock(0, header, over_data);
    if (page1_stock) fill_stock(1, header, over_data);
    migrate_check(NO_VALID_PAGE, true);         /* nothing of the stock code reads as a setting or key */
    put(3, 0x0042);
    put(400, 0xBEEF);
    read_all();
    v1_kept(true);
    CHECK(refused == 0);
}
static void case_stock_0000(void) { stock(0x0000, false, false); stock(0x0000, false, true); }
static void case_stock_eeee(void) { stock(0xEEEE, false, false); stock(0xEEEE, false, true); }
static void case_stock_other(void) { stock(0x4F21, false, false); stock(0x4F21, false, true); }
static void case_stock_ffff(void) { stock(0, true, false); stock(0, true, true); }

/* a valid page, on either sector, the other erased or stock code: every id, newer copies, torn
 * records skipped, every key state */
static void case_v1_valid(void)
{
    for (int variant = 0; variant < 4 && !fails; variant++)
    {
        const uint8_t p = (uint8_t)(variant & 1);
        flash_blank();
        if (variant & 2) fill_stock(p ^ 1, 0x4F21, false);
        v1_page_marks(p, 1);
        v1_full(p, 3, true);
        v1_keys(p, 0, true);
        migrate_check(p, true);
    }
}
/* power lost while copying: the valid page whole, the receiving page holds the save that started
 * the copy and part of the rest. As v1's Flash_InitA, the receive page's records first, then the
 * valid page's (store-v2-fix 6; this case took the valid page alone before). The erase counts
 * above at 1 (12-13: 2) count the migration's target erase: a copy target not erased this boot is
 * erased first (store-v2-fix 4) */
static void case_v1_copying(void)
{
    for (int variant = 0; variant < 2 && !fails; variant++)
    {
        const uint8_t p = (uint8_t)variant, q = (uint8_t)(p ^ 1);
        uint8_t rec[48];
        flash_blank();
        v1_page_marks(p, 1);
        v1_full(p, 3, true);
        v1_keys(p, 0, true);
        v1_page_marks(q, 0);
        v1_var(q, 5, 0x5555, true);
        for (uint16_t id = 0; id < 300; id++) if (id != 5) v1_var(q, id, model[id], false);
        key_rec(rec, 0x66);
        v1_key(q, 3, rec, true);
        migrate_check(p, true);
    }
}
/* power lost while marking the copy valid (a DONE page: the old page already erased, torn in its
 * erase, or Flash_InitA's own second copy cut): the DONE page comes over */
static void case_v1_done(void)
{
    for (int variant = 0; variant < 6 && !fails; variant++)
    {
        const uint8_t p = (uint8_t)(variant & 1), q = (uint8_t)(p ^ 1);
        flash_blank();
        v1_page_marks(p, 2);
        v1_full(p, 9, true);
        v1_keys(p, 1, true);
        if (variant >> 1 == 1) fill_stock(q, 0x0000, false);
        if (variant >> 1 == 2)
        {
            v1_page_marks(q, 0);
            for (uint16_t id = 0; id < 100; id++) v1_var(q, id, model[id], false);
        }
        migrate_check(p, true);
    }
}
/* power lost after the copy, in or after the old page's erase: the receiving page comes over */
static void case_v1_receive(void)
{
    for (int variant = 0; variant < 4 && !fails; variant++)
    {
        const uint8_t p = (uint8_t)(variant & 1);
        flash_blank();
        v1_page_marks(p, 0);
        v1_full(p, 5, true);
        v1_keys(p, 2, true);
        if (variant & 2) fill_stock(p ^ 1, 0xEEEE, false);
        migrate_check(p, true);
    }
}
/* a pair the store never leaves (both valid, both receiving, both done): Flash_InitA formatted,
 * so nothing comes over */
static void case_v1_pairs(void)
{
    for (int st = 0; st < 3 && !fails; st += 2)   /* two receiving pages: case_v1_both_receive (page-roll) */
    {
        flash_blank();
        for (uint8_t p = 0; p < 2; p++)
        {
            v1_page_marks(p, st == 0 ? 1 : 2);
            v1_full(p, (uint16_t)(p + 1), false);
            v1_keys(p, p, false);
        }
        migrate_check(NO_VALID_PAGE, true);
    }
}
/* image J: page 0 only the receive mark, page 1 blank: an empty page, no erase every boot */
static void case_receive_mark_only(void)
{
    flash_blank();
    v1_page_marks(0, 0);
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    migrate_check(PAGE0, true);
    CHECK(erases_all() == 1);
    const long e = erases_all(), p = programs;
    CHECK(Flash_Init() == HAL_OK && erases_all() == e && programs == p);   /* no erase every boot */
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(9, 0x0123) == HAL_OK && Flash_Init() == HAL_OK);
    CHECK(Flash_ReadVariable(9, &v) == 0 && v == 0x0123 && erases_all() == e);
    v1_kept(true);
}

/* a store the old firmware wrote (ids 1-494, the format of docs/reports/store-h7.md, built by hand
 * here) migrates whole, then a copy of the combined store keeps it */
static void old_slot(uint32_t slot, uint16_t id, uint16_t v)
{
    uint32_t w[PMR171_FW_WORDS] = { 0 };
    w[0] = (uint32_t)(0xAA01u + id) << 16 | v;
    w[1] = ~w[0];
    memcpy(flash + slot * FW, w, FW);
    programmed[slot] = 1;
    model[id] = v; has[id] = true;
}
static void case_old_store(void)
{
    flash_blank();
    memcpy(flash, pmr171_mark_receive, FW); programmed[0] = 1;
    memcpy(flash + FW, pmr171_mark_valid, FW); programmed[1] = 1;
    uint32_t slot = PMR171_SLOT_FIRST;
    for (uint16_t id = 1; id <= 494; id++) old_slot(slot++, id, (uint16_t)(id * 5u + 2u));
    for (uint16_t id = 7; id <= 494; id += 7) old_slot(slot++, id, (uint16_t)(0x8000u | id));   /* newer copies */
    migrate_check(PAGE0, true);                 /* 1-494 as written, 0 and 495-1022 absent */
    if (fails) return;
    copy_now();
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    v1_kept(true);
    CHECK(refused == 0);
}
/* ids above the old limit (0x1ff): broadcast FM's 513-522, others' and the top one, from the v1
 * page and through copies both ways */
static void case_high_ids(void)
{
    static const uint16_t ids[] = { 512, 513, 514, 515, 518, 522, 523, 700, 1000, NB_OF_VAR - 1 };
    CHECK(NB_OF_VAR == 0x3ff);
    CHECK(Flash_GetVirtAddrForId(NB_OF_VAR - 1) == 0xADFFu);    /* the top id: no wrap, far below 0xFFFF */
    flash_blank();
    v1_page_marks(0, 1);
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++) v1_var(0, ids[i], (uint16_t)(0xC000u + ids[i]), true);
    migrate_check(PAGE0, true);
    for (int round = 0; round < 2 && !fails; round++)   /* 12 to 13, then back */
    {
        copy_now();
        put(514, (uint16_t)(7 + round));
        put(NB_OF_VAR - 1, (uint16_t)(0x77 + round));
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
    }
    CHECK(refused == 0);
}
/* the one-pass table (pmr171_tab_get, now the migration's reader) against a plain scan, one a
 * look-up: the last good copy wins, a torn or unreadable slot is skipped */
static bool ref_get(uint8_t page, uint16_t va, uint16_t* v)
{
    bool found = false;
    for (uint32_t s = PMR171_SLOT_FIRST; s < PMR171_SLOTS; s++)
    {
        uint32_t q[PMR171_FW_WORDS];
        if (pmr171_fw_read(pmr171_slot_addr(page, s), q, 2) && (q[0] >> 16) == va && q[1] == ~q[0])
        {
            *v = (uint16_t)q[0];
            found = true;
        }
    }
    return found;
}
static void tab_cmp(const char* what)
{
    const uint16_t page = (Pmr171Flash_V1Begin(), pmr171_v1_page);
    CHECK(page != NO_VALID_PAGE);
    for (uint32_t id = 0; id <= NB_OF_VAR; id++)
    {
        uint16_t a = 0xDEAD, b = 0xBEEF;
        const bool r = ref_get((uint8_t)page, Flash_GetVirtAddrForId((uint16_t)id), &b);
        const int got = Pmr171Flash_V1Setting((uint16_t)id, &a);
        if ((got == 1) != r || (r && a != b))
        {
            printf("    %s: id %u table %d/%04x scan %d/%04x\n", what, (unsigned)id, got, a, r, b);
            fails++;
            return;
        }
    }
}
#define SAVE_N 668u                            /* MAX_VAR_ADDR: the values a save writes */
/* a save as UiConfiguration's: Flash_UpdateVariable over every value, the first changes of them
 * new: one program a changed value, nothing for the rest */
static void save_programs(uint32_t changes)
{
    const long p0 = programs, c0 = copies;
    for (uint32_t id = 0; id < SAVE_N; id++)
    {
        const uint16_t v = (uint16_t)((has[id] ? model[id] : 0x4000u + id) ^ (id < changes ? 0x0101u : 0u));
        const long p = programs;
        CHECK(Flash_UpdateVariable((uint16_t)id, v) == HAL_OK);
        if (programs - p > 1) copies++;
        model[id] = v; has[id] = true;
    }
    CHECK(copies == c0 && programs - p0 == (long)changes);
}
/* page-roll: a cut in an older build's last erase can leave both pages receiving: the whole copy moves in */
/* a whole copy whose valid mark was cut beside a receiving page: the receiving page's values go first, the rest from the
 * whole one, as batch 7's own start (Flash_InitA's PMR171_PG_DONE) reads the pair */
static void case_v1_cut_mark_and_receive(void)
{
    for (int part = 0; part < 2; part++)
    {
        flash_blank();
        v1_page_marks((uint8_t)!part, 2); v1_page_marks((uint8_t)part, 0);
        for (uint16_t id = 0; id < 600; id++) v1_var((uint8_t)!part, id, (uint16_t)(id + 7u), true);
        for (uint16_t id = 0; id < 40; id++) v1_var((uint8_t)part, id, (uint16_t)(id + 900u), true);
        CHECK(Flash_Init() == HAL_OK);
        read_all();
    }
}
static void case_v1_both_receive(void)
{
    for (int part = 0; part < 2; part++)
    {
        flash_blank();
        v1_page_marks(part, 0); v1_page_marks(!part, 0);
        for (uint16_t id = 0; id < 40; id++) v1_var((uint8_t)part, id, 1, false);        /* what the erase left */
        for (uint16_t id = 0; id < 600; id++) v1_var((uint8_t)!part, id, (uint16_t)(id + 7u), true);
        CHECK(Flash_Init() == HAL_OK);
        read_all();
    }
}
/* review-366 L4: bank 2 busy past a wait at the start: nothing is moved or written on that, and the next start has it all */
static void case_busy_start(void)
{
    flash_blank();
    v1_page_marks(0, 1);
    for (uint16_t id = 0; id < 60; id++) v1_var(0, id, (uint16_t)(id + 100u), true);
    stuck_till = fl_us + 2000000u; bank_stuck = true;   /* a wait that ends inside its 3 s is only a wait */
    CHECK(Flash_Init() == HAL_OK);
    bank_stuck = false; stuck_till = 0;
    read_all();
    flash_blank();
    v1_page_marks(0, 1);
    for (uint16_t id = 0; id < 60; id++) v1_var(0, id, (uint16_t)(id + 100u), true);
    const long e0 = erases_all(), p0 = programs;
    stuck_till = fl_us + 3000500u; bank_stuck = true;
    CHECK(Flash_Init() != HAL_OK && erases_all() == e0 && programs == p0);
    bank_stuck = false; stuck_till = 0;
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    stuck_till = fl_us + 3000500u; bank_stuck = true;   /* and the same once moved */
    const long e1 = erases_all(), p1 = programs;
    CHECK(Flash_Init() != HAL_OK && erases_all() == e1 && programs == p1);
    bank_stuck = false; stuck_till = 0;
    CHECK(Flash_Init() == HAL_OK);
    read_all();
}
/* store-autosave on the log: the count writes nothing; a save that fits writes, one that doesn't is skipped or said to turn */
static uint32_t as_changes, as_saves;
static uint16_t as_pass(void)
{
    uint16_t r = 0;
    Pmr171Flash_SaveBegin();
    for (uint16_t id = 0; id < 90u; id++) r |= Flash_UpdateVariable(id, (uint16_t)(model[id] + (id < as_changes ? 1u : 0u)));
    return r | Pmr171Flash_SaveEnd();
}
static uint16_t as_save(void)
{
    as_saves++;
    const uint16_t r = as_pass();
    for (uint16_t id = 0; r == 0 && id < as_changes; id++) model[id]++;
    return r;
}
static void case_autosave_log(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < 90u; id++) put(id, id);
    while (Pmr171Flash_FreeSlots() > 5u * 6u && !fails) put(1000, (uint16_t)(model[1000] + 1u));   /* five words left */
    const long e0 = erases_all();
    long p0 = programs;
    as_changes = 30u;
    CHECK(Pmr171Flash_AutoSave(994u, as_pass, as_save) == PMR171_AUTOSAVE_SKIPPED && as_saves == 0 && programs == p0);   /* fits, but not the margin */
    CHECK(Pmr171Flash_SaveTurns(as_pass) == 0 && programs == p0);
    as_changes = 31u;
    CHECK(Pmr171Flash_SaveTurns(as_pass) == 1 && programs == p0);
    as_changes = 14u;
    CHECK(Pmr171Flash_AutoSave(994u, as_pass, as_save) == PMR171_AUTOSAVE_OK && as_saves == 1 && programs == p0 + 3 && erases_all() == e0);
    as_changes = 12u;
    CHECK(Pmr171Flash_SaveTurns(as_pass) == 0 && as_save() == 0 && erases_all() == e0 && Pmr171Flash_FreeSlots() == 0);   /* to the last word, no erase */
    as_changes = 1u;
    CHECK(Pmr171Flash_SaveTurns(as_pass) == 1 && as_save() == 0 && erases_all() == e0 + 1);
    uint32_t w[PMR171_STORE_DIAG_WORDS];
    Pmr171Flash_StoreDiag(w);
    CHECK(((w[4] >> 16) == 12u || (w[4] >> 16) == 13u) && w[5] >> 16 == 4096u && (w[5] & 0xFFFFu) == 4096u - Pmr171Flash_FreeSlots() / 6u);
    CHECK(Flash_Init() == HAL_OK);
    read_all();
}
static void case_table_vs_scan(void)
{
    flash_blank();
    v1_page_marks(0, 1);
    tab_forget();
    tab_cmp("empty");
    for (uint32_t n = 0; n < 3000 && !fails; n++)
    {
        v1_var(0, (uint16_t)(n * 37u % NB_OF_VAR), (uint16_t)n, true);
        if (n % 97 == 0) v1_torn(0, (uint16_t)(n % 50), 0xEEEE);
    }
    tab_forget();
    tab_cmp("duplicates and torn");
    while (v1_next[0] < PMR171_SLOTS) v1_var(0, (uint16_t)(700 + v1_next[0] % 300), (uint16_t)v1_next[0], true);
    tab_forget();
    tab_cmp("full to the last slot");
    migrate_check(PAGE0, true);                 /* the migration takes the table's values */
    if (fails) return;
    save_programs(SAVE_N);
    save_programs(10);
    save_programs(0);
    read_all();
    flash_blank();                              /* page 1 valid, page 0 stock code */
    fill_stock(0, 0x0000, false);
    v1_page_marks(1, 1);
    for (uint32_t n = 0; n < 2000; n++) v1_var(1, (uint16_t)(n * 11u % NB_OF_VAR), (uint16_t)(n ^ 0x3333u), true);
    tab_forget();
    tab_cmp("page 1");
    migrate_check(PAGE1, true);
    if (fails) return;
    bad_set(pmr171_slot_addr(PAGE1, 128));      /* unreadable: 128 used slots */
    tab_forget();
    tab_cmp("unreadable");
    CHECK(refused == 0);
}
/* chanstore-reread finding 1: an unreadable word in the v1 page at boot. The marks: not a page
 * the store trusts (Flash_InitA formatted), no fault, the store works */
static void case_unreadable_marks(void)
{
    flash_blank();
    v1_page_marks(0, 1);
    for (uint16_t id = 0; id < 50; id++) v1_var(0, id, (uint16_t)(id + 1), false);
    bad_set(WIN_BASE);                          /* page 10's marks and first slots */
    migrate_check(NO_VALID_PAGE, false);
    put(9, 0x5678);
    read_all();
    CHECK(refused == 0);
}
/* the slots' tail unreadable: what reads comes over, the rest is skipped as torn */
static void case_unreadable_tail(void)
{
    flash_blank();
    v1_page_marks(0, 1);
    for (uint16_t id = 0; id < 200; id++) v1_var(0, id, (uint16_t)(id + 1), id + PMR171_SLOT_FIRST < 128);
    bad_set(WIN_BASE + 4096u);                  /* slots 128-255: the last records and blank slots */
    migrate_check(PAGE0, false);
    put(300, 0x4242);
    read_all();
    CHECK(refused == 0);
}
/* power lost at each step of the migration (before it, or in its middle): the next boot brings
 * every setting and key, 10-11 whole */
static void power_loss_migrate(int tornmode)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW];
    flash_blank();
    v1_page_marks(0, 1);
    v1_full(0, 100, true);
    v1_keys(0, 0, true);
    memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW);
    const long p0 = programs, e0 = erases_all();
    tab_forget();
    CHECK(Flash_Init() == HAL_OK);
    const long ops = programs - p0 + erases_all() - e0;
    long steps = 0;
    for (long cutat = 0; ; cutat++)
    {
        dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW);
        tab_forget();
        budget = cutat; torn = tornmode;
        volatile bool lost = false;
        if (setjmp(cut) == 0) (void)Flash_Init();
        else lost = true;
        budget = -1;
        if (!lost)
        {
            CHECK(tcs_open && !chs2_needs_migration(&tcs));
            read_all();
            keys_all();
            break;
        }
        steps++;
        dc_reset();                             /* the reboot: the cache starts empty */
        tab_forget();
        CHECK(Flash_Init() == HAL_OK && !chs2_needs_migration(&tcs));   /* the boot after the power comes back */
        read_all();
        keys_all();
        CHECK(memcmp(snap, flash, 2 * SECT) == 0 && erases[10] + erases[11] == 0);
        const uint16_t keep = model[5];
        put(5, 0x1111);                         /* still writable */
        read_all();
        model[5] = keep;
        if (fails) return;
        CHECK(cutat < 1000);
    }
    CHECK(steps == ops && ops > 50);            /* every step of the migration was cut once */
    CHECK(refused == 0);
}
static void case_power_loss_migrate_before(void) { power_loss_migrate(0); }
static void case_power_loss_migrate_torn(void) { power_loss_migrate(1); }
/* power lost at each step of a copy (erase of the old copy's sector, base, header), started by a
 * save: the next boot has the old or the new value, everything else, and saves */
static void power_loss_copy(int tornmode)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW];
    static uint16_t snapmodel[NB_OF_VAR];
    static struct chs2 snaptcs;
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id + 100u));
    copy_now();                                 /* the next copy goes back over the first sector: an erase step */
    for (int n = 0; n < 10000 && !fails; n++)   /* the state just before the save that takes it */
    {
        memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW); memcpy(snapmodel, model, sizeof model);
        memcpy(&snaptcs, &tcs, sizeof tcs);
        const long c = copies;
        put(9, (uint16_t)(model[9] + 1));
        if (copies != c) break;
    }
    CHECK(copies == 2);
    long steps = 0, ops = 0;
    for (long cutat = -1; ; cutat++)            /* -1: the copy uncut, counting its steps */
    {
        dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW); memcpy(model, snapmodel, sizeof model);
        memcpy(&tcs, &snaptcs, sizeof tcs);
        tcs_open = 1;
        const long p0 = programs, e0 = erases_all();
        budget = cutat < 0 ? -1 : cutat; torn = tornmode;
        volatile bool lost = false;
        if (setjmp(cut) == 0) CHECK(Flash_WriteVariable(5, 0x5555) == HAL_OK);
        else lost = true;
        budget = -1;
        if (cutat < 0)
        {
            ops = programs - p0 + erases_all() - e0;
            CHECK(erases_all() - e0 == 1 && ops > 50);
            continue;
        }
        if (!lost)
        {
            model[5] = 0x5555;
            read_all();
            break;
        }
        steps++;
        dc_reset();                             /* the reboot: the cache starts empty */
        uint16_t v = 0;
        CHECK(Flash_ReadVariable(5, &v) == 0 && (v == model[5] || v == 0x5555));
        model[5] = v;
        read_all();
        put(5, 0x1111);                         /* still writable */
        read_all();
        if (fails) return;
        CHECK(cutat < 1000);
    }
    CHECK(steps == ops);                        /* every step of the copy was cut once */
    CHECK(refused == 0 && erases[10] + erases[11] == 0);
}
static void case_power_loss_copy_before(void) { power_loss_copy(0); }
static void case_power_loss_copy_torn(void) { power_loss_copy(1); }

/* ---- saves in 12-13 ---- */
static void case_every_variable(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id * 3u + 1u));
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    CHECK(refused == 0);
}

/* key records in the combined store: settings unchanged, keys kept through copies */
static void case_keys(void)
{
    uint8_t rec[48], got[48];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id * 7u + 3u));
    for (uint8_t k = 0; k < 4; k++) { key_rec(rec, (uint8_t)(0x11 * (k + 1))); CHECK(Pmr171Flash_KeyPut(k, rec) == 0); }
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    for (uint8_t k = 0; k < 4; k++) CHECK(Pmr171Flash_KeyGet(k, got) == 1 && got[0] == 1 && got[5] == 0x11 * (k + 1) && got[47] == 0x11 * (k + 1));
    CHECK(Pmr171Flash_KeyPut(1, NULL) == 0 && Pmr171Flash_KeyGet(1, got) == 0 && got[47] == 0);
    key_rec(rec, 0x99);
    CHECK(Pmr171Flash_KeyPut(2, rec) == 0 && Pmr171Flash_KeyGet(2, got) == 1 && got[30] == 0x99);
    CHECK(Pmr171Flash_KeyGet(4, got) == -1 && Pmr171Flash_KeyPut(4, rec) == -1);
    for (int round = 0; round < 2; round++)     /* 12 to 13, then back */
    {
        copy_now();
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
        CHECK(Pmr171Flash_KeyGet(0, got) == 1 && got[47] == 0x11 && Pmr171Flash_KeyGet(1, got) == 0);
        CHECK(Pmr171Flash_KeyGet(2, got) == 1 && got[47] == 0x99 && Pmr171Flash_KeyGet(3, got) == 1 && got[47] == 0x44);
    }
    CHECK(refused == 0 && erases[10] + erases[11] == 0);
}
/* copies both ways with every id set (was the page transfer) */
static void case_transfer(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id ^ 0x5A5A));
    for (int round = 0; round < 2; round++)     /* 12 to 13, then back */
    {
        copy_now();
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
    }
    CHECK(refused == 0 && erases[10] + erases[11] == 0);
}
/* every id and every key, then a copy: its programs, and the saves until the next one */
static void case_full_transfer(void)
{
    uint8_t rec[48];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id * 7u + 3u));
    for (uint8_t k = 0; k < 4; k++) { key_rec(rec, (uint8_t)(k + 1)); CHECK(Pmr171Flash_KeyPut(k, rec) == 0); }
    const long c = copies;
    long cp = 0, n = 0;
    for (; copies == c && n < 10000 && !fails; n++) { const long p = programs; put(100, (uint16_t)n); cp = programs - p; }
    CHECK(copies == c + 1);
    for (n = 0; copies == c + 1 && n < 10000 && !fails; n++) put(101, (uint16_t)n);
    printf("    a copy with every setting and 4 keys: %ld programs; %ld saves to the next\n", cp, n - 1);
    CHECK(copies == c + 2 && cp <= 100 && n > 3900);
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    CHECK(refused == 0);
}
/* watchdog-1: the IWDG refreshed just before each erase and program step and after each erase
 * (a sector erase takes seconds), so a long store write never meets the time-out */
static void case_wdg_kicks(void)
{
    static const uint32_t w[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    flash_blank();
    kicks = 0; unkicked = 0; kicked = false;
    CHECK(Flash_Erase(12) == HAL_OK && erases[12] == 1);
    CHECK(kicks == 2 && unkicked == 0 && kicked);        /* before and after the erase */
    kicked = false;
    CHECK(Flash_Program(0x08180000u, w) == HAL_OK && programs >= 1);
    CHECK(unkicked == 0 && kicks >= 3);
    flash_blank();                              /* a whole store's work: the migration, saves, copies */
    v1_page_marks(0, 1);
    v1_full(0, 1, true);
    CHECK(Flash_Init() == HAL_OK);
    copy_now();
    copy_now();
    CHECK(unkicked == 0 && erases_all() >= 1);
}
/* the guard: 10-11 refused now, 12-13 allowed, 0-9, 14 and 15 refused, before the HAL is called */
static void case_guard(void)
{
    static const uint32_t w[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    flash_blank();
    static const uint32_t bad[] = { 0, 1, 9, 10, 11, 14, 15, 16 };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        pmr171_store_state[2] = 0;
        CHECK(Flash_Erase(bad[i]) != HAL_OK && pmr171_store_state[2] == (PMR171_ST_GUARD | bad[i] << 8));
    }
    CHECK(Pmr171Flash_ChanErase(10) != 0 && Pmr171Flash_ChanErase(11) != 0 && Pmr171Flash_ChanErase(14) != 0);
    CHECK(refused == 0 && erases_all() == 0);
    static const uint32_t no[] = { 0x08000000u, 0x08140000u, 0x08160000u, 0x0817FFE0u, 0x081C0000u, 0x081E0000u };
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++)
        CHECK(Flash_Program(no[i], w) != HAL_OK && Pmr171Flash_ChanProgram(no[i], w) != 0);
    CHECK(refused == 0 && programs == 0 && page_blank(0) && page_blank(1));
    CHECK(Flash_Erase(12) == HAL_OK && erases[12] == 1 && Flash_Erase(13) == HAL_OK && erases[13] == 1);
    stub_flash_regs.OPTCR |= FLASH_OPTCR_SWAP_BANK;
    CHECK(Flash_Erase(12) != HAL_OK && erases[12] == 1);
    CHECK(Flash_Program(0x08180000u, w) != HAL_OK && *(volatile uint32_t *)0x08180000u == 0xFFFFFFFFu);
    stub_flash_regs.OPTCR = 0;
    CHECK(Flash_Program(0x08180000u, w) == HAL_OK && *(volatile uint32_t *)0x08180000u == 1u);
    CHECK(Flash_Program(0x081BFFE0u, w) == HAL_OK && *(volatile uint32_t *)0x081BFFE0u == 1u && refused == 0);
}
#define CHAN_BASE 0x08180000u                 /* sector 12 */
static void case_probe_double_ecc(void)
{
    flash_blank();
    ecc_on_read = FLASH_SR_DBECCERR;
    CHECK(Pmr171Flash_ChanReadable(CHAN_BASE) == 0);
    CHECK(stub_flash_regs.SR2 == 0 && Pmr171Flash_EccCount() == 1);
    CHECK((stub_scb.CCR & SCB_CCR_BFHFNMIGN_Msk) == 0 && stub_faultmask == 0);
    CHECK(Pmr171Flash_ChanReadable(CHAN_BASE) == 1 && Pmr171Flash_EccCount() == 1);
}
static void case_probe_single_ecc(void)
{
    flash_blank();
    stub_flash_regs.SR2 = FLASH_SR_SNECCERR;    /* left by an earlier corrected read */
    CHECK(Pmr171Flash_ChanReadable(CHAN_BASE) == 1);
    CHECK(stub_flash_regs.SR2 == 0 && Pmr171Flash_EccCount() == 1);
    ecc_on_read = FLASH_SR_SNECCERR;           /* corrected on the probe's own read */
    CHECK(Pmr171Flash_ChanReadable(CHAN_BASE) == 1);
    CHECK(stub_flash_regs.SR2 == 0 && Pmr171Flash_EccCount() == 2 && stub_faultmask == 0);
    CHECK(Pmr171Flash_ChanReadable(CHAN_BASE + 4) == 0 && Pmr171Flash_ChanReadable(0x081C0000u) == 0);
}

/* bank 1 left unlocked at boot, bank 2 locked (store 0x05 on the radio, 1 Dec 2026): the
 * store still starts, saves, and keeps a setting over the next boot */
static void case_one_bank_unlocked(void)
{
    flash_blank();
    stub_flash_regs.CR1 = 0;
    stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK);
    CHECK(pmr171_store_state[0] == (2u << 16));
    CHECK(Flash_UpdateVariable(7, 0x1234) == HAL_OK);
    CHECK((pmr171_store_state[1] & 0xFFFFu) == HAL_OK && pmr171_store_state[1] >> 16 == 1u);
    stub_flash_regs.CR1 = 0;
    CHECK(Flash_Init() == HAL_OK);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(7, &v) == 0 && v == 0x1234);
}
/* this unit's start (1 Dec 2026): both banks locked, every sector blank, the HAL back before the
 * flash is done: the store's base programmed in 12-13, no erase, the banks locked again */
static void case_unit_start(void)
{
    flash_blank();
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK);
    CHECK(pmr171_store_state[0] == (3u << 16) && pmr171_store_state[2] == 0);
    const long base = programs;
    CHECK((Pmr171Flash_V1Begin(), pmr171_v1_page) == NO_VALID_PAGE && erases_all() == 1 && base > 0 && in_store(0) && page_blank(0) && page_blank(1));
    CHECK((stub_flash_regs.CR1 & FLASH_CR_LOCK) && (stub_flash_regs.CR2 & FLASH_CR_LOCK));
    CHECK(Flash_UpdateVariable(7, 0x0055) == HAL_OK && pmr171_store_state[1] == (1u << 16) && programs == base + 1);
    CHECK(Flash_Init() == HAL_OK);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(7, &v) == 0 && v == 0x0055 && erases_all() == 1 && programs == base + 1);
}

/* store-16: the first start over the stock (and over a blank store) ends with a valid store, nothing
 * left failed, and a restart neither erases nor programs. store-v3: the store is CHS2 (the v1
 * page writer is gone), so the valid page and its mark are no longer checked; the read-back is */
static void case_pg_late(void)
{
    for (int over_stock = 1; over_stock >= 0; over_stock--)
    {
        flash_blank();
        if (over_stock)
        {
            fill_stock(0, 0x4F21, false);
            fill_stock(1, 0x4F21, false);
        }
        stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
        pg_race = 1;
        pg_race_n = 0;
        CHECK(Flash_Init() == HAL_OK);
        CHECK((pmr171_store_state[0] & 0xFFFFu) == 0 && (pmr171_store_state[2] & 0xFFu) == 0);
        CHECK(refused == 0);
        pg_race_n = 0;                             /* a restart */
        const long e = erases_all(), p = programs;
        CHECK(Flash_Init() == HAL_OK && erases_all() == e && programs == p);
        uint16_t v = 0;
        CHECK(Flash_UpdateVariable(9, 0x0123) == HAL_OK && Flash_ReadVariable(9, &v) == 0 && v == 0x0123);
        CHECK(!(stub_flash_regs.CR2 & FLASH_CR_PG));
        pg_race = 0;
    }
}
/* bank 2 still locked after the unlock: nothing tried, the step named (store-review 5) */
static void case_unlock_fails(void)
{
    uint8_t rec[48];
    flash_blank();
    unlock_fails = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() != HAL_OK);
    CHECK(pmr171_store_state[0] >> 16 == 7u && pmr171_store_state[2] == PMR171_ST_LOCKED);
    CHECK(Flash_UpdateVariable(7, 1) != HAL_OK && (pmr171_store_state[1] & 0xFFFFu) == HAL_ERROR);
    key_rec(rec, 0x12);
    CHECK(Pmr171Flash_KeyPut(0, rec) != 0);
    CHECK(erases_all() == 0 && programs == 0 && stub_flash_regs.SR2 == 0 && flash[2 * SECT] == 0xFF);
}
/* the flash reports an error at the end of the store's second program: step, word and SR2 kept */
static void case_flash_error_kept(void)
{
    flash_blank();
    program_err_at = 1;
    CHECK(Flash_Init() != HAL_OK && in_store(1));
    CHECK(pmr171_store_state[2] == (PMR171_ST_PROGRAM | where_of(1)));
    CHECK(pmr171_store_state[3] == FLASH_SR_OPERR && stub_flash_regs.SR2 == 0);
}
/* rx-readback: the first read after a program comes back flagged; a re-read passes and
 * the first bad read is kept */
static void case_readback_flagged(void)
{
    flash_blank();
    after_program_n = 1;
    CHECK(Flash_Init() == HAL_OK && in_store(0));
    const uint32_t want = PMR171_ST_READBACK | PMR171_RB_UNREADABLE | where_of(0) | 2u << 26 | PMR171_RB_PASSED;
    CHECK(pmr171_store_state[2] == want);
    CHECK(pmr171_store_state[3] == FLASH_SR_DBECCERR && stub_flash_regs.SR2 == 0);
    after_program_n = 1000;
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
    /* the first note stays: a later one never replaces it (store-review-3) */
    CHECK(pmr171_store_state[2] == want);
}
/* rx-readback: a word that lands wrong fails after every read, with the word and value kept */
static void case_readback_differs(void)
{
    flash_blank();
    land_wrong = 1;
    CHECK(Flash_Init() != HAL_OK && in_store(0) && erases[10] + erases[11] == 0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | where_of(0) | 3u << 23 | 15u << 26));
    CHECK(pmr171_store_state[3] == (prog_w[0][3] ^ 1u));
}
/* rx-readback item 4: the radio as image K left it (sector 10 only the receive mark, the rest
 * blank), each program's first read flagged: the store starts, no erase, 12-13 read and save */
static void case_image_k_next_boot(void)
{
    flash_blank();
    v1_page_marks(0, 0);
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    after_program_n = 1000;
    CHECK((Pmr171Flash_V1Begin(), pmr171_v1_page) == PAGE0);
    CHECK(Flash_Init() == HAL_OK && erases_all() == 1 && in_store(0));
    CHECK(Pmr171Flash_Readable(CHAN_BASE, 0x40000u) == 1);
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
    CHECK(Flash_Init() == HAL_OK && erases_all() == 1 && Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
}
/* layout-11: the image's end. Up to the end of sector 9 the page in 10 moves; one byte over, sector 10 is the image's,
 * whatever it holds, and the page in 11 still moves; into 11, neither is read */
static void case_image_end(void)
{
    static const struct { unsigned end; uint16_t page[2]; } t[] = {
        { 0x08140000u, { PAGE0, PAGE1 } }, { 0x08140001u, { NO_VALID_PAGE, PAGE1 } }, { 0x08160000u, { NO_VALID_PAGE, PAGE1 } },
        { 0x08160001u, { NO_VALID_PAGE, NO_VALID_PAGE } }, { 0x08180000u, { NO_VALID_PAGE, NO_VALID_PAGE } } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++)
        for (int p = 0; p < 2; p++)
        {
            flash_blank();
            v1_page_marks(p, 1);
            image_end = t[i].end;
            CHECK(Pmr171Flash_V1Begin() == (t[i].page[p] != NO_VALID_PAGE) && pmr171_v1_page == t[i].page[p]);
            CHECK(Pmr171Flash_ImageEnd() == t[i].end);
        }
    image_end = 0x08130000u;
}
/* PAST_9: from 1.0-beta1-test.14 or test.15 (settings moved to 12-13, the old page still in 10) to an image that fills 10 and 11:
 * whatever the image holds there, even bytes like a page's marks, the first start reads the same settings, erases nothing
 * and saves on */
static void case_image_past_9_after_the_move(void)
{
    for (int kind = 0; kind < 3; kind++)
    {
        flash_blank();
        v1_page_marks(0, 1);
        uint16_t v = 0;
        CHECK(Flash_Init() == HAL_OK && in_store(0));
        CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK);
        const unsigned was = erases_all();
        static uint8_t store[0x40000];
        memcpy(store, flash + 0x40000, sizeof store);
        image_end = kind == 1 ? 0x08140001u : 0x08180000u;
        if (kind < 2) memset(flash, 0x5A, 0x40000); else v1_page_marks(1, 1);   /* the image over 10-11; 2: marks in it */
        tab_forget();
        CHECK(Flash_Init() == HAL_OK && erases_all() == was && !memcmp(store, flash + 0x40000, sizeof store));
        CHECK(pmr171_v1_page == NO_VALID_PAGE);
        CHECK(Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
        CHECK(Flash_UpdateVariable(7, 0x0043) == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0043 && erases[10] + erases[11] == 0);
        image_end = 0x08130000u;
    }
}
/* store-13, image O: every second program ends after the HAL's wait (EOP set late) and reads
 * blank for 5 reads: passed on a later read, never issued again, and [2] says so */
static void case_image_o_late(void)
{
    flash_blank();
    late_period = 2;
    late_reads = 5;
    late_eop = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK && erases_all() == 1 && refused == 0 && in_store(1));
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | where_of(1) | 3u << 26 | PMR171_RB_PASSED | PMR171_RB_LATE));
    CHECK(pmr171_store_state[3] == 0xFFFFFFFFu);
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_UpdateVariable(8, 0x0043) == HAL_OK);
    CHECK(Flash_ReadVariable(7, &v) == 0 && v == 0x0042 && Flash_ReadVariable(8, &v) == 0 && v == 0x0043);
    CHECK(Flash_Init() == HAL_OK && erases_all() == 1 && refused == 0);
    CHECK(Flash_ReadVariable(7, &v) == 0 && v == 0x0042 && Flash_ReadVariable(8, &v) == 0 && v == 0x0043);
}
/* store-13: reads served stale: each program ended inside the HAL's wait (the HAL took EOP),
 * yet the first 3 reads see the word erased: passed on a later read, no late bit */
static void case_stale_read(void)
{
    flash_blank();
    late_period = 1;
    late_reads = 3;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK && erases_all() == 1 && refused == 0 && in_store(0));
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | where_of(0) | 3u << 26 | PMR171_RB_PASSED));
    CHECK(pmr171_store_state[3] == 0xFFFFFFFFu);
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_Init() == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
}
/* store-13: a program held past every read-back read, landing at the check before a second
 * issue: that word is no longer erased, so the store refuses the second issue itself */
static void case_late_past_reads(void)
{
    flash_blank();
    late_period = 1;
    late_reads = PMR171_READBACK_TRIES;
    late_eop = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() != HAL_OK && programs == 1 && refused == 0 && in_store(0));
    const uint32_t want = PMR171_ST_READBACK | where_of(0) | 15u << 26;
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
    CHECK(erases[10] + erases[11] == 0 && erases[12] + erases[13] == 2);   /* the failed base's sector, erased by the service */
    stub_flash_regs.CR2 = 0;                    /* the same on a word programmed directly: landed, no second issue */
    const uint32_t a = 0x081A0000u + 5 * FW;
    CHECK(pmr171_fw_blank(a) && Flash_Program(a, prog_w[0]) == HAL_ERROR && programs == 2 && refused == 0);
    CHECK(!pmr171_fw_blank(a));
    CHECK(Flash_Program(a, prog_w[0]) == HAL_ERROR && programs == 2 && refused == 0);
    CHECK(pmr171_store_state[2] == want);
}
/* store-14, images R2 and R3: the HAL's wait saw the program end (EOP), yet every read-back
 * read and the check after it see the word erased: its own step, no second issue */
static void case_stale_past_reads(void)
{
    flash_blank();
    late_period = 1;
    late_reads = 2 * PMR171_READBACK_TRIES;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() != HAL_OK && programs == 1 && refused == 0 && in_store(0));
    const uint32_t want = PMR171_ST_STALE | where_of(0) | 15u << 26;
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
    CHECK(erases[10] + erases[11] == 0 && erases[12] + erases[13] == 2);   /* the failed base's sector, erased by the service */
    stub_flash_regs.CR2 = 0;                    /* a direct program: its own step, no second issue, the first kept */
    const uint32_t a = 0x081A0000u + 5 * FW;
    CHECK(pmr171_fw_blank(a) && Flash_Program(a, prog_w[0]) == HAL_ERROR && programs == 2 && refused == 0);
    CHECK(pmr171_store_state[2] == want);
}
static void case_dcache_stale_line(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK && refused == 0 && programs >= 1);
    CHECK(pmr171_store_state[2] == 0 && dc_count() == 0);
    put(7, 0x1234);
    CHECK(dc_count() == 0);
    read_all();
    CHECK(Flash_Init() == HAL_OK && refused == 0 && dc_count() == 0);
    read_all();
}
/* store-12, image N: every second program never runs: each such word is issued once more and
 * lands, and [2] keeps the first as a note (step 9, passed) */
static void case_image_n_drop(void)
{
    flash_blank();
    drop_period = 2;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK && erases_all() == 1 && refused == 0 && in_store(1));
    CHECK(pmr171_store_state[2] == (PMR171_ST_REISSUE | where_of(1) | 15u << 26 | PMR171_RB_PASSED));
    CHECK(pmr171_store_state[3] == 0xFFFFFFFFu);
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_UpdateVariable(8, 0x0043) == HAL_OK);
    CHECK(Flash_Init() == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0042 && Flash_ReadVariable(8, &v) == 0 && v == 0x0043);
}
/* every program dropped: the start fails after one second issue, and a later failure in 12-13
 * leaves Flash_Init's, the first, in [2] (step 9, kept before the second issue) */
static void case_first_failure_kept(void)
{
    flash_blank();
    drop_period = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    /* two erases of 12: the migration's copy, then chs2_service's of the dirty target its failed
     * programs left (fix 4: a sector that reads blank is erased all the same) */
    CHECK(Flash_Init() != HAL_OK && erases[12] == 2 && erases_all() == 2 && programs == 2 && in_store(0));
    const uint32_t want = PMR171_ST_REISSUE | where_of(0) | 15u << 26;
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
    CHECK(Flash_UpdateVariable(7, 1) != HAL_OK && programs == 4 && erases_all() == 3);   /* a save retries the migration's copy: one second issue; its header's program fails, so chs2.c erases that copy at once */
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
}

/* store-v2-fix 5: a save's settings written up to six a word */
static void case_save_batch(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    const long p0 = (long)prog_n;
    Pmr171Flash_SaveBegin();
    for (uint16_t id = 20; id < 32; id++) CHECK(Flash_UpdateVariable(id, (uint16_t)(id + 0x300u)) == HAL_OK);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(25, &v) == 0 && v == 25u + 0x300u);   /* a waiting value reads back */
    CHECK(Pmr171Flash_SaveEnd() == HAL_OK);
    CHECK((long)prog_n - p0 == 2);
    CHECK(Flash_Init() == HAL_OK && Flash_ReadVariable(31, &v) == 0 && v == 31u + 0x300u);
}
/* store-v2-fix-3 4: a batched save whose store write fails: SaveEnd says so, batching ends, the
 * dropped pairs read as the store's values (so the next autosave sees them changed) and go in then */
static void case_save_batch_fails(void)
{
    uint16_t v = 0;
    flash_blank();
    CHECK(Flash_Init() == HAL_OK && Flash_UpdateVariable(40, 0x111u) == HAL_OK);
    drop_period = 1;
    Pmr171Flash_SaveBegin();
    CHECK(Flash_UpdateVariable(40, 0x222u) == HAL_OK);
    CHECK(Pmr171Flash_SaveEnd() != HAL_OK);
    drop_period = 0;
    CHECK(Flash_ReadVariable(40, &v) == 0 && v == 0x111u);
    CHECK(Flash_UpdateVariable(40, 0x222u) == HAL_OK);
    CHECK(Flash_Init() == HAL_OK && Flash_ReadVariable(40, &v) == 0 && v == 0x222u);
}
/* fix-6-5 1: more than a batch changed: the mid-save batch fails, the rest goes in, and SaveEnd still
 * reports the failure (the caller's retval is overwritten by each later entry that goes well) */
static void case_save_batch_mid_fails(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    Pmr171Flash_SaveBegin();
    drop_period = 1;
    uint16_t last = HAL_OK;
    for (uint16_t id = 100; id < 148; id++) last = Flash_UpdateVariable(id, (uint16_t)(id + 0x400u));
    CHECK(last != HAL_OK);                                   /* the 48th fills the batch, and its write fails */
    drop_period = 0;
    for (uint16_t id = 148; id < 152; id++) CHECK(Flash_UpdateVariable(id, (uint16_t)(id + 0x400u)) == HAL_OK);
    CHECK(Pmr171Flash_SaveEnd() != HAL_OK);
    uint16_t v = 0;
    CHECK(Flash_Init() == HAL_OK && Flash_ReadVariable(151, &v) == 0 && v == 151u + 0x400u);
    Pmr171Flash_SaveBegin();                                 /* the next save starts clean */
    CHECK(Flash_UpdateVariable(160, 1u) == HAL_OK && Pmr171Flash_SaveEnd() == HAL_OK);
}
/* store-v2-fix 6: a valid page beside a receiving one (a v1 transfer cut): the receive page's records first */
static void fw_put(uint32_t addr, const void* w) { memcpy((void*)(uintptr_t)addr, w, FW); programmed[(addr - WIN_BASE) / FW] = 1; }
static void case_valid_beside_receive(void)
{
    flash_blank();
    fw_put(pmr171_page_base(PAGE0), pmr171_mark_receive);
    fw_put(pmr171_page_base(PAGE0) + FW, pmr171_mark_valid);
    fw_put(pmr171_page_base(PAGE1), pmr171_mark_receive);
    uint32_t w[PMR171_FW_WORDS] = { 0 };
    w[0] = (uint32_t)(0xAA01u + 5u) << 16 | 0x1111u; w[1] = ~w[0];
    fw_put(pmr171_slot_addr(PAGE0, PMR171_SLOT_FIRST), w);
    w[0] = (uint32_t)(0xAA01u + 5u) << 16 | 0x2222u; w[1] = ~w[0];
    fw_put(pmr171_slot_addr(PAGE1, PMR171_SLOT_FIRST), w);
    for (uint32_t part = 0; part < 2; part++)       /* key slot 1 in the valid page */
    {
        memset(w, 0x5A, sizeof w);
        w[0] = PMR171_KEY_TAG | 1u << 8 | part;
        if (part == 0) ((uint8_t*)&w[2])[0] = 1;
        w[1] = pmr171_key_check(w);
        fw_put(pmr171_slot_addr(PAGE0, PMR171_SLOT_FIRST + 1u + part), w);
    }
    memset(w, 0, sizeof w);                          /* and its clear, the save that started the transfer */
    w[0] = PMR171_KEY_TAG | 1u << 8;
    w[1] = pmr171_key_check(w);
    fw_put(pmr171_slot_addr(PAGE1, PMR171_SLOT_FIRST + 1u), w);
    CHECK(Flash_Init() == HAL_OK);
    uint16_t v = 0;
    uint8_t rec[48];
    CHECK(Flash_ReadVariable(5, &v) == 0 && v == 0x2222u);
    CHECK(Pmr171Flash_KeyGet(1, rec) == 0);
}

/* storedump (tools/swd/storedump.c): the old stores read before the migration, CHS2 after it,
 * by the firmware's own readers; the compare finds nothing missing, then each change it must name */
static struct sd_store sd_old, sd_new;
static char sd_out[1 << 16];
static int sd_cmp(void)
{
    memset(sd_out, 0, sizeof sd_out);
    FILE* o = fmemopen(sd_out, sizeof sd_out - 1, "w");
    const int r = sd_compare(o, &sd_old, &sd_new);
    fclose(o);
    return r;
}
static bool sd_has(const char* line) { return strstr(sd_out, line) != NULL; }
static void sd_rec(uint8_t* rec, uint16_t ch, uint8_t salt) { memset(rec, salt + ch, CHANSTORE_MAX_REC); rec[0] = (uint8_t)ch; }
/* CHS1 by the v1 build's writer: channels 0, 3, ... 39, an ext on channel 3 */
static void sd_v1_channels(void)
{
    static struct chanstore cs;
    uint8_t rec[CHANSTORE_MAX_REC], ext[CHANSTORE_EXT_SIZE];
    CHECK(chanstore_open(&cs, &t_ops, 12, 13, CHANSTORE_MODEL_PMR171) == CHS_OK);
    for (uint16_t ch = 0; ch < 40; ch += 3)
    {
        sd_rec(rec, ch, 1);
        CHECK(chanstore_put(&cs, ch, rec, true) == CHS_OK);
    }
    memset(ext, 0x5A, sizeof ext);
    ext[0] = 1;
    CHECK(chanstore_put_ext(&cs, 3, ext, true) == CHS_OK);
}
/* the built tool (build/storedump) on image files: exit code; its output in sd_out */
static char sd_dir[] = "/tmp/storedump-XXXXXX";
static void sd_file(const char* name, const uint8_t* p, size_t n)
{
    char path[64];
    snprintf(path, sizeof path, "%s/%s", sd_dir, name);
    FILE* f = fopen(path, "wb");
    if (f) { fwrite(p, 1, n, f); fclose(f); }
}
static int sd_tool(const char* args)
{
    char cmd[512], path[64], here[256];
    snprintf(path, sizeof path, "%s/out", sd_dir);
    if (!getcwd(here, sizeof here)) return -1;
    snprintf(cmd, sizeof cmd, "cd %s && %s/build/storedump %s > out 2>&1 < /dev/null", sd_dir, here, args);
    const int r = system(cmd);
    memset(sd_out, 0, sizeof sd_out);
    FILE* f = fopen(path, "r");
    if (f) { if (fread(sd_out, 1, sizeof sd_out - 1, f)) { } fclose(f); }
    return WIFEXITED(r) ? WEXITSTATUS(r) : -1;
}
static void sd_clean(void)
{
    static const char* const names[] = { "old.bin", "new.bin", "new12.bin", "short.bin", "out" };
    char path[64];
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
    {
        snprintf(path, sizeof path, "%s/%s", sd_dir, names[i]);
        unlink(path);
    }
    rmdir(sd_dir);
}
static void sd_old_stores(bool channels)
{
    flash_blank();
    v1_page_marks(0, 1);
    v1_full(0, 3, true);
    v1_keys(0, 0, true);
    if (channels) sd_v1_channels();
    tab_forget();
}
static void case_storedump_old(void)
{
    sd_old_stores(true);
    if (fails) return;
    sd_read_old(&sd_old);
    unsigned n = 0;
    for (uint16_t id = 0; id < NB_OF_VAR; id++)
    {
        CHECK(sd_old.set_has[id] == has[id] && (!has[id] || sd_old.set[id] == model[id]));
        n += has[id];
    }
    CHECK(n > NB_OF_VAR / 2);
    for (uint16_t id = NB_OF_VAR; id < CHS2_SETTINGS; id++) CHECK(!sd_old.set_has[id]);
    for (uint8_t k = 0; k < 4; k++)
        CHECK(sd_old.key[k] == khas[k] && memcmp(sd_old.keyrec[k], kmodel[k], 48) == 0);
    CHECK(sd_old.chan_known && sd_old.chan_has[39] && sd_old.chan[39][0] == 39 && !sd_old.chan_has[40] && !sd_old.chan_has[4]);
    CHECK(sd_old.ext_has[3] && sd_old.ext[3][1] == 0x5A && !sd_old.ext_has[0]);
    CHECK(!sd_read_new(&sd_new) && sd_cmp() == 1 && sd_has("the new image holds no CHS2 store"));
}
static void case_storedump_compare(void)
{
    sd_old_stores(true);
    if (fails) return;
    sd_read_old(&sd_old);
    static uint8_t old_img[WIN_SIZE];
    memcpy(old_img, flash, WIN_SIZE);
    CHECK(Pmr171Store_Open() == 0 && erases[10] == 0 && erases[11] == 0);
    CHECK(sd_read_new(&sd_new));
    CHECK(sd_cmp() == 0 && sd_has("every setting, key and channel came over") && !sd_has(": missing") && !sd_has(": differs"));
    CHECK(sd_has("keys 2, channels 14, exts 1 in the old stores; 0 missing or different, 0 added"));
    CHECK(sd_has("key 0: same\n") && sd_has("key 2: same\n") && !sd_has("key 1:") && !sd_has("key 3:"));
    /* the built tool on the image files: 10-13 and 12-13 alone; show prints no key bytes */
    CHECK(mkdtemp(sd_dir) != NULL);
    sd_file("old.bin", old_img, WIN_SIZE);
    sd_file("new.bin", flash, WIN_SIZE);
    sd_file("new12.bin", flash + 2 * SECT, 2 * SECT);
    sd_file("short.bin", flash, SECT);
    CHECK(sd_tool("compare old.bin new.bin") == 0 && sd_has("every setting, key and channel came over"));
    CHECK(sd_tool("compare old.bin new12.bin") == 0 && sd_has("every setting, key and channel came over"));
    CHECK(sd_tool("compare old.bin short.bin") == 2 && sd_has("not 0x80000"));
    CHECK(sd_tool("show old.bin") == 0 && sd_has("key 0 present\nkey 1 empty\nkey 2 present\n") && sd_has("old stores: settings"));
    CHECK(sd_tool("show new.bin") == 0 && sd_has("CHS2: settings") && sd_has("key 2 present\n") && !sd_has("11 11"));
    /* a setting changed, then put back; one the old page never held is added, not counted */
    const uint16_t id = 21, was = model[id];
    char line[96];
    CHECK(Pmr171Store_SetPut(id, (uint16_t)(was + 1)) == 0 && sd_read_new(&sd_new) && sd_cmp() == 1);
    snprintf(line, sizeof line, "setting %u: differs (old %u, new %u)\n", id, was, (unsigned)(uint16_t)(was + 1));
    CHECK(sd_has(line) && sd_has("1 missing or different"));
    CHECK(Pmr171Store_SetPut(id, was) == 0 && Pmr171Store_SetPut(1023, 7) == 0 && sd_read_new(&sd_new));
    CHECK(sd_cmp() == 0 && sd_has("setting 1023: added (new 7)\n") && sd_has("1 added"));
    /* a key changed: named, never shown; a key cleared: missing */
    uint8_t rec[CHANSTORE_MAX_REC];
    key_rec(rec, 0x99);
    CHECK(Pmr171Store_KeyPut(2, rec) == 0 && Pmr171Store_KeyPut(0, NULL) == 0 && sd_read_new(&sd_new) && sd_cmp() == 1);
    CHECK(sd_has("key 2: differs\n") && sd_has("key 0: missing\n") && sd_has("2 missing or different"));
    CHECK(!sd_has("99") && !sd_has("11 ") && !sd_has("0x"));
    CHECK(Pmr171Store_KeyPut(0, kmodel[0]) == 0 && Pmr171Store_KeyPut(2, kmodel[2]) == 0 && sd_read_new(&sd_new) && sd_cmp() == 0);
    /* a channel and an ext changed, a channel added; a channel gone (from the decoded copy) */
    sd_rec(rec, 6, 2);
    CHECK(chs2_put(&tcs, 6, rec, true) == CHS_OK && chs2_put(&tcs, 7, rec, true) == CHS_OK);
    uint8_t ext[CHANSTORE_EXT_SIZE];
    memset(ext, 0x5B, sizeof ext);
    ext[0] = 1;
    CHECK(chs2_put_ext(&tcs, 3, ext, true) == CHS_OK && sd_read_new(&sd_new));
    sd_new.chan_has[9] = 0;
    CHECK(sd_cmp() == 1 && sd_has("channel 6: differs\n") && sd_has("ext 3: differs\n") && sd_has("channel 7: added\n"));
    CHECK(sd_has("channel 9: missing\n") && sd_has("3 missing or different"));
    sd_file("new.bin", flash, WIN_SIZE);
    CHECK(sd_tool("compare old.bin new.bin") == 1 && sd_has("channel 6: differs\n") && !sd_has("channel 9:"));
    sd_clean();
}
/* no CHS1 store: the migration takes the stock import's channels (sector 14), not in the image */
static void case_storedump_no_chs1(void)
{
    sd_old_stores(false);
    if (fails) return;
    sd_read_old(&sd_old);
    CHECK(!sd_old.chan_known);
    CHECK(Pmr171Store_Open() == 0 && sd_read_new(&sd_new) && sd_cmp() == 3);
    CHECK(sd_has("the channels are not checked") && sd_has("0 missing or different"));
    CHECK(Pmr171Store_SetPut(5, (uint16_t)(model[5] ^ 1u)) == 0 && sd_read_new(&sd_new) && sd_cmp() == 1);
}

static const struct { const char* name; void (*fn)(void); } cases[] =
{
    { "watchdog: refreshed before each erase and program step, after each erase; a store's work", case_wdg_kicks },
    { "image O: every second program ends late, passed on a later read, no second issue", case_image_o_late },
    { "read-back: reads served stale, passed on a later read", case_stale_read },
    { "read-back: held past every read, landed: no second issue", case_late_past_reads },
    { "read-back: erased throughout though the HAL saw EOP (R2, R3): step 10, no second issue", case_stale_past_reads },
    { "D-cache at FAULTMASK: a line loaded erased is not read after the program (image Y)", case_dcache_stale_line },
    { "PG2 set after the word's writes (test.9 over the stock): set and read back first, store valid", case_pg_late },
    { "image N: every second program never runs, issued once more", case_image_n_drop },
    { "every program dropped: one second issue, the first failure kept", case_first_failure_kept },
    { "read-back: a flagged first read, passed on a re-read", case_readback_flagged },
    { "read-back: a word landed wrong, word and value kept", case_readback_differs },
    { "image K's state at the next boot: the store starts, 12-13 read and save", case_image_k_next_boot },
    { "bank 1 left unlocked at boot: bank 2 still unlocked", case_one_bank_unlocked },
    { "this unit's start: both locked, blank, the HAL back early", case_unit_start },
    { "v1: page 0 only the receive mark", case_receive_mark_only },
    { "bank 2 still locked after the unlock: nothing tried", case_unlock_fails },
    { "a flash error at the end of a program: step and bits kept", case_flash_error_kept },
    { "v1: unreadable marks at boot", case_unreadable_marks },
    { "v1: the slots' tail unreadable at boot", case_unreadable_tail },
    { "first boot on blank sectors", case_blank },
    { "v1: stock leftovers, header 0x0000", case_stock_0000 },
    { "v1: stock leftovers, header 0xEEEE", case_stock_eeee },
    { "v1: stock leftovers, other header", case_stock_other },
    { "v1: stock leftovers, 0xFFFF over data", case_stock_ffff },
    { "v1: a valid page, either sector, the other erased or stock", case_v1_valid },
    { "store-v2-fix 5: a save's settings six a word", case_save_batch },
    { "store-v2-fix-3 4: a batched save that fails", case_save_batch_fails },
    { "fix-6-5 1: a mid-save batch that fails", case_save_batch_mid_fails },
    { "store-v2-fix 6: valid page beside a receiving one", case_valid_beside_receive },
    { "v1: power lost while copying (valid and receiving)", case_v1_copying },
    { "v1: power lost while marking the copy valid (DONE)", case_v1_done },
    { "v1: power lost after the copy (receiving, the old page gone)", case_v1_receive },
    { "v1: pairs the store never leaves: nothing comes over", case_v1_pairs },
    { "every variable written and read back", case_every_variable },
    { "copies both ways", case_transfer },
    { "ids above 511 from the v1 page and through copies", case_high_ids },
    { "a store with ids 1-494 migrates whole", case_old_store },
    { "key records: settings unchanged, keys kept through copies", case_keys },
    { "every id and key: a copy and the room after it", case_full_transfer },
    { "power loss before each step of the migration", case_power_loss_migrate_before },
    { "power loss in the middle of each step of the migration", case_power_loss_migrate_torn },
    { "power loss before each step of a copy", case_power_loss_copy_before },
    { "power loss in the middle of each step of a copy", case_power_loss_copy_torn },
    { "guard: 12-13 only; 0-11, 14, 15 refused", case_guard },
    { "probe: a double ECC error on the read", case_probe_double_ecc },
    { "probe: a single ECC flag cleared and counted", case_probe_single_ecc },
    { "the one-pass table against a scan a look-up; a save's programs", case_table_vs_scan },
    { "store-next: v1 a copy with its valid mark cut beside a receiving page", case_v1_cut_mark_and_receive },
    { "store-next: two receiving pages: the whole copy moves in", case_v1_both_receive },
    { "store-next: a busy bank at the start: nothing moved or written on it", case_busy_start },
    { "store-next: the autosave's count and decision on the log; DIAG's store words", case_autosave_log },
    { "storedump: the old stores as the migration reads them", case_storedump_old },
    { "storedump: the compare after the migration, and each change it names", case_storedump_compare },
    { "storedump: no CHS1 store, the channels not checked", case_storedump_no_chs1 },
    { "layout-11: a page the image reaches is never read", case_image_end },
    { "PAST_9: settings moved by test.14 or test.15 are kept by an image that fills sectors 10-11", case_image_past_9_after_the_move },
};

#define LONG_CPU_S  900    /* seconds of CPU time for a long case */
#define LONG_WALL_S 3000   /* and of wall time, for every case */

static void cpu_limit(int s)   /* seconds of this process's own CPU time */
{
    const struct itimerval t = { { 0, 0 }, { s, 0 } };
    setitimer(ITIMER_PROF, &t, NULL);
}
int main(void)
{
    flash = mmap((void*)(uintptr_t)WIN_BASE, WIN_SIZE, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (flash != (uint8_t*)(uintptr_t)WIN_BASE)
    {
        printf("flash store: can't map sectors 10-13 at 0x%08x\n", WIN_BASE);
        return 2;
    }
    int passed = 0, n = (int)(sizeof cases / sizeof cases[0]);
    for (int i = 0; i < n; i++)
    {
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0)
        {
            /* a case that loops fails by SIGALRM, never hangs make; a power-loss case cuts each of a
             * transfer's 1027 steps, with a boot and two full reads after each */
            const bool lg = cases[i].fn == case_power_loss_migrate_before || cases[i].fn == case_power_loss_migrate_torn
                || cases[i].fn == case_power_loss_copy_before || cases[i].fn == case_power_loss_copy_torn || cases[i].fn == case_table_vs_scan;
            cpu_limit(lg ? LONG_CPU_S : 60);
            alarm(LONG_WALL_S);
            cases[i].fn();
            fflush(stdout);
            _exit(fails ? 1 : 0);
        }
        int st = 0;
        waitpid(pid, &st, 0);
        bool ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
        if (ok) passed++;
        else if (WIFSIGNALED(st)) printf("  FAIL %s (signal %d)\n", cases[i].name, WTERMSIG(st));
        else printf("  FAIL %s\n", cases[i].name);
    }
    printf("flash store: %d/%d cases passed\n", passed, n);
    return passed == n ? 0 : 1;
}
