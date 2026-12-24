/* test_font: the display calls pmr171_font.c makes, drawn on a canvas by the test */
#ifndef FONT_STUB_LCD_H
#define FONT_STUB_LCD_H
#include <stdint.h>
void UiLcdHy28_BulkPixel_OpenWrite(uint16_t x, uint16_t w, uint16_t y, uint16_t h);
void UiLcdHy28_BulkPixel_Put(uint16_t px);
void UiLcdHy28_BulkPixel_CloseWrite(void);
void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint16_t c);
void UiLcdHy28_DrawColorPoint(uint16_t x, uint16_t y, uint16_t c);
#endif
