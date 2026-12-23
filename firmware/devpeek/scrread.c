/* SCREEN_GET's read of the panel, development builds only: see scrread.h. */
#include "scrread.h"
#include <string.h>

/* SPI2 (RM0433, the SPI registers), as tools/swd/screen.py's read has them */
enum { R_CR1 = 0x00, R_CR2 = 0x04, R_CFG1 = 0x08, R_CFG2 = 0x0C, R_IER = 0x10, R_SR = 0x14, R_IFCR = 0x18, R_RXDR = 0x30 };
#define CR1_SPE     (1u << 0)
#define CR1_MASRX   (1u << 8)
#define CR1_CSTART  (1u << 9)
#define CR1_CSUSP   (1u << 10)
#define CR1_SSI     (1u << 12)
#define SR_RXP      (1u << 0)
#define SR_EOT      (1u << 3)
#define SR_OVR      (1u << 6)
#define SR_SUSP     (1u << 11)
#define SR_LEFT     (3u << 13 | 1u << 15)          /* RXPLVL, RXWNE: bytes still in the receive FIFO */
#define SR_FLAGS    0xFF8u                         /* EOT to SUSP: what IFCR clears */
#define CFG2_HALF   (3u << 17)
#define CFG2_MASTER (1u << 22)
/* AFCNTR, SSM, and the clock's idle level and phase: SCK must not move while the panel is selected */
#define CFG2_KEEP   (1u << 31 | 1u << 26 | 1u << 25 | 1u << 24)
#define CFG1_READ   (31u | DPK_SCR_MBR << 28)      /* 32-bit frames, one a packet, no DMA, no CRC */

uint8_t dpk_scr_check(unsigned x, unsigned y, unsigned w, unsigned h, unsigned max)
{
    if (!w || !h) return DPK_SCR_EMPTY;
    if (x >= DPK_SCR_W || w > DPK_SCR_W - x || y >= DPK_SCR_H || h > DPK_SCR_H - y) return DPK_SCR_OUTSIDE;
    if (h > DPK_SCR_ROWS || DPK_SCR_HEAD + 2u * w * h > max) return DPK_SCR_TOO_BIG;
    return DPK_SCR_OK;
}

void dpk_scr_drawn(dpk_scr_rows_t *r, unsigned x, unsigned w, unsigned y, unsigned h, bool secret)
{
    if (y >= DPK_SCR_H || !h) return;
    const unsigned end = h > DPK_SCR_H - y ? DPK_SCR_H : y + h;
    for (unsigned s = y / 8u; s <= (end - 1u) / 8u; s++) r->strip[s]++;
    if (secret) memset(&r->secret[y], 1, end - y);
    else if (x == 0u && w >= DPK_SCR_W) memset(&r->secret[y], 0, end - y);
}

bool dpk_scr_secret(const dpk_scr_rows_t *r, unsigned y, unsigned h)
{
    for (unsigned i = y; i < y + h && i < DPK_SCR_H; i++)
        if (r->secret[i]) return true;
    return false;
}

uint16_t dpk_scr_draws(const dpk_scr_rows_t *r, unsigned y, unsigned h)
{
    uint16_t n = 0;
    for (unsigned s = y / 8u; h && s <= (y + h - 1u) / 8u && s < DPK_SCR_H / 8u; s++) n = (uint16_t)(n + r->strip[s]);
    return n;
}

/* n frames into out. MASRX stops the clock while the FIFO is full, so an interrupt can't overrun it; the run then stays
 * suspended until SUSP is cleared and CSTART set again (seen on the radio, 15 Dec 2026: tools/swd/screen.py). */
static bool frames(const dpk_scr_ops_t *o, uint32_t cr1, unsigned px, uint8_t *out)
{
    const uint32_t n = DPK_SCR_WORDS(px), t0 = o->ms();
    uint32_t got = 0, c = 0, rgb = 0;
    const uint32_t end = DPK_SCR_DUMMY / 8u + 3u * px;     /* the bytes that count; a last frame may hold more */
    for (;;) {
        const uint32_t s = o->rd(R_SR);
        if (s & SR_OVR) return false;
        if (got < n && (s & SR_RXP)) {
            const uint32_t v = o->rd(R_RXDR);
            got++;
            for (int sh = 24; sh >= 0; sh -= 8, c++) {
                if (c < DPK_SCR_DUMMY / 8u || c >= end) continue;
                rgb = rgb << 8 | (v >> sh & 0xFFu);
                if ((c - DPK_SCR_DUMMY / 8u) % 3u != 2u) continue;
                const uint16_t p = (uint16_t)((rgb >> 8 & 0xF800u) | (rgb >> 5 & 0x07E0u) | (rgb >> 3 & 0x001Fu));
                *out++ = (uint8_t)p;
                *out++ = (uint8_t)(p >> 8);
            }
            continue;
        }
        if (got == n && (s & SR_EOT)) return true;
        if (o->ms() - t0 > DPK_SCR_CAP_MS) return false;
        if (s & SR_SUSP) {
            o->wr(R_IFCR, SR_SUSP);
            o->wr(R_CR1, cr1 | CR1_CSTART);
        }
    }
}

uint8_t dpk_scr_read(const dpk_scr_ops_t *o, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t *out)
{
    if (!o->begin(x, x + w - 1u, y, y + h - 1u)) { o->release(); return DPK_SCR_BUS; }
    const uint32_t cr1 = o->rd(R_CR1), cr2 = o->rd(R_CR2), cfg1 = o->rd(R_CFG1), cfg2 = o->rd(R_CFG2), ier = o->rd(R_IER);
    if (cr1 & CR1_SPE) { o->release(); return DPK_SCR_BUS; }   /* not off, as every transfer leaves it: not ours to touch */
    const uint32_t off = cr1 & CR1_SSI, on = off | CR1_MASRX | CR1_SPE;   /* HDDIR 0: receive */
    o->wr(R_CR1, off);
    o->wr(R_IER, 0);
    o->wr(R_CFG1, CFG1_READ);
    o->wr(R_CFG2, (cfg2 & CFG2_KEEP) | CFG2_HALF | CFG2_MASTER);
    o->wr(R_CR2, DPK_SCR_WORDS(w * h));
    o->wr(R_IFCR, SR_FLAGS);
    o->wr(R_CR1, on);
    o->wr(R_CR1, on | CR1_CSTART);
    const bool ok = frames(o, on, w * h, out);
    if (!ok) {                                             /* stop the clock before SPI2 goes off */
        const uint32_t t0 = o->ms();
        o->wr(R_CR1, on | CR1_CSUSP);
        while (!(o->rd(R_SR) & (SR_SUSP | SR_EOT)) && o->ms() - t0 < DPK_SCR_STOP_MS) { }
    }
    for (unsigned i = 0; i < 8u && (o->rd(R_SR) & (SR_RXP | SR_LEFT)); i++) (void)o->rd(R_RXDR);
    o->wr(R_CR1, off);
    o->release();                                          /* before our end drives the data line again */
    o->wr(R_CFG1, cfg1);
    o->wr(R_CFG2, cfg2);
    o->wr(R_CR2, cr2);
    o->wr(R_IER, ier);
    o->wr(R_IFCR, SR_FLAGS);
    o->wr(R_CR1, cr1 & ~CR1_CSTART);
    return ok ? DPK_SCR_OK : DPK_SCR_STUCK;
}
