/* PEEK (docs/protocol.md, 0xD3 and 0xD4): RAM and a few registers read over the USB cable, in a development build
 * only (PMR171_DEV_PEEK=1 tools/build-uhsdr.sh firmware-pmr171). This file and devpeek.c are compiled into no other
 * image: tools/check-pmr171-layout.sh check 8. Reads only; there is no write. Portable C, host-tested
 * (test/test_devpeek.c); drivers/pmr171/pmr171_devpeek_glue.c gives the guarded read and the lists of what is refused. */
#ifndef DEVPEEK_H
#define DEVPEEK_H

#include <stdint.h>

/* A place whose bytes are never handed out, by its own symbol, so it stays refused wherever the linker puts it. A list
 * ends with n 0. */
typedef struct { const volatile void *at; uint32_t n; } dpk_no_t;
/* DPK_NO(v); beside a static, at file scope or in the function that has it, refuses it: the linker script gathers these
 * into one list (dpk_no_all). tools/devpeek-secrets.py checks that list in the built image against tools/devpeek-secrets.txt. */
#define DPK_NO(v)  static const dpk_no_t dpk_no_##v __attribute__((used, section(".dpk_no"), aligned(4))) = { &(v), sizeof (v) }
#define DPK_NO_END { 0, 0 }

typedef struct { uint32_t lo, hi; } dpk_span_t;   /* hi: the first address after it */
extern const dpk_span_t dpk_regs[];               /* the registers a read can't change; ends with hi 0 */

/* ram_end: where the AXI RAM's variables end (_ebss): the heap and the stack after it are refused, as key work leaves
 * unnamed copies there. no: the lists of refused places, ending with 0. */
typedef struct { uint32_t ram_end; const dpk_no_t *const *no; } dpk_rules_t;

/* ERROR 3's detail for PEEK: the reason in bits 0-2, the span's number in the request in bits 3-7 */
enum { DPK_OK = 0, DPK_NOT_LISTED = 1, DPK_SECRET = 2, DPK_WORDS = 3, DPK_UNREADABLE = 4, DPK_EMPTY = 5, DPK_TOO_LONG = 6 };
#define DPK_WHY(reason, span) ((uint8_t)((reason) | (span) << 3))

/* One span asked for: DPK_OK or the reason it is refused */
int dpk_check(const dpk_rules_t *r, uint32_t at, uint32_t n);

#define DPK_PIECE 8u   /* words read at once, interrupts held: the first 32 bytes of a span are one moment's */
typedef int (*dpk_read_fn)(uint32_t at, uint32_t *out, unsigned words);   /* aligned words; 0: they don't read */

/* A whole request (spans of u32 address, u16 bytes; len a multiple of 6) answered into out: the same six bytes and the
 * data for each span, at most max. 0 and *n, or DPK_WHY of the first span refused, with nothing read for any. */
uint8_t dpk_answer(const dpk_rules_t *r, dpk_read_fn read, const uint8_t *req, uint16_t len,
                   uint8_t *out, uint16_t max, uint16_t *n);

#endif
