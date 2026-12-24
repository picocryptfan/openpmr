/* ft8-stall-4: the keyed refusals at their sites, cut from the glue by name (firmware/Makefile):
 * the link's FT8_CTL and JS8_CTL, setting 523 (ST_R_FT8), the keypad's typed frequency and the
 * band list's pick, and the key poll's list, panel and apps grid open and close. Each refuses
 * while keyed or tuning and lets a stop through; the band refusal compares with the band of the
 * frequency the radio is on, which the dial and the memories move without ts.band. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "uikeys.h"
#include "settings.h"
#include "txrefuse.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int keyed;
static int Pmr171TxRefuse_Keyed(void) { return keyed; }
static uint8_t pmr171_ft8_mode;
#define WAS 0x5Au
static int sides;   /* the side set after a start, from the mode before it */
static unsigned Pmr171ModeKey_Now(void) { return WAS; }
static void Pmr171ModeKey_DecSide(unsigned was) { if (was == WAS) sides++; }

/* the link (pmr171_oproto_glue.c) */
#define JS8_MODE_FIRST 3u
static int errs, last_err, replies, ft8_set = -1, js8_set = -1;
static struct { bool ft8_on; } port, *P = &port;
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { (void)type; (void)seq; errs++; last_err = code; }
static void reply_send(const struct oproto_msg *a, uint8_t seq) { (void)a; (void)seq; replies++; }
#define Pmr171Ft8_SetMode(v) (ft8_set = (int)(v))
#define Pmr171Ft8_SetUtc(u) ((void)(u))
#define Pmr171Ft8_State(c, u, s) ((void)(c), (void)(u), (void)(s), 0)
#define Pmr171Js8_SetCtl(md, off) (js8_set = (int)(md), (void)(off))
#define Pmr171Js8_Ctl(md, off) ((void)(md), (void)(off))
static void link_msg(const struct oproto_msg *m, uint8_t seq)
{
    switch (m->type)
    {
#include RFG_LINK
    default: break;
    }
}

/* setting 523 (pmr171_uiapps_glue.c) */
static const char busy[] = "Not while transmitting";
static const char *refused;
static int row_ft8(unsigned v)
{
    refused = NULL;
    switch (ST_R_FT8)
    {
#include RFG_523
    default: break;
    }
    return 0;
}

/* the Decoder row, setting 540 */
static uint8_t pmr171_decoder;
static int row_decoder(unsigned v)
{
    refused = NULL;
    switch (ST_R_DECODER)
    {
#include RFG_540
    default: break;
    }
    return 0;
}

/* the keys (pmr171_uikeys_glue.c) */
typedef struct { uint32_t lo, hi; } BandInfo;
static const BandInfo b40 = { 7000000u, 7300000u }, b20 = { 14000000u, 14350000u }, gen = { 0u, 0u };
static const BandInfo *RadioManagement_GetBand(uint32_t hz)
{
    if (hz >= b40.lo && hz < b40.hi) return &b40;
    if (hz >= b20.lo && hz < b20.hi) return &b20;
    return &gen;
}
static struct { const BandInfo *band; } ts = { &b40 };
static struct { uint32_t tune_new; } df = { 7074000u };
static uk_state_t st;
static uint32_t moved_to, picked;
static void band_to(uint64_t hz, bool jump) { (void)jump; moved_to = (uint32_t)hz; }
static void band_pick(uint32_t hz) { picked = hz; }
static int Pmr171ModeKey_Set(unsigned m) { (void)m; return 1; }
static void key_act(uk_out_t o)
{
    switch (o.act)
    {
#include RFG_KEYS
    default: break;
    }
}

static void link_case(uint8_t type, unsigned mode, bool want_err)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    if (type == OP_FT8_CTL) m.u.ft8.mode = (uint8_t)mode; else m.u.js8_ctl.mode = (uint8_t)mode;
    errs = 0; replies = 0; ft8_set = js8_set = -1;
    link_msg(&m, 1);
    CHECK(errs == (want_err ? 1 : 0));
    CHECK(!want_err || last_err == OPE_BUSY);
    CHECK(replies == (want_err ? 0 : 1));
    if (type == OP_FT8_CTL) CHECK(ft8_set == (want_err ? -1 : (int)mode));
    else CHECK(js8_set == (want_err ? -1 : (int)mode));
}

static void key_case(unsigned act, uint32_t hz, bool want_refused)
{
    moved_to = picked = 0; st.msg = NULL;
    key_act((uk_out_t){ .act = (uint8_t)act, .hz = hz });
    const uint32_t got = act == UK_A_SET_FREQ ? moved_to : picked;
    CHECK(got == (want_refused ? 0u : hz));
    CHECK((st.msg != NULL) == want_refused);
}

int main(void)
{
    /* the link: a new decoder refused while keyed, a stop (0) and the one running let through */
    pmr171_ft8_mode = 0; keyed = 1;
    link_case(OP_FT8_CTL, 1, true);
    link_case(OP_FT8_CTL, 0, false);
    link_case(OP_JS8_CTL, 1, true);
    link_case(OP_JS8_CTL, 0, false);
    pmr171_ft8_mode = JS8_MODE_FIRST;   /* JS8 Normal running: its own mode again is no new decoder */
    link_case(OP_JS8_CTL, 1, false);
    keyed = 0; pmr171_ft8_mode = 0;
    sides = 0;
    link_case(OP_FT8_CTL, 1, false);
    link_case(OP_JS8_CTL, 2, false);
    CHECK(sides == 2);

    /* setting 523 */
    keyed = 1; pmr171_ft8_mode = 0;
    CHECK(row_ft8(1) == 1 && refused == busy && pmr171_ft8_mode == 0);
    CHECK(row_ft8(0) == 0 && refused == NULL && pmr171_ft8_mode == 0);
    pmr171_ft8_mode = 1;
    CHECK(row_ft8(0) == 0 && pmr171_ft8_mode == 0);   /* the stop goes through while keyed */
    keyed = 0;
    sides = 0;
    CHECK(row_ft8(2) == 0 && pmr171_ft8_mode == 2 && sides == 1);

    /* setting 540, the Decoder row: the same (review-n10 3) */
    keyed = 1; pmr171_decoder = 0; sides = 0;
    CHECK(row_decoder(2) == 1 && refused == busy && pmr171_decoder == 0 && sides == 0);
    pmr171_decoder = 6;
    CHECK(row_decoder(1) == 1 && refused == busy && pmr171_decoder == 6);   /* another one */
    CHECK(row_decoder(6) == 0 && refused == NULL && pmr171_decoder == 6);
    CHECK(row_decoder(0) == 0 && refused == NULL && pmr171_decoder == 0);   /* the stop goes through */
    keyed = 0; sides = 0;
    CHECK(row_decoder(2) == 0 && pmr171_decoder == 2 && sides == 1);

    /* the keys: ts.band says 40 m, but the dial (or a memory) has the radio on 20 m */
    ts.band = &b40; df.tune_new = 14074000u; keyed = 1;
    key_case(UK_A_SET_FREQ, 14200000u, false);   /* on the band the radio is on: let through */
    key_case(UK_A_SET_FREQ, 7100000u, true);     /* ts.band's 40 m is another band now: refused */
    key_case(UK_A_SET_BAND, 14074000u, false);
    key_case(UK_A_SET_BAND, 7074000u, true);
    keyed = 0;
    key_case(UK_A_SET_FREQ, 7100000u, false);
    key_case(UK_A_SET_BAND, 7074000u, false);

    printf("refuse glue: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
