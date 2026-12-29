/* dial-fix: the link's STATE_SET (set_state, pmr171_oproto_glue.c, cut out by the Makefile) moves
 * the band memory with the frequency, as a typed frequency does (Pmr171UiKeys_TuneBand), so the
 * saves go to the band tuned. radio-check-8 row 1: 14.360 MHz saved in 80 m's memory. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "wattset.h"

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
static struct { struct opctl ctl; struct oproto_state last_state; } port0, *P = &port0;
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
static bool link_mode;                                  /* a mode the link knows */
static int mode_taken;                                  /* and the radio takes */
static bool cat_rsel_from_link(uint8_t mode, struct cat_rsel *s) { (void)mode; (void)s; return link_mode; }
static int Pmr171Cat_ModeTaken(const struct cat_rsel *s) { (void)s; return mode_taken; }
static void mode_seen(void);
static bool Pmr171Cat_ModeApply(const struct cat_rsel *s, int how) { (void)s; (void)how; mode_seen(); return false; }
static void UiDriver_UpdateDisplayAfterParamChange(void) {}
static int cw_named = -1;                               /* cat-b9: the code CW was named by, told after the mode */
static bool is_vfo_b(void) { return false; }
static void Pmr171Cat_CwTold(int link, int b, uint8_t code) { cw_named = link == 1 && b == 0 ? code : -2; }
static void set_filter(uint32_t hz) { (void)hz; }
static int in_steps_now;
static const lvls_t *RadioManagement_PowerLevels(void) { return in_steps_now ? NULL : &mchf_power_levelsInfo; }
static int set_step = -1;                               /* steps-usb: the step the link passed the setter */
static int RadioManagement_SetPowerStep(uint8_t st) { set_step = st; return 0; }
static int set_applies, power_after;                    /* fix-374: the move applied before the message's power */
static void RadioManagement_SetPowerLevel(const BandInfo *b, power_level_t l) { (void)b; (void)l; power_after = set_applies; }
static int hand, hand_tune = -1, hand_mode = -1, hand_apply = -1, dial_calls;   /* app-hand: whose set it is, as the band move and the mode saw it */
static void Pmr171ModeKey_Hand(int on) { hand = on; }
static void Pmr171UiKeys_TuneDial(uint32_t hz) { dial_calls++; tuned_hz = hz; hand_tune = hand; }
static void Pmr171UiKeys_TuneBand(uint32_t hz) { hand_tune = hand; tune_calls++; tuned_hz = hz; }   /* the band move; df.tune_new not set here */

static int moved_calls, stops;
static uint32_t moved_from, moved_to;
static void Pmr171ChanUi_FreqMoved(uint32_t from, uint32_t to) { moved_calls++; moved_from = from; moved_to = to; }

/* scan-remote-stop: a frequency or a mode ends a running scan first; its end may move the dial */
static uint32_t stop_hz;
#define PMR171_REMOTE_MODE 0u
static uint32_t asked_hz;
static int applied_at_tune;
static int Pmr171ChanUi_RemoteSet(uint32_t hz) { stops++; asked_hz = hz; if (stop_hz) df.tune_new = stop_hz; return 0; }
static void Pmr171ChanUi_RemoteApply(void) { hand_apply = hand; set_applies++; applied_at_tune = tune_calls; }

/* fix-374-2: a power ends a scan first, as RemoteWill's level; the TX frequency through RemoteB, split as before the end */
#define PMR171_RK_POWER 0x04u
#define PMR171_POWER_STEPS 30
static int wills, will_v = -1, b_split = -1, split_set;
static uint8_t RadioManagement_PowerStepTop(void) { return 25; }
static void Pmr171ChanUi_RemoteWill(uint8_t what, uint8_t v) { if (what == PMR171_RK_POWER) { wills++; will_v = v; } }
static int Pmr171ChanUi_SplitSet(void) { return split_set; }
static void Pmr171ChanUi_RemoteB(uint32_t hz, uint8_t s) { b_split = s; other_vfo()->dial_value = hz; }

static int watts_set = -1, watts_no;                    /* watts-power: the figure the link passed the setter; 1: it refuses */
static const char *Pmr171EepromCal_RemotePwrW(uint16_t dw) { if (watts_no) return "no"; watts_set = dw; return NULL; }
static void mode_seen(void) { hand_mode = hand; }
#include SETSTATE

/* app-hand: no field or 0 is a program's set; 1 a key or a typed frequency; 2 the dial, which moves no band memory */
static void by_hand(void)
{
    for (int by = -1; by <= 2; by++) {
        struct oproto_msg m;
        memset(&m, 0, sizeof m);
        m.type = OP_STATE_SET;
        m.u.state_set.mask = OPROTO_SET_RX | OPROTO_SET_MODE | (by < 0 ? 0u : OPROTO_SET_BY);
        m.u.state_set.by = by < 0 ? 0u : (uint8_t)by;
        m.u.state_set.v.rx_hz = 14230000u;
        m.u.state_set.v.mode = 3;
        cw_named = -1;
        const bool lm = link_mode;
        link_mode = true;
        const int t = tune_calls, d = dial_calls;
        hand_tune = hand_mode = hand_apply = -1;
        CHECK(set_state(&m, 1) && tuned_hz == 14230000u && hand == 0);
        CHECK(cw_named == 3);
        CHECK(hand_tune == (by > 0) && hand_mode == (by > 0) && hand_apply == (by > 0));
        CHECK(tune_calls - t == (by != 2) && dial_calls - d == (by == 2));
        m.u.state_set.mask &= (uint8_t)~OPROTO_SET_MODE;   /* side-lows: a frequency alone: the mark is off again after it too */
        hand_tune = hand_mode = -1;
        CHECK(set_state(&m, 1) && hand_tune == (by > 0) && hand_mode == -1 && hand == 0);
        link_mode = lm;
    }
}

/* watts-power: the fields sent, against the STATE last told: 0 nothing set, 1 the step, 2 the watts */
static int picked(uint8_t mask, uint8_t step, uint16_t dw, uint8_t told_step, uint16_t told_dw)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = OP_STATE_SET;
    m.u.state_set.mask = mask;
    m.u.state_set.v.power_step = step;
    m.u.state_set.v.power_dw = dw;
    port0.last_state.power_step = told_step;
    port0.last_state.power_dw = told_dw;
    set_step = watts_set = -1;
    const int w = wills;
    CHECK(set_state(&m, 60) == (watts_no == 0 || watts_set < 0 || set_step >= 0) || watts_no);
    CHECK(!(set_step >= 0 && watts_set >= 0) && (set_step < 0 || set_step == step) && (watts_set < 0 || watts_set == dw));
    CHECK(wills == w + (set_step >= 0));                /* the step's own end of a scan; the watts' is in their setter */
    return set_step >= 0 ? 1 : watts_set >= 0 ? 2 : 0;
}

static void t_watts(void)
{
    const uint8_t both = OPROTO_SET_STEP | OPROTO_SET_POWER;
    in_steps_now = 1;
    CHECK(picked(both, 8, 50, 8, 50) == 0);             /* a whole STATE sent back, in watts */
    CHECK(picked(both, 10, 0, 10, 0) == 0);             /* and by step */
    CHECK(picked(both, 9, 50, 8, 50) == 1);             /* an older app's step in it ends the watts */
    CHECK(picked(both, 8, 60, 8, 50) == 2);             /* a figure in it */
    CHECK(picked(both, 9, 60, 8, 50) == 2);             /* both changed: the watts */
    CHECK(picked(both, 10, 50, 10, 0) == 2);            /* from a step to watts */
    CHECK(picked(both, 8, 0, 8, 50) == 1);              /* watts taken out: by step */
    CHECK(picked(OPROTO_SET_STEP, 8, 0, 8, 50) == 1);   /* a step alone is always set */
    CHECK(picked(OPROTO_SET_POWER, 0, 50, 8, 50) == 2); /* watts alone too */
    CHECK(picked(OPROTO_SET_POWER, 0, 0, 8, 50) == 0);  /* but not 0 */
    watts_no = 1;
    errors = 0;
    CHECK(picked(OPROTO_SET_POWER, 0, 250, 8, 50) == 0 && errors == 1);
    CHECK(picked(both, 9, 250, 8, 50) == 0 && errors == 2);   /* refused: no step in its place */
    watts_no = 0;
    in_steps_now = 0;
}

static void power_and_tx(void)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.u.state_set.mask = OPROTO_SET_STEP;
    m.u.state_set.v.power_step = 12;
    wills = 0;
    CHECK(set_state(&m, 60) && wills == 0);                 /* not in steps: the setter refuses it, no scan ends */
    in_steps_now = 1;
    CHECK(set_state(&m, 61) && wills == 1 && will_v == 18);
    m.u.state_set.v.power_step = 28;                        /* held to the top, as the setter holds it */
    CHECK(set_state(&m, 62) && wills == 2 && will_v == 5);
    in_steps_now = 0;
    m.u.state_set.mask = OPROTO_SET_POWER;
    CHECK(set_state(&m, 63) && wills == 3);
    m.u.state_set.mask = OPROTO_SET_TX;
    m.u.state_set.v.tx_hz = 14080000u;
    split = 1; split_set = 0;                               /* a channel's split, told by STATE */
    CHECK(set_state(&m, 64) && b_split == 1 && other.dial_value == 14080000u);
    split = 0; split_set = 0; b_split = -1;                 /* without split TX is RX */
    CHECK(set_state(&m, 65) && b_split == -1);
    split_set = 1;                                          /* split on, lost with the scan's end: put back */
    CHECK(set_state(&m, 66) && b_split == 1);
    split_set = 0;
}

int main(void)
{
    by_hand();
    static const BandInfo b80 = { 0 };
    ts.band = &b80;
    power_and_tx();
    tune_calls = moved_calls = stops = set_applies = power_after = 0; other.dial_value = 0; set_step = -1;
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
    m.u.state_set.mask = OPROTO_SET_MODE;                   /* fix-368-4: the mode too, not left out in silence */
    CHECK(!set_state(&m, 6) && errors == 2);
    m.u.state_set.mask = OPROTO_SET_RX; errors = 1;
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

    stops = 0; stop_hz = 14100000u;                         /* scan-remote-stop */
    m.u.state_set.mask = OPROTO_SET_RX;
    tune_calls = set_applies = 0;
    CHECK(set_state(&m, 40) && stops == 1 && moved_from == 14100000u && asked_hz == m.u.state_set.v.rx_hz);
    CHECK(set_applies == 1 && applied_at_tune == 1);        /* fix-374: applied once the dial is set */
    m.u.state_set.mask = OPROTO_SET_MODE;
    CHECK(set_state(&m, 41) && stops == 1);                 /* a mode unknown or refused: the scan goes on */
    link_mode = true;
    CHECK(set_state(&m, 41) && stops == 1);
    link_mode = false; mode_taken = 1;
    CHECK(set_state(&m, 41) && stops == 1);
    link_mode = true;
    CHECK(set_state(&m, 41) && stops == 2 && asked_hz == PMR171_REMOTE_MODE);
    m.u.state_set.mask = OPROTO_SET_RX | OPROTO_SET_POWER;  /* one message: the power after the move is applied */
    set_applies = power_after = 0; stops = 1;
    CHECK(set_state(&m, 44) && stops == 2 && power_after == 1);
    m.u.state_set.mask = OPROTO_SET_TX | OPROTO_SET_STEP | OPROTO_SET_FILTER;   /* neither: the scan goes on */
    CHECK(set_state(&m, 42) && stops == 2);
    m.u.state_set.mask = OPROTO_SET_RX;                     /* refused: nothing changed, the scan neither */
    port0.ctl.busy = 1;
    CHECK(!set_state(&m, 43) && stops == 2);
    port0.ctl.busy = 0;

    t_watts();
    printf("setstate glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
