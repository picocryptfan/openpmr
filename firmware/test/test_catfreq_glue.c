/* dial-fix-2: CAT's frequency set (glue_set_freq, pmr171_cat_glue.c, cut out by the Makefile) moves
 * the band memory with the frequency, as the link's STATE_SET does (Pmr171UiKeys_TuneBand), unless the
 * CAT sandbox is on; keyed it does nothing (review-fixes); the other VFO is written after the move, in the new band. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define FLAGS1_CAT_IN_SANDBOX 0x0100
typedef struct { uint8_t band_mode; } BandInfo;
static BandInfo band_now;
static struct { uint32_t flags1; uint8_t txrx_mode, dmod_mode, ptt_req; const BandInfo *band; } ts = { .band = &band_now };
static int carrier;                 /* a tune or the sweep, between two of its key-ups */
static int Pmr171PttStop_OnAir(void) { return ts.txrx_mode == TRX_MODE_TX || carrier; }
static struct { uint32_t tune_new; } df;
typedef struct { uint32_t dial_value; uint8_t decod_mode; } VfoReg;
static VfoReg other;
static void Pmr171ModeKey_Prog(int on) { (void)on; }   /* sb-pick: test_modeset_glue runs the real one */
static int oth_named = -1;
static void Pmr171ModeKey_ProgOther(uint16_t dm, int is_new) { (void)dm; oth_named = is_new; }   /* side-lows: the same */
static int on_b, tune_calls, notes, oth_after_tune;
static uint32_t tuned_hz;
static bool is_vfo_b(void) { return on_b; }
static uint32_t freq_delta(void) { return 0; }
static void sandbox_note(void) { notes++; }
static VfoReg *other_vfo(void) { oth_after_tune = tune_calls > 0; return &other; }
static void Pmr171UiKeys_TuneBand(uint32_t hz) { tune_calls++; tuned_hz = hz; }   /* the band move; df.tune_new not set here */
static int keeps;   /* am-level: the band moves that keep the mode a program just set */
static void Pmr171UiKeys_TuneBandKeep(uint32_t hz) { keeps++; Pmr171UiKeys_TuneBand(hz); }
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
static void Pmr171Cat_CwTold(int link, int b, uint8_t code) { (void)link; (void)b; (void)code; }   /* test_modeset_glue */
static void Pmr171Cat_ModeNow(uint8_t mode, struct cat_rsel *s) { s->mode = now_mode = mode; }
static uint8_t Pmr171Cat_ModeDemod(uint8_t m) { return m; }
static bool cat_rsel_from_cat(uint8_t m, struct cat_rsel *s) { if (m > 9) return false; s->mode = m; return true; }
static int Pmr171Cat_ModeTaken(const struct cat_rsel *w) { (void)w; return taken; }
static int Pmr171Cat_ModeApply(const struct cat_rsel *w, int named) { (void)named; ts.dmod_mode = w->mode; applies++; return 1; }
static void UiDriver_UpdateDisplayAfterParamChange(void) {}
#define BAND_MODE_160 16
#define BAND_MODE_4 10   /* stock-gaps: 0x1D 14 to 16 */
#define BAND_MODE_2200 14
#define BAND_MODE_630 15
static int get_active_vfo(void) { return 0; }
static uint8_t last_band;
/* stock-gaps: 0x0C's sleep */
static volatile uint8_t pmr171_cat_asleep;
static int letting_go, sending, wspr;
static int RadioManagement_LettingGo(void) { return letting_go; }
static int Pmr171PttStop_Sending(void) { return sending; }
static int Pmr171WsprTx_Sending(void) { return wspr; }
static void UiDriver_SelectBandMemory(int v, uint8_t b) { (void)v; last_band = b; bands++; df.tune_new = 21074000u; }

#include CATFREQ

/* am-level: 0x0A then 0x09: the mode holds through the next frequency, then the band's side is picked again */
static void test_mode_then_freq(void)
{
#define FRESH() do { cat_kept = cat_kept_m[0] = cat_kept_m[1] = 0; stop_hz = 0; chan_tx = split_set = on_b = carrier = 0; taken = 1; ts.flags1 = 0; ts.txrx_mode = 0; \
                     keeps = 0; tune_calls = 0; ts.dmod_mode = 1; df.tune_new = 14200000u; band_now.band_mode = 5; \
                     other.decod_mode = 1; other.dial_value = 14250000u; } while (0)
    FRESH(); glue_set_freq(7150000u, 0);                      /* no mode set: the band's side */
    CHECK(tune_calls == 1 && keeps == 0);
    FRESH(); glue_set_mode(1, 1); glue_set_freq(7150000u, 0); /* the mode in use set again counts too */
    CHECK(tune_calls == 1 && keeps == 1);
    glue_set_freq(3700000u, 0);                               /* only the next one */
    CHECK(tune_calls == 2 && keeps == 1);
    FRESH(); glue_set_mode(3, 1); glue_set_freq(14200000u, 0);/* the dial it is on is no new frequency */
    CHECK(tune_calls == 0); glue_set_freq(7150000u, 0); CHECK(keeps == 1);
    FRESH(); glue_set_mode(1, 77); glue_set_freq(7150000u, 0);/* Hamlib's 0xFF for the other VFO */
    CHECK(keeps == 1);
    FRESH(); glue_set_mode(1, 0); glue_set_freq(7150000u, 0); /* the other VFO's mode set, this one's sent as read */
    CHECK(tune_calls == 1 && keeps == 0);
    FRESH(); glue_set_mode(3, 0); glue_set_freq(7150000u, 0); /* side-lows: both new: this one's is a set all the same */
    CHECK(keeps == 1 && ts.dmod_mode == 3 && other.decod_mode == 0 && oth_named == 1);
    FRESH(); cat_kept_m[1] = 1u; glue_set_mode(1, 0); glue_set_freq(7150000u, 0);   /* the other VFO's as the program knew it, new to */
    CHECK(keeps == 1 && other.decod_mode == 0);              /* the radio since the band moved: this one's is the set */
    FRESH(); cat_kept_m[1] = 2u; glue_set_mode(1, 0); glue_set_freq(7150000u, 0);   /* and not as it knew it: the other one's */
    CHECK(keeps == 0 && other.decod_mode == 0);
    FRESH(); glue_set_mode(1, 1); ts.dmod_mode = 0; glue_set_freq(7150000u, 0);      /* the user's pick since */
    CHECK(tune_calls == 1 && keeps == 0);
    FRESH(); glue_set_mode(1, 1); band_now.band_mode = 7; glue_set_freq(7150000u, 0);/* a band change since */
    CHECK(tune_calls == 1 && keeps == 0);
    FRESH(); glue_set_mode(77, 1); glue_set_freq(7150000u, 0);                       /* no mode of the radio's */
    CHECK(tune_calls == 1 && keeps == 0);
    /* am-level-2: the dial or the band moved by hand since, and back: seen by the main loop's passes in between */
    FRESH(); glue_set_mode(1, 1); (void)cat_kept_now(); (void)cat_kept_now(); glue_set_freq(7150000u, 0);
    CHECK(keeps == 1);                                                               /* passes with no move */
    FRESH(); glue_set_mode(1, 1); df.tune_new += 100u; (void)cat_kept_now(); df.tune_new -= 100u; glue_set_freq(7150000u, 0);
    CHECK(tune_calls == 1 && keeps == 0);
    FRESH(); glue_set_mode(1, 1); df.tune_new = 7100000u; band_now.band_mode = 1; (void)cat_kept_now();
    df.tune_new = 14200000u; band_now.band_mode = 5; glue_set_freq(7150000u, 0);
    CHECK(tune_calls == 1 && keeps == 0);
    FRESH(); glue_set_mode(1, 1); df.tune_new += 100u; glue_set_freq(7150000u, 0);   /* moved in the same pass */
    CHECK(tune_calls == 1 && keeps == 0);
}

/* CAT 0x33's own line in glue_cw_ctl: the stock's sound source is Settings' USB row */
enum { CWP_C33, PMR171_USB_SDR_AUDIO = 0, PMR171_USB_SDR_IQ };
static uint8_t pmr171_usb_sdr;
static void set_33(int32_t f)
{
    switch ((int)CWP_C33) {
#include CATFREQ_33
    }
}

static void test_sleep_and_bands(void)
{
    set_33(2); CHECK(pmr171_usb_sdr == PMR171_USB_SDR_IQ);
    set_33(1); CHECK(pmr171_usb_sdr == PMR171_USB_SDR_AUDIO);
    static const uint8_t to[17] = { 16, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 10, 14, 15 };   /* UHSDR's ids, by the stock's slot */
    for (uint8_t b = 0; b < 17; b++) {
        glue_set_band(b);
        CHECK(last_band == to[b]);
    }
    glue_sleep(1);
    CHECK(pmr171_cat_asleep == 1);
    glue_sleep(1);
    CHECK(pmr171_cat_asleep == 1);                          /* asked twice: asleep still */
    glue_sleep(0);
    CHECK(pmr171_cat_asleep == 0);
    /* refused while anything sends, waits to, or has asked for TX; taken as an over ends */
    ts.txrx_mode = TRX_MODE_TX; glue_sleep(1); CHECK(pmr171_cat_asleep == 0);
    letting_go = 1; glue_sleep(1); CHECK(pmr171_cat_asleep == 1); glue_sleep(0);
    letting_go = 0; ts.txrx_mode = TRX_MODE_RX;
    sending = 1; glue_sleep(1); CHECK(pmr171_cat_asleep == 0); sending = 0;
    wspr = 1; glue_sleep(1); CHECK(pmr171_cat_asleep == 0); wspr = 0;
    ts.ptt_req = 1; glue_sleep(1); CHECK(pmr171_cat_asleep == 0); ts.ptt_req = 0;
    stops = bands = 0;
}

int main(void)
{
    test_sleep_and_bands();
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
    glue_set_band(17);                                      /* no such band */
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

    test_mode_then_freq();
    printf("catfreq glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
