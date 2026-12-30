/* ctl-vfo-2: the link's radio(), fill_state() and vfo_ctl(), lifted from pmr171_oproto_glue.c by awk (Makefile),
 * on stubs.  (1) The pre-key-up check and STATE's tx_hz carry XIT and the tuning clamp, as the key-up adds them
 * before every TX check (radio_management.c, dead-keys and tx-fix).  (2) A=B is refused with ERROR 7 whenever the
 * radio's own A=B test (UiDriver_AbCopyKeyed) refuses, not only when opctl_may_retune does. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "opctl.h"
#include "txpolicy.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define TRX_MODE_TX 1
#define AUDIO_FILTER_PATH_NUM 1
typedef struct { uint8_t band_mode; } BandInfo;
static struct { uint8_t dmod_mode, txrx_mode, filter_path; bool ptt_req; int32_t power, rit_value; const BandInfo *band; } ts;
static struct { uint32_t tune_new; } df;
typedef struct { uint32_t dial_value; } VfoReg;
static VfoReg other;
static const struct { uint32_t width; } FilterInfo[1] = { { 2400 } };
static const struct { uint8_t id; } FilterPathInfo[1] = { { 0 } };
static bool pmr171_region_lock;
static struct { struct opctl ctl; } port0, *P = &port0;
enum { P171_UA_SWAP = 1, P171_UA_COPY = 2 };

static int split, vfo_b, xit_hz, ab_keyed, clamps, errors, last_error, actions, last_action;
static uint32_t clamp_hi = 0xFFFFFFFFu;
int32_t Pmr171UiKeys_XitHz(void) { return xit_hz; }
bool UiDriver_AbCopyKeyed(void) { return ab_keyed != 0; }   /* ui_driver.c: the A=B key's own test */
static uint32_t Pmr171Tune_Clamp(uint32_t hz) { clamps++; return hz > clamp_hi ? clamp_hi : hz; }
static uint32_t freq_delta(void) { return 0; }
static bool is_splitmode(void) { return split != 0; }
static bool is_vfo_b(void) { return vfo_b != 0; }
static VfoReg *other_vfo(void) { return &other; }
static uint8_t mode_out(void) { return 0; }
static bool RadioManagement_IsTxDisabled(void) { return false; }
static const int mchf_power_levelsInfo, step_levels;
static const int *levels = &mchf_power_levelsInfo;
static const int *RadioManagement_PowerLevels(void) { return levels; }
static uint16_t pmr171_pwr_w;
static uint16_t Pmr171EepromCal_PwrSetDw(uint32_t hz) { return hz >= 118000000u ? 25u : pmr171_pwr_w; }     /* vu-watts: 2 m and 70 cm hold their own */
                             /* watts-power */
static uint32_t tick, held_asked, held_hz;             /* full-power: what holds the power, asked four times a second */
static uint8_t held_by;
static uint32_t HAL_GetTick(void) { return tick; }
static uint8_t Pmr171EepromCal_HeldBy(uint32_t hz, int8_t *c) { held_asked++; held_hz = hz; *c = held_by == OPROTO_HELD_HEAT ? 57 : 0; return held_by; }
static uint8_t RadioManagement_PowerStepSet(void) { return 0; }
static uint8_t RadioManagement_PowerStepUse(uint8_t s) { return s; }
static uint8_t RadioManagement_PowerStepTopIn(int fm) { (void)fm; return 0; }
static int ab_wait;
static int Pmr171ChanUi_AbBusy(void) { return ab_wait; }   /* a scan, or a request not yet applied */
#define RadioManagement_LettingGo() false   /* app-hand: no release waits here: test_pttend */
#define CatDriver_CatPttActive() false
#define Board_PttDahLinePressed() false
static bool Pmr171PttStop_ProgramWaits(void) { return false; }   /* no carrier and no program's send waits here */
static int carrier;
static bool Pmr171PttStop_Carrier(void) { return carrier != 0; }   /* TUNE, a tune, the sweep: on the air */
static int on_air;
static bool Pmr171PttStop_OnAir(void) { return on_air != 0; }
static int tx_keyed, sending;
static int Pmr171TxRefuse_Keyed(void) { return tx_keyed; }         /* a key-up held on any route */
static bool Pmr171PttStop_Sending(void) { return sending != 0; }   /* a send in hand, between two key-ups too */
static uint32_t asked_hz;                               /* the TX check, on 20 m's own limits */
static uint8_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t mode)
{
    (void)mode; asked_hz = hz;
    return hz >= 14000000u && hz <= 14350000u ? 0 : (uint8_t)TXP_REFUSED_REGION_BAND;
}
static uint8_t tx_protect(void *ctx) { (void)ctx; return 0; }
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { (void)type; (void)seq; errors++; last_error = code; }
static void UiDriver_Pmr171Action(int a) { actions++; last_action = a; }
static void Pmr171Cat_SetSplit(bool on) { split = on; }
static void Pmr171MainView_Refresh(void) {}
static void Pmr171UiKeys_SetRit(int16_t s) { (void)s; }
static void Pmr171UiKeys_SetXit(int16_t s) { (void)s; }

#include VFOCTL

int main(void)
{
    static const BandInfo b20 = { 0 };
    ts.band = &b20;
    struct opctl_radio r;
    struct oproto_msg m;

    df.tune_new = 14349000u;                       /* XIT +1200: the key-up checks 14.350200 */
    other.dial_value = 14200000u;
    xit_hz = 1200;
    radio(&r);
    CHECK(r.rx_hz == 14350200u && r.tx_hz == 14201200u && clamps == 2);
    xit_hz = -1200; split = 1;
    radio(&r);
    CHECK(r.split && r.tx_hz == 14198800u && r.rx_hz == 14347800u);
    clamp_hi = 14200000u;                          /* the tuning clamp, after XIT, as the key-up */
    radio(&r);
    CHECK(r.tx_hz == 14198800u && r.rx_hz == 14200000u);
    clamp_hi = 0xFFFFFFFFu;

    /* vu-join: the link's PTT asks the TX check at the frequency the key-up goes out on, XIT in it once: at 20 m's
     * edges, on either VFO (df.tune_new is the one in use) and in split. As opctl asks it. */
    static const struct { uint32_t dial, other; int split, xit; uint32_t out; bool ok; } edge[] = {
        { 14348500u, 14100000u, 0, 1000, 14349500u, true }, { 14349500u, 14100000u, 0, 1000, 14350500u, false },
        { 14001500u, 14100000u, 0, -1000, 14000500u, true }, { 14000500u, 14100000u, 0, -1000, 13999500u, false },
        { 14100000u, 14348500u, 1, 1000, 14349500u, true }, { 14100000u, 14349500u, 1, 1000, 14350500u, false },
        { 14349500u, 14100000u, 1, 1000, 14101000u, true }, { 14348500u, 14100000u, 0, 0, 14348500u, true } };
    for (vfo_b = 0; vfo_b < 2; vfo_b++)
        for (unsigned i = 0; i < sizeof edge / sizeof edge[0]; i++) {
            df.tune_new = edge[i].dial; other.dial_value = edge[i].other; split = edge[i].split; xit_hz = edge[i].xit;
            radio(&r);
            CHECK((r.policy(r.ctx, r.split ? r.tx_hz : r.rx_hz) == 0) == edge[i].ok && asked_hz == edge[i].out);
        }
    vfo_b = 0; df.tune_new = 14349000u; other.dial_value = 14200000u;

    struct oproto_state s;                         /* STATE: tx_hz is what a key-up keys */
    split = 0; xit_hz = 1200;
    fill_state(&s);
    CHECK(s.rx_hz == 14349000u && s.tx_hz == 14350200u && s.xit_hz == 1200);
    split = 1;
    fill_state(&s);
    CHECK(s.rx_hz == 14349000u && s.tx_hz == 14201200u);
    split = 0; xit_hz = 0;
    fill_state(&s);
    CHECK(s.tx_hz == 14349000u);

    /* full-power: STATE says what holds the power at the frequency a key-up keys; asked again after 250 ms or a move */
    CHECK(s.held == OPROTO_HELD_NO && held_hz == 14349000u);
    held_by = OPROTO_HELD_HEAT; held_asked = 0; tick += 249u;
    fill_state(&s); CHECK(s.held == OPROTO_HELD_NO && held_asked == 0u);
    tick += 1u;
    fill_state(&s); CHECK(s.held == OPROTO_HELD_HEAT && s.held_c == 57 && held_asked == 1u);
    held_by = OPROTO_HELD_NO; xit_hz = 100;
    fill_state(&s); CHECK(s.held == OPROTO_HELD_NO && s.held_c == 0 && held_hz == 14349100u);
    xit_hz = 0;

    /* review-app-next-1, finding 2: on the air df.tune_new is the TX frequency itself (XIT and the clamp taken at the
     * key-up; in split the TX VFO), so STATE says it as it is, and so does the check of a link's PTT that comes over
     * a tune's carrier */
    static const struct { int split, xit; uint32_t on_air; } keyed[] = {
        { 0, 1200, 14350200u }, { 0, -1200, 14347800u }, { 0, 0, 14349000u },
        { 1, 1200, 14201200u }, { 1, -1200, 14198800u }, { 1, 0, 14200000u } };
    ts.txrx_mode = TRX_MODE_TX;
    for (unsigned i = 0; i < sizeof keyed / sizeof keyed[0]; i++) {
        split = keyed[i].split; xit_hz = keyed[i].xit; df.tune_new = keyed[i].on_air;
        fill_state(&s);
        CHECK(s.tx_hz == keyed[i].on_air && (s.flags & 1u) && s.xit_hz == keyed[i].xit);
        carrier = 1;
        radio(&r);
        carrier = 0;
        CHECK(!r.tx && (r.split ? r.tx_hz : r.rx_hz) == keyed[i].on_air);
    }
    ts.txrx_mode = 0; split = 0; xit_hz = 0; df.tune_new = 14349000u;

    memset(&m, 0, sizeof m);                       /* A=B: done when the radio's own test lets it */
    m.type = OP_VFO_CTL; m.u.vfo_ctl.action = OPROTO_VFO_COPY;
    CHECK(vfo_ctl(&m, 1) && actions == 1 && last_action == P171_UA_COPY && errors == 0);
    ab_keyed = 1;                                  /* tuning, another port's PTT, VOX: ERROR 7, nothing done */
    actions = 0;
    CHECK(!vfo_ctl(&m, 2) && actions == 0 && errors == 1 && last_error == OPE_BUSY);
    m.u.vfo_ctl.action = OPROTO_VFO_SWAP;          /* A/B: not the A=B key's test, but the rules below */
    CHECK(vfo_ctl(&m, 3) && actions == 1 && last_action == P171_UA_SWAP);
    ab_keyed = 0; errors = 0; actions = 0;
    ts.ptt_req = true;                             /* a key-up asked for: every action busy */
    m.u.vfo_ctl.action = OPROTO_VFO_COPY;
    CHECK(!vfo_ctl(&m, 4) && actions == 0 && last_error == OPE_BUSY);

    ts.ptt_req = false; errors = 0; ab_wait = 1;   /* the radio would refuse a swap or A=B: ERROR 7, split and offsets go on */
    static const uint8_t moves[] = { OPROTO_VFO_SWAP, OPROTO_VFO_B, OPROTO_VFO_COPY };
    for (unsigned i = 0; i < sizeof moves; i++) {
        m.u.vfo_ctl.action = moves[i];
        CHECK(!vfo_ctl(&m, 6) && last_error == OPE_BUSY && actions == 0 && errors == (int)i + 1);
    }
    m.u.vfo_ctl.action = OPROTO_VFO_A;             /* on A already: nothing to refuse */
    CHECK(vfo_ctl(&m, 6) && actions == 0);
    m.u.vfo_ctl.action = OPROTO_VFO_SPLIT; m.u.vfo_ctl.value = 1;
    CHECK(vfo_ctl(&m, 6) && split == 1 && errors == 3);
    ab_wait = 0; errors = 0;
    ts.ptt_req = false; errors = 0;                /* a carrier on the air (TUNE, a tune, the sweep): every action busy */
    on_air = 1;
    static const uint8_t all[] = { OPROTO_VFO_SWAP, OPROTO_VFO_A, OPROTO_VFO_B, OPROTO_VFO_COPY, OPROTO_VFO_SPLIT, OPROTO_VFO_RIT, OPROTO_VFO_XIT };
    for (unsigned i = 0; i < sizeof all; i++) {
        m.u.vfo_ctl.action = all[i]; m.u.vfo_ctl.value = 0;
        CHECK(!vfo_ctl(&m, 5) && errors == (int)i + 1 && last_error == OPE_BUSY && actions == 0);
    }
    on_air = 0;
    /* Aram's review of #414: PTT held by CAT, Bluetooth, VOX or the keyer, or typed CW between its elements or FT8 before
     * its slot: the next key-up would move, so every action is busy, as a scan's start is; after it, taken */
    for (int how = 0; how < 3; how++) {
        tx_keyed = how == 0; sending = how == 1; split = 0; errors = 0; actions = 0;
        for (unsigned i = 0; i < sizeof all; i++) {
            m.u.vfo_ctl.action = all[i]; m.u.vfo_ctl.value = all[i] == OPROTO_VFO_SPLIT;
            CHECK(vfo_ctl(&m, 7) == (how == 2) && errors == (how == 2 ? 0 : (int)i + 1));
        }
        CHECK(split == (how == 2) && (how == 2 || (last_error == OPE_BUSY && actions == 0)));
    }
    tx_keyed = sending = split = 0; errors = 0; actions = 0;

    struct oproto_state ws;                             /* watts-power: STATE tells the watts set, 0 by step */
    ts.power = 5000; pmr171_pwr_w = 73;
    fill_state(&ws); CHECK(ws.power_dw == 50);          /* UHSDR's levels: theirs */
    levels = &step_levels;
    fill_state(&ws); CHECK(ws.power_dw == 73);
    { const uint32_t was = df.tune_new; df.tune_new = 146520000u; fill_state(&ws); CHECK(ws.power_dw == 25); df.tune_new = was; }    /* vu-watts: the band's own there */
    pmr171_pwr_w = 0;
    fill_state(&ws); CHECK(ws.power_dw == 0);
    levels = &mchf_power_levelsInfo;
    printf("vfoctl glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
