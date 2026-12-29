/* PEEK's rules, development builds only: see devpeek.h. */
#include "devpeek.h"
#include <string.h>
#include "bank2.h"   /* BANK2_CODE: called from the main loop only, never on the store's path */

/* tools/swd/run.py RAM_SPANS: DTCM, AXI RAM, SRAM1-3, SRAM4. AXI RAM ends at dpk_rules_t's ram_end. */
static const dpk_span_t dpk_ram[] = {
    { 0x20000000u, 0x20020000u }, { 0x24000000u, 0x24080000u }, { 0x30000000u, 0x30048000u }, { 0x38000000u, 0x38010000u },
    { 0, 0 } };
#define DPK_AXI_LO 0x24000000u

/* Registers in RM0433 rev 9 (the page is the PDF's) whose descriptions name no bit that a read clears or changes.
 * Left out on purpose: SAI xDR and SPI RXDR (a read takes a sample), timers' CCRx (a read clears a capture flag), ADC DR
 * (clears EOC), SysTick CTRL (clears COUNTFLAG), USB, UART and I2C (FIFOs and data registers). */
const dpk_span_t dpk_regs[] = {
    { 0x58020000u, 0x58020028u }, { 0x58020400u, 0x58020428u }, { 0x58020800u, 0x58020828u },   /* GPIOA-GPIOK, MODER to AFRH: */
    { 0x58020C00u, 0x58020C28u }, { 0x58021000u, 0x58021028u }, { 0x58021400u, 0x58021428u },   /* register map p. 547-548 */
    { 0x58021800u, 0x58021828u }, { 0x58021C00u, 0x58021C28u }, { 0x58022000u, 0x58022028u },
    { 0x58022400u, 0x58022428u }, { 0x58022800u, 0x58022828u },
    { 0x58024400u, 0x580244F8u },                                 /* RCC, CR to APB4ENR: p. 496-505 */
    { 0x40003800u, 0x40003818u }, { 0x40003850u, 0x40003854u },   /* SPI2, CR1 to SR, and I2SCFGR: p. 2233-2234 */
    { 0x40007400u, 0x40007408u }, { 0x4000742Cu, 0x40007440u },   /* DAC1, CR and SWTRIGR, DOR1 to MCR: p. 1081-1082 */
    { 0x40015800u, 0x4001581Cu }, { 0x40015824u, 0x4001583Cu },   /* SAI1 and SAI2, GCR to ASR and BCR1 to BSR: p. 2300-2301 */
    { 0x40015C00u, 0x40015C1Cu }, { 0x40015C24u, 0x40015C3Cu },
    { 0xE000ED00u, 0xE000ED04u }, { 0x5C001000u, 0x5C001004u },   /* which chip: the core's CPUID and DBGMCU_IDC, p. 3195 */
    { 0x5200201Cu, 0x52002020u },                                 /* FLASH_OPTSR_CUR, read only: p. 212. run.py asks these three before every row */
    { 0, 0 } };

static int dpk_in(const dpk_span_t *s, uint32_t ram_end, uint32_t at, uint32_t n)
{
    for (; s->hi; s++) {
        const uint32_t hi = s->lo == DPK_AXI_LO && ram_end < s->hi ? ram_end : s->hi;
        if (at >= s->lo && at < hi && n <= hi - at) return 1;
    }
    return 0;
}

BANK2_CODE int dpk_check(const dpk_rules_t *r, uint32_t at, uint32_t n)
{
    if (!n) return DPK_EMPTY;
    const uint64_t end = (uint64_t)at + n;
    for (const dpk_no_t *const *t = r->no; *t; t++)
        for (const dpk_no_t *p = *t; p->n; p++) {
            const uint32_t a = (uint32_t)(uintptr_t)p->at;
            if (at < (uint64_t)a + p->n && a < end) return DPK_SECRET;
        }
    if (dpk_in(dpk_ram, r->ram_end, at, n)) return DPK_OK;
    if (dpk_in(dpk_regs, 0xFFFFFFFFu, at, n)) return (at | n) & 3u ? DPK_WORDS : DPK_OK;
    return DPK_NOT_LISTED;
}

static uint32_t dpk_at(const uint8_t *q) { return q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24; }
static uint32_t dpk_n(const uint8_t *q) { return q[4] | (uint32_t)q[5] << 8; }

BANK2_CODE uint8_t dpk_answer(const dpk_rules_t *r, dpk_read_fn read, const uint8_t *req, uint16_t len,
                              uint8_t *out, uint16_t max, uint16_t *n)
{
    uint32_t o = 0;
    for (unsigned i = 0; i * 6u < len; i++) {        /* every span judged before the first is read */
        const int why = dpk_check(r, dpk_at(req + i * 6u), dpk_n(req + i * 6u));
        if (why) return DPK_WHY(why, i);
        o += 6u + dpk_n(req + i * 6u);
        if (o > max) return DPK_WHY(DPK_TOO_LONG, i);
    }
    o = 0;
    for (unsigned i = 0; i * 6u < len; i++) {
        const uint32_t at = dpk_at(req + i * 6u), end = at + dpk_n(req + i * 6u);
        memcpy(out + o, req + i * 6u, 6); o += 6u;
        for (uint32_t a = at & ~3u; a < end; a += DPK_PIECE * 4u) {
            uint32_t w[DPK_PIECE], left = (end - a + 3u) / 4u;
            if (left > DPK_PIECE) left = DPK_PIECE;
            if (!read(a, w, left)) return DPK_WHY(DPK_UNREADABLE, i);
            const uint32_t from = a < at ? at - a : 0u;
            uint32_t to = left * 4u;
            if (a + to > end) to = end - a;
            memcpy(out + o, (const uint8_t *)w + from, to - from); o += to - from;
        }
    }
    *n = (uint16_t)o;
    return 0;
}
