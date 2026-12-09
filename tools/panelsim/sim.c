/*  panelsim: runs the fork's LCD code on the host and records what reaches the
 *  panel: every SPI2 byte with the data/command, select and other-select levels,
 *  select rises, delays and the backlight.  check.py decodes the record.
 *
 *  sim <boot|test> <stream file> <manifest file>
 *    boot: the boot test's screen (pmr171_boot_screen.c) through a bus like the
 *          boot test's own (data/command, select, bytes, select high)
 *    test: UHSDR's LCD layer (UiLcdHy28_Init picks the ST7789V) drawing each font,
 *          rectangles, lines, a point and a spectrum-style bulk block
 *  The manifest lists each drawn box and what it must hold.
 *
 *  Licence: GNU GPLv3
 */
#include <stdio.h>
#include <stdlib.h>
#include "uhsdr_board.h"
#include "spi.h"
#include "fmc.h"
#include "ui_lcd_hy28.h"
#include "ui_lcd_hy28_fonts.h"
#include "ui_lcd_st7789.h"
#include "pmr171_boot_pins.h"
#include "pmr171_power_glue.h"

volatile pmr171_diag_t pmr171_diag; /* the fork's counters (rx-screen) land here */
RCC_TypeDef sim_rcc;
#include "pmr171_boot_screen.h"
#include "pmr171_font.h"


/* ---- the recorder ---- */
enum { REC_BYTE = 0x10, REC_CS_RISE = 0x30, REC_DELAY = 0x40, REC_BACKLIGHT = 0x50 };
enum { F_DC = 1, F_CS_HIGH = 2, F_OTHER_SEL_LOW = 4, F_NOT_MODE0 = 8 };

GPIO_TypeDef sim_gpio[11];
SPI_TypeDef sim_spi2;
SPI_HandleTypeDef hspi2;
SRAM_HandleTypeDef hsram1;
DMA_Stream_TypeDef sim_dma1_stream4;
const LcdLayout pmr171_base_layout = { { 320, 240 } };
uint8_t disp_resolution;
TransceiverState ts;
static FILE* rec;

static void put(uint8_t tag, uint8_t v) { fputc(tag, rec); fputc(v, rec); }

static int level(GPIO_TypeDef* port, uint32_t pin) { return (port->ODR & pin) != 0; }

void HAL_GPIO_Init(GPIO_TypeDef* port, GPIO_InitTypeDef* init) { (void)port; (void)init; }

static void gpio_set(GPIO_TypeDef* port, uint32_t pins, int high)
{
    const int cs_was = level(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN);
    const int bl_was = level(PMR171_BOOT_LCD_BL_PORT, PMR171_BOOT_LCD_BL_PIN);
    if (high) { port->ODR |= pins; } else { port->ODR &= ~pins; }
    if (!cs_was && level(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN)) { put(REC_CS_RISE, 0); }
    if (bl_was != level(PMR171_BOOT_LCD_BL_PORT, PMR171_BOOT_LCD_BL_PIN))
    {
        put(REC_BACKLIGHT, !bl_was);
    }
}

void GPIO_SetBits(GPIO_TypeDef* port, uint32_t pins) { gpio_set(port, pins, 1); }
void GPIO_ResetBits(GPIO_TypeDef* port, uint32_t pins) { gpio_set(port, pins, 0); }
void HAL_GPIO_WritePin(GPIO_TypeDef* port, uint32_t pin, GPIO_PinState s) { gpio_set(port, pin, s == GPIO_PIN_SET); }
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef* port, uint32_t pin) { return level(port, pin) ? GPIO_PIN_SET : GPIO_PIN_RESET; }

uint32_t HAL_GetTick(void) { return 0; }

void HAL_Delay(uint32_t ms)
{
    fputc(REC_DELAY, rec);
    for (int i = 0; i < 4; i++) { fputc((ms >> (8 * i)) & 0xFF, rec); }
}

void Error_Handler(void) { fprintf(stderr, "Error_Handler\n"); exit(2); }

HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef* h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef* h, uint8_t* tx, uint16_t n)
{
    (void)h; (void)tx; (void)n;
    fprintf(stderr, "SPI DMA used\n");
    exit(2);
}
HAL_StatusTypeDef HAL_SRAM_DeInit(SRAM_HandleTypeDef* h) { (void)h; return HAL_OK; }
void MX_FMC_Init(void) { fprintf(stderr, "parallel bus started\n"); exit(2); }

static void spi_byte(uint8_t b)
{
    uint8_t f = 0;
    if (level(PMR171_BOOT_LCD_DC_PORT, PMR171_BOOT_LCD_DC_PIN)) { f |= F_DC; }
    if (level(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN)) { f |= F_CS_HIGH; }
    if (!level(PMR171_BOOT_BK4819_SEL_PORT, PMR171_BOOT_BK4819_SEL_PIN) ||
        !level(PMR171_BOOT_FLASH_SEL_PORT, PMR171_BOOT_FLASH_SEL_PIN) ||
        !level(PMR171_BOOT_SPI2_DEV4_SEL_PORT, PMR171_BOOT_SPI2_DEV4_SEL_PIN) ||
        !level(PMR171_BOOT_TOUCH_SEL_PORT, PMR171_BOOT_TOUCH_SEL_PIN)) { f |= F_OTHER_SEL_LOW; }
    if (hspi2.Init.CLKPolarity != SPI_POLARITY_LOW || hspi2.Init.CLKPhase != SPI_PHASE_1EDGE) { f |= F_NOT_MODE0; }
    put(REC_BYTE | f, b);
}

HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef* h, uint8_t* tx, uint8_t* rx, uint16_t n, uint32_t timeout)
{
    (void)timeout;
    if (h != &hspi2) { fprintf(stderr, "not SPI2\n"); exit(2); }
    for (uint16_t i = 0; i < n; i++) { spi_byte(tx[i]); rx[i] = 0; }
    return HAL_OK;
}

/* ---- scene boot: a bus as pmr171_boot_test.c's lcd_write ---- */
static void boot_write(bool is_data, const uint8_t* bytes, uint32_t len)
{
    HAL_GPIO_WritePin(PMR171_BOOT_LCD_DC_PORT, PMR171_BOOT_LCD_DC_PIN, is_data ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN, GPIO_PIN_RESET);
    for (uint32_t i = 0; i < len; i++) { spi_byte(bytes[i]); }
    HAL_GPIO_WritePin(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN, GPIO_PIN_SET);
}
static const St7789_Bus boot_bus = { boot_write, HAL_Delay };

static FILE* man;
static void box(const char* kind, int x, int y, int w, int h, unsigned fg, unsigned bg)
{
    fprintf(man, "%s %d %d %d %d 0x%04X 0x%04X\n", kind, x, y, w, h, fg & 0xFFFF, bg & 0xFFFF);
}

static void scene_boot(void)
{
    /* as boot_pins(): the other selects and the panel select high, SPI2 in mode 0 */
    GPIO_SetBits(PMR171_BOOT_BK4819_SEL_PORT, PMR171_BOOT_BK4819_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_FLASH_SEL_PORT, PMR171_BOOT_FLASH_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_SPI2_DEV4_SEL_PORT, PMR171_BOOT_SPI2_DEV4_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_TOUCH_SEL_PORT, PMR171_BOOT_TOUCH_SEL_PIN);
    GPIO_SetBits(PMR171_BOOT_LCD_CS_PORT, PMR171_BOOT_LCD_CS_PIN);
    hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;

    Pmr171_BootScreen_Draw(&boot_bus);
    HAL_GPIO_WritePin(PMR171_BOOT_LCD_BL_PORT, PMR171_BOOT_LCD_BL_PIN, GPIO_PIN_SET);
    Pmr171_BootScreen_Loop(&boot_bus, 1);

    const unsigned fg = ST7789_RGB565(255, 255, 255), dim = ST7789_RGB565(160, 160, 160);
    const int w16 = GL_Font16x24.Width + GL_Font16x24.Spacing, w8 = GL_Font8x12.Width + GL_Font8x12.Spacing;
    box("text", 8, 8, (int)strlen("PMR-171") * w16, 24, fg, 0);
    box("text", 8, 32, (int)strlen("open firmware") * w16, 24, fg, 0);
    box("text", 8, 64, (int)strlen("boot test, TX compiled out") * w8, 12, dim, 0);
    box("text", 8, 80, (int)strlen("built " __DATE__ " " __TIME__) * w8, 12, dim, 0);
    box("text", 8, PMR171_BOOT_LOOP_Y, 6 * w16, 24, fg, 0);         /* "loop 1" */
}

/* ---- scene test: UHSDR's primitives on the ST7789V ---- */
static void scene_test(void)
{
    /* SPI2 as the OVI40 MX_SPI2_Init leaves it (mode 3): the display type must set mode 0 */
    hspi2.Instance = SPI2;
    hspi2.Init.CLKPolarity = SPI_POLARITY_HIGH;
    hspi2.Init.CLKPhase = SPI_PHASE_2EDGE;

    if (UiLcdHy28_Init() != DISPLAY_ST7789V_SPI || mchf_display.DeviceCode != 0x7789 ||
        mchf_display.MAX_X != 320 || mchf_display.MAX_Y != 240)
    {
        fprintf(stderr, "UiLcdHy28_Init did not pick the ST7789V at 320x240\n");
        exit(2);
    }
    if (strcmp(UiLcdHy28_DisplayInfoGet(DISPLAY_ST7789V_SPI)->name, "ST7789V SPI") != 0)
    {
        fprintf(stderr, "UiLcdHy28_DisplayInfoGet\n");
        exit(2);
    }
    UiLcdHy28_BacklightEnable(true);
    UiLcdHy28_LcdClear(Black);

    /* each UHSDR font number, one line each, left column: our font's blends since legacy-fonts */
    uint16_t y = 2;
    for (uint8_t f = 0; f < 6; f++)
    {
        const char* t = f == 5 ? "1409" : "Ag09";   /* the 8-bit font holds digits only */
        const uint16_t w = UiLcdHy28_TextWidth(t, f), h = UiLcdHy28_TextHeight(f);
        UiLcdHy28_PrintText(2, y, t, White, Black, f);
        box("blend", 2, y, w, h, White, Black);   /* legacy-fonts: UHSDR's font numbers draw in our font on the PMR-171 */
        y += h + 2;
    }
    /* our font (pmr171_font.c), each size, right column below the rectangles */
    {
        const char* t[] = { "S 1 3 5 +20", "VFO A USB", "MENU", "14.074", "SET", "7.0", "STEP", "SCAN" };
        _Static_assert(sizeof t / sizeof t[0] == P171_FONT_COUNT, "a test string for each font");
        uint16_t ty = 50;
        for (uint8_t f = 0; f < P171_FONT_COUNT; f++)
        {
            const uint16_t fg = f == 5 ? RGB(0xEE, 0xEB, 0xE2) : f & 1 ? RGB(0xE8, 0xA3, 0x3D) : White, bg = f & 2 ? RGB(0x1A, 0x19, 0x16) : Black;
            const bool big = f == P171_FONT_53B;   /* bottom left, clear of the scope test at x 100-300, y 150-214 */
            const bool col2 = f >= P171_FONT_16;   /* the 16 px pair: right of the column, clear of the scope test */
            const uint16_t tx = big ? 2 : col2 ? 240 : 120, yy = big ? 186 : col2 ? (uint16_t)(50 + (f - P171_FONT_16) * 20) : ty;
            const uint16_t end = Pmr171Font_Print(tx, yy, t[f], fg, bg, f);
            if (end != tx + Pmr171Font_Width(t[f], f)) { fprintf(stderr, "font %u: end %u, width %u\n", f, end, Pmr171Font_Width(t[f], f)); exit(2); }
            box("blend", tx, yy, end - tx, Pmr171Font_Height(f), fg, bg);
            if (!big && !col2) ty += Pmr171Font_Height(f) + 2;
        }
    }
    /* filled and outlined rectangles, lines, a point */
    UiLcdHy28_DrawFullRect(120, 4, 20, 40, Red);            /* Height 20, Width 40 */
    box("fill", 120, 4, 40, 20, Red, 0);
    UiLcdHy28_DrawEmptyRect(170, 4, 20, 40, Green);         /* outline 41 x 21 */
    box("outline", 170, 4, 41, 21, Green, Black);
    UiLcdHy28_DrawStraightLine(120, 34, 100, LCD_DIR_HORIZONTAL, Yellow);
    box("fill", 120, 34, 100, 1, Yellow, 0);
    UiLcdHy28_DrawStraightLineDouble(230, 4, 40, LCD_DIR_VERTICAL, Cyan);
    box("fill", 230, 4, 2, 40, Cyan, 0);
    UiLcdHy28_DrawColorPoint(300, 10, Blue);
    box("fill", 300, 10, 1, 1, Blue, 0);

    /* a spectrum-style block: one bulk window, column heights rising and falling */
    const uint16_t sx = 100, sy = 150, sw = 200, sh = 64, bar = Yellow, back = RGB(0x10, 0x10, 0x40);
    uint16_t row[200];
    UiLcdHy28_BulkPixel_OpenWrite(sx, sw, sy, sh);
    unsigned bars = 0;
    for (uint16_t r = 0; r < sh; r++)
    {
        for (uint16_t c = 0; c < sw; c++)
        {
            const uint16_t height = (c * 7) % sh;
            row[c] = (sh - 1 - r) < height ? bar : back;
            bars += row[c] == bar;
        }
        if (r & 1) { UiLcdHy28_BulkPixel_PutBuffer(row, sw); }
        else { for (uint16_t c = 0; c < sw; c++) { UiLcdHy28_BulkPixel_Put(row[c]); } }
    }
    UiLcdHy28_BulkPixel_CloseWrite();
    fprintf(man, "count %d %d %d %d 0x%04X %u 0x%04X %u\n", sx, sy, sw, sh, bar, bars, back, sw * sh - bars);
}

int main(int argc, char** argv)
{
    if (argc != 4) { fprintf(stderr, "usage: sim <boot|test> <stream> <manifest>\n"); return 2; }
    rec = fopen(argv[2], "wb");
    man = fopen(argv[3], "w");
    if (!rec || !man) { perror("open"); return 2; }
    for (int i = 0; i < 11; i++) { sim_gpio[i].name = 'A' + i; }
    if (strcmp(argv[1], "boot") == 0) { scene_boot(); }
    else if (strcmp(argv[1], "test") == 0) { scene_test(); }
    else { fprintf(stderr, "unknown scene %s\n", argv[1]); return 2; }
    fclose(rec);
    fclose(man);
    return 0;
}
