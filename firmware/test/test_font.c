/* The antialiased text (uhsdr pmr171_font.c): every glyph of the 28 and 53 px fonts, drawn from the packed tables
 * by Print and PrintOver, against the plain tables drawn here, pixel for pixel, whole and cut at each edge of the
 * panel; the six plain fonts the same way. It says what a packed glyph costs to read.
 *
 * Licence: GNU GPLv3 */
#include <stdio.h>
#include <string.h>
#include "uhsdr_board.h"
#include "ui_lcd_hy28.h"
#include "pmr171_font.h"

const mchf_display_t mchf_display = { LCD_W, LCD_H };
struct pack_stat pack_stat;
static uint16_t got[LCD_H][LCD_W], want[LCD_H][LCD_W];
static struct { int x, w, y, h, n; } win;
static int fails, checks;

#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

void UiLcdHy28_BulkPixel_OpenWrite(uint16_t x, uint16_t w, uint16_t y, uint16_t h)
{
    CHECK(win.n == win.w * win.h, "a window left with %d of %d pixels", win.n, win.w * win.h);
    win.x = x; win.w = w; win.y = y; win.h = h; win.n = 0;
    CHECK(x + w <= LCD_W && y + h <= LCD_H, "window %u+%u, %u+%u off the panel", x, w, y, h);
}
void UiLcdHy28_BulkPixel_Put(uint16_t px)
{
    const int x = win.x + win.n % win.w, y = win.y + win.n / win.w;
    win.n++;
    if (x < LCD_W && y < LCD_H) got[y][x] = px;
}
void UiLcdHy28_BulkPixel_CloseWrite(void) { CHECK(win.n == win.w * win.h, "%d of %d pixels", win.n, win.w * win.h); }
void UiLcdHy28_DrawColorPoint(uint16_t x, uint16_t y, uint16_t c)
{
    CHECK(x < LCD_W && y < LCD_H, "a point off the panel");
    if (x < LCD_W && y < LCD_H) got[y][x] = c;
}
void UiLcdHy28_DrawFullRect(uint16_t x, uint16_t y, uint16_t h, uint16_t w, uint16_t c)
{
    for (int r = y; r < y + h && r < LCD_H; r++) for (int k = x; k < x + w && k < LCD_W; k++) got[r][k] = c;
}

static int alpha(const p171_font_t *f, const p171_glyph_t *g, int c, int r)
{
    c -= g->x; r -= g->y;
    if (c < 0 || r < 0 || c >= g->w || r >= g->h) return -1;
    const int k = r * g->w + c;
    return f->data[g->off + k / 2] >> (k % 2 ? 0 : 4) & 15;
}

/* glyph number i of plain font f, n times from x, as Print (over = 0) or PrintOver draws it */
static void draw(const p171_font_t *f, int i, int n, int x, int y, uint16_t fg, uint16_t bg, int over)
{
    for (int k = 0; k < n; k++) {
        const int x0 = x + (k * f->adv16 + 8) / 16, x1 = x + ((k + 1) * f->adv16 + 8) / 16;
        /* PrintOver draws the glyph's own box, which may pass the cell's sides; Print holds it to the cell */
        for (int r = 0; r < f->height; r++)
            for (int c = over ? -8 : 0; c < x1 - x0 + (over ? 8 : 0); c++) {
                const int a = alpha(f, &f->glyph[i], c, r);
                if (x0 + c < 0 || x0 + c >= LCD_W || y + r >= LCD_H || (over && a < 4)) continue;
                want[y + r][x0 + c] = Pmr171Font_Blend(fg, bg, (uint8_t)(a < 0 ? 0 : a));
            }
    }
}

static void put_cp(char *s, unsigned cp, int n)
{
    for (; n; n--) {
        if (cp < 0x80) *s++ = (char)cp;
        else { *s++ = (char)(0xE0 | cp >> 12); *s++ = (char)(0x80 | (cp >> 6 & 63)); *s++ = (char)(0x80 | (cp & 63)); }
    }
    *s = 0;
}

static void test_glyphs(int id, const p171_font_t *plain)
{
    const p171_font_t *f = p171_fonts[id];
    CHECK(f->height == plain->height && f->ascent == plain->ascent && f->adv16 == plain->adv16 && f->first == plain->first
          && f->count == plain->count && f->n_extra == plain->n_extra, "font %d: its measures", id);
    struct pack_stat sum = { 0 }, top = { 0 };
    unsigned px = 0, top_px = 0;
    const int n = plain->count + plain->n_extra;
    for (int i = 0; i < n; i++) {
        const unsigned cp = i < plain->count ? (unsigned)(plain->first + i) : plain->extra[i - plain->count];
        const p171_glyph_t *g = &plain->glyph[i], *q = &f->glyph[i];
        CHECK(g->x == q->x && g->y == q->y && g->w == q->w && g->h == q->h, "font %d U+%04X: its box", id, cp);
        const struct { int x, y, n; } at[] = { { 20, 30, 1 }, { 21, 31, 3 }, { LCD_W - f->adv16 / 16 - 5, 7, 2 },
                                               { 40, LCD_H - f->height / 2, 1 }, { 0, LCD_H - 1, 2 }, { 0, 0, 1 } };
        for (unsigned k = 0; k < sizeof at / sizeof at[0]; k++)
            for (int over = 0; over < 2; over++) {
                static const uint16_t fg[] = { 0xFFFF, 0x0000, 0xFD20 }, bg[] = { 0x0000, 0xFFFF, 0x10A2 };
                char s[16];
                put_cp(s, cp, at[k].n);
                for (int r = 0; r < LCD_H; r++) for (int c = 0; c < LCD_W; c++) got[r][c] = want[r][c] = 0x1234;
                draw(plain, i, at[k].n, at[k].x, at[k].y, fg[k % 3], bg[k % 3], over);
                memset(&pack_stat, 0, sizeof pack_stat);
                (over ? Pmr171Font_PrintOver : Pmr171Font_Print)((uint16_t)at[k].x, (uint16_t)at[k].y, s, fg[k % 3], bg[k % 3], (uint8_t)id);
                CHECK(memcmp(got, want, sizeof got) == 0, "font %d U+%04X at %d,%d x%d%s: pixels differ", id, cp, at[k].x, at[k].y, at[k].n,
                      over ? ", over" : "");
                if (k == 0 && !over) {   /* one whole glyph */
                    sum.bit += pack_stat.bit; sum.byte += pack_stat.byte; px += (unsigned)g->w * g->h;
                    if (pack_stat.bit > top.bit) { top = pack_stat; top_px = (unsigned)g->w * g->h; }
                    const unsigned size = (i + 1 < n ? f->glyph[i + 1].off : 0u) - q->off;
                    CHECK(!f->packed || i + 1 == n || (pack_stat.bit <= size * 8u && pack_stat.bit + 8u > size * 8u && pack_stat.byte <= size + 2u),
                          "font %d U+%04X: read %u bits, %u bytes of its %u", id, cp, pack_stat.bit, pack_stat.byte, size);
                }
            }
    }
    if (f->packed) printf("test_font: font %d packed: a glyph reads %u bits in %u bytes, at most %u in %u; plain, %u pixels, a byte read each (that one %u)\n",
                          id, sum.bit / (unsigned)n, sum.byte / (unsigned)n, top.bit, top.byte, px / (unsigned)n, top_px);
    else CHECK(sum.bit == 0, "font %d is plain", id);
}

int main(void)
{
    int packed = 0;
    for (int i = 0; i < P171_FONT_COUNT; i++) {
        const p171_font_t *plain = i == P171_FONT_28B ? &p171_font_28b_raw : i == P171_FONT_53B ? &p171_font_53b_raw : p171_fonts[i];
        CHECK(!plain->packed, "font %d: the plain table", i);
        packed += p171_fonts[i]->packed;
        test_glyphs(i, plain);
    }
    CHECK(packed == 2, "%d packed fonts", packed);
    printf("test_font: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
