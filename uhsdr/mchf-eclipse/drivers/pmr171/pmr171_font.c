/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**  PMR-171: the main view's antialiased text, drawn from 4-bit alpha glyph tables
**  License:   GNU GPLv3
************************************************************************************/
#include "uhsdr_board.h"
#include "pmr171_font.h"
#include "ui_lcd_hy28.h"
#include <string.h>

static const p171_font_t* font_of(uint8_t font) { return p171_fonts[font < P171_FONT_COUNT ? font : 0]; }

/* the next code point of a UTF-8 string; a broken sequence reads as '?' */
static uint32_t next_cp(const char** sp)
{
    const uint8_t* s = (const uint8_t*)*sp;
    uint32_t c = *s++;
    uint8_t more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (c >= 0x80 && more == 0) { *sp = (const char*)s; return '?'; }
    if (more) { c &= 0x3F >> more; }
    for (; more; more--)
    {
        if ((*s & 0xC0) != 0x80) { *sp = (const char*)s; return '?'; }
        c = (c << 6) | (*s++ & 0x3F);
    }
    *sp = (const char*)s;
    return c;
}

static const p171_glyph_t* glyph_of(const p171_font_t* f, uint32_t cp)
{
    if (cp >= f->first && cp < (uint32_t)f->first + f->count) { return &f->glyph[cp - f->first]; }
    for (uint8_t i = 0; i < f->n_extra; i++)
    {
        if (f->extra[i] == cp) { return &f->glyph[f->count + i]; }
    }
    return &f->glyph['?' - f->first];
}

uint16_t Pmr171Font_Blend(uint16_t fg, uint16_t bg, uint8_t a)
{
    const int32_t r = (bg >> 11) + (((int32_t)(fg >> 11) - (bg >> 11)) * a + 7) / 15;
    const int32_t g = ((bg >> 5) & 0x3F) + (((int32_t)((fg >> 5) & 0x3F) - ((bg >> 5) & 0x3F)) * a + 7) / 15;
    const int32_t b = (bg & 0x1F) + (((int32_t)(fg & 0x1F) - (bg & 0x1F)) * a + 7) / 15;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

uint16_t Pmr171Font_Chars(const char* s)
{
    uint16_t n = 0;
    while (s != NULL && *s) { next_cp(&s); n++; }
    return n;
}

uint16_t Pmr171Font_Width(const char* s, uint8_t font)
{
    return (uint16_t)(((uint32_t)Pmr171Font_Chars(s) * font_of(font)->adv16 + 8) >> 4);
}

uint8_t Pmr171Font_Height(uint8_t font) { return font_of(font)->height; }
uint8_t Pmr171Font_Ascent(uint8_t font) { return font_of(font)->ascent; }

uint16_t pmr171_text_lost;

/* The two big fonts are packed (tools/fonts/pack_big_fonts.py says how): a glyph is read a row at a time, from
 * its first row down, into px. The test counts what it reads (P171_PACK_STAT). */
#ifndef P171_PACK_STAT
#define P171_PACK_STAT(what, n) ((void)0)
#endif
typedef struct { const uint8_t* d; uint32_t bits, left; } pack_bits_t;   /* the last bits read; how many of them not used yet */
typedef struct
{
    pack_bits_t b;
    uint8_t w, below;               /* the glyph's width; a row read already */
    uint8_t px[P171_PACK_W];        /* the row's alphas */
} pack_rd_t;

static void pack_open(pack_rd_t* p, const p171_font_t* f, const p171_glyph_t* g)
{
    p->b = (pack_bits_t){ f->data + g->off, 0, 0 };
    p->below = 0;
    p->w = g->w <= P171_PACK_W ? g->w : P171_PACK_W;
    memset(p->px, 0, sizeof(p->px));
}

/* the next P171_PACK_BITS bits, not used yet: reads up to 2 bytes past a glyph (each font's data ends in 2 spare) */
static inline uint32_t pack_peek(pack_bits_t* p)
{
    while (p->left < P171_PACK_BITS) { p->bits = p->bits << 8 | *p->d++; p->left += 8; P171_PACK_STAT(byte, 1); }
    return (p->bits >> (p->left - P171_PACK_BITS)) & ((1u << P171_PACK_BITS) - 1u);
}

static inline uint32_t pack_sym(pack_bits_t* p, uint32_t code)
{
    uint32_t v = pack_peek(p);
    const uint32_t e = p171_pack_fast[code][v >> (P171_PACK_BITS - 4u)];
    if (e != 0xFF)   /* a code of 4 bits or fewer, as most are */
    {
        p->left -= (e >> 6) + 1u;
        P171_PACK_STAT(bit, (e >> 6) + 1u);
        return e & 63u;
    }
    const uint8_t* n = p171_pack_count[code];
    const uint8_t* s = &p171_pack_sym[p171_pack_at[code]];
    /* v: less the codes shorter than this length */
    for (uint32_t rest = P171_PACK_BITS; rest-- > 0; )
    {
        const uint32_t k = *n++;
        if (v < k << rest)
        {
            p->left -= P171_PACK_BITS - rest;
            P171_PACK_STAT(bit, P171_PACK_BITS - rest);
            return s[v >> rest];
        }
        v -= k << rest;
        s += k;
    }
    return 0;
}

static __attribute__((noinline)) void pack_row(pack_rd_t* p)   /* one copy for both prints */
{
    pack_bits_t b = p->b;
    uint32_t code = 0;   /* 3 x what is left of the pixel: the row's start, a run of 0, of 15, another alpha */
    uint8_t* px = p->px;
    uint8_t* const end = px + p->w;
    if (p->below)
    {
        const uint32_t again = pack_peek(&b) >> (P171_PACK_BITS - 1u);
        b.left--;
        P171_PACK_STAT(bit, 1);
        if (again) { px = end; }   /* the row above again */
    }
    p->below = 1;
    uint32_t a = 0;
    while (px < end)
    {
        if (code < 12u) { code += *px == 0 ? 0u : *px == 15 ? 2u : 1u; }
        const uint32_t s = pack_sym(&b, code);
        if (code >= 12u)   /* a run's pixels less 1; past the row: to its end */
        {
            for (uint32_t k = 0; k <= s && px < end; k++) { *px++ = (uint8_t)a; }
            code = a ? 6u : 3u;
        }
        else if (s != 0 && s != 15) { *px++ = (uint8_t)s; code = 9u; }
        else { a = s; code = s ? 13u : 12u; }
    }
    p->b = b;
}

#ifdef PMR171_PANELSIM
/* panelsim records each print's box, so its check can find text a later draw covers in part */
void Pmr171Sim_Text(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const char* s, uint16_t bg);
#define SIM_TEXT(x, y, w, h, s, bg) Pmr171Sim_Text(x, y, w, h, s, bg)
#else
#define SIM_TEXT(x, y, w, h, s, bg) ((void)0)
#endif

uint16_t Pmr171Font_Print(uint16_t x, uint16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t font)
{
    const p171_font_t* f = font_of(font);
    const uint16_t max_x = mchf_display.MAX_X, max_y = mchf_display.MAX_Y;
    if (s == NULL || y >= max_y) { return x; }
    const uint8_t h = (uint16_t)y + f->height > max_y ? (uint8_t)(max_y - y) : f->height;
    if (h < f->height) { pmr171_text_lost++; }
#ifdef PMR171_PANELSIM
    {
        const uint16_t tw = Pmr171Font_Width(s, font);
        SIM_TEXT(x, y, x >= max_x ? 0 : tw > max_x - x ? max_x - x : tw, h, s, bg);
    }
#endif
    pack_rd_t rd;
    uint16_t pal[16];
    for (uint8_t a = 0; a < 16; a++) { pal[a] = Pmr171Font_Blend(fg, bg, a); }

    uint32_t i = 0;   /* glyphs so far: each starts at x + i * advance, rounded */
    uint16_t x0 = x;
    while (*s)
    {
        const p171_glyph_t* g = glyph_of(f, next_cp(&s));
        i++;
        uint16_t x1 = (uint16_t)(x + ((i * f->adv16 + 8) >> 4));
        if (x1 > max_x) { pmr171_text_lost++; }
        if (x0 >= max_x) { x0 = x1; continue; }
        const uint16_t w = x1 > max_x ? max_x - x0 : x1 - x0;
        UiLcdHy28_BulkPixel_OpenWrite(x0, w, y, h);
        const uint8_t* d = f->data + g->off;
        if (f->packed) { pack_open(&rd, f, g); }
        for (int16_t r = 0; r < h; r++)
        {
            const int16_t gy = r - g->y;
            if (f->packed)
            {
                const uint8_t gw = gy >= 0 && gy < g->h ? rd.w : 0;
                if (gw) { pack_row(&rd); }
                const uint8_t* const px = rd.px;
                for (uint32_t gx = (uint32_t)-g->x, end = gx + w; gx != end; gx++)   /* left of the box: past gw too */
                {
                    UiLcdHy28_BulkPixel_Put(gx < gw ? pal[px[gx]] : bg);
                }
                continue;
            }
            for (int16_t c = 0; c < w; c++)
            {
                const int16_t gx = c - g->x;
                uint8_t a = 0;
                if (gy >= 0 && gy < g->h && gx >= 0 && gx < g->w)
                {
                    const uint16_t k = (uint16_t)(gy * g->w + gx);
                    a = (k & 1) ? (d[k >> 1] & 0x0F) : (d[k >> 1] >> 4);
                }
                UiLcdHy28_BulkPixel_Put(pal[a]);
            }
        }
        UiLcdHy28_BulkPixel_CloseWrite();
        x0 = x1;
    }
    SIM_TEXT(0, 0, 0, 0, NULL, 0);   /* the print's end */
    return x0;
}

uint16_t Pmr171Font_PrintRight(uint16_t right, uint16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t font)
{
    const uint16_t w = Pmr171Font_Width(s, font), x = w > right ? 0 : right - w;
    Pmr171Font_Print(x, y, s, fg, bg, font);
    return x;
}

uint16_t Pmr171Font_PrintCentered(uint16_t x, uint16_t y, uint16_t w, const char* s, uint16_t fg, uint16_t bg, uint8_t font)
{
    const uint16_t tw = Pmr171Font_Width(s, font), h = Pmr171Font_Height(font);
    const uint16_t off = tw > w ? 0 : (uint16_t)((w - tw + 1) / 2);
    if (off) { UiLcdHy28_DrawFullRect(x, y, h, off, bg); }
    const uint16_t x1 = Pmr171Font_Print((uint16_t)(x + off), y, s, fg, bg, font);
    if (x1 < x + w) { UiLcdHy28_DrawFullRect(x1, y, h, (uint16_t)(x + w - x1), bg); }
    return (uint16_t)(x + off);
}

uint16_t Pmr171Font_PrintOver(uint16_t x, uint16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t font)
{
    const p171_font_t* f = font_of(font);
    const int32_t max_x = mchf_display.MAX_X, max_y = mchf_display.MAX_Y;
    if (s == NULL || y >= max_y) { return x; }
    pack_rd_t rd;
    uint32_t i = 0;
    uint16_t x0 = x;
    while (*s)
    {
        const p171_glyph_t* g = glyph_of(f, next_cp(&s));
        i++;
        const uint16_t x1 = (uint16_t)(x + ((i * f->adv16 + 8) >> 4));
        const uint8_t* d = f->data + g->off;
        if (f->packed) { pack_open(&rd, f, g); }
        for (int16_t gy = 0; gy < g->h; gy++)
        {
            const int32_t py = (int32_t)y + g->y + gy;
            if (py >= max_y) { break; }
            if (f->packed) { pack_row(&rd); }
            for (int16_t gx = 0; gx < g->w; gx++)
            {
                const uint16_t k = (uint16_t)(gy * g->w + gx);
                const uint8_t a = f->packed ? rd.px[gx] : (k & 1) ? (d[k >> 1] & 0x0F) : (d[k >> 1] >> 4);
                const int32_t px = (int32_t)x0 + g->x + gx;
                if (a < 4 || px < 0 || px >= max_x) { continue; }
                UiLcdHy28_DrawColorPoint((uint16_t)px, (uint16_t)py, Pmr171Font_Blend(fg, bg, a));
            }
        }
        x0 = x1;
    }
    return x0;
}
