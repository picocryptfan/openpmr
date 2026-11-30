/* Host tests for firmware/vox: VOX on USB audio, with a fake radio whose TX
 * check can refuse every key-up (TX lock, region lock, -DPMR171_RX_ONLY). */
#include <stdio.h>
#include "vox.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct radio { struct vox v; struct vox_in in; int refuse, keys, unkeys; };

static void reset(struct radio *r)
{
    vox_init(&r->v);
    r->in = (struct vox_in){ 1, 20, 1, 1, 0, 0 };
    r->refuse = 0; r->keys = 0; r->unkeys = 0;
}

/* one 10 ms tick: 10 packets at level, then the main loop's TX check */
static void tick(struct radio *r, unsigned pk, uint8_t level)
{
    const enum vox_act a = vox_tick(&r->v, &r->in, pk, level);
    if (a == VOX_KEY) { r->keys++; r->in.pending = 1; }
    if (a == VOX_UNKEY) { r->unkeys++; r->in.tx_on = 0; r->in.pending = 0; }
    if (r->in.pending) { r->in.pending = 0; r->in.tx_on = !r->refuse; }
}

static void ticks(struct radio *r, int n, unsigned pk, uint8_t level)
{
    while (n--) tick(r, pk, level);
}

int main(void)
{
    struct radio r;
    const int16_t pcm[4] = { 100, -32768, 16384, 0 };
    CHECK(vox_peak_level(pcm, 4) == 100, "peak level %u", vox_peak_level(pcm, 4));
    CHECK(vox_peak_level(pcm + 2, 1) == 50, "half scale");

    reset(&r);                                   /* under the threshold: no key */
    ticks(&r, 20, 10, 20);
    CHECK(r.keys == 0 && !r.in.tx_on, "at the threshold: no key");
    ticks(&r, 20, 10, 40);                       /* over it: keys once */
    CHECK(r.keys == 1 && r.in.tx_on, "over the threshold: keyed");
    ticks(&r, 49, 10, 0);                        /* the hang */
    CHECK(r.in.tx_on && r.unkeys == 0, "held through the hang");
    ticks(&r, 10, 10, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1, "released after the hang");
    CHECK(r.v.keyed == 0, "request cleared");

    reset(&r);                                   /* threshold the other way */
    r.in.threshold = 90;
    ticks(&r, 20, 10, 60);
    CHECK(r.keys == 0, "under a high threshold: no key");

    reset(&r);                                   /* another TX source */
    r.in.usb_source = 0;
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0, "line or mic source: no key");

    reset(&r);                                   /* threshold 0 is off */
    r.in.threshold = 0;
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0, "threshold 0: no key");

    reset(&r);                                   /* VOX off */
    r.in.enable = 0;
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0, "VOX off: no key");

    reset(&r);                                   /* turned off while keyed */
    ticks(&r, 5, 10, 100);
    CHECK(r.in.tx_on, "keyed");
    r.in.enable = 0;
    tick(&r, 10, 100);
    CHECK(!r.in.tx_on && r.unkeys == 1, "VOX off while keyed: released at once");

    reset(&r);                                   /* source leaves USB while keyed */
    ticks(&r, 5, 10, 100);
    r.in.usb_source = 0;
    tick(&r, 10, 100);
    CHECK(!r.in.tx_on && r.unkeys == 1, "source changed: released");

    reset(&r);                                   /* USB drops while keyed */
    ticks(&r, 5, 10, 100);
    r.in.usb_up = 0;
    tick(&r, 0, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1, "USB down: released");

    reset(&r);                                   /* the stream stops while keyed */
    ticks(&r, 5, 10, 100);
    ticks(&r, VOX_STALL + VOX_HANG + 1, 0, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1, "stream stopped: released after the hang");

    reset(&r);                                   /* TX check refuses (RX-only, TX lock) */
    r.refuse = 1;
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 1 && !r.in.tx_on, "refused: asked once, not retried (%d)", r.keys);
    CHECK(r.v.keyed == 0, "refused: request cleared");
    ticks(&r, 10, 10, 0);
    r.refuse = 0;
    ticks(&r, 10, 10, 100);
    CHECK(r.keys == 2 && r.in.tx_on, "after the level fell: may key again");

    reset(&r);                                   /* a trip or the TX timer ends TX */
    ticks(&r, 5, 10, 100);
    r.in.tx_on = 0;
    ticks(&r, 100, 10, 100);
    CHECK(r.keys == 1 && !r.in.tx_on && r.v.keyed == 0, "trip: cleared, no re-key while audio stays");

    reset(&r);                                   /* PTT or CAT already transmitting */
    r.in.tx_on = 1;
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0 && r.unkeys == 0, "another path's TX: left alone");

    printf("test_vox: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
