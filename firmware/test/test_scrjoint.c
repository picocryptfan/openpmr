/* SPDX-License-Identifier: GPL-3.0-or-later
 * The probe's screen hold (firmware/scrhold) and SCREEN_GET (firmware/devpeek/scrread) in one development image: the two
 * lines of ui_lcd_hy28.c where they meet, taken from it as they are (Makefile, SCRJ_SRC). A draw the hold drops leaves the
 * old picture on the panel, so a key page's rows stay refused after it; and nothing reads the panel while the probe has it. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pmr171_devpeek_glue.h"
#include "scrhold.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- what the lines use of the driver ---- */
#define PMR171_BOARD
typedef unsigned short ushort_t;
#define ushort ushort_t
static scrhold_t pmr171_scrhold;
static uint8_t pmr171_scrhold_on;
#define PMR171_PANEL_HELD() (pmr171_scrhold_on && scrhold_drop(&pmr171_scrhold))
static struct { uint32_t wx, wx1, cx, cy; bool on; } pmr171_band;
static uint16_t pmr171_dma_buf[2], pmr171_band_buf[2];
static struct { int State; } hspi2;
enum { HAL_SPI_STATE_READY = 1 };
static bool UiLcdHy28_SpiDisplayUsed(void) { return true; }
static unsigned opened;
static void UiLcdHy28_FinishWaitBulkWrite(void) { }
static void UiLcdHy28_SetActiveWindow(unsigned x0, unsigned x1, unsigned y0, unsigned y1) { (void)x0; (void)x1; (void)y0; (void)y1; opened++; }
static void UiLcdHy28_SetCursorA(unsigned x, unsigned y) { (void)x; (void)y; }
static void UiLcdHy28_WriteRAM_Prepare(void) { }
static int keys_up;
int Pmr171UiApps_KeysUp(void) { return keys_up; }

/* ---- the panel: which page's picture each row holds ---- */
static char row[DPK_SCR_H];
static unsigned reads, key_rows_read, read_while_held;
static uint32_t Pmr171Scr_Rd(unsigned reg) { (void)reg; return 0; }
static void Pmr171Scr_Wr(unsigned reg, uint32_t v) { (void)reg; (void)v; }
static int Pmr171Scr_Begin(unsigned x0, unsigned x1, unsigned y0, unsigned y1) { (void)x0; (void)x1; (void)y0; (void)y1; return 1; }
static void Pmr171Scr_Release(void) { }
static uint32_t Pmr171Scr_Ms(void) { return 0; }
static uint8_t panel_read(const dpk_scr_ops_t *o, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t *out)
{
    (void)o; (void)x; (void)w; (void)out;
    reads++;
    read_while_held += pmr171_scrhold_on && pmr171_scrhold.active;
    for (unsigned i = y; i < y + h; i++) key_rows_read += row[i] == 'K';
    return DPK_SCR_OK;
}
#define dpk_scr_read panel_read
#include SCRJ_SRC
#undef dpk_scr_read

/* a page's draw as the driver makes one: the window, then the pixels, which the hold drops */
static void draw(unsigned y, unsigned h, char page)
{
    UiLcdHy28_OpenBulkWrite(0, DPK_SCR_W, (ushort)y, (ushort)h);
    if (!PMR171_PANEL_HELD()) memset(&row[y], page, h);
}
static uint8_t px[1024];
static uint16_t n0, n1;
static uint8_t get(unsigned y, uint16_t *n) { return UiLcdHy28_Pmr171_ScreenRead(0, (uint16_t)y, 60, 8, px, n); }
static void hold(uint32_t seq, uint32_t ms, int keyed)
{
    if (!pmr171_scrhold_on) { memset(&pmr171_scrhold, 0, sizeof pmr171_scrhold); pmr171_scrhold_on = 1; }   /* HoldTick's first */
    pmr171_scrhold.hold = seq;
    (void)scrhold_tick(&pmr171_scrhold, ms, keyed, 0, 0, 0);
}

int main(void)
{
    hspi2.State = HAL_SPI_STATE_READY;

    /* before HoldTick's first run the hold's words are whatever the DTCM held: no hold */
    memset(&pmr171_scrhold, 0xA5, sizeof pmr171_scrhold);
    draw(0, DPK_SCR_H, 'M');
    CHECK(get(40, &n0) == DPK_SCR_OK && reads == 1 && n0 == 1);

    /* a key page, then the probe's hold, and the page closed while it lasts: the panel still shows the key page */
    keys_up = 1;
    draw(0, DPK_SCR_H, 'K');
    CHECK(get(40, &n0) == DPK_SCR_KEYS);
    hold(1, 1000, 0);
    keys_up = 0;
    draw(0, DPK_SCR_H, 'M');                       /* dropped */
    CHECK(row[40] == 'K');
    CHECK(get(40, &n0) == DPK_SCR_BUS);            /* and the bus is the probe's */
    hold(0, 1100, 0);
    CHECK(get(40, &n0) == DPK_SCR_KEYS);           /* the hold over, the main view not yet drawn again */
    draw(32, 8, 'M');                              /* one strip of it */
    CHECK(get(32, &n0) == DPK_SCR_OK && get(40, &n0) == DPK_SCR_KEYS);
    draw(0, DPK_SCR_H, 'M');
    CHECK(get(40, &n0) == DPK_SCR_OK);
    CHECK(key_rows_read == 0);

    /* held: no read reaches the panel, whatever is on it, until the hold's own end, by 0, by its 2 s or by a key-up */
    const unsigned r0 = reads;
    hold(2, 2000, 0);
    for (unsigned y = 0; y < DPK_SCR_H; y += 8) CHECK(get(y, &n0) == DPK_SCR_BUS);
    CHECK(reads == r0 && read_while_held == 0);
    hold(2, 2000 + SCRHOLD_MAX_MS, 0);
    CHECK(get(40, &n0) == DPK_SCR_OK);
    hold(3, 5000, 0);
    CHECK(get(40, &n0) == DPK_SCR_BUS);
    hold(3, 5100, 1);
    CHECK(get(40, &n0) == DPK_SCR_OK);
    hold(0, 5200, 0);

    /* a dropped draw changed nothing on the panel: the strip's count stays, so two halves of it still match */
    CHECK(get(40, &n0) == DPK_SCR_OK);
    hold(4, 6000, 0);
    draw(40, 8, 'M');
    hold(0, 6100, 0);
    CHECK(get(40, &n1) == DPK_SCR_OK && n1 == n0);
    draw(40, 8, 'M');
    CHECK(get(40, &n1) == DPK_SCR_OK && n1 == (uint16_t)(n0 + 1u));

    /* a key page opened and closed inside a hold never reached the panel: the rows stay readable */
    hold(5, 7000, 0);
    keys_up = 1;
    draw(0, DPK_SCR_H, 'K');
    keys_up = 0;
    hold(0, 7100, 0);
    CHECK(row[40] == 'M' && get(40, &n0) == DPK_SCR_OK);

    /* a band being drawn, or SPI2 at work: busy, and a draw into the band opens no window */
    const unsigned o0 = opened;
    pmr171_band.on = true;
    UiLcdHy28_OpenBulkWrite(0, 320, 40, 8);
    CHECK(opened == o0 && get(40, &n1) == DPK_SCR_BUS);
    pmr171_band.on = false;
    hspi2.State = 0;
    CHECK(get(40, &n1) == DPK_SCR_BUS);
    CHECK(key_rows_read == 0 && read_while_held == 0);

    if (fails) { printf("test_scrjoint: %d of %d failed\n", fails, checks); return 1; }
    printf("test_scrjoint: %d checks passed\n", checks);
    return 0;
}
