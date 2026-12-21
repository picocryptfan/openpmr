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
static uint8_t RadioManagement_PowerStepSet(void) { return 0; }
static uint8_t tx_policy(void *ctx, uint32_t hz) { (void)ctx; (void)hz; return 0; }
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

    memset(&m, 0, sizeof m);                       /* A=B: done when the radio's own test lets it */
    m.type = OP_VFO_CTL; m.u.vfo_ctl.action = OPROTO_VFO_COPY;
    CHECK(vfo_ctl(&m, 1) && actions == 1 && last_action == P171_UA_COPY && errors == 0);
    ab_keyed = 1;                                  /* tuning, another port's PTT, VOX: ERROR 7, nothing done */
    actions = 0;
    CHECK(!vfo_ctl(&m, 2) && actions == 0 && errors == 1 && last_error == OPE_BUSY);
    m.u.vfo_ctl.action = OPROTO_VFO_SWAP;          /* A/B keeps its own rule: opctl_may_retune only */
    CHECK(vfo_ctl(&m, 3) && actions == 1 && last_action == P171_UA_SWAP);
    ab_keyed = 0; errors = 0; actions = 0;
    ts.ptt_req = true;                             /* a key-up asked for: every action busy */
    m.u.vfo_ctl.action = OPROTO_VFO_COPY;
    CHECK(!vfo_ctl(&m, 4) && actions == 0 && last_error == OPE_BUSY);

    printf("vfoctl glue: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
