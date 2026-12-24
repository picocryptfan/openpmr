/* test_font: what pmr171_font.c takes from the board header, and the count of what it reads from the packed fonts */
#ifndef FONT_STUB_BOARD_H
#define FONT_STUB_BOARD_H
#include <stddef.h>
#include <stdint.h>
#define LCD_W 320
#define LCD_H 240
typedef struct { uint16_t MAX_X, MAX_Y; } mchf_display_t;
extern const mchf_display_t mchf_display;
struct pack_stat { unsigned bit, byte; };
extern struct pack_stat pack_stat;
#ifndef P171_PACK_STAT
#define P171_PACK_STAT(what, n) ((void)(pack_stat.what += (n)))
#endif
#endif
