/* stock-small M19: the broadcast radio by CAT (pmr171_cat_glue.c glue_broadcast, broadcast_poll, cut out by the Makefile):
 * a seek's reply goes to the link that asked, once, when the seek has ended. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_dispatch.h"
#include "fmapp.h"

static volatile uint8_t pmr171_fm_open;
static struct { enum cat_iface active; } ctx;
static uint8_t bc_wait, bc_up;
static enum cat_iface bc_if;
static bool ready, seeking;            /* the chip */
static uint16_t freq = 9380;
static int seeks, up_was, sent, sent_if;
static uint8_t out[CAT_MAX_FRAME];
static size_t out_n;

static int Pmr171Fm_Open(void) { pmr171_fm_open = 1; ready = seeking = false; return 0; }
static void Pmr171Fm_Close(void) { pmr171_fm_open = 0; seeking = false; }
static void Pmr171Fm_Seek(int up) { if (pmr171_fm_open && ready && !seeking) { seeking = true; seeks++; up_was = up; } }
static void Pmr171Fm_Screen(fa_screen_t *o) { memset(o, 0, sizeof *o); o->open = pmr171_fm_open; o->starting = !ready; o->seeking = seeking; o->freq = freq; }
static void glue_send(enum cat_iface i, const uint8_t *f, size_t n) { sent++; sent_if = (int)i; memcpy(out, f, n); out_n = n; }
#include BCST_FN

static int fails;
#define CHECK(c, w) do { if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, w); } } while (0)
static void passes(int n) { while (n--) broadcast_poll(); }

int main(void)
{
    glue_broadcast(CAT_BC_UP); passes(3);
    CHECK(!seeks && !sent && !pmr171_fm_open, "closed: a seek does nothing and has no reply");
    glue_broadcast(CAT_BC_OPEN); CHECK(pmr171_fm_open, "opened");
    ctx.active = CAT_IF_BT;
    glue_broadcast(CAT_BC_UP); passes(5);
    CHECK(!seeks && !sent, "the chip still starts: it waits");
    ready = true; passes(4);
    CHECK(seeks == 1 && up_was == 1 && !sent, "one seek up, no reply while it runs");
    ctx.active = CAT_IF_USB;
    glue_broadcast(CAT_BC_DOWN);       /* during a seek: dropped */
    seeking = false; freq = 10170; passes(4);
    const uint8_t want[2] = { 0x27, 0xBA };
    uint8_t f[CAT_MAX_FRAME];
    const size_t n = cat_frame_build(f, 0x02, want, 2);
    CHECK(sent == 1 && sent_if == CAT_IF_BT && out_n == n && !memcmp(out, f, n), "one reply, cmd 02 and 101.7 MHz, to the link that asked");
    glue_broadcast(CAT_BC_DOWN); passes(1); seeking = false; passes(2);
    CHECK(seeks == 2 && up_was == 0 && sent == 2 && sent_if == CAT_IF_USB, "a seek down, to USB");
    glue_broadcast(CAT_BC_UP); passes(1); glue_broadcast(CAT_BC_CLOSE); passes(3);
    CHECK(!pmr171_fm_open && sent == 2, "closed during a seek: no reply");
    glue_broadcast(CAT_BC_OPEN); ready = true; passes(5);
    CHECK(sent == 2 && seeks == 3, "opened again: the old seek is gone");
    printf("broadcast by CAT: %d failures\n", fails);
    return fails != 0;
}
