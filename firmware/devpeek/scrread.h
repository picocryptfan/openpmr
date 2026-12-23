/* SCREEN_GET (docs/protocol.md, 0xD5 and 0xD6; docs/screen-read-firmware.md): the panel's own pixels read back over
 * SPI2, in a development build only, as PEEK. Compiled into no other image: tools/check-pmr171-layout.sh check 8 fails
 * one that holds a dpk_* name. Portable C over the few register and pin accesses of dpk_scr_ops_t, host-tested against
 * a stand-in SPI2 and panel (test/test_scrread.c); ui_lcd_hy28.c gives the radio's. Main loop only, never an interrupt. */
#ifndef SCRREAD_H
#define SCRREAD_H

#include <stdint.h>   /* and no stdbool.h: the fork's own bool is another type (tools/check-boolorder.py) */

#define DPK_SCR_W      320u
#define DPK_SCR_H      240u
#define DPK_SCR_ROWS   8u          /* rows in one request at most */
#define DPK_SCR_HEAD   10u         /* the answer's x, y, w, h and draw count, before its pixels */

/* The panel's read clock: 64 MHz / 16 = 4 MHz, 250 ns a cycle. The ST7789VW datasheet V1.0 (the panel answers its
 * RDDID, 85 85 52) asks 150 ns at least for a serial read, page 44, table 6, TSCYCR; the next divider down, 8 MHz, is
 * 125 ns. A pixel is 24 clocks (the 18-bit read format) after 8 dummy clocks. */
#define DPK_SCR_KERNEL_HZ 64000000u
#define DPK_SCR_MBR       3u       /* CFG1's field: divide by 2 << 3 */
#define DPK_SCR_HZ        (DPK_SCR_KERNEL_HZ / (2u << DPK_SCR_MBR))
#define DPK_SCR_DUMMY     8u
#define DPK_SCR_WORDS(px) ((DPK_SCR_DUMMY + 24u * (px) + 31u) / 32u)   /* 32-bit frames for px pixels */
#define DPK_SCR_CAP_MS    7u       /* the frames, 3 ms at 507 pixels plus the interrupts, given up after this */
#define DPK_SCR_STOP_MS   1u       /* and a stuck run's own stop after this: under 10 ms in all */

/* ERROR 3's detail (the request itself), then ERROR 7's (not now) */
enum { DPK_SCR_OK = 0, DPK_SCR_OUTSIDE = 1, DPK_SCR_EMPTY = 2, DPK_SCR_TOO_BIG = 3 };
enum { DPK_SCR_TX = 1, DPK_SCR_TUNING = 2, DPK_SCR_UPDATE = 3, DPK_SCR_KEYS = 4, DPK_SCR_WAITING = 5, DPK_SCR_BUS = 6,
       DPK_SCR_STUCK = 7 };

/* The window asked for: DPK_SCR_OK, or why not. max: the answer's largest payload. */
uint8_t dpk_scr_check(unsigned x, unsigned y, unsigned w, unsigned h, unsigned max);

/* What the radio knows of its own draws: how often each strip of 8 rows was drawn on, and which rows still show a page
 * with a key or a passphrase. Told of every window opened on the panel. */
typedef struct { uint16_t strip[DPK_SCR_H / 8u]; uint8_t secret[DPK_SCR_H]; } dpk_scr_rows_t;
/* A window was opened for pixels. secret: a key page is up. A row stays secret until a full-width draw covers it. */
void dpk_scr_drawn(dpk_scr_rows_t *r, unsigned x, unsigned w, unsigned y, unsigned h, int secret);
int dpk_scr_secret(const dpk_scr_rows_t *r, unsigned y, unsigned h);
/* The draws on the strips rows y to y+h-1 lie in: the same number twice, and none was drawn on in between */
uint16_t dpk_scr_draws(const dpk_scr_rows_t *r, unsigned y, unsigned h);

typedef struct {
    uint32_t (*rd)(unsigned reg);                  /* SPI2's register at this offset */
    void (*wr)(unsigned reg, uint32_t v);
    /* the bus idle, the window set, RAMRD sent, data/command high, the select left low: 0 if SPI2 failed */
    int (*begin)(unsigned x0, unsigned x1, unsigned y0, unsigned y1);
    void (*release)(void);                         /* the select high: the panel lets go of the data line */
    uint32_t (*ms)(void);
} dpk_scr_ops_t;

/* A checked window's pixels, RGB565, low byte first, into out (2*w*h bytes). DPK_SCR_OK, DPK_SCR_BUS (SPI2 not off or
 * the command failed) or DPK_SCR_STUCK (the frames didn't come in time). SPI2 goes back as it was found, off. */
uint8_t dpk_scr_read(const dpk_scr_ops_t *o, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t *out);

#endif
