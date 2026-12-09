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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "flash_hal_stub.h"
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
void stub_dcache_loads(uint32_t addr, uint32_t nfw)
{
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
uint32_t stub_sr2_read(void)
{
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
/* dmr-bootblock-fix: a flash step that fails at run time, not a power cut: the erase or program
 * at err_at (counted from 0 over both) returns HAL_ERROR and changes nothing; with err_sticky
 * every later one fails too */
static long err_at = -1, err_steps;
static int err_sticky, err_fired;
static bool err_goes(void)
{
    if (err_at < 0) return false;
    if (err_fired && err_sticky) return true;
    if (err_steps++ != err_at) return false;
    err_fired = 1;
    return true;
}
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
    if (err_goes()) return HAL_ERROR;
    uint8_t* s = flash + (sector - 10) * SECT;
    bad_erased(s);
    if (power_goes())
    {
        if (torn) memset(s + SECT / 2, 0xFF, SECT / 2);   /* the header half survives */
        longjmp(cut, 1);
    }
    erases[sector]++;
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
    if (bank2_locked())
    {
        stub_flash_regs.SR2 |= FLASH_SR_PGSERR;
        return HAL_OK;
    }
    if (type != FLASH_TYPEPROGRAM_FLASHWORD || addr % FW != 0 || addr < WIN_BASE
        || addr - WIN_BASE > WIN_SIZE - FW || programmed[(addr - WIN_BASE) / FW])
    {
        refused++;
        return HAL_ERROR;
    }
    if (err_goes()) return HAL_ERROR;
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

/* blob records (the DMR boot block's forms) among the variables and keys: back whole,
 * the newest wins, a torn newest falls back to the older, transfers both ways keep them */
static void blob_rec(uint8_t* rec, uint8_t v) { for (uint32_t i = 0; i < 2048; i++) rec[i] = (uint8_t)(v + i * 7u); }
static void case_blobs(void)
{
    static uint8_t rec[2048], got[2048];
    uint8_t key[48], kgot[48];
    flash_blank();
    CHECK(Flash_Init() == HAL_OK);
    CHECK(Pmr171Flash_BlobGet(0, got) == 0);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id * 5u + 1u));
    key_rec(key, 0x33);
    CHECK(Pmr171Flash_KeyPut(1, key) == 0);
    for (uint8_t b = 0; b < 4; b++) { blob_rec(rec, (uint8_t)(0x10 * (b + 1))); CHECK(Pmr171Flash_BlobPut(b, rec) == 0); }
    read_all();
    CHECK(Flash_Init() == HAL_OK);
    read_all();
    for (uint8_t b = 0; b < 4; b++) { blob_rec(rec, (uint8_t)(0x10 * (b + 1))); CHECK(Pmr171Flash_BlobGet(b, got) == 1 && !memcmp(got, rec, 2048)); }
    CHECK(Pmr171Flash_KeyGet(1, kgot) == 1 && kgot[47] == 0x33);
    CHECK(Pmr171Flash_BlobGet(4, got) == -1 && Pmr171Flash_BlobPut(4, rec) == -1 && Pmr171Flash_BlobPut(0, NULL) == -1);
    /* a newer record of 2, then one of 1 whose part 40 is torn: 1 reads its older record */
    blob_rec(rec, 0x99);
    CHECK(Pmr171Flash_BlobPut(2, rec) == 0 && Pmr171Flash_BlobGet(2, got) == 1 && !memcmp(got, rec, 2048));
    blob_rec(rec, 0x77);
    CHECK(Pmr171Flash_BlobPut(1, rec) == 0 && Pmr171Flash_BlobGet(1, got) == 1 && got[5] == rec[5]);
    {
        uint8_t* hit = NULL;
        for (uintptr_t a = 0x08140000u; a < 0x08180000u; a += 32u)
            if (a >= WIN_BASE && a + 32u <= WIN_BASE + WIN_SIZE) { uint32_t w0; memcpy(&w0, (void*)a, 4); if (w0 == (0x424C0000u | 1u << 8 | 40u)) hit = (uint8_t*)a; }
        CHECK(hit != NULL);
        if (hit) hit[12] ^= 0x01;   /* the newest part 40: its check fails */
        blob_rec(rec, 0x20);
        CHECK(Pmr171Flash_BlobGet(1, got) == 1 && !memcmp(got, rec, 2048));
    }
    for (int round = 0; round < 2; round++)     /* page 0 to 1, then back */
    {
        long before = erases[10] + erases[11];
        for (uint32_t n = 0; erases[10] + erases[11] == before && n < 10000 && !fails; n++) put((uint16_t)(n % 5), (uint16_t)n);
        CHECK(erases[10] + erases[11] == before + 1);
        read_all();
        CHECK(Flash_Init() == HAL_OK);
        read_all();
        blob_rec(rec, 0x10); CHECK(Pmr171Flash_BlobGet(0, got) == 1 && !memcmp(got, rec, 2048));
        blob_rec(rec, 0x20); CHECK(Pmr171Flash_BlobGet(1, got) == 1 && !memcmp(got, rec, 2048));
        blob_rec(rec, 0x99); CHECK(Pmr171Flash_BlobGet(2, got) == 1 && !memcmp(got, rec, 2048));
        blob_rec(rec, 0x40); CHECK(Pmr171Flash_BlobGet(3, got) == 1 && !memcmp(got, rec, 2048));
        CHECK(Pmr171Flash_KeyGet(1, kgot) == 1 && kgot[47] == 0x33);
    }
    /* puts until the page is full: the put that doesn't fit moves to the other page with everything */
    {
        long before = erases[10] + erases[11];
        uint32_t n = 0;
        for (; erases[10] + erases[11] == before && n < 200 && !fails; n++) { blob_rec(rec, (uint8_t)n); CHECK(Pmr171Flash_BlobPut(3, rec) == 0); }
        CHECK(erases[10] + erases[11] == before + 1);
        blob_rec(rec, (uint8_t)(n - 1)); CHECK(Pmr171Flash_BlobGet(3, got) == 1 && !memcmp(got, rec, 2048));
        blob_rec(rec, 0x99); CHECK(Pmr171Flash_BlobGet(2, got) == 1 && !memcmp(got, rec, 2048));
        read_all();
        CHECK(Pmr171Flash_KeyGet(1, kgot) == 1 && kgot[47] == 0x33);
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
static void case_power_loss_before(void) { power_loss(0); }
static void case_power_loss_torn(void) { power_loss(1); }

/* dmr-bootblock-fix (review dmr-bootblock 1, 4): a store move made by each kind of write (op 0 a
 * blob record, 1 a key, 2 a variable), with variables, key 1 and blob record 0 present */
static uint8_t fx_r0[2048], fx_r1[2048], fx_rn[2048], fx_r1b[2048], fx_got[2048];
static void move_setup(int op, uint32_t want_free)
{
    uint8_t key[48];
    flash_blank();
    err_at = -1;
    CHECK(Flash_Init() == HAL_OK);
    for (uint16_t id = 0; id < NB_OF_VAR; id++) put(id, (uint16_t)(id + 100u));
    key_rec(key, 0x33);
    CHECK(Pmr171Flash_KeyPut(1, key) == 0);
    blob_rec(fx_r0, 0x10); CHECK(Pmr171Flash_BlobPut(0, fx_r0) == 0);
    blob_rec(fx_r1, 0x20); CHECK(Pmr171Flash_BlobPut(1, fx_r1) == 0);
    blob_rec(fx_rn, 0x55); blob_rec(fx_r1b, 0x66);
    (void)op;
    for (uint32_t n = 0; Pmr171Flash_FreeSlots() > want_free && !fails; n++) put(11, (uint16_t)n);
    CHECK(Pmr171Flash_FreeSlots() == want_free);
}
static int move_op(int op)
{
    uint8_t key[48];
    key_rec(key, 0x44);
    return op == 0 ? Pmr171Flash_BlobPut(0, fx_rn) : op == 1 ? Pmr171Flash_KeyPut(2, key)
         : Flash_WriteVariable(5, 0x5555) == HAL_OK ? 0 : -1;
}
/* the store before the op (newer false) or after it; key 1 kept or cleared */
static void move_check(int op, bool newer, bool key1)
{
    uint8_t k[48];
    if (op == 2 && newer) model[5] = 0x5555;
    read_all();
    CHECK(Pmr171Flash_KeyGet(1, k) == (key1 ? 1 : 0) && (!key1 || k[47] == 0x33));
    CHECK(Pmr171Flash_KeyGet(2, k) == (op == 1 && newer ? 1 : 0));
    CHECK(Pmr171Flash_BlobGet(0, fx_got) == 1 && !memcmp(fx_got, op == 0 && newer ? fx_rn : fx_r0, 2048));
    CHECK(Pmr171Flash_BlobGet(1, fx_got) == 1 && !memcmp(fx_got, fx_r1, 2048));
}
/* a flash error at each step of the move (sticky: at every step from there on). The caller is
 * told; with one failed step the store reads as before and the half-filled page is erased; a
 * variable write and a key clear after it are taken (sticky: refused), and the next start keeps
 * what was taken: the review's case lost variable 7 and brought key 1 back */
static void move_error(int op, int sticky)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW];
    static uint16_t snapmodel[NB_OF_VAR];
    move_setup(op, op == 0 ? 40u : op == 1 ? 1u : 0u);
    if (fails) return;
    memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW); memcpy(snapmodel, model, sizeof model);
    long steps = 0;
    for (long at = 0; ; at++)
    {
        dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW); memcpy(model, snapmodel, sizeof model);
        CHECK(Flash_Init() == HAL_OK);
        err_at = at; err_sticky = sticky; err_fired = 0; err_steps = 0;
        const int rc = move_op(op);
        if (!err_fired)
        {
            err_at = -1;
            CHECK(rc == 0);
            move_check(op, true, true);
            break;
        }
        steps++;
        CHECK(rc != 0);                         /* the caller is told */
        const uint16_t vp = pmr171_valid_page();
        if (vp != NO_VALID_PAGE && !sticky)
        {
            move_check(op, false, true);
            CHECK(page_blank(vp == PAGE0 ? 1 : 0));
        }
        const bool wv = Flash_WriteVariable(7, 0xBEEF) == HAL_OK, wk = Pmr171Flash_KeyPut(1, NULL) == 0;
        err_at = -1;
        CHECK(vp == NO_VALID_PAGE || sticky || (wv && wk));
        CHECK((vp != NO_VALID_PAGE && !sticky) || (!wv && !wk));
        if (wv) model[7] = 0xBEEF;
        CHECK(Flash_Init() == HAL_OK);          /* the next start */
        uint8_t k[48];
        uint16_t v = 0;
        bool newer = op == 0 ? Pmr171Flash_BlobGet(0, fx_got) == 1 && !memcmp(fx_got, fx_rn, 2048)
                   : op == 1 ? Pmr171Flash_KeyGet(2, k) == 1 : Flash_ReadVariable(5, &v) == 0 && v == 0x5555;
        CHECK(vp == NO_VALID_PAGE ? newer : sticky || !newer);
        move_check(op, newer, !wk);
        put(9, 0x1234);                         /* still writable */
        read_all();
        if (fails) { printf("    op %d sticky %d: first failure at step %ld\n", op, sticky, at); return; }
        CHECK(at < 8000);
    }
    CHECK(steps > 2);
    CHECK(refused == 0);
}
static void case_move_error_blob(void) { move_error(0, 0); if (!fails) move_error(0, 1); }
static void case_move_error_key(void) { move_error(1, 0); if (!fails) move_error(1, 1); }
static void case_move_error_var(void) { move_error(2, 0); if (!fails) move_error(2, 1); }

/* power cut before or in each step: op 0 a blob record that moves the store, 1 a variable write
 * that moves it with blob records present, 2 a blob record inside the page. The next start reads
 * every variable, key and record whole, old or new, and takes writes (the review's harness) */
static void move_cut(int tornmode, int op)
{
    static uint8_t snap[WIN_SIZE], snapprog[NFW];
    static uint16_t snapmodel[NB_OF_VAR];
    uint8_t kgot[48];
    move_setup(op, op == 0 ? 40u : op == 1 ? 0u : 1000u);
    if (fails) return;
    memcpy(snap, flash, WIN_SIZE); memcpy(snapprog, programmed, NFW); memcpy(snapmodel, model, sizeof model);
    long steps = 0;
    for (long cutat = 0; ; cutat++)
    {
        dc_reset(); memcpy(flash, snap, WIN_SIZE); memcpy(programmed, snapprog, NFW); memcpy(model, snapmodel, sizeof model);
        CHECK(Flash_Init() == HAL_OK);
        long before = erases[10] + erases[11];
        budget = cutat; torn = tornmode;
        volatile bool lost = false;
        volatile int rc = 0;
        if (setjmp(cut) == 0) rc = op == 1 ? (int)Flash_WriteVariable(5, 0x5555) : Pmr171Flash_BlobPut(0, fx_rn);
        else lost = true;
        budget = -1;
        if (!lost)
        {
            CHECK(rc == 0);
            if (op == 1) model[5] = 0x5555;
            CHECK(erases[10] + erases[11] == before + (op == 2 ? 0 : 1));
            read_all();
            CHECK(Pmr171Flash_BlobGet(0, fx_got) == 1 && !memcmp(fx_got, op == 1 ? fx_r0 : fx_rn, 2048));
            CHECK(Pmr171Flash_BlobGet(1, fx_got) == 1 && !memcmp(fx_got, fx_r1, 2048));
            break;
        }
        steps++;
        CHECK(Flash_Init() == HAL_OK);
        uint16_t v = 0;
        CHECK(Flash_ReadVariable(5, &v) == 0 && (v == model[5] || v == 0x5555));
        model[5] = v;
        read_all();
        CHECK(Pmr171Flash_BlobGet(0, fx_got) == 1 && (!memcmp(fx_got, fx_r0, 2048) || (op != 1 && !memcmp(fx_got, fx_rn, 2048))));
        CHECK(Pmr171Flash_BlobGet(1, fx_got) == 1 && !memcmp(fx_got, fx_r1, 2048));
        CHECK(Pmr171Flash_KeyGet(1, kgot) == 1 && kgot[47] == 0x33);
        CHECK(Pmr171Flash_BlobPut(1, fx_r1b) == 0 && Pmr171Flash_BlobGet(1, fx_got) == 1 && !memcmp(fx_got, fx_r1b, 2048));
        put(5, 0x1111);
        read_all();
        if (fails) { printf("    op %d torn %d: first failure at cut %ld\n", op, tornmode, cutat); return; }
        CHECK(cutat < 8000);
    }
    CHECK(steps > (op == 2 ? 80 : 1000));
    CHECK(refused == 0);
}
static void case_move_cut_blob(void) { move_cut(0, 0); if (!fails) move_cut(1, 0); }
static void case_move_cut_var(void) { move_cut(0, 1); if (!fails) move_cut(1, 1); }
static void case_move_cut_inside(void) { move_cut(0, 2); if (!fails) move_cut(1, 2); }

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
static void fill_to(uint32_t slot)
{
    for (uint32_t n = 0; pmr171_next_free_slot((uint8_t)pmr171_valid_page()) < slot && n < 5000 && !fails; n++)
    {
        put((uint16_t)(700 + n % 300), (uint16_t)n);   /* ids above the save's, high ones too */
    }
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
    { "blob records: whole, newest, torn, kept through transfers", case_blobs },
    { "a full transfer of 1023 ids fits", case_full_transfer },
    { "power loss before each step of a transfer", case_power_loss_before },
    { "power loss in the middle of each step", case_power_loss_torn },
    { "a flash error at each step of a blob record's store move", case_move_error_blob },
    { "a flash error at each step of a key's store move", case_move_error_key },
    { "a flash error at each step of a variable's store move", case_move_error_var },
    { "power loss at each step of a blob record's store move", case_move_cut_blob },
    { "power loss at each step of a variable's store move, records present", case_move_cut_var },
    { "power loss at each step of a blob record inside the page", case_move_cut_inside },
    { "guard refuses sectors 0-9, 14, 15", case_guard },
    { "probe: a double ECC error on the read", case_probe_double_ecc },
    { "probe: a single ECC flag cleared and counted", case_probe_single_ecc },
    { "the one-pass table against a scan a look-up; a save's words and slot reads", case_table_vs_scan },
};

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
            alarm(cases[i].fn == case_power_loss_before || cases[i].fn == case_power_loss_torn || cases[i].fn == case_table_vs_scan ? 600
                  : cases[i].fn == case_move_cut_blob || cases[i].fn == case_move_cut_var || cases[i].fn == case_move_cut_inside
                    || cases[i].fn == case_move_error_blob || cases[i].fn == case_move_error_key || cases[i].fn == case_move_error_var ? 900 : 60);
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
