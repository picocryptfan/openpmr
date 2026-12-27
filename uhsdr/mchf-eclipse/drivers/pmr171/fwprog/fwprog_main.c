/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The writer program: start-up, the flash driver (fw_flash_hw_*), the module's UART, the IWDG,
   the screen's lines and the poll loop (docs/serial-update.md §1, §2). Nothing here calls flash. */
#include <string.h>
#include "fwprog_hw.h"
#include "fwprog.h"
#include "fwrescue.h"
#include "startcount.h"

/* ---- libc pieces the portable code needs (no newlib in the blob) ---- */
void *memcpy(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *a = d; const uint8_t *b = s;
    if (a < b) while (n--) *a++ = *b++;
    else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
void *memset(void *d, int c, size_t n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
int memcmp(const void *x, const void *y, size_t n)
{
    const uint8_t *a = x, *b = y;
    for (; n; n--, a++, b++) if (*a != *b) return *a - *b;
    return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }

/* ---- time and the watchdog ---- */
static uint32_t ms_acc, cyc_last, cyc_ms = 400000u;
uint32_t fp_now_ms(void)
{
    uint32_t d = DWT->CYCCNT - cyc_last, k = d / cyc_ms;
    ms_acc += k;
    cyc_last += k * cyc_ms;
    return ms_acc;
}
void fp_kick(void) { IWDG1->KR = 0xAAAAu; }
void fp_set_core_hz(uint32_t hz) { cyc_ms = hz / 1000u; }

/* ---- the Bluetooth module's UART (USART1, 115200, as the app left it), polled into a ring ---- */
#define BT USART1
#define BT_RING 2048u
static uint8_t bt_ring[BT_RING];
static uint16_t bt_w, bt_r;
static uint8_t bt_on;
static void bt_drain(void)
{
    if (!bt_on) return;
    while (BT->ISR & USART_ISR_RXNE) {
        uint8_t b = (uint8_t)BT->RDR;
        uint16_t n = (uint16_t)((bt_w + 1u) % BT_RING);
        if (n != bt_r) { bt_ring[bt_w] = b; bt_w = n; }
    }
    if (BT->ISR & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE))
        BT->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NCF | USART_ICR_PECF;
}
static void bt_init(void)
{
    BT->CR1 &= ~(USART_CR1_RXNEIE | USART_CR1_TXEIE | USART_CR1_TCIE | USART_CR1_IDLEIE | USART_CR1_PEIE);
    BT->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT | USART_CR3_EIE);
    BT->ICR = 0xFFFFFFFFu;
    bt_on = 1;
}
static void bt_send(const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        uint32_t t = fp_now_ms();
        while (!(BT->ISR & USART_ISR_TXE)) {
            fp_service();
            if (fp_now_ms() - t > 20u) return;      /* the module stopped taking bytes: drop the frame */
        }
        BT->TDR = p[i];
    }
}

void fp_service(void) { fp_kick(); bt_drain(); fpu_poll(); }
void fp_delay_ms(uint32_t ms) { uint32_t t = fp_now_ms(); while (fp_now_ms() - t < ms) fp_service(); }

/* ---- the flash driver: the only code that touches the flash registers. One sector at a time,
   SER and SNB cleared after each; KEYR1 and KEYR2 only, never OPTKEYR. ---- */
#define FL_BASE   0x52002000u
#define FL_KEYR(b) (*(volatile uint32_t *)(FL_BASE + 0x004u + (b) * 0x100u))
#define FL_CR(b)   (*(volatile uint32_t *)(FL_BASE + 0x00Cu + (b) * 0x100u))
#define FL_SR(b)   (*(volatile uint32_t *)(FL_BASE + 0x010u + (b) * 0x100u))
#define FL_CCR(b)  (*(volatile uint32_t *)(FL_BASE + 0x014u + (b) * 0x100u))
#define FL_OPTCR   (*(volatile uint32_t *)(FL_BASE + 0x018u))
#define OPTCR_SWAP_BANK 0x80000000u   /* the banks swapped: sector numbers no longer name these addresses (Flash_Erase refuses too) */
#define CR_LOCK 0x1u
#define CR_PG 0x2u
#define CR_SER 0x4u
#define CR_PSIZE32 0x20u
#define CR_PSIZE 0x30u
#define CR_START 0x80u
#define CR_SNB 0x700u
#define SR_BUSY 0x7u                 /* BSY, WBNE, QW */
#define SR_ERR 0x006E0000u           /* WRPERR, PGSERR, STRBERR, INCERR, OPERR */
#define SR_DBECC 0x04000000u
#define CCR_ALL 0x0FEF0000u

int fw_flash_hw_wait(uint32_t bank, uint32_t limit_ms)
{
    uint32_t t = fp_now_ms(), e;
    while (FL_SR(bank) & SR_BUSY) {
        fp_service();                /* the erase runs on: the watchdog, the UART and USB's control go on */
        if (fp_now_ms() - t > limit_ms) return -1;
    }
    e = FL_SR(bank) & SR_ERR;
    FL_CCR(bank) = CCR_ALL;
    return e ? -1 : 0;
}

static int fw_flash_hw_unlock(uint32_t bank)
{
    if (FL_CR(bank) & CR_LOCK) { FL_KEYR(bank) = 0x45670123u; FL_KEYR(bank) = 0xCDEF89ABu; }
    return (FL_CR(bank) & CR_LOCK) ? -1 : 0;
}

static int fw_flash_hw_erase(void *ctx, uint32_t sector)
{
    uint32_t bank = sector >= 8u, r;
    if (!fw_hw_sector_ok((const fw_t *)ctx, sector)) return -1;   /* never 0 or 12-15; 1-11, or stock mode's reach */
    if (FL_OPTCR & OPTCR_SWAP_BANK) return -1;
    if (fw_flash_hw_wait(bank, 100u) || fw_flash_hw_unlock(bank)) return -1;
    FL_CCR(bank) = CCR_ALL;
    FL_CR(bank) = (FL_CR(bank) & ~(CR_SNB | CR_PSIZE | CR_PG)) | CR_PSIZE32 | CR_SER | ((sector & 7u) << 8);
    FL_CR(bank) |= CR_START;
    __DSB();
    r = (uint32_t)fw_flash_hw_wait(bank, 10000u);
    FL_CR(bank) &= ~(CR_SER | CR_SNB);
    FL_CR(bank) |= CR_LOCK;
    return r ? -1 : 0;
}

static int fw_flash_hw_program(void *ctx, uint32_t addr, const uint8_t *word)
{
    uint32_t bank = addr >= 0x08100000u, w[8], r;
    volatile uint32_t *dst = (volatile uint32_t *)addr;
    if (!fw_hw_range_ok((const fw_t *)ctx, addr, FW_WORD) || (addr & 31u) || (FL_OPTCR & OPTCR_SWAP_BANK)) return -1;
    memcpy(w, word, sizeof w);
    if (fw_flash_hw_wait(bank, 100u) || fw_flash_hw_unlock(bank)) return -1;
    FL_CCR(bank) = CCR_ALL;
    FL_CR(bank) = (FL_CR(bank) & ~(CR_SNB | CR_PSIZE | CR_SER)) | CR_PSIZE32 | CR_PG;
    for (int i = 0; i < 8; i++) dst[i] = w[i];
    __ISB();
    __DSB();
    r = (uint32_t)fw_flash_hw_wait(bank, 100u);
    FL_CR(bank) &= ~CR_PG;
    FL_CR(bank) |= CR_LOCK;
    return r ? -1 : 0;
}

static int fw_flash_hw_read(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len)
{
    uint32_t bank = addr >= 0x08100000u, bad;
    (void)ctx;
    /* a word with two bad bits sets the flag and answers the load with a bus error (RM0433 4.7.7): with FAULTMASK and
       BFHFNMIGN set the load carries on, so it is a read that failed, tried again and reported, never a fault */
    FL_CCR(bank) = SR_DBECC;
    SCB->CFSR = SCB_CFSR_BUSFAULTSR_Msk;
    __disable_fault_irq();
    SCB->CCR |= SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    memcpy(dst, (const void *)addr, len);
    __DSB();
    SCB->CCR &= ~SCB_CCR_BFHFNMIGN_Msk;
    __DSB();
    __ISB();
    bad = (FL_SR(bank) & SR_DBECC) | (SCB->CFSR & SCB_CFSR_BUSFAULTSR_Msk);
    FL_CCR(bank) = SR_DBECC;
    SCB->CFSR = SCB_CFSR_BUSFAULTSR_Msk;
    __enable_fault_irq();
    return bad ? 1 : 0;
}

/* ---- the dispatch, the screen, the end ---- */
static fwp_t P;
static uint8_t shown_state = 0xFF;
static uint32_t shown_next = 0xFFFFFFFFu, shown_ms;

static uint32_t op_now(void *ctx) { (void)ctx; return fp_now_ms(); }
static void op_kick(void *ctx) { (void)ctx; fp_kick(); }
static void op_changed(void *ctx) { (void)ctx; fwp_push_state(&P); }
static uint16_t supply_cb(void *ctx) { (void)ctx; return fpr_supply_mv(); }
static void send_cb(void *ctx, uint8_t link, const uint8_t *p, size_t n)
{
    (void)ctx;
    if (link == FW_LINK_USB) (void)fpu_send(p, n);
    else bt_send(p, n);
}

static char *put_u(char *o, uint32_t v)
{
    char t[10]; int n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *o++ = t[--n];
    *o = 0;
    return o;
}
static char *put_s(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }

/* ---- boot-rescue: opened by the start-up code, no update to begin ---- */
static uint8_t rescue;           /* this run is a rescue */
static uint8_t rescue_page;      /* its screen shows: no update has begun */
static uint32_t rescue_pc, supply_ms, shown_left;
static uint8_t openings;         /* rescues in a row: how long this one waits */
static uint32_t hb[FW_HANDOFF_HB];   /* the app's heartbeat and fault record, under the block */

static void starts_store(uint32_t v)
{
    volatile uint32_t *w = (volatile uint32_t *)SC_ADDR;
    w[0] = SC_MAGIC;
    w[1] = v;
    w[2] = ~v;
}
/* before the app starts again: its record back, for the next start's report */
static void hb_back(void)
{
    for (unsigned i = 0; i < FW_HANDOFF_HB; i++) ((volatile uint32_t *)FW_HANDOFF_ADDR)[i] = hb[i];
    __DSB();
}
/* one normal start: SC_RETRY, a client asked; SC_AUTO, nobody there, so that start holds TX */
static void rescue_leave(uint32_t how)
{
    const uint32_t t = fp_now_ms();
    fpl_line(4, "STARTING", 0xFFFFu);
    while (fp_now_ms() - t < 1000u && !(fpu_idle() && (BT->ISR & USART_ISR_TC))) fp_service();
    starts_store((uint32_t)openings << 8 | how);
    hb_back();
    NVIC_SystemReset();
}

static void show_rescue(uint8_t state)
{
    char line[FWR_COLS + 1u];
    if (state == FW_S_IDLE) {
        if (rescue_page) return;
        rescue_page = 1;
        shown_left = 0xFFFFFFFFu;
        for (unsigned r = 0; r < FWR_ROWS; r++)
            fpl_line((int)r, fwr_row(r, rescue_pc, fpr_tx_off(), line), r == 0 ? 0x07FFu : r == 1 ? 0xFFE0u
                     : r == FWR_ROWS - 1u && !fpr_tx_off() ? 0xF800u : 0xFFFFu);
        fpr_light();
    } else if (rescue_page) {                     /* an update began: its own screen from here */
        rescue_page = 0;
        shown_state = 0xFF;
        for (unsigned r = 1; r < FWR_ROWS; r++) fpl_line((int)r, "", 0xFFFFu);
        fpl_line(0, "OPENPMR UPDATE", 0x07FFu);
        fpl_line(5, "DO NOT REMOVE THE BATTERY", 0xFFE0u);
    }
}

/* each pass while nothing has begun: the power key, a client's RESTART, the count to a normal start by itself, and
   the supply for BEGIN's floor once a second */
static void rescue_tick(void)
{
    char line[FWR_COLS + 1u];
    if (!fwr_may_switch_off(P.fw.state)) return;
    if (fpr_off_asked()) { hb_back(); fpr_off(); }
    if (P.restart) rescue_leave(SC_RETRY);
    const uint32_t left = fwr_left_s(openings, fp_now_ms() - P.offered_ms);
    if (left == 0) rescue_leave(SC_AUTO);
    if (left != shown_left) { shown_left = left; fpl_line(4, fwr_count(left, line), 0xFFFFu); }
    if (fp_now_ms() - supply_ms >= 1000u) { supply_ms = fp_now_ms(); P.battery_mv = fpr_supply_mv(); }
}

static void show(void)
{
    fw_status_t st;
    char line[32], *o = line;
    uint32_t now = fp_now_ms();
    fw_status(&P.fw, &st);
    if (rescue) { show_rescue(st.state); if (rescue_page) return; }
    if (st.state == shown_state && (st.next == shown_next || now - shown_ms < 250u)) return;
    shown_ms = now;
    shown_next = st.next;
    switch (st.state) {
    case FW_S_ERASING: o = put_s(o, "ERASING "); o = put_u(o, st.erased); o = put_s(o, "/"); put_u(o, st.to_erase); break;
    case FW_S_RECEIVING: o = put_s(o, "WRITING "); o = put_u(o, st.size ? (uint32_t)((uint64_t)st.next * 100u / st.size) : 0); put_s(o, "%"); break;
    case FW_S_CHECKING: put_s(o, "CHECKING"); break;
    case FW_S_VECTORS: put_s(o, "FINISHING"); break;
    case FW_S_DONE: put_s(o, "DONE. RESTARTING"); break;
    case FW_S_FAILED:
        o = put_s(o, "FAILED: ");
        if (st.reason == FW_R_FLASH) { o = put_s(o, "FLASH SECTOR "); put_u(o, st.flash_sector); }
        else if (st.reason == FW_R_SHA) put_s(o, "IMAGE CHECK");
        else put_u(o, st.reason);
        break;
    case FW_S_WAITING: put_s(o, "WAITING FOR THE APP"); break;
    case FW_S_REFUSED: o = put_s(o, "REFUSED: "); put_u(o, st.reason); break;
    default: put_s(o, "READY"); break;
    }
    fpl_line(3, line, st.state == FW_S_FAILED ? 0xF800u : 0xFFFFu);
    if (st.state != shown_state) {                /* what to do about it */
        const char *a = fwp_hint(st.state, 0);
        fpl_line(5, a ? a : "DO NOT REMOVE THE BATTERY", 0xFFE0u);
        fpl_line(6, fwp_hint(st.state, 1), 0xFFE0u);
    }
    if (st.state != shown_state && st.state == FW_S_ERASING) fpl_bar(st.erased, st.to_erase ? st.to_erase : 1u);
    else if (st.state == FW_S_ERASING) fpl_bar(st.erased, st.to_erase ? st.to_erase : 1u);
    else if (st.state == FW_S_RECEIVING) fpl_bar(st.next, st.size ? st.size : 1u);
    else if (st.state >= FW_S_CHECKING && st.state <= FW_S_DONE) fpl_bar(1, 1);
    shown_state = st.state;
}

static void finish(void)
{
    uint32_t t = fp_now_ms();
    show();
    while (fp_now_ms() - t < 1000u && !(fpu_idle() && (!bt_on || (BT->ISR & USART_ISR_TC)))) fp_service();
    *(volatile uint32_t *)SC_ADDR = 0;           /* the new image starts with no faults and no failed starts to its name */
    *(volatile uint32_t *)SC_FAULT_ADDR = 0;
    *(volatile uint32_t *)0x38000000u = 0x55u;   /* the stock bootloader's "rebooted" mark: its own check runs */
    __DSB();
    NVIC_SystemReset();
}

static void stop(const char *why)
{
    fpl_line(3, why, 0xF800u);
    if (rescue && fwr_may_switch_off(P.fw.state)) {   /* nothing written: the watchdog restarts the radio, about 32 s */
        fpl_line(5, "RESTARTS BY ITSELF", 0xFFE0u);
        starts_store((uint32_t)openings << 8 | SC_AUTO);
        for (;;) {}
    }
    fpl_line(5, "DO NOT REMOVE THE BATTERY", 0xFFE0u);
    for (;;) fp_kick();
}

void fp_fault(void)
{
    char line[32], *o = put_s(line, "WRITER FAULT ");
    put_u(o, SCB->CFSR);
    stop(line);
}

static uint8_t buf[256];

int main(void)
{
    const fw_handoff_t *h = (const fw_handoff_t *)FW_HANDOFF_ADDR;
    fw_ops_t ops = { 0 };
    fw_config_t cfg;
    uint32_t resets;

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->LAR = 0xC5ACCE55u;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    const int bad = h->magic != FW_HANDOFF_MAGIC || h->version != FW_HANDOFF_VERSION || h->size != sizeof *h ||
                    h->crc != fw_crc32(0, h, offsetof(fw_handoff_t, crc));
    if (!bad && h->rescue) {
        rescue = 1;
        rescue_pc = h->fault_pc;
        openings = h->openings;
        for (unsigned i = 0; i < FW_HANDOFF_HB; i++) hb[i] = h->hb[i];
        fpr_start(h);
    } else if (!bad) {
        fpr_update_pins(h);                          /* an update: the app left them so; held here again */
    }
    fpl_init();
    if (!rescue) {
        fpl_line(0, "OPENPMR UPDATE", 0x07FFu);
        fpl_line(5, "DO NOT REMOVE THE BATTERY", 0xFFE0u);
        if (bad) stop("HANDOFF BAD: RESTART");
        if (h->core_hz >= 1000000u) cyc_ms = h->core_hz / 1000u;
    }
    bt_init();
    fpu_init(h);
    resets = fpu_resets();

    ops.erase = fw_flash_hw_erase;
    ops.program = fw_flash_hw_program;
    ops.read = fw_flash_hw_read;
    ops.now_ms = op_now;
    ops.kick = op_kick;
    ops.changed = op_changed;
    ops.ctx = &P.fw;           /* the flash driver's check follows the core's mode */
    fw_config_default(&cfg, h->model, h->variant);
    cfg.floor_mv = h->floor_mv;
    cfg.takeover_links = h->takeover_links;
    cfg.store_in_use = !rescue && h->store_in_use;   /* not known, or a rescue: no image over an old settings page */
    fwp_init(&P, &ops, &cfg, rescue ? fpr_supply_mv() : h->battery_mv, send_cb, NULL);
    P.rescue = rescue;
    P.offered_ms = fp_now_ms();
    P.rescue_wait_ms = rescue ? fwr_left_s(openings, 0) * 1000u : 0u;
    if (!rescue) {
        fpr_update_adc();
        P.supply = supply_cb;   /* a rescue reads it once a second itself (rescue_tick) */
        (void)fwp_start_handoff(&P, h);
    }

    for (;;) {
        size_t n;
        fp_service();
        if (fpu_resets() != resets) { resets = fpu_resets(); fwp_link_lost(&P, FW_LINK_USB); }
        while ((n = fpu_read(buf, sizeof buf)) > 0) fwp_rx(&P, FW_LINK_USB, buf, n, fp_now_ms());
        for (n = 0; bt_r != bt_w && n < sizeof buf; n++) { buf[n] = bt_ring[bt_r]; bt_r = (uint16_t)((bt_r + 1u) % BT_RING); }
        if (n) fwp_rx(&P, FW_LINK_BT, buf, n, fp_now_ms());
        fw_poll(&P.fw);
        if (rescue) rescue_tick();
        show();
        if (fwp_done(&P)) finish();
    }
}

/* ---- start-up: the vectors in ITCM at 0, .data from ITCM to DTCM ---- */
extern uint32_t _sidata[], _sdata[], _edata[], _sbss[], _ebss[], _estack[];
void fp_reset(void)
{
    uint32_t *s = _sidata, *d = _sdata;
    while (d < _edata) *d++ = *s++;
    for (d = _sbss; d < _ebss;) *d++ = 0;
    main();
    for (;;) fp_kick();
}
__attribute__((section(".isr_vector"), used))
void (*const fp_vectors[16])(void) = {
    (void (*)(void))_estack, fp_reset, fp_fault, fp_fault, fp_fault, fp_fault, fp_fault, 0, 0, 0, 0,
    fp_fault, fp_fault, 0, fp_fault, fp_fault,
};
