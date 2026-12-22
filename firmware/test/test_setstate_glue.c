/* dial-fix: the link's STATE_SET (set_state, pmr171_oproto_glue.c, cut out by the Makefile) moves
 * the band memory with the frequency, as a typed frequency does (Pmr171UiKeys_TuneBand), so the
 * saves go to the band tuned. radio-check-8 row 1: 14.360 MHz saved in 80 m's memory. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define TRX_MODE_TX 1
typedef int power_level_t;
typedef struct { uint8_t band_mode; } BandInfo;
static struct { uint8_t dmod_mode, txrx_mode; const BandInfo *band; } ts;
static struct { uint32_t tune_new; } df;
typedef struct { uint32_t dial_value; } VfoReg;
static VfoReg other;
struct opctl_radio { int keyed; };
struct opctl { int busy; };
static struct { struct opctl ctl; } port0, *P = &port0;
typedef struct { int32_t mW; } lvl_t;
typedef struct { const lvl_t *levels; uint32_t count; } lvls_t;
static const lvl_t lv[] = { { 5000 } };
static const lvls_t mchf_power_levelsInfo = { lv, 1 };
struct cat_rsel { int x; };

static int errors, tune_calls, split, tx_after_tune;
static uint32_t tuned_hz;
static void radio(struct opctl_radio *r) { r->keyed = 0; }
static int opctl_may_retune(const struct opctl *c, const struct opctl_radio *r) { (void)r; return !c->busy; }
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { (void)code; (void)type; (void)seq; errors++; }
static uint32_t freq_delta(void) { return 0; }
static bool is_splitmode(void) { return split; }
static VfoReg *other_vfo(void) { tx_after_tune = tune_calls > 0; return &other; }
static void Pmr171Cat_ModeNow(uint8_t mode, struct cat_rsel *s) { (void)mode; (void)s; }
static bool cat_rsel_from_link(uint8_t mode, struct cat_rsel *s) { (void)mode; (void)s; return false; }
static bool Pmr171Cat_ModeApply(const struct cat_rsel *s, int how) { (void)s; (void)how; return false; }
static void UiDriver_UpdateDisplayAfterParamChange(void) {}
static void set_filter(uint32_t hz) { (void)hz; }
static const lvls_t *RadioManagement_PowerLevels(void) { return &mchf_power_levelsInfo; }
static int set_step = -1;                               /* steps-usb: the step the link passed the setter */
static int RadioManagement_SetPowerStep(uint8_t st) { set_step = st; return 0; }
static void RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t l) { (void)b; (void)l; }
static void Pmr171UiKeys_TuneBand(uint32_t hz) { tune_calls++; tuned_hz = hz; }   /* the band move; df.tune_new not set here */

static int moved_calls;
static uint32_t moved_from, moved_to;
static void Pmr171ChanUi_FreqMoved(uint32_t from, uint32_t to) { moved_calls++; moved_from = from; moved_to = to; }

#include SETSTATE

int main(void)
{
    static const BandInfo b80 = { 0 };
    ts.band = &b80;
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.u.state_set.mask = OPROTO_SET_RX;
    m.u.state_set.v.rx_hz = 14360000u;
    df.tune_new = 3573000u;
    CHECK(set_state(&m, 1));
    CHECK(tune_calls == 1 && tuned_hz == 14360000u);       /* through the band move */
    CHECK(df.tune_new == 3573000u);                         /* not the dial alone */
    CHECK(moved_calls == 1 && moved_from == 3573000u && moved_to == 14360000u);   /* review-251b R1: a real move */
    moved_calls = 0; tune_calls = 0; m.u.state_set.v.rx_hz = 3573000u;           /* the frequency it is on */
    CHECK(set_state(&m, 5) && moved_calls == 1 && moved_from == 3573000u && moved_to == 3573000u);
    tune_calls = 0; m.u.state_set.v.rx_hz = 14360000u;

    tune_calls = 0;                                         /* keyed: refused, nothing moves */
    port0.ctl.busy = 1;
    CHECK(!set_state(&m, 2) && errors == 1 && tune_calls == 0);
    port0.ctl.busy = 0;

    split = 1;                                              /* split: TX goes to the new band's other VFO */
    m.u.state_set.mask = OPROTO_SET_RX | OPROTO_SET_TX;
    m.u.state_set.v.tx_hz = 14365000u;
    CHECK(set_state(&m, 3) && tune_calls == 1 && tx_after_tune && other.dial_value == 14365000u);

    tune_calls = 0;                                         /* no RX in the mask: no band move */
    m.u.state_set.mask = OPROTO_SET_TX;
    CHECK(set_state(&m, 4) && tune_calls == 0);

    m.u.state_set.mask = OPROTO_SET_STEP;                   /* steps-usb: 26-30 reach the setter, which holds */
    for (unsigned s = 1; s <= 30; s++) {                    /* a step to the model's own 1-PMR171_POWER_STEPS */
        set_step = -1;                                      /* (radio-rx-3 R4: 26-30 read back 25) */
        m.u.state_set.v.power_step = (uint8_t)s;
        CHECK(set_state(&m, (uint8_t)(4 + s)) && set_step == (int)s);
    }

    printf("setstate glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
