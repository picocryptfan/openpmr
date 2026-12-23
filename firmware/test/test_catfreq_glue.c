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
static struct { uint32_t flags1; uint8_t txrx_mode, dmod_mode; } ts;
static int carrier;                 /* a tune or the sweep, between two of its key-ups */
static int Pmr171PttStop_OnAir(void) { return ts.txrx_mode == TRX_MODE_TX || carrier; }
static struct { uint32_t tune_new; } df;
typedef struct { uint32_t dial_value; uint8_t decod_mode; } VfoReg;
static VfoReg other;
static int on_b, tune_calls, notes, oth_after_tune;
static uint32_t tuned_hz;
static bool is_vfo_b(void) { return on_b; }
static uint32_t freq_delta(void) { return 0; }
static void sandbox_note(void) { notes++; }
static VfoReg *other_vfo(void) { oth_after_tune = tune_calls > 0; return &other; }
static void Pmr171UiKeys_TuneBand(uint32_t hz) { tune_calls++; tuned_hz = hz; }   /* the band move; df.tune_new not set here */
/* scan-remote-stop: a set ends a running scan first (Pmr171ChanUi_RemoteSet), before it reads the dial or the mode:
 * the scan's end may move them (a priority look goes back). stop_hz: where the scan's end leaves the dial, 0 no move */
static int stops, applies, bands;
static uint32_t stop_hz, moved_from, moved_to;
static uint8_t now_mode;
#define PMR171_REMOTE_MODE 0u
#define PMR171_REMOTE_BAND 0xFFFFFFFFu
static uint32_t asked_hz, oth_at_apply;
static int set_applies, applied_at_tune, chan_tx, taken = 1;
static int Pmr171ChanUi_RemoteSet(uint32_t hz) { stops++; asked_hz = hz; if (stop_hz) { df.tune_new = stop_hz; ts.dmod_mode = 7; } if (chan_tx) other.dial_value = 147120000u; return chan_tx; }
static void Pmr171ChanUi_RemoteApply(void) { set_applies++; applied_at_tune = tune_calls; oth_at_apply = other.dial_value; }
static int b_split, split_set;   /* fix-374-2: split told to RemoteB; split on */
static int Pmr171ChanUi_SplitSet(void) { return split_set; }
static void Pmr171ChanUi_RemoteB(uint32_t hz, uint8_t s) { b_split = s; oth_after_tune = tune_calls > 0; other.dial_value = hz; }
static void Pmr171ChanUi_FreqMoved(uint32_t from_hz, uint32_t to_hz) { moved_from = from_hz; moved_to = to_hz; }
struct cat_rsel { uint8_t mode; };
static void Pmr171Cat_ModeNow(uint8_t mode, struct cat_rsel *s) { s->mode = now_mode = mode; }
static uint8_t Pmr171Cat_ModeDemod(uint8_t m) { return m; }
static bool cat_rsel_from_cat(uint8_t m, struct cat_rsel *s) { if (m > 9) return false; s->mode = m; return true; }
static int Pmr171Cat_ModeTaken(const struct cat_rsel *w) { (void)w; return taken; }
static int Pmr171Cat_ModeApply(const struct cat_rsel *w, int named) { (void)named; ts.dmod_mode = w->mode; applies++; return 1; }
static void UiDriver_UpdateDisplayAfterParamChange(void) {}
#define BAND_MODE_160 16
static int get_active_vfo(void) { return 0; }
static void UiDriver_SelectBandMemory(int v, uint8_t b) { (void)v; (void)b; bands++; df.tune_new = 21074000u; }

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
    carrier = 1;                                            /* fix-368-4: nor during a tune or the sweep */
    glue_set_freq(7075000u, 7076000u);
    CHECK(tune_calls == 0 && notes == 1 && df.tune_new == 7074000u && other.dial_value == 7000000u);
    carrier = 0;

    glue_set_freq(7074000u, 0);                             /* the same frequency: nothing */
    CHECK(tune_calls == 0 && notes == 1);

    /* scan-remote-stop: a frequency, a mode and a band each end the scan first; keyed, none is asked */
    stops = 0; stop_hz = 14100000u; tune_calls = 0;
    df.tune_new = 146520000u;                               /* the priority channel's: the frequency asked for */
    glue_set_freq(146520000u, 0);
    CHECK(stops == 1 && tune_calls == 1 && tuned_hz == 146520000u && moved_from == 14100000u && moved_to == 146520000u);
    CHECK(asked_hz == 146520000u);
    glue_set_mode(3, 3);
    CHECK(stops == 2 && now_mode == 7 && applies == 1 && ts.dmod_mode == 3 && asked_hz == PMR171_REMOTE_MODE);
    glue_set_band(9);
    CHECK(stops == 3 && bands == 1 && moved_from == 14100000u && moved_to == 21074000u && asked_hz == PMR171_REMOTE_BAND);
    glue_set_freq(0, 7000000u);                             /* the other VFO only: the scan goes on */
    glue_set_band(14);                                      /* no such band */
    CHECK(stops == 3);
    ts.txrx_mode = TRX_MODE_TX;
    glue_set_freq(7075000u, 0); glue_set_mode(1, 1); glue_set_band(3);
    CHECK(stops == 3 && applies == 1 && bands == 1);
    ts.txrx_mode = 0;

    /* fix-374: the move is applied after the band move and before the other VFO; a channel's TX frequency read back is
     * not written; a mode the radio refuses ends no scan */
    stop_hz = 0; set_applies = tune_calls = 0; other.dial_value = 147120000u;
    glue_set_freq(14076000u, 14080000u);
    CHECK(set_applies == 1 && applied_at_tune == 1 && oth_at_apply == 147120000u && other.dial_value == 14080000u);
    glue_set_band(3);
    CHECK(set_applies == 2);
    chan_tx = 1; other.dial_value = 14200000u; stop_hz = 14100000u;
    b_told = 14200000u;
    glue_set_freq(14076000u, 14200000u);                    /* B as read before the scan ended on a channel: not written */
    CHECK(other.dial_value == 147120000u && b_held == 14200000u);
    split_set = 1;
    glue_set_freq(14076000u, 14200000u);                    /* fix-374-2: with split on it is the TX frequency */
    CHECK(other.dial_value == 14200000u && b_split == 1 && b_held == 0);
    split_set = 0;
    glue_set_freq(14076000u, 14080000u);                    /* another: written */
    CHECK(other.dial_value == 14080000u);
    stops = applies = 0;
    glue_set_mode(77, 3);
    CHECK(stops == 0 && applies == 0);                      /* the active VFO's mode unknown */
    taken = 0; glue_set_mode(3, 3);
    CHECK(stops == 0);
    taken = 1; glue_set_mode(3, 77);
    CHECK(stops == 1);

    printf("catfreq glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
