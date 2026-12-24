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
#include "flash_hal_stub.h"
static uint32_t fl_us;                          /* review-362 M3: the flash's own clock: 1 us a look at SR2 */
uint32_t stub_tick(void) { return fl_us / 1000u; }
#include FLASH_SRC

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
    if (power_goes())
    {
        if (torn) { memcpy(d, src, FW / 2); programmed[(addr - WIN_BASE) / FW] = 1; }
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
    CHECK(Flash_WriteVariable(id, v) == HAL_OK);
    model[id] = v; has[id] = true;
}

/* ---- cases -------------------------------------------------------------- */
static void case_blank(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    CHECK(refused == 0);
    CHECK(page_blank(1));
    read_all();
    put(7, 0x1234);
    CHECK(Flash_Init() == HAL_OK);              /* second boot keeps it */
    read_all();
    CHECK(refused == 0);
}

static void stock(uint16_t header, bool over_data, bool page1_stock)
{
    flash_blank();
    fill_stock(0, header, over_data);
    if (page1_stock) fill_stock(1, header, over_data);
    CHECK(Flash_Init() == HAL_OK);
    CHECK(refused == 0);
    CHECK(page_blank(1));
    read_all();                                 /* nothing of the stock code reads as a setting */
    put(3, 0x0042);
    put(400, 0xBEEF);
    read_all();
    CHECK(refused == 0);
}
static void case_stock_0000(void) { stock(0x0000, false, false); stock(0x0000, false, true); }
static void case_stock_eeee(void) { stock(0xEEEE, false, false); stock(0xEEEE, false, true); }
static void case_stock_other(void) { stock(0x4F21, false, false); stock(0x4F21, false, true); }
static void case_stock_ffff(void) { stock(0, true, false); stock(0, true, true); }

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

/* key records among the variables: every setting back unchanged, keys back,
 * a clear, an update, and transfers both ways keep both */
static void key_rec(uint8_t* rec, uint8_t v) { memset(rec, v, 48); rec[0] = 1; }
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
    for (int round = 0; round < 2; round++)     /* page 0 to 1, then back */
    {
        long before = erases[10] + erases[11];
        for (uint32_t n = 0; erases[10] + erases[11] == before && n < 10000 && !fails; n++) put((uint16_t)(n % 5), (uint16_t)n);
        CHECK(erases[10] + erases[11] == before + 1);
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
        CHECK(Pmr171Flash_KeyGet(0, got) == 1 && got[47] == 0x11 && Pmr171Flash_KeyGet(1, got) == 0);
        CHECK(Pmr171Flash_KeyGet(2, got) == 1 && got[47] == 0x99 && Pmr171Flash_KeyGet(3, got) == 1 && got[47] == 0x44);
    }
    CHECK(refused == 0);
}

static void case_transfer(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id ^ 0x5A5A));
    for (int round = 0; round < 2; round++)     /* page 0 to 1, then back */
    {
        long before = erases[10] + erases[11];
        for (uint32_t n = 0; erases[10] + erases[11] == before && n < 10000 && !fails; n++) put((uint16_t)(n % 5), (uint16_t)n);
        CHECK(erases[10] + erases[11] == before + 1);
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
    }
    CHECK(refused == 0);
}

static void power_loss(int tornmode)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW];
    static uint16_t snapmodel[NB_OF_VAR];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id + 100u));
    long before = erases[10] + erases[11];
    for (int n = 0; erases[10] + erases[11] == before && n < 10000 && !fails; n++) put(9, (uint16_t)(model[9] + 1));
    CHECK(erases[10] + erases[11] == before + 1);   /* one transfer done */
    for (uint32_t n = 0; n < 4094u - NB_OF_VAR - 1 && !fails; n++) put(11, (uint16_t)n);  /* page nearly full */
    CHECK(!fails);
    memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW); memcpy(snapmodel, model, sizeof model);
    long steps = 0;
    for (long cutat = 0; ; cutat++)     /* each case stops at its first failure */
    {
        dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW); memcpy(model, snapmodel, sizeof model);
        before = erases[10] + erases[11];
        put(11, 0x7777);                        /* fills the last slot */
        budget = cutat; torn = tornmode;
        volatile bool lost = false;
        if (setjmp(cut) == 0) Flash_WriteVariable(5, 0x5555);   /* starts the next transfer */
        else lost = true;
        budget = -1;
        if (!lost)
        {
            model[5] = 0x5555;
            CHECK(erases[10] + erases[11] == before + 1);
            read_all();
            break;
        }
        steps++;
        CHECK(Flash_Init() == HAL_OK);          /* the boot after the power comes back */
        uint16_t v = 0;
        CHECK(Flash_ReadVariable(5, &v) == 0 && (v == model[5] || v == 0x5555));
        model[5] = v;
        read_all();
        put(5, 0x1111);                         /* still writable */
        read_all();
        if (fails) return;
        CHECK(cutat < 5000);                    /* a transfer is about 1027 steps */
    }
    CHECK(steps > NB_OF_VAR);                   /* every step of the transfer was cut once */
    CHECK(refused == 0);
}
/* page-roll: a truck's supply. The turn-over cut in its last steps (the copy's end, the old page's erase, the valid mark)
 * and here and there in the copy, each way an erase can stop; then the next start cut too, at every step of a short
 * recovery and here and there in a long one; the start after that has every value, the changed one old or new. */
static void case_power_loss_twice(void)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW], mid[WIN_SIZE], midprog[NFW];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id + 100u));
    for (uint32_t n = 0; n < 4094u - NB_OF_VAR && !fails; n++) put(11, (uint16_t)n);   /* page full */
    CHECK(!fails && Pmr171Flash_FreeSlots() == 0);
    memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW);
    budget = 1000000;
    CHECK(Flash_WriteVariable(5, 0x5555) == HAL_OK);
    const long steps = 1000000 - budget;
    CHECK(steps > NB_OF_VAR && steps < 5000);
    long runs = 0;
    for (int mode = 0; mode <= 6; mode++)
        for (long c1 = 0; c1 < steps; c1 += c1 < steps - 4 && c1 + 257 < steps - 4 ? 257 : c1 < steps - 4 ? steps - 4 - c1 : 1)
            for (volatile long c2 = -1, more = 1; more; )   /* -1: the recovery not cut */
            {
                dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW);
                budget = c1; torn = mode;
                if (setjmp(cut) == 0) { Flash_WriteVariable(5, 0x5555); CHECK(!"the first cut came"); }
                memcpy(mid, flash, WIN_SIZE); memcpy(midprog, programmed, NFW);
                dc_reset(); memcpy(flash, mid, WIN_SIZE); memcpy(programmed, midprog, NFW);
                budget = c2;
                if (setjmp(cut) == 0) { CHECK(Flash_Init() == HAL_OK); if (c2 >= 0) more = 0; }
                budget = -1;
                if (more) { dc_reset(); CHECK(Flash_Init() == HAL_OK); }
                uint16_t v = 0;
                const bool ok5 = Flash_ReadVariable(5, &v) == 0 && (v == 105u || v == 0x5555);
                if (!ok5) printf("    erase kind %d, cut at step %ld of %ld, then at %ld of the start: id 5 reads %u\n", mode, c1, steps, c2, (unsigned)v);
                CHECK(ok5);
                model[5] = v;
                read_all();
                if (fails) { printf("    erase kind %d, cut at step %ld of %ld, then at %ld of the start\n", mode, c1, steps, c2); return; }
                runs++;
                c2 += c2 < 6 ? 1 : 211;
            }
    printf("    a turn-over of %ld steps: %ld cuts and starts, every value there\n", steps, runs);
    CHECK(refused == 0);
}
/* page-roll (review-366): the turn-over at a start: a page with few slots left, the four Hop keys, one of them cleared */
static uint8_t st_snap[WIN_SIZE], st_prog[NFW];
static bool st_keys(void)
{
    uint8_t got[48];
    bool ok = true;
    for (uint8_t k = 0; k < 4; k++) if (k != 1) ok = ok && Pmr171Flash_KeyGet(k, got) == 1 && got[0] == 1 && got[7] == 0x11 * (k + 1) && got[47] == 0x11 * (k + 1);
    return ok;
}
static void st_page(uint16_t ids)
{
    uint8_t rec[48];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < ids; id++) put(id, (uint16_t)(id + 100u));
    for (uint8_t k = 0; k < 4; k++) { key_rec(rec, (uint8_t)(0x11 * (k + 1))); CHECK(Pmr171Flash_KeyPut(k, rec) == 0); }
    CHECK(Pmr171Flash_KeyPut(1, NULL) == 0);
    for (uint32_t n = 0; Pmr171Flash_FreeSlots() >= PMR171_START_FREE && !fails; n++)
    {
        CHECK(!Pmr171Flash_StartFull());
        put(11, (uint16_t)n);
    }
    memcpy(st_snap, flash, WIN_SIZE); memcpy(st_prog, programmed, NFW);
}
static void st_again(void) { dc_reset(); memcpy(flash, st_snap, WIN_SIZE); memcpy(programmed, st_prog, NFW); }
static void case_start_turn(void)
{
    st_page(NB_OF_VAR);
    CHECK(Pmr171Flash_StartFull());
    const long e0 = erases[10] + erases[11];
    const uint32_t c0 = Pmr171Flash_Erases();
    CHECK(Pmr171Flash_StartTurn() == 1 && erases[10] + erases[11] == e0 + 1 && Pmr171Flash_Erases() == c0 + 1);
    CHECK(!Pmr171Flash_StartFull() && Pmr171Flash_FreeSlots() >= 3000u && page_blank(0) && st_keys());
    read_all();
    CHECK(Flash_Init() == HAL_OK && !Pmr171Flash_StartFull() && erases[10] + erases[11] == e0 + 1 && st_keys());
    read_all();
    const uint32_t c1 = Pmr171Flash_Erases();          /* a channel save's erase is a stop as well: what test_stopkeys goes by */
    CHECK(Pmr171Flash_ChanErase(12) == 0 && Pmr171Flash_Erases() == c1 + 1);
}
/* the supply cut at every step of it, each way an erase can stop, and the next start cut too; and a radio switched off
 * the same few steps into each start gets there in the end */
static void case_start_turn_cuts(void)
{
    st_page(60);
    budget = 1000000;
    CHECK(Pmr171Flash_StartTurn() == 1);
    const long steps = 1000000 - budget;
    CHECK(steps == 1 + 60 + 6 + 1 + 1);        /* the receive mark, the values, three keys, the erase, the valid mark */
    long runs = 0, back = 0;
    for (int mode = 0; mode <= 6 && !fails; mode++)
        for (volatile long c1 = 0; c1 < steps && !fails; c1++)
            for (volatile long c2 = -1, more = 1; more && !fails; c2 += c2 < 4 ? 1 : 5)
            {
                uint8_t got[48];
                st_again();
                budget = c1; torn = mode;
                if (setjmp(cut) == 0) { (void)Pmr171Flash_StartTurn(); CHECK(!"the first cut came"); }
                dc_reset();
                budget = c2;
                if (setjmp(cut) == 0) { CHECK(Flash_Init() == HAL_OK); if (c2 >= 0) more = 0; }
                budget = -1;
                if (more) { dc_reset(); CHECK(Flash_Init() == HAL_OK); }
                if (Pmr171Flash_StartFull() && Pmr171Flash_StartTurn() != 1)
                {
                    printf("    erase kind %d, cut at step %ld of %ld, then at %ld of the start: the turn after it failed, 0x%x, state %d %d\n", mode, c1, steps, c2, (unsigned)pmr171_store_state[1], pmr171_page_state(PAGE0), pmr171_page_state(PAGE1));
                    CHECK(!"turned over");
                }
                read_all();
                CHECK(st_keys() && Pmr171Flash_FreeSlots() >= 3000u);
                back += Pmr171Flash_KeyGet(1, got) == 1;
                if (fails) printf("    erase kind %d, cut at step %ld of %ld, then at %ld of the start\n", mode, c1, steps, c2);
                runs++;
            }
    printf("    a start's turn-over of %ld steps: %ld cuts and starts, every value and key there; a cleared key back in %ld\n", steps, runs, back);
    for (volatile int every = 3; every <= 40 && !fails; every += 37)
    {
        st_again();
        volatile int starts = 0;
        for (volatile bool done = false; !done && starts < 200; )
        {
            dc_reset(); torn = 1; budget = every + starts % 3; starts++;   /* not always at the same step: a cut on each valid mark copies again for ever */
            if (setjmp(cut) == 0) { CHECK(Flash_Init() == HAL_OK); if (Pmr171Flash_StartFull()) (void)Pmr171Flash_StartTurn(); done = true; }
        }
        budget = -1;
        printf("    cut %d to %d steps into each start: done at start %d, pages %d %d\n", every, every + 2, starts, pmr171_page_state(PAGE0), pmr171_page_state(PAGE1));
        CHECK(starts < 200 && !Pmr171Flash_StartFull() && st_keys());
        read_all();
    }
    /* refused isn't 0 here: a cut erase that left the page reading blank is found by its first program, then erased */
}
/* an unreadable word anywhere in a page whose erase was cut */
static void case_start_turn_unreadable(void)
{
    st_page(60);
    for (int mode = 1; mode <= 6 && !fails; mode++)
        for (volatile uint32_t at = 0; at < SECT && !fails; at += 3u * 4096u)
        {
            st_again();
            budget = 1 + 60 + 6; torn = mode;      /* the erase */
            if (setjmp(cut) == 0) { (void)Pmr171Flash_StartTurn(); CHECK(!"the cut came"); }
            budget = -1; dc_reset();
            bad_set(WIN_BASE + at);
            CHECK(Flash_Init() == HAL_OK && st_keys());
            read_all();
            if (fails) printf("    erase kind %d, unreadable at 0x%x\n", mode, (unsigned)at);
            if (bad_pg) bad_erased(flash + (bad_pg - WIN_BASE) / SECT * SECT);
        }
}
/* review-366 L2: a valid mark torn, the copy made again, and that copy's erase cut once it had taken a key */
static void case_key_after_two_cuts(void)
{
    st_page(60);
    budget = 1 + 60 + 6 + 1; torn = 1;             /* the valid mark */
    if (setjmp(cut) == 0) { (void)Pmr171Flash_StartTurn(); CHECK(!"the first cut came"); }
    dc_reset(); torn = 2;
    budget = pmr171_page_state(PAGE1) == PMR171_PG_DONE ? 1 + 60 + 6 : 0;
    if (setjmp(cut) == 0) { (void)Flash_Init(); CHECK(!"the second cut came"); }
    budget = -1; dc_reset();
    CHECK(pmr171_page_state(PAGE0) == PMR171_PG_RECEIVE && pmr171_page_state(PAGE1) == PMR171_PG_RECEIVE);
    for (uint32_t s = PMR171_SLOT_FIRST; s < PMR171_SLOTS; s++)
        if ((*(uint32_t*)(void*)(flash + SECT + s * FW) >> 16) == PMR171_KEY_TAG >> 16) memset(flash + SECT + s * FW, 0xFF, FW);
    CHECK(Flash_Init() == HAL_OK && st_keys());
    read_all();
}
/* review-366 M2: what the stop is made of, at its longest: every value and key held, the page full */
static void case_turn_count(void)
{
    st_page(NB_OF_VAR);
    for (uint32_t n = 0; Pmr171Flash_FreeSlots() > 0 && !fails; n++) put(11, (uint16_t)n);
    const long r0 = fw_reads;
    budget = 1000000;
    CHECK(Flash_WriteVariable(5, 0x5555) == HAL_OK);
    printf("    the longest turn-over: %ld flash words read, %ld programmed, 1 erase\n", fw_reads - r0, 1000000 - budget - 1);
    CHECK(fw_reads - r0 < 40000);
    model[5] = 0x5555;
    budget = -1;
    read_all();
}
/* review-366 L4: a bank busy past the wait as the marks are read, then idle: the store is never formatted on that */
static void case_busy_start(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < 60; id++) put(id, (uint16_t)(id + 100u));
    const long e0 = erases[10] + erases[11];
    stuck_till = fl_us + 3000500u;
    bank_stuck = true;
    CHECK(Flash_Init() != HAL_OK && erases[10] + erases[11] == e0);
    bank_stuck = false; stuck_till = 0;
    CHECK(Flash_Init() == HAL_OK);
    read_all();
}
/* review-362 M3: a bank stuck busy: one wait of 3 s, then none: a power-off's three saves and all their reads end well
 * inside the watchdog's 32 s, and the store works again once the bank is idle */
static void case_bank_stuck(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < 700; id++) put(id, id);
    const uint32_t t0 = stub_tick();
    bank_stuck = true;
    unsigned bad = 0;
    for (int save = 0; save < 3; save++)
        for (uint16_t id = 0; id < 700; id++) bad += Flash_UpdateVariable(id, (uint16_t)(id + 1u)) != HAL_OK;
    printf("    a stuck bank: 3 saves of 700 values took %u ms of waits\n", (unsigned)(stub_tick() - t0));
    CHECK(bad == 2100u && stub_tick() - t0 >= 3000u && stub_tick() - t0 < 10000u);
    bank_stuck = false;
    put(5, 0x1234);
    read_all();
}
/* review-362 L3: a turn-over whose last erase fails: the old page stays the valid one, here with its newer half gone. The
 * whole copy is never erased for a new one: the next write finishes the turn-over, or fails again and loses nothing. */
/* erase_err_at: erases from now until one fails with part of the sector gone */
static void case_turn_erase_fails(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id + 100u));
    for (uint32_t n = 0; n < 4094u - NB_OF_VAR && !fails; n++) put(11, (uint16_t)n);
    CHECK(!fails && Pmr171Flash_FreeSlots() == 0);
    erase_err_at = 0;
    CHECK(Flash_WriteVariable(5, 0x5555) != HAL_OK);
    model[5] = 0x5555;                         /* it went into the copy */
    erase_err_at = 0;
    CHECK(Flash_WriteVariable(6, 0x6666) != HAL_OK);
    erase_err_at = -1;
    put(6, 0x6667);
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
}
static void case_power_loss_before(void) { power_loss(0); }
static void case_power_loss_torn(void) { power_loss(1); }

/* watchdog-1: the IWDG refreshed just before each erase and program step and after each erase
 * (a sector erase takes seconds), so a long store write never meets the time-out. */
static void case_wdg_kicks(void)
{
    flash_blank();
    kicks = 0; unkicked = 0; kicked = false;
    CHECK(Flash_Erase(10) == HAL_OK && erases[10] == 1);
    CHECK(kicks == 2 && unkicked == 0 && kicked);        /* before and after the erase */
    static const uint32_t w[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    kicked = false;
    CHECK(Flash_Program(0x08140000u, w) == HAL_OK && programs >= 1);
    CHECK(unkicked == 0 && kicks >= 3);
}

static void case_guard(void)
{
    flash_blank();
    uint32_t bad[] = { 0, 1, 9, 14, 15, 16 };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(Flash_Erase(bad[i]) != HAL_OK);
    CHECK(refused == 0);                        /* refused before the HAL is called */
    CHECK(Flash_Erase(10) == HAL_OK && erases[10] == 1);
    stub_flash_regs.OPTCR |= FLASH_OPTCR_SWAP_BANK;
    CHECK(Flash_Erase(10) != HAL_OK && erases[10] == 1);
    static const uint32_t w[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    CHECK(Flash_Program(0x08140000u, w) != HAL_OK && *(volatile uint32_t *)0x08140000u == 0xFFFFFFFFu);
    stub_flash_regs.OPTCR = 0;
    CHECK(Flash_Program(0x08140000u, w) == HAL_OK && *(volatile uint32_t *)0x08140000u == 1u);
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

/* chanstore-reread finding 1: an unreadable word in the config store at boot */
static void case_unreadable_marks(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    put(7, 0x1234);
    bad_set(WIN_BASE);                          /* page 10's marks and first slots */
    (void)Flash_Init();                         /* the boot: no fault */
    memset(has, 0, sizeof has);
    put(9, 0x5678);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(9, &v) == 0 && v == 0x5678);
    CHECK(refused == 0);
}

static void case_unreadable_tail(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < 200; id++) put(id, (uint16_t)(id + 1));
    bad_set(WIN_BASE + 4096u);                  /* slots 128-255: the last writes and blank slots */
    (void)Flash_Init();
    for (uint16_t id = 0; id < 100; id++)
    {
        uint16_t v = 0;
        CHECK(Flash_ReadVariable(id, &v) == 0 && v == id + 1);
    }
    put(300, 0x4242);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(300, &v) == 0 && v == 0x4242);
    CHECK(refused == 0);
}


/* writes until the valid page's last slot is taken: the next write starts a transfer */
static void fill_page(void)
{
    for (uint32_t n = 0; pmr171_next_free_slot((uint8_t)pmr171_valid_page()) < PMR171_SLOTS && n < 5000 && !fails; n++)
    {
        put((uint16_t)(n % 5), (uint16_t)n);
    }
    CHECK(pmr171_next_free_slot((uint8_t)pmr171_valid_page()) == PMR171_SLOTS);
}

/* ids above the old limit (0x1ff): broadcast FM's 513-522, others' and the top one */
static void case_high_ids(void)
{
    static const uint16_t ids[] = { 512, 513, 514, 515, 518, 522, 523, 700, 1000, NB_OF_VAR - 1 };
    CHECK(NB_OF_VAR == 0x3ff);
    CHECK(Flash_GetVirtAddrForId(NB_OF_VAR - 1) == 0xADFFu);    /* the top id: no wrap, far below 0xFFFF */
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++) put(ids[i], (uint16_t)(0xC000u + ids[i]));
    read_all();
    for (int round = 0; round < 2 && !fails; round++)   /* page 0 to 1, then back */
    {
        long before = erases[10] + erases[11];
        fill_page();
        put(514, (uint16_t)(7 + round));
        CHECK(erases[10] + erases[11] == before + 1);
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
    }
    CHECK(refused == 0);
}

/* a store the old firmware wrote (ids 1-494, the format of docs/reports/store-h7.md, built by hand
 * here) boots unchanged: nothing written, every value read back, then a transfer keeps them */
static void old_slot(uint32_t slot, uint16_t id, uint16_t v)
{
    uint32_t w[PMR171_FW_WORDS] = { 0 };
    w[0] = (uint32_t)(0xAA01u + id) << 16 | v;
    w[1] = ~w[0];
    memcpy(flash + slot * FW, w, FW);
    programmed[slot] = 1;
    model[id] = v; has[id] = true;
}
/* bank 1 left unlocked at boot, bank 2 locked (store 0x05 on the radio, 1 Dec 2026): the
 * store still formats, saves, and keeps a setting over the next boot */
static void case_one_bank_unlocked(void)
{
    memset(flash, 0xFF, WIN_SIZE);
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

static void case_old_store(void)
{
    static uint8_t snap[WIN_SIZE];
    flash_blank();
    memcpy(flash, pmr171_mark_receive, FW); programmed[0] = 1;
    memcpy(flash + FW, pmr171_mark_valid, FW); programmed[1] = 1;
    uint32_t slot = PMR171_SLOT_FIRST;
    for (uint16_t id = 1; id <= 494; id++) old_slot(slot++, id, (uint16_t)(id * 5u + 2u));
    for (uint16_t id = 7; id <= 494; id += 7) old_slot(slot++, id, (uint16_t)(0x8000u | id));   /* newer copies */
    memcpy(snap, flash, WIN_SIZE);
    CHECK(Flash_Init() == HAL_OK);
    CHECK(memcmp(snap, flash, WIN_SIZE) == 0);  /* the boot writes nothing */
    CHECK(programs == 0 && erases[10] + erases[11] == 0);
    read_all();                                 /* 1-494 as written, 0 and 495-1022 absent */
    fill_page();
    put(3, 0x0303);                             /* the transfer */
    CHECK(erases[10] == 1);
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    CHECK(refused == 0);
}

/* every id written, then a full transfer: one record each, plus the two marks */
static void case_full_transfer(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id * 7u + 3u));
    fill_page();
    long before = programs, erased = erases[10] + erases[11];
    uint8_t from = (uint8_t)pmr171_valid_page();
    put(100, 0x1001);
    uint8_t to = (uint8_t)pmr171_valid_page();
    CHECK(to != from && erases[10] + erases[11] == erased + 1);
    CHECK(programs - before == NB_OF_VAR + 2);  /* 1023 records and the receive and valid marks */
    CHECK(pmr171_next_free_slot(to) == PMR171_SLOT_FIRST + NB_OF_VAR);  /* 1025 of 4096 slots */
    CHECK(pmr171_next_free_slot(to) * 3 < PMR171_SLOTS);                /* about 3070 left for writes */
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    CHECK(refused == 0);
}
static long erases_all(void) { return erases[10] + erases[11] + erases[12] + erases[13]; }

/* this unit's start (1 Dec 2026): both banks locked, sectors 10-11 blank, the HAL back before
 * the flash is done. Image J stopped after the receive mark with Flash_Init 1. */
/* diag-link: the store's state for DIAG section 2, nothing written; and the sector hash's guarded read */
static void case_store_diag(void)
{
    uint32_t w[PMR171_STORE_DIAG_WORDS], fw[PMR171_FW_WORDS];
    memset(flash, 0xFF, WIN_SIZE);
    Pmr171Flash_StoreDiag(w);
    CHECK((w[4] & 0xFFFFu) == 0 && w[4] >> 16 == 0xFFu && w[5] == (4094u << 16));   /* both pages erased, no valid page */
    CHECK(Flash_Init() == HAL_OK);
    CHECK(Flash_UpdateVariable(7, 0x1234) == HAL_OK && Flash_UpdateVariable(8, 0x1234) == HAL_OK);
    const uint32_t before = programs;
    Pmr171Flash_StoreDiag(w);
    CHECK(w[0] == pmr171_store_state[0] && w[1] == pmr171_store_state[1] && w[1] >> 16 == 2u && w[2] == 0 && w[3] == 0);
    CHECK((w[4] & 0xFFu) == PMR171_PG_VALID && (w[4] >> 8 & 0xFFu) == PMR171_PG_ERASED && w[4] >> 16 == PAGE0);
    CHECK((w[5] & 0xFFFFu) == 4094u - Pmr171Flash_FreeSlots() && (w[5] & 0xFFFFu) == 2u && w[5] >> 16 == 4094u);
    CHECK(w[6] == Pmr171Flash_EccCount() && programs == before);
    CHECK(Pmr171Flash_HashRead(WIN_BASE, fw) == 1 && !memcmp(fw, flash, FW));
    CHECK(Pmr171Flash_HashRead(0x08200000u, fw) == 0 && Pmr171Flash_HashRead(0x07FFFFE0u, fw) == 0 && Pmr171Flash_HashRead(WIN_BASE + 4u, fw) == 0);
    /* review-358 M2: each sector's own count of programs and erases, 10 to 13, the channel store's too */
    uint32_t n[16], word[PMR171_FW_WORDS] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    for (uint32_t s = 0; s < 16u; s++) n[s] = Pmr171Flash_Writes(s);
    CHECK(Flash_UpdateVariable(7, 0x4321) == HAL_OK && Pmr171Flash_Writes(10) != n[10] && Pmr171Flash_Writes(11) == n[11]);
    n[10] = Pmr171Flash_Writes(10);
    CHECK(Pmr171Flash_ChanProgram(0x08180000u, word) == 0 && Pmr171Flash_Writes(12) == n[12] + 1u && Pmr171Flash_Writes(13) == n[13]);
    CHECK(Pmr171Flash_ChanErase(13) == 0 && Pmr171Flash_Writes(13) == n[13] + 1u && Pmr171Flash_Writes(12) == n[12] + 1u);
    CHECK(Pmr171Flash_ChanErase(12) == 0 && Pmr171Flash_Writes(12) == n[12] + 2u && Pmr171Flash_Writes(10) == n[10]);
    for (uint32_t s = 0; s < 17u; s++) if (s < 10u || s > 13u) CHECK(Pmr171Flash_Writes(s) == 0u);
}

static void case_unit_start(void)
{
    flash_blank();
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK);
    CHECK(pmr171_store_state[0] == (3u << 16) && pmr171_store_state[2] == 0);
    CHECK(pmr171_valid_page() == PAGE0 && erases_all() == 0 && programs == 2);
    CHECK((stub_flash_regs.CR1 & FLASH_CR_LOCK) && (stub_flash_regs.CR2 & FLASH_CR_LOCK));
    CHECK(Flash_UpdateVariable(7, 0x0055) == HAL_OK && pmr171_store_state[1] == (1u << 16));
    CHECK(Flash_Init() == HAL_OK);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(7, &v) == 0 && v == 0x0055 && erases_all() == 0 && programs == 3);
}

/* the next boot from what image J left: page 0 only the receive mark, page 1 blank */
/* store-16: the first start over the stock (and over a blank store) ends with a valid store, nothing
 * left failed, and a restart neither erases nor programs */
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
        CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() != NO_VALID_PAGE);
        CHECK((pmr171_store_state[0] & 0xFFFFu) == 0 && (pmr171_store_state[2] & 0xFFu) == 0);
        CHECK(memcmp(flash + FW, pmr171_mark_valid, FW) == 0 && refused == 0);
        pg_race_n = 0;                             /* a restart */
        const long e = erases_all(), p = programs;
        CHECK(Flash_Init() == HAL_OK && erases_all() == e && programs == p);
        uint16_t v = 0;
        CHECK(Flash_UpdateVariable(9, 0x0123) == HAL_OK && Flash_ReadVariable(9, &v) == 0 && v == 0x0123);
        CHECK(!(stub_flash_regs.CR2 & FLASH_CR_PG));
        pg_race = 0;
    }
}
static void case_receive_mark_only(void)
{
    flash_blank();
    memcpy(flash, pmr171_mark_receive, FW);
    programmed[0] = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() != NO_VALID_PAGE && erases_all() <= 1);
    const long e = erases_all(), p = programs;
    CHECK(Flash_Init() == HAL_OK && erases_all() == e && programs == p);   /* no erase every boot */
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(9, 0x0123) == HAL_OK && Flash_Init() == HAL_OK);
    CHECK(Flash_ReadVariable(9, &v) == 0 && v == 0x0123 && erases_all() == e);
}

/* bank 2 still locked after the unlock: nothing tried, the step named (store-review 5) */
static void case_unlock_fails(void)
{
    flash_blank();
    unlock_fails = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() != HAL_OK);
    CHECK(pmr171_store_state[0] >> 16 == 7u && pmr171_store_state[2] == PMR171_ST_LOCKED);
    CHECK(Flash_UpdateVariable(7, 1) == NO_VALID_PAGE);
    CHECK(erases_all() == 0 && programs == 0 && stub_flash_regs.SR2 == 0 && flash[0] == 0xFF);
}

/* the flash reports an error at the end of the valid mark's program: step, word and SR2 kept */
static void case_flash_error_kept(void)
{
    flash_blank();
    program_err_at = 1;
    CHECK(Flash_Init() != HAL_OK);
    CHECK(pmr171_store_state[2] == (PMR171_ST_PROGRAM | 1u << 8));
    CHECK(pmr171_store_state[3] == FLASH_SR_OPERR && stub_flash_regs.SR2 == 0);
}

/* rx-readback: the first read after a program comes back flagged; a re-read passes and
 * the first bad read is kept */
static void case_readback_flagged(void)
{
    flash_blank();
    after_program_n = 1;
    CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() == PAGE0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | PMR171_RB_UNREADABLE | 2u << 26 | PMR171_RB_PASSED));
    CHECK(pmr171_store_state[3] == FLASH_SR_DBECCERR && stub_flash_regs.SR2 == 0);
    after_program_n = 1000;
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
    /* the first note stays: a later one never replaces it (store-review-3) */
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | PMR171_RB_UNREADABLE | 2u << 26 | PMR171_RB_PASSED));
}

/* rx-readback: a word that lands wrong fails after every read, with the word and value kept */
static void case_readback_differs(void)
{
    flash_blank();
    land_wrong = 1;
    CHECK(Flash_Init() != HAL_OK && erases_all() == 0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | 3u << 23 | 15u << 26));
    CHECK(pmr171_store_state[3] == (pmr171_mark_receive[3] ^ 1u));
}

/* rx-readback item 4: the radio as image K left it (sector 10 only the receive mark, the
 * rest and sector 12 blank), each program's first read flagged: a valid page, at most one
 * erase, and the channel store's sectors read and take a program */
static void case_image_k_next_boot(void)
{
    flash_blank();
    memcpy(flash, pmr171_mark_receive, FW);
    programmed[0] = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    after_program_n = 1000;
    CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() == PAGE0 && erases_all() <= 1);
    CHECK(Pmr171Flash_Readable(CHAN_BASE, 0x40000u) == 1);
    const uint32_t w[8] = { 0x12345678u, 1, 2, 3, 4, 5, 6, 7 };
    CHECK(Pmr171Flash_ChanProgram(CHAN_BASE + FW, w) == 0 && !memcmp(flash + (CHAN_BASE + FW - WIN_BASE), w, FW));
    const long e = erases_all();
    CHECK(e <= 1 && Flash_Init() == HAL_OK && erases_all() == e);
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
    CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() == PAGE0 && erases_all() == 0 && refused == 0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | 1u << 8 | 3u << 26 | PMR171_RB_PASSED | PMR171_RB_LATE));
    CHECK(pmr171_store_state[3] == 0xFFFFFFFFu);
    const uint32_t w[8] = { 0x12345678u, 1, 2, 3, 4, 5, 6, 7 }, x[8] = { 0x9ABCDEF0u, 8, 9 };
    CHECK(Pmr171Flash_ChanProgram(CHAN_BASE + FW, w) == 0 && Pmr171Flash_ChanProgram(CHAN_BASE + 2 * FW, x) == 0);
    CHECK(!memcmp(flash + (CHAN_BASE + FW - WIN_BASE), w, FW) && !memcmp(flash + (CHAN_BASE + 2 * FW - WIN_BASE), x, FW));
    uint16_t v = 0;
    CHECK(Flash_UpdateVariable(7, 0x0042) == HAL_OK && Flash_ReadVariable(7, &v) == 0 && v == 0x0042);
    CHECK(Flash_Init() == HAL_OK && erases_all() == 0 && refused == 0);
}

/* store-13: reads served stale: each program ended inside the HAL's wait (the HAL took EOP),
 * yet the first 3 reads see the word erased: passed on a later read, no late bit */
static void case_stale_read(void)
{
    flash_blank();
    late_period = 1;
    late_reads = 3;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() == PAGE0 && erases_all() == 0 && refused == 0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_READBACK | 3u << 26 | PMR171_RB_PASSED));
    CHECK(pmr171_store_state[3] == 0xFFFFFFFFu);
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
    CHECK(Flash_Init() != HAL_OK && erases_all() == 0 && programs == 1 && refused == 0);
    const uint32_t want = PMR171_ST_READBACK | 15u << 26;
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
    stub_flash_regs.CR2 = 0;
    CHECK(!pmr171_fw_blank(WIN_BASE));
    CHECK(Flash_Program(WIN_BASE, pmr171_mark_valid) == HAL_ERROR && programs == 1 && refused == 0);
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
    CHECK(Flash_Init() != HAL_OK && erases_all() == 0 && programs == 1 && refused == 0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_STALE | 15u << 26) && pmr171_store_state[3] == 0xFFFFFFFFu);
}

/* store-15, image Y: the scan before the first program leaves each line in the D-cache as
 * erased; with no invalidate around the guarded loads every read-back of sector 10's mark
 * hits its line (step 10 after 16384 or more reads). After each step no line is left. */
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
    CHECK(Flash_Init() == HAL_OK && pmr171_valid_page() == PAGE0 && erases_all() == 0 && refused == 0);
    CHECK(pmr171_store_state[2] == (PMR171_ST_REISSUE | 1u << 8 | 15u << 26 | PMR171_RB_PASSED));
    CHECK(pmr171_store_state[3] == 0xFFFFFFFFu);
    const uint32_t w[8] = { 0x12345678u, 1, 2, 3, 4, 5, 6, 7 };
    CHECK(Pmr171Flash_ChanProgram(CHAN_BASE + FW, w) == 0 && !memcmp(flash + (CHAN_BASE + FW - WIN_BASE), w, FW));
}

/* every program dropped: the start fails after one second issue, and the channel store's
 * later failure leaves Flash_Init's, the first, in [2] (step 9, kept before the second issue) */
static void case_first_failure_kept(void)
{
    flash_blank();
    drop_period = 1;
    stub_flash_regs.CR1 = stub_flash_regs.CR2 = FLASH_CR_LOCK;
    CHECK(Flash_Init() != HAL_OK && erases_all() == 0 && programs == 2);
    const uint32_t want = PMR171_ST_REISSUE | 15u << 26;
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
    const uint32_t w[8] = { 0x12345678u, 1, 2, 3, 4, 5, 6, 7 };
    CHECK(Pmr171Flash_ChanProgram(CHAN_BASE + 2 * FW, w) != 0 && programs == 4);
    CHECK(pmr171_store_state[2] == want && pmr171_store_state[3] == 0xFFFFFFFFu);
}

/* pf2-fix-2: the one-pass table (pmr171_tab_get) against a plain scan, one a look-up, as
 * pmr171_find did: the last good copy wins, a torn or unreadable slot is skipped */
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
/* every virtual address 0-1023 */
static void tab_cmp(const char* what)
{
    const uint16_t page = pmr171_valid_page();
    CHECK(page != NO_VALID_PAGE);
    for (uint32_t id = 0; id <= NB_OF_VAR; id++)
    {
        uint16_t a = 0xDEAD, b = 0xBEEF;
        const bool r = ref_get((uint8_t)page, Flash_GetVirtAddrForId((uint16_t)id), &b);
        const uint16_t got = Flash_ReadVariable((uint16_t)id, &a);
        if ((got == 0) != r || (r && a != b))
        {
            printf("    %s: id %u table %u/%04x scan %d/%04x\n", what, (unsigned)id, got, a, r, b);
            fails++;
            return;
        }
    }
}
/* a boot: RAM starts over */
static void tab_reboot(void)
{
    pmr171_tab_page = 0xFF;
    pmr171_tab_next = 0;
    pmr171_tab_stale = true;
    (void)Flash_Init();
}
static void raw_slot(uint8_t page, uint32_t s, uint32_t w0, uint32_t w1)
{
    uint32_t w[PMR171_FW_WORDS] = { 0 };
    w[0] = w0;
    w[1] = w1;
    const uint32_t off = pmr171_slot_addr(page, s) - WIN_BASE;
    memcpy(flash + off, w, FW);
    programmed[off / FW] = 1;
}
#define SAVE_N 668u                            /* MAX_VAR_ADDR: the values a save writes */
/* a save as UiConfiguration's: Flash_UpdateVariable over every value, the first changes of them new;
 * the same words as before: one program a changed value, in order, nothing else */
static long save_reads(uint32_t changes)
{
    const uint8_t page = (uint8_t)pmr171_valid_page();
    const uint32_t r0 = pmr171_tab_reads, s0 = pmr171_next_free_slot(page);
    const long p0 = programs;
    for (uint32_t id = 0; id < SAVE_N; id++)
    {
        const uint16_t v = (uint16_t)((has[id] ? model[id] : 0x4000u + id) ^ (id < changes ? 0x0101u : 0u));
        if (Flash_UpdateVariable((uint16_t)id, v) != HAL_OK) { printf("    save: id %u\n", (unsigned)id); fails++; return -1; }
        model[id] = v; has[id] = true;
    }
    if (programs - p0 != (long)changes) { printf("    save: %ld programs for %u changes\n", programs - p0, (unsigned)changes); fails++; return -1; }
    for (uint32_t i = 0; i < changes; i++)
    {
        uint32_t q[PMR171_FW_WORDS];
        const uint32_t w0 = (uint32_t)Flash_GetVirtAddrForId((uint16_t)i) << 16 | model[i];
        if (!pmr171_fw_read(pmr171_slot_addr(page, s0 + i), q, 2) || q[0] != w0 || q[1] != ~w0)
        {
            printf("    save: slot %u not id %u's words\n", (unsigned)(s0 + i), (unsigned)i);
            fails++;
            return -1;
        }
    }
    return (long)(pmr171_tab_reads - r0);
}
/* store-autosave: the count-only mode counts the values that differ, writes nothing, then ends */
static void case_count_only(void)
{
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 1; id <= 100; id++) CHECK(Flash_UpdateVariable(id, (uint16_t)(id + 7u)) == HAL_OK);
    const uint32_t free0 = Pmr171Flash_FreeSlots();
    Pmr171Flash_CountBegin();
    for (uint16_t id = 1; id <= 100; id++)
    {
        CHECK(Flash_UpdateVariable(id, (uint16_t)(id % 10u == 0u ? id + 9u : id + 7u)) == HAL_OK);
    }
    CHECK(Flash_UpdateVariable(200, 5) == HAL_OK);   /* not in the store yet: counted */
    CHECK(Pmr171Flash_CountEnd() == 11u);
    CHECK(Pmr171Flash_FreeSlots() == free0);
    uint16_t v = 0;
    CHECK(Flash_ReadVariable(10, &v) == 0 && v == 17u);
    CHECK(Flash_ReadVariable(200, &v) != 0);
    CHECK(Flash_UpdateVariable(10, 19) == HAL_OK);   /* the count has ended: written */
    CHECK(Pmr171Flash_FreeSlots() == free0 - 1u);
    CHECK(Flash_ReadVariable(10, &v) == 0 && v == 19u);
}
static void fill_to(uint32_t slot)
{
    for (uint32_t n = 0; pmr171_next_free_slot((uint8_t)pmr171_valid_page()) < slot && n < 5000 && !fails; n++)
    {
        put((uint16_t)(700 + n % 300), (uint16_t)n);   /* ids above the save's, high ones too */
    }
}
/* fix-340: the autosave's decision (Pmr171Flash_AutoSave). A save of ids 1-40, the first
 * as_changes of them changed; the store holds id i = i. */
#define AS_IDS  40u
#define AS_NEAR 994u   /* MAX_VAR_ADDR, as ui_driver.c passes it (EEPROM_FIRST_UNUSED 995) */
static uint32_t as_changes, as_counts, as_saves;
static uint16_t as_pass(void)
{
    for (uint16_t id = 1; id <= AS_IDS; id++)
    {
        if (Flash_UpdateVariable(id, (uint16_t)(id <= as_changes ? id + 1000u : id)) != HAL_OK) return 1;
    }
    return 0;
}
static uint16_t as_count(void) { as_counts++; return as_pass(); }
static uint16_t as_save(void) { as_saves++; return as_pass(); }
static uint16_t as_fail(void) { as_saves++; return 1; }
/* a store of ids 1-40 with free_slots free (0: as it is after them), then one autosave */
static pmr171_autosave_t as_run(uint32_t free_slots, uint32_t changes, uint16_t (*save)(void))
{
    flash_blank();
    bool ok = Flash_Init() == HAL_OK;
    for (uint16_t id = 1; id <= AS_IDS; id++) ok = ok && Flash_UpdateVariable(id, id) == HAL_OK;
    if (free_slots != 0u)
    {
        fill_to(PMR171_SLOTS - free_slots);
        ok = ok && Pmr171Flash_FreeSlots() == free_slots;
    }
    if (!ok)
    {
        printf("    autosave: the store's set-up with %u free failed\n", (unsigned)free_slots);
        fails++;
        return (pmr171_autosave_t)99;   /* no result: the case's CHECK fails too */
    }
    as_changes = changes;
    as_counts = as_saves = 0;
    return Pmr171Flash_AutoSave(AS_NEAR, as_count, save);
}
static bool as_stored(uint32_t changes)   /* ids 1-40 read as a save of `changes` changes left them */
{
    for (uint16_t id = 1; id <= AS_IDS; id++)
    {
        uint16_t v = 0;
        if (Flash_ReadVariable(id, &v) != 0 || v != (id <= changes ? id + 1000u : id)) return false;
    }
    return true;
}
static void case_autosave_decision(void)
{
    /* the counters' index: [0] saved, [1] failed, [2] skipped */
    CHECK(PMR171_AUTOSAVE_OK == 0 && PMR171_AUTOSAVE_FAILED == 1 && PMR171_AUTOSAVE_SKIPPED == 2);
    /* far from full: saved with no count, even with more changes than a near page could take */
    CHECK(as_run(0, 30, as_save) == PMR171_AUTOSAVE_OK);
    CHECK(Pmr171Flash_FreeSlots() >= AS_NEAR && as_counts == 0 && as_saves == 1 && as_stored(30));
    /* near full, the changes fit: counted, then saved */
    CHECK(as_run(500, 30, as_save) == PMR171_AUTOSAVE_OK);
    CHECK(as_counts == 1 && as_saves == 1 && as_stored(30) && Pmr171Flash_FreeSlots() == 470u);
    /* near full, they don't: skipped, nothing written, the count mode ended */
    CHECK(as_run(40, 30, as_save) == PMR171_AUTOSAVE_SKIPPED);
    CHECK(as_counts == 1 && as_saves == 0 && as_stored(0) && Pmr171Flash_FreeSlots() == 40u);
    CHECK(Flash_UpdateVariable(1, 1001) == HAL_OK && Pmr171Flash_FreeSlots() == 39u);
    /* the margin's edge: changes + 16 free saves, changes + 15 skips */
    CHECK(as_run(30u + PMR171_AUTOSAVE_MARGIN, 30, as_save) == PMR171_AUTOSAVE_OK);
    CHECK(as_counts == 1 && as_saves == 1 && as_stored(30) && Pmr171Flash_FreeSlots() == PMR171_AUTOSAVE_MARGIN);
    CHECK(as_run(30u + PMR171_AUTOSAVE_MARGIN - 1u, 30, as_save) == PMR171_AUTOSAVE_SKIPPED);
    CHECK(as_saves == 0 && as_stored(0) && Pmr171Flash_FreeSlots() == 30u + PMR171_AUTOSAVE_MARGIN - 1u);
    /* the threshold's edge: AS_NEAR free is not near (no count), one fewer is */
    CHECK(as_run(AS_NEAR, 30, as_save) == PMR171_AUTOSAVE_OK && as_counts == 0 && as_saves == 1);
    CHECK(as_run(AS_NEAR - 1u, 30, as_save) == PMR171_AUTOSAVE_OK && as_counts == 1 && as_saves == 1);
    /* a save that fails is counted as failed, near full or not */
    CHECK(as_run(0, 30, as_fail) == PMR171_AUTOSAVE_FAILED && as_saves == 1);
    CHECK(as_run(500, 30, as_fail) == PMR171_AUTOSAVE_FAILED && as_counts == 1 && as_saves == 1);
}
static void case_table_vs_scan(void)
{
    long r[7];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    tab_cmp("empty");
    r[0] = save_reads(SAVE_N);                  /* empty page: every value new */
    tab_cmp("first save");
    fill_to(2048);
    tab_reboot();
    r[1] = save_reads(5);                       /* mid, first save after a boot */
    tab_cmp("mid");
    r[2] = save_reads(5);                       /* mid, the next */
    tab_cmp("mid saved");
    /* torn: ids 3 and 500 with a newer copy half written, then a good copy of 4 */
    uint8_t page = (uint8_t)pmr171_valid_page();
    uint32_t s = pmr171_next_free_slot(page);
    uint32_t w = (uint32_t)Flash_GetVirtAddrForId(3) << 16 | 0x7777u;
    raw_slot(page, s, w, 0xFFFFFFFFu);
    w = (uint32_t)Flash_GetVirtAddrForId(500) << 16 | 0x7778u;
    raw_slot(page, s + 1, w, ~w ^ 1u);
    w = (uint32_t)Flash_GetVirtAddrForId(4) << 16 | 0x7779u;
    raw_slot(page, s + 2, w, ~w);
    model[4] = 0x7779u;
    tab_reboot();
    tab_cmp("torn");
    fill_to(PMR171_SLOTS - 10);
    tab_cmp("near full");
    r[3] = save_reads(5);                       /* near full, no boot between */
    tab_reboot();
    r[4] = save_reads(5);                       /* near full, first after a boot */
    fill_page();
    tab_cmp("full");
    put(1, 0x1111);                             /* a transfer */
    CHECK(pmr171_valid_page() != page);
    tab_cmp("after transfer");
    r[5] = save_reads(5);                       /* just after a transfer */
    tab_cmp("after transfer, saved");
    /* the table on one page, two transfers with no look-up between: back on that page,
     * shrunk, then grown past where the table stopped */
    page = (uint8_t)pmr171_valid_page();
    fill_page();
    put(2, 0x2222);
    CHECK(pmr171_valid_page() != page);
    fill_page();
    put(3, 0x3333);
    CHECK(pmr171_valid_page() == page);
    tab_cmp("shrunk");
    fill_page();
    put(2, 0x2223);
    fill_page();
    put(3, 0x3334);
    CHECK(pmr171_valid_page() == page);
    for (uint16_t i = 0; i < 40; i++) put(900, i);   /* past where the table stopped, before a look-up */
    tab_cmp("grown past the table");
    for (uint16_t i = 0; i < 4 && !fails; i++)    /* the stale mark: a look-up after each program */
    {
        put((uint16_t)(10 + i), (uint16_t)(0x5000u + i));
        tab_cmp("after a program");
    }
    /* unreadable: 128 used slots */
    bad_set(pmr171_slot_addr((uint8_t)pmr171_valid_page(), 128));
    tab_reboot();
    tab_cmp("unreadable");
    r[6] = 0;
    printf("    slot reads a save: empty %ld; mid %ld boot, %ld next; near full %ld next, %ld boot; after transfer %ld\n",
           r[0], r[1], r[2], r[3], r[4], r[5]);
    CHECK(refused == 0);
}

static const struct { const char* name; void (*fn)(void); } cases[] =
{
    { "watchdog: refreshed before each erase and program step, after each erase", case_wdg_kicks },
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
    { "image K's state at the next boot: valid page, channel store", case_image_k_next_boot },
    { "bank 1 left unlocked at boot: bank 2 still unlocked", case_one_bank_unlocked },
    { "this unit's start: both locked, blank, the HAL back early", case_unit_start },
    { "the next boot: page 0 only the receive mark", case_receive_mark_only },
    { "bank 2 still locked after the unlock: nothing tried", case_unlock_fails },
    { "a flash error at the end of a program: step and bits kept", case_flash_error_kept },
    { "unreadable word: page 10's marks at boot", case_unreadable_marks },
    { "unreadable word: the slots' tail at boot", case_unreadable_tail },
    { "first boot on blank sectors", case_blank },
    { "stock leftovers, header 0x0000", case_stock_0000 },
    { "stock leftovers, header 0xEEEE", case_stock_eeee },
    { "stock leftovers, other header", case_stock_other },
    { "stock leftovers, 0xFFFF over data", case_stock_ffff },
    { "every variable written and read back", case_every_variable },
    { "page transfer, both ways", case_transfer },
    { "ids above 511 survive transfers both ways", case_high_ids },
    { "a store with ids 1-494 boots unchanged", case_old_store },
    { "key records: settings unchanged, keys kept through transfers", case_keys },
    { "a full transfer of 1023 ids fits", case_full_transfer },
    { "power loss before each step of a transfer", case_power_loss_before },
    { "power loss in the middle of each step", case_power_loss_torn },
    { "a start with few slots left turns the page over", case_start_turn },
    { "that turn-over cut at every step, twice, and at each start", case_start_turn_cuts },
    { "an unreadable word in a half-erased page", case_start_turn_unreadable },
    { "two cuts keep every Hop key", case_key_after_two_cuts },
    { "the longest turn-over, counted", case_turn_count },
    { "a bank busy at a start is never formatted", case_busy_start },
    { "review-362: a bank stuck busy is waited for once", case_bank_stuck },
    { "review-362: a turn-over whose erase fails keeps the whole copy", case_turn_erase_fails },
    { "page-roll: the turn-over cut, each way an erase can stop, and the next start cut too", case_power_loss_twice },
    { "guard refuses sectors 0-9, 14, 15", case_guard },
    { "the store's state for DIAG, and the sector hash's read", case_store_diag },
    { "probe: a double ECC error on the read", case_probe_double_ecc },
    { "probe: a single ECC flag cleared and counted", case_probe_single_ecc },
    { "the one-pass table against a scan a look-up; a save's words and slot reads", case_table_vs_scan },
    { "count only: what differs is counted, nothing written", case_count_only },
    { "autosave: saved far from full or when the changes fit, skipped when they and the margin don't", case_autosave_decision },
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
            /* a case that loops fails by SIGPROF, never hangs make, and a busy computer fails none (review-366 M5); a power-loss case cuts each of a
             * transfer's 1027 steps, with a boot and two full reads after each. SIGALRM stands behind it for one that waits without running */
            const bool is_long = cases[i].fn == case_power_loss_before || cases[i].fn == case_power_loss_torn || cases[i].fn == case_power_loss_twice || cases[i].fn == case_table_vs_scan;
            cpu_limit(is_long ? LONG_CPU_S : 60);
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
