/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's refusal glue (pmr171_txrefuse_glue.c) and the protection glue's
 * trip branch (cut from pmr171_txprotect_glue.c), trip-push (issue #155): every TX protection
 * trip while keyed is pushed to the links as PTT_STATE off, reason 1, with the trip's own code,
 * once per trip; pmr171_txr_count moves for the watt trip only, as before.
 */
#include <stdio.h>
#include <string.h>
#include GLUE_SRC

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t now_ms = 100000;
uint32_t HAL_GetTick(void) { return now_ms; }
static struct { unsigned n; uint8_t code; int listeners; uint8_t first; int first_listeners; } sent;
void Pmr171Oproto_TxRefusedAll(uint8_t txcheck, int listeners)
{
    if (sent.n == 0) { sent.first = txcheck; sent.first_listeners = listeners; }
    sent.n++; sent.code = txcheck; sent.listeners = listeners;
}

void CwGen_AbortSending(void) {}   /* refusal-ends-send: the glue's call, tested in test_refusal_send */

/* what the trip branch touches besides the refusal glue */
volatile uint32_t pmr171_txpr_trip_count;
volatile uint8_t  pmr171_txpr_trip_last;
static unsigned last_trips;
static void Pmr171Meters_TxLastTrip(uint8_t reason, int watt, int swr, int heat) { (void)reason; (void)watt; (void)swr; (void)heat; last_trips++; }
/* issue #153 item 4: the trip branch records the trip for the SWD diag. The real one is static in the
 * protection glue, which this harness doesn't compile, so stub it; the test only checks the refusal push. */
static void Pmr171TxProtect_Trp1Record(txpr_reason_t r, uint32_t hz, uint32_t ms) { (void)r; (void)hz; (void)ms; }

/* the protection glue's tick after txpr_tick gave out.tripped */
static void trip_branch(txpr_reason_t tripped)
{
    txpr_out_t out;
    memset(&out, 0, sizeof out);
    out.tripped = tripped;
    txpr_reason_t pending = TXPR_OK;
    _Bool shown = 1;
    const uint32_t freq = 0, ms = 0;   /* locals of Pmr171TxProtect_Tick in the firmware; the Trp1Record stub ignores them */
#include TRIP_FRAG
    (void)pending; (void)shown;
}

int main(void)
{
    /* #176: "keyed or tuning" hears every source alone, and none */
    CHECK(!Pmr171TxRefuse_Keyed(), "nothing held");
    int *const src[] = { &held.cat, &held.link, &held.bt, &held.vox, &held.keyer };
    for (unsigned i = 0; i < sizeof src / sizeof src[0]; i++) {
        *src[i] = 1; CHECK(Pmr171TxRefuse_Keyed(), "PTT source %u", i); *src[i] = 0;
    }
    ts.txrx_mode = TRX_MODE_TX; CHECK(Pmr171TxRefuse_Keyed(), "TX"); ts.txrx_mode = TRX_MODE_RX;
    ts.ptt_req = true; CHECK(Pmr171TxRefuse_Keyed(), "a key-up asked"); ts.ptt_req = false;
    ts.tune = true; CHECK(Pmr171TxRefuse_Keyed(), "TUNE"); ts.tune = false;
    CHECK(!Pmr171TxRefuse_Keyed(), "all let go");

    /* the trips that can fire while keyed (txprotect.c), with the code each must carry (docs/protocol.md) */
    static const struct { txpr_reason_t r; uint8_t code; } trips[] = {
        { TXPR_VSWR_HIGH, 33 }, { TXPR_TOT, 34 }, { TXPR_HIGH_TEMP, 35 }, { TXPR_NO_TEMP, 40 },
        { TXPR_NO_CLOCK, 43 }, { TXPR_NO_SWR, 44 }, { TXPR_WATT_HIGH, 47 },
    };
    for (unsigned i = 0; i < sizeof trips / sizeof trips[0]; i++) {
        const txpr_reason_t r = trips[i].r;
        const int f0 = fails;
        now_ms += 5000;                                  /* past the quiet time of anything told before */
        memset(&sent, 0, sizeof sent);
        const uint32_t txr0 = pmr171_txr_count, trip0 = pmr171_txpr_trip_count;
        const uint8_t last0 = pmr171_txr_last;
        trip_branch(r);
        const char *txt = Pmr171TxRefuse_Tick();
        CHECK(sent.n == 1 && sent.code == trips[i].code && sent.listeners == 1,
              "trip %d: pushed %u time(s), code %u, listeners %d (want once, %u, 1)", (int)r, sent.n, sent.code, sent.listeners, trips[i].code);
        CHECK(sent.code == txr_wire(txr_from_txpr(r)), "trip %d: code %u is not txr_wire's %u", (int)r, sent.code, txr_wire(txr_from_txpr(r)));
        CHECK(txt == NULL, "trip %d: the refusal glue shows \"%s\" (the protection glue shows its own text)", (int)r, txt ? txt : "");
        now_ms += 10;
        (void)Pmr171TxRefuse_Tick();
        CHECK(sent.n == 1, "trip %d: pushed %u time(s) by the next tick (want once)", (int)r, sent.n);
        CHECK(pmr171_txpr_trip_count == trip0 + 1 && pmr171_txpr_trip_last == (uint8_t)r, "trip %d: trip count or last not moved once", (int)r);
        if (r == TXPR_WATT_HIGH)
            CHECK(pmr171_txr_count == txr0 + 1 && pmr171_txr_last == TXR_WATT_HIGH, "watt trip: pmr171_txr_count not moved once, as before");
        else
            CHECK(pmr171_txr_count == txr0 && pmr171_txr_last == last0, "trip %d: pmr171_txr_count or _last moved (%u to %u)", (int)r, (unsigned)txr0, (unsigned)pmr171_txr_count);
        if (fails != f0) printf("  trip %d (%s): not pushed as it should be\n", (int)r, txr_text(txr_from_txpr(r)));
    }

    /* a trip right after a refusal with the same reason was told (within the quiet time) is still told to every link */
    now_ms += 5000;
    Pmr171TxRefuse_Note(TXR_VSWR_HIGH);
    (void)Pmr171TxRefuse_Tick();
    memset(&sent, 0, sizeof sent);
    now_ms += 200;
    trip_branch(TXPR_VSWR_HIGH);
    (void)Pmr171TxRefuse_Tick();
    CHECK(sent.n == 1 && sent.code == 33 && sent.listeners == 1, "SWR trip 200 ms after an SWR refusal: pushed %u, code %u, listeners %d", sent.n, sent.code, sent.listeners);
    /* a refusal repeated within the quiet time stays quiet for listeners, as before */
    memset(&sent, 0, sizeof sent);
    now_ms += 200;
    Pmr171TxRefuse_Note(TXR_VSWR_HIGH);
    (void)Pmr171TxRefuse_Tick();
    CHECK(sent.n == 1 && sent.listeners == 0, "repeated refusal: listeners %d (want 0)", sent.listeners);
    /* fix-157: a refusal noted after a trip, before that pass's tick (an interrupt's Note), doesn't replace the trip:
     * the tick pushes both, the trip first, and the refusal keeps its own quiet time */
    now_ms += 5000;
    memset(&sent, 0, sizeof sent);
    trip_branch(TXPR_TOT);
    Pmr171TxRefuse_Note(TXR_BUSY);
    (void)Pmr171TxRefuse_Tick();
    CHECK(sent.n == 2 && sent.first == 34 && sent.first_listeners == 1 && sent.code == txr_wire(TXR_BUSY) && sent.listeners == 1,
          "a Note after a trip, same pass: pushed %u, first code %u (want 2 pushes, 34 then %u)", sent.n, sent.first, txr_wire(TXR_BUSY));
    memset(&sent, 0, sizeof sent);
    now_ms += 200;
    Pmr171TxRefuse_Note(TXR_BUSY);
    (void)Pmr171TxRefuse_Tick();
    CHECK(sent.n == 1 && sent.listeners == 0, "the refusal after the trip, repeated within the quiet time: listeners %d (want 0)", sent.listeners);
    CHECK(last_trips == 9, "the trip branch ran %u times", last_trips);

    now_ms += 5000; Pmr171TxRefuse_Note(TXR_BUSY);
    { const char *const txt = Pmr171TxRefuse_Tick(); CHECK(txt && !strcmp(txt, txr_text(TXR_BUSY)), "another reason keeps its own text"); }
    printf("txrefuse glue: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
