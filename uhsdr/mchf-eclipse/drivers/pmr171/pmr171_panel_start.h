/* SPDX-License-Identifier: GPL-3.0-or-later
 * The ST7789V's start-up table: ui_lcd_st7789.c sends it, and the update writer when the start-up code
 * opened it (fwprog/fwprog_rescue.c). The order and values: ui_lcd_st7789.c's head. */
#ifndef PMR171_PANEL_START_H
#define PMR171_PANEL_START_H
#include <stdint.h>

#define ST7789_DELAY 0xFF   /* table entry: wait <n> ms */
#define ST7789_END   0x00

/* { command, number of data bytes, data... }, or { ST7789_DELAY, ms } */
static const uint8_t pmr171_panel_start[] =
{
    0x11, 0, ST7789_DELAY, 120,                 /* sleep out */
    0x36, 1, 0x60,                              /* MADCTL: row/column exchange, column order: landscape */
    0x3A, 1, 0x05,                              /* COLMOD: 16-bit RGB565 */
    0xB2, 5, 0x08, 0x08, 0x00, 0x22, 0x22,      /* porch */
    0xB7, 1, 0x70,                              /* gate control */
    0xBB, 1, 0x3E,                              /* VCOM */
    0xC0, 1, 0x2C,                              /* LCM control */
    0xC2, 1, 0x01,                              /* VDV/VRH enable */
    0xC3, 1, 0x0D,                              /* VRH */
    0xC4, 1, 0x20,                              /* VDV */
    0xC6, 1, 0x0F,                              /* frame rate: 60 Hz */
    0xD0, 2, 0xA4, 0xA1,                        /* power control */
    0xE0, 14, 0xF0, 0x03, 0x05, 0x08, 0x08, 0x05, 0x1F, 0x44, 0x2F, 0x14, 0x0B, 0x0A, 0x06, 0x0D,
    0xE1, 13, 0xF0, 0x03, 0x06, 0x05, 0x04, 0x12, 0x1F, 0x53, 0x2F, 0x27, 0x0A, 0x0A, 0x05,
    0x21, 0,                                    /* inversion on */
    0x2A, 4, 0x00, 0x00, 0x00, 0xEF,            /* columns 0-239 */
    0x2B, 4, 0x00, 0x00, 0x01, 0x3F,            /* rows 0-319 */
    0x29, 0,                                    /* display on */
    ST7789_END
};

#endif
