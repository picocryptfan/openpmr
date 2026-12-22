/* dial-fix-2: CAT's frequency set (glue_set_freq, pmr171_cat_glue.c, cut out by the Makefile) moves
 * the band memory with the frequency, as the link's STATE_SET does (Pmr171UiKeys_TuneBand), unless the
 * CAT sandbox is on; keyed it does nothing (review-fixes); the other VFO is written after the move, in the new band. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define TRX_MODE_TX 1
#define FLAGS1_CAT_IN_SANDBOX 0x0100
static struct { uint32_t flags1; uint8_t txrx_mode; } ts;
static struct { uint32_t tune_new; } df;
typedef struct { uint32_t dial_value; } VfoReg;
static VfoReg other;
static int on_b, tune_calls, notes, oth_after_tune;
static uint32_t tuned_hz;
static bool is_vfo_b(void) { return on_b; }
static uint32_t freq_delta(void) { return 0; }
static void sandbox_note(void) { notes++; }
static VfoReg *other_vfo(void) { oth_after_tune = tune_calls > 0; return &other; }
static void Pmr171UiKeys_TuneBand(uint32_t hz) { tune_calls++; tuned_hz = hz; }   /* the band move; df.tune_new not set here */
static void Pmr171ChanUi_FreqMoved(uint32_t from_hz, uint32_t to_hz) { (void)from_hz; (void)to_hz; }   /* chan-txoff (#251); not under test here */

#include CATFREQ

int main(void)
{
    df.tune_new = 3573000u;                                 /* 80 m, sandbox off (the default), RX */
    glue_set_freq(14360000u, 0);
    CHECK(tune_calls == 1 && tuned_hz == 14360000u);        /* through the band move */
    CHECK(df.tune_new == 3573000u && notes == 0);           /* not the dial alone */

    tune_calls = 0;                                         /* B active: B's value is the dial, A the other VFO */
    on_b = 1;
    glue_set_freq(14365000u, 14070000u);
    CHECK(tune_calls == 1 && tuned_hz == 14070000u && other.dial_value == 14365000u && oth_after_tune);
    on_b = 0;

    tune_calls = 0;                                         /* the sandbox on: the old write, no band move */
    ts.flags1 = FLAGS1_CAT_IN_SANDBOX;
    glue_set_freq(7074000u, 0);
    CHECK(tune_calls == 0 && notes == 1 && df.tune_new == 7074000u);
    ts.flags1 = 0;

    ts.txrx_mode = TRX_MODE_TX;                             /* review-fixes: keyed, nothing moves, */
    other.dial_value = 7000000u;                            /* neither VFO */
    glue_set_freq(7075000u, 7076000u);
    CHECK(tune_calls == 0 && notes == 1 && df.tune_new == 7074000u && other.dial_value == 7000000u);
    ts.txrx_mode = 0;

    glue_set_freq(7074000u, 0);                             /* the same frequency: nothing */
    CHECK(tune_calls == 0 && notes == 1);

    printf("catfreq glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
