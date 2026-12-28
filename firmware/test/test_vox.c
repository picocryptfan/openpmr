/* Host tests for firmware/vox: VOX on USB audio, with a fake radio whose TX
 * check can refuse every key-up (TX lock, region lock, -DPMR171_RX_ONLY). */
#include <stdio.h>
#include <string.h>
#include "vox.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct radio { struct vox v; struct vox_in in; int refuse, keys, unkeys; };

static void reset(struct radio *r)
{
    vox_init(&r->v);
    r->in = (struct vox_in){ 1, 20, 1, 1, 0, 0, 0, 0, 0, 0xFFFFFF00u, 0, 0, 0 };   /* the clock wraps early on */
    r->refuse = 0; r->keys = 0; r->unkeys = 0;
}

#define T(ms) ((int)((ms) / 10u))   /* a wait in the 10 ms ticks below */

/* ms after the last tick: pk packets at the newest min(pk, VOX_HEAR) of level, then the main loop's TX check */
static void pass(struct radio *r, unsigned ms, unsigned pk, const uint8_t *level)
{
    r->in.ms += ms;
    const enum vox_act a = vox_tick(&r->v, &r->in, pk, level);
    r->in.off_cmd = r->in.off_rx = 0;
    if (a == VOX_KEY) { r->keys++; r->in.pending = 1; }
    if (a == VOX_UNKEY) { r->unkeys++; r->in.tx_on = 0; r->in.pending = 0; }
    if (r->in.pending) { r->in.pending = 0; r->in.tx_on = !r->refuse; }
}

/* one 10 ms tick: pk packets at level */
static void tick(struct radio *r, unsigned pk, uint8_t level)
{
    uint8_t l[VOX_HEAR];
    memset(l, level, sizeof l);
    pass(r, 10, pk, l);
}

static void ticks(struct radio *r, int n, unsigned pk, uint8_t level)
{
    while (n--) tick(r, pk, level);
}

/* A stuck source after the lockout: gaps of 10 ms, 1 s and 10 s, as silence and
 * as a stopped stream, with loud audio between: never keys again. */
static void stuck(struct radio *r, int keys, const char *what)
{
    static const int gap[3] = { 1, 100, 1000 };
    for (int g = 0; g < 3; g++) {
        ticks(r, gap[g], 10, 0);
        ticks(r, 200, 10, 100);
        ticks(r, gap[g], 0, 0);
        ticks(r, 200, 10, 100);
    }
    CHECK(r->keys == keys && !r->in.tx_on && vox_locked(&r->v), "%s: locked through the gaps (%d keys)", what, r->keys);
}

/* The operator turns VOX off and on again: keys normally. */
static void off_on(struct radio *r, int keys, const char *what)
{
    r->in.enable = 0;
    tick(r, 10, 100);
    CHECK(!vox_locked(&r->v) && r->keys == keys - 1, "%s: VOX off clears the lock", what);
    r->in.enable = 1;
    ticks(r, 10, 10, 100);
    CHECK(r->keys == keys && r->in.tx_on && !vox_locked(&r->v), "%s: off and on again keys", what);
}

/* a start-up: the glue's vox_init and vox_start_lock, then ticks */
static void start(struct radio *r)
{
    reset(r);
    vox_start_lock(&r->v);
    tick(r, 0, 0);                               /* the waits count from the first tick */
}

static void start_up(void)
{
    struct radio r;

    start(&r);                                   /* audio already playing: a crash with the PC still sending */
    ticks(&r, 6000, 10, 100);
    CHECK(r.keys == 0 && !r.in.tx_on && vox_locked(&r.v), "start: audio playing never keys (%d)", r.keys);
    ticks(&r, 10, 10, 0);                        /* a gap shorter than the wait, as silence and as no stream */
    ticks(&r, 200, 10, 100);
    ticks(&r, T(VOX_START_QUIET) - 1, 0, 0);
    ticks(&r, 200, 10, 100);
    ticks(&r, T(VOX_START_QUIET) - 1, 10, 0);
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 0 && vox_locked(&r.v), "start: short gaps don't open it, nor add up (%d)", r.keys);
    ticks(&r, T(VOX_START_QUIET) + 2, 10, 0);
    CHECK(!vox_locked(&r.v), "start: silence opens it");
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 1 && r.in.tx_on, "start: keys after the silence (%d)", r.keys);

    start(&r);                                   /* a normal start: no stream yet, then the operator talks */
    ticks(&r, T(VOX_START_QUIET) - 1, 0, 0);
    CHECK(vox_locked(&r.v), "start: waits the whole time");
    ticks(&r, 1, 0, 0);
    CHECK(!vox_locked(&r.v) && r.keys == 0, "start: no stream is quiet");
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 1 && r.in.tx_on, "start: quiet first, then audio keys");
    r.in.tx_on = 0;                              /* a trip after it: the lock that only off clears */
    ticks(&r, 10, 10, 100);
    stuck(&r, 1, "start, then a trip");
    ticks(&r, 2 * T(VOX_START_QUIET), 10, 0);
    CHECK(vox_locked(&r.v), "start, then a trip: quiet doesn't open that lock");
    off_on(&r, 2, "start, then a trip");

    start(&r);                                   /* audio at the threshold is quiet, as it is for keying */
    ticks(&r, T(VOX_START_QUIET), 10, 20);
    CHECK(!vox_locked(&r.v) && r.keys == 0, "start: at the threshold is quiet");

    start(&r);                                   /* USB not up yet: the PC hasn't had its chance to play */
    r.in.usb_up = 0;
    ticks(&r, 10 * T(VOX_START_QUIET), 0, 0);
    r.in.usb_up = 1;
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 0 && vox_locked(&r.v), "start: the time before USB is up doesn't count (%d)", r.keys);

    start(&r);                                   /* USB drops part-way: the count starts again */
    ticks(&r, T(VOX_START_QUIET) - 1, 0, 0);
    r.in.usb_up = 0;
    tick(&r, 0, 0);
    r.in.usb_up = 1;
    ticks(&r, T(VOX_START_QUIET) - 1, 0, 0);
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 0 && vox_locked(&r.v), "start: a USB drop starts the count again (%d)", r.keys);

    start(&r);                                   /* another source at the start, then USB with audio playing */
    r.in.usb_source = 0;
    ticks(&r, 200, 10, 100);
    r.in.usb_source = 1;
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 0 && vox_locked(&r.v), "start: a source change doesn't open it (%d)", r.keys);

    start(&r);                                   /* VOX off at the start: turned on later keys as before */
    r.in.enable = 0;
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0 && !vox_locked(&r.v), "start: VOX off has no lock");
    r.in.enable = 1;
    ticks(&r, 10, 10, 100);
    CHECK(r.keys == 1 && r.in.tx_on, "start: VOX turned on in the menu keys, as before");

    start(&r);                                   /* level 0 is VOX off too */
    r.in.threshold = 0;
    ticks(&r, 20, 10, 100);
    r.in.threshold = 20;
    ticks(&r, 10, 10, 100);
    CHECK(r.keys == 1 && r.in.tx_on, "start: VOX level raised from 0 keys, as before");

    start(&r);                                   /* the operator's off and on opens it, as after a trip */
    ticks(&r, 200, 10, 100);
    off_on(&r, 1, "start");

    start(&r);                                   /* another path's TX while waiting: left alone */
    r.in.tx_on = 1;
    ticks(&r, 200, 10, 100);
    r.in.tx_on = 0;
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 0 && r.unkeys == 0, "start: PTT meanwhile doesn't open it");

    reset(&r);                                   /* after a reset in TX: the lock a trip leaves */
    vox_off_lock(&r.v);
    ticks(&r, 2 * T(VOX_START_QUIET), 0, 0);
    ticks(&r, 2 * T(VOX_START_QUIET), 10, 0);
    stuck(&r, 0, "reset in TX");
    off_on(&r, 1, "reset in TX");
}

/* USB going away sets the start-up lock again (review-353 M1) */
static void usb_gone(void)
{
    struct radio r;

    reset(&r);                                   /* while VOX holds TX */
    ticks(&r, 10, 10, 100);
    r.in.usb_up = 0;
    tick(&r, 0, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1 && vox_locked(&r.v) == VOX_LOCK_START, "USB gone in TX: released, locked");
    ticks(&r, 2 * T(VOX_START_QUIET), 0, 0);
    r.in.usb_up = 1;
    ticks(&r, 1000, 10, 100);
    CHECK(r.keys == 1, "USB back with audio: never keys (%d)", r.keys);
    ticks(&r, T(VOX_START_QUIET) + 2, 10, 0);
    ticks(&r, 10, 10, 100);
    CHECK(r.keys == 2 && r.in.tx_on, "USB back, quiet, then audio: keys");

    reset(&r);                                   /* in receive, for one tick, VOX open */
    r.in.usb_up = 0;
    tick(&r, 0, 0);
    r.in.usb_up = 1;
    ticks(&r, 1000, 10, 100);
    CHECK(r.keys == 0 && vox_locked(&r.v), "USB gone in receive: locked (%d)", r.keys);
    off_on(&r, 1, "USB gone");

    reset(&r);                                   /* a trip in the same tick: its own lock, not the one quiet opens */
    ticks(&r, 10, 10, 100);
    r.in.usb_up = 0; r.in.tx_on = 0;
    tick(&r, 0, 0);
    CHECK(vox_locked(&r.v) == VOX_LOCK_ENDED && r.unkeys == 0, "a trip and USB gone: the trip's lock");
    ticks(&r, 1000, 0, 0);
    r.in.usb_up = 1;
    stuck(&r, 1, "a trip and USB gone");
    off_on(&r, 2, "a trip and USB gone");

    reset(&r);                                   /* VOX off or at level 0: no lock */
    r.in.enable = 0; r.in.usb_up = 0;
    ticks(&r, 10, 0, 0);
    CHECK(!vox_locked(&r.v), "USB gone, VOX off: no lock");
    r.in.enable = 1; r.in.threshold = 0;
    ticks(&r, 10, 0, 0);
    CHECK(!vox_locked(&r.v), "USB gone, level 0: no lock");
}

/* another path's TX with the PC playing (the mic), then quiet: what played during it never keys */
static void after_other(void)
{
    struct radio r;
    for (int n = 1; n < 20; n++) {
        reset(&r);
        r.in.tx_on = 1; ticks(&r, n, 10, 100);
        r.in.tx_on = 0;
        tick(&r, 10, 100);                       /* the packets up to its end */
        ticks(&r, T(VOX_START_QUIET) + 2, 10, 0);
        CHECK(r.keys == 0 && !vox_locked(&r.v), "after %d ticks of TX: old audio never keys (%d)", n, r.keys);
        ticks(&r, 10, 10, 100);
        CHECK(r.keys == 1, "after it, new audio keys");
    }
}

/* review-353-2 H1, review-353-3 H1: the mic's, the front panel's or TUNE's end with the PC still playing: 3 s of quiet */
static void other_goes_on(void)
{
    struct radio r;
    for (int n = 1; n < 400; n += 57) {
        reset(&r);
        r.in.tx_on = 1; ticks(&r, n, 10, 100);
        r.in.tx_on = 0; ticks(&r, 6000, 10, 100);
        CHECK(r.keys == 0 && vox_locked(&r.v) == VOX_LOCK_START, "TX ended after %d ticks, sound goes on: never keys (%d)", n, r.keys);
        for (int g = 0; g < 20; g++) {           /* gaps under 3 s, as silence and as no stream */
            ticks(&r, T(VOX_START_QUIET), 10, 0);
            ticks(&r, 20, 10, 100);
            ticks(&r, T(VOX_START_QUIET) - 1, 0, 0);
            ticks(&r, 20, 10, 100);
        }
        CHECK(r.keys == 0 && vox_locked(&r.v), "short gaps don't open it, nor add up (%d)", r.keys);
        ticks(&r, T(VOX_START_QUIET) + 2, 10, 0);
        CHECK(!vox_locked(&r.v), "3 s of quiet opens it");
        ticks(&r, 10, 10, 100);
        CHECK(r.keys == 1 && r.in.tx_on, "then the next sound keys (%d)", r.keys);
    }
    reset(&r);                                   /* the PC silent through a mic over: no wait after it */
    ticks(&r, 400, 10, 0);
    r.in.tx_on = 1; ticks(&r, 100, 10, 0);
    CHECK(vox_locked(&r.v) == VOX_LOCK_START, "locked while the mic sends");
    r.in.tx_on = 0; tick(&r, 10, 0);
    CHECK(!vox_locked(&r.v), "quiet all the while: open at its end");
    reset(&r);                                   /* the stream stops: quiet too */
    r.in.tx_on = 1; ticks(&r, 100, 10, 100);
    r.in.tx_on = 0; ticks(&r, 100, 10, 100);
    ticks(&r, T(VOX_START_QUIET), 0, 0);
    CHECK(!vox_locked(&r.v), "the stream stopping opens it");
    reset(&r);                                   /* VOX off, then on */
    r.in.tx_on = 1; ticks(&r, 100, 10, 100);
    r.in.tx_on = 0; ticks(&r, 100, 10, 100);
    off_on(&r, 1, "after another path's TX");
    reset(&r);                                   /* TX with VOX off: the operator's later "on" keys, as before */
    r.in.enable = 0; r.in.tx_on = 1; ticks(&r, 100, 10, 100);
    r.in.tx_on = 0; ticks(&r, 100, 10, 100);
    r.in.enable = 1; ticks(&r, 10, 10, 100);
    CHECK(r.keys == 1, "TX with VOX off sets no wait");

    /* VOX's own unkey takes some ticks: sound that starts again meanwhile keys, it isn't another path's TX */
    for (int late = 0; late < T(VOX_TAIL); late++) {
        reset(&r);
        ticks(&r, 10, 10, 100);
        while (r.unkeys == 0) tick(&r, 10, 0);
        r.in.tx_on = 1; ticks(&r, late, 10, 100);
        r.in.tx_on = 0; ticks(&r, 10, 10, 100);
        CHECK(r.keys == 2, "own unkey %d ticks late: the next send keys (%d)", late, r.keys);
    }
    reset(&r);                                   /* a trip, VOX off and on, a short over: not VOX's own unkey */
    ticks(&r, 10, 10, 100);
    r.in.tx_on = 0; tick(&r, 10, 100);
    r.in.enable = 0; tick(&r, 10, 0); r.in.enable = 1;
    r.in.tx_on = 1; ticks(&r, 5, 10, 100);
    r.in.tx_on = 0; ticks(&r, 300, 10, 100);
    CHECK(r.keys == 1 && vox_locked(&r.v) == VOX_LOCK_START, "a short over after a trip: it waits too (%d)", r.keys);
    reset(&r);                                   /* but a key-up that takes over from VOX is another path's */
    ticks(&r, 10, 10, 100);
    while (r.unkeys == 0) tick(&r, 10, 0);
    r.in.tx_on = 1; ticks(&r, 300, 10, 100);
    r.in.tx_on = 0; ticks(&r, 300, 10, 100);
    CHECK(r.keys == 1 && vox_locked(&r.v), "TX held past VOX's release: its end holds (%d)", r.keys);
}

/* Levels as a voice gives them, one a ms: pulses 8 ms apart that die away, syllables of 90 to 250 ms with
 * 30 to 160 ms between, and every so often a breath of 0.4 to 1.2 s.  peak: the loudest syllable's. */
#define TALK 60000
static uint8_t talk[TALK];
static void speak(int peak)
{
    uint32_t rnd = 12345;
    int i = 0;
    memset(talk, 0, sizeof talk);
    for (int n = 1; ; n++) {
        rnd = rnd * 1103515245u + 12345u;
        const int len = 90 + (int)(rnd >> 16) % 160, top = peak * (45 + (int)(rnd >> 8 & 0xFF) % 56) / 100;
        const int gap = n % 9 == 0 ? 400 + (int)(rnd >> 20) % 800 : 30 + (int)(rnd >> 20) % 130;
        if (i + len + gap > TALK) return;
        for (int k = 0; k < len; k++) {
            const int env = k < 20 ? top * k / 20 : top * (len - k) / (len - 20);
            talk[i + k] = (uint8_t)(env * (8 - k % 8) / 8);
        }
        i += len + gap;
    }
}
/* one pass of ms: the voice from *at on, going round */
static void talk_pass(struct radio *r, unsigned ms, uint32_t *at)
{
    uint8_t l[VOX_HEAR];
    const unsigned n = ms < VOX_HEAR ? ms : VOX_HEAR;
    for (unsigned i = 0; i < n; i++) l[i] = talk[(*at + ms - n + i) % TALK];
    *at += ms;
    pass(r, ms, ms, l);
}
static const unsigned pass_ms[4] = { 10, 30, 95, 0 };   /* 0: 10 to 95, a different one each time */
static unsigned next_ms(int p, uint32_t at) { return pass_ms[p] ? pass_ms[p] : 10u + at * 7u % 86u; }

/* review-353-3 H1: CAT's or the app's TX-off, whatever the sound does after it */
static void command(void)
{
    struct radio r;
    speak(50);
    for (int own = 0; own < 2; own++)            /* another path's over, and VOX's own */
        for (int p = 0; p < 4; p++)
            for (uint32_t t0 = 0; t0 < 60; t0++) {
                uint32_t at = t0 * 997u;
                reset(&r);
                if (own) { for (int i = 0; i < 4000 && !r.in.tx_on; i++) talk_pass(&r, next_ms(p, at), &at); }
                else r.in.tx_on = 1;
                CHECK(r.in.tx_on, "on the air");
                for (int i = 0; i < 5; i++) talk_pass(&r, next_ms(p, at), &at);
                const int k = r.keys;
                r.in.off_cmd = 1;
                talk_pass(&r, next_ms(p, at), &at);  /* the radio still sends for a pass */
                r.in.tx_on = 0;
                for (uint32_t end = at + 60000u; at < end; ) talk_pass(&r, next_ms(p, at), &at);
                CHECK(r.keys == k && vox_locked(&r.v) == VOX_LOCK_ENDED, "TX-off %u, pass %u ms, own %d: a voice goes on, never keys", (unsigned)t0, pass_ms[p], own);
            }
    stuck(&r, r.keys, "a TX-off by command");
    off_on(&r, r.keys + 1, "a TX-off by command");

    reset(&r);                                   /* a request not yet taken: ended before TX came on */
    r.in.pending = 1; r.in.off_cmd = 1;
    (void)vox_tick(&r.v, &r.in, 0, NULL);
    r.in.pending = 0; r.in.off_cmd = 0;
    stuck(&r, 0, "a TX-off before TX was on");
    reset(&r);                                   /* CAT's off and on in one pass of VOX's over: CAT's new over stays */
    ticks(&r, 10, 10, 100);
    r.in.off_cmd = r.in.taken = 1; ticks(&r, 50, 10, 100);
    CHECK(r.unkeys == 0 && r.in.tx_on && !r.v.keyed, "off, then on by CAT: not ended by VOX");
    r.in.tx_on = r.in.taken = 0; stuck(&r, 1, "off, then on by CAT");
    reset(&r);                                   /* VOX off or at level 0: nothing to lock */
    r.in.enable = 0; r.in.off_cmd = 1; tick(&r, 10, 100);
    r.in.enable = 1; ticks(&r, 10, 10, 100);
    CHECK(r.keys == 1, "a TX-off with VOX off sets no lock");

    /* L2: the TX-off, or a trip, in the same tick as a change to CW or another source, or level 0 */
    for (int c = 0; c < 6; c++) {
        reset(&r);
        ticks(&r, 10, 10, 100);
        r.in.tx_on = 0; r.in.off_cmd = (uint8_t)(c & 1);
        if (c < 2) r.in.usb_source = 0; else if (c < 4) r.in.threshold = 0; else r.in.usb_up = 0;
        tick(&r, 10, 100);
        CHECK(vox_locked(&r.v) == VOX_LOCK_ENDED, "case %d: a TX-off in the tick of another change locks", c);
        r.in.usb_source = r.in.usb_up = 1; r.in.threshold = 20;
        stuck(&r, 1, "a TX-off in the tick of another change");
    }
}

/* review-353-4 M1: the TX-off comes between two words, when VOX has let go: nothing is on the air */
static void command_in_pause(void)
{
    struct radio r;
    speak(50);
    for (int p = 0; p < 4; p++)
        for (uint32_t t0 = 0; t0 < 60; t0++) {
            uint32_t at = t0 * 997u;
            reset(&r);
            for (int i = 0; i < 20000 && !r.unkeys; i++) talk_pass(&r, next_ms(p, at), &at);
            CHECK(r.unkeys == 1 && !r.in.tx_on, "in a pause");
            const int k = r.keys;
            r.in.off_rx = 1;
            for (uint32_t end = at + 60000u; at < end; ) talk_pass(&r, next_ms(p, at), &at);
            CHECK(r.keys == k && vox_locked(&r.v) == VOX_LOCK_ENDED, "TX-off in pause %u, pass %u ms: the next word never keys", (unsigned)t0, pass_ms[p]);
        }
    stuck(&r, r.keys, "a TX-off in a pause");
    off_on(&r, r.keys + 1, "a TX-off in a pause");

    /* fix-353-5: during another lock, or at level 0: it locks if VOX has just sent, else it changes nothing */
    for (int lk = 0; lk < 3; lk++)
        for (int own = 0; own < 2; own++) {
            reset(&r);
            if (own) { ticks(&r, 10, 10, 100); ticks(&r, 100, 10, 0); CHECK(r.unkeys == 1, "VOX's own over"); }
            if (lk == 0) vox_start_lock(&r.v);
            if (lk == 1) r.in.usb_up = 0;
            if (lk == 2) r.in.threshold = 0;
            tick(&r, 0, 0);
            const uint8_t was = vox_locked(&r.v);
            r.in.off_rx = 1; tick(&r, 0, 0);
            CHECK(vox_locked(&r.v) == (own ? VOX_LOCK_ENDED : was), "a TX-off during lock %d, own %d: %u", lk, own, vox_locked(&r.v));
            r.in.usb_up = 1; r.in.threshold = 20;
            if (own) { stuck(&r, 1, "a TX-off during another lock"); continue; }
            ticks(&r, T(VOX_START_QUIET) + 2, 10, 0); ticks(&r, 10, 10, 100);
            CHECK(r.keys == 1 && r.in.tx_on, "lock %d and a TX-off, VOX never keyed: quiet, then sound keys", lk);
        }

    /* the 10 s, to the pass, with the clock's wrap at every place in them; and a clock come round to the over again */
    for (uint32_t w = 0; w < 12000u; w += 370u)
        for (int c = 0; c < 3; c++) {
            reset(&r);
            r.in.ms = 0u - w - 700u;
            ticks(&r, 10, 10, 100);
            while (!r.unkeys) tick(&r, 10, 0);
            const uint32_t end = r.in.ms;
            ticks(&r, c == 0 ? T(VOX_STOP_MS) - 1 : c == 1 ? T(VOX_STOP_MS) : 1100, 10, 0);
            if (c == 2) r.in.ms = end + 5000u;   /* 49.7 days on */
            r.in.off_rx = 1; tick(&r, 10, 0);
            CHECK(vox_locked(&r.v) == (c == 0 ? VOX_LOCK_ENDED : VOX_OPEN), "wrap at %u, case %d: lock %u", (unsigned)w, c, vox_locked(&r.v));
        }
    reset(&r);                                   /* a key-up refused, then VOX off and on: VOX wasn't transmitting */
    r.refuse = 1; ticks(&r, 10, 10, 100);
    r.in.enable = 0; ticks(&r, 30, 10, 0); r.in.enable = 1; r.refuse = 0; r.in.off_rx = 1; tick(&r, 10, 0);
    CHECK(r.keys == 1 && !vox_locked(&r.v), "a TX-off after a refused key-up, off and on: no lock");

    /* L1: the radio lost the TX-off itself (it came during the switch to TX): VOX asks for it again */
    reset(&r);
    ticks(&r, 10, 10, 100);
    r.in.off_cmd = 1; tick(&r, 10, 100);
    CHECK(r.unkeys == 1 && !r.in.tx_on, "a TX-off that TX outlived: VOX unkeys (%d)", r.unkeys);
    stuck(&r, 1, "a TX-off that TX outlived");
}

/* the mic let go with a voice from the PC going on: its breaths are under 3 s */
static void mic_talk(void)
{
    struct radio r;
    speak(50);
    for (int p = 0; p < 4; p++)
        for (uint32_t t0 = 0; t0 < 60; t0++) {
            uint32_t at = t0 * 997u;
            reset(&r);
            r.in.tx_on = 1;
            for (int i = 0; i < 40; i++) talk_pass(&r, next_ms(p, at), &at);
            r.in.tx_on = 0;
            for (uint32_t end = at + 60000u; at < end; ) talk_pass(&r, next_ms(p, at), &at);
            CHECK(r.keys == 0, "the mic let go at %u, pass %u ms: a voice goes on, never keys (%d)", (unsigned)t0, pass_ms[p], r.keys);
        }
}

/* review-353-3 M1: a quiet voice gets through; before review-353-2's 60 ms rule 34 % of a recording's loud parts did
 * at this level, with it 11 % */
static void voice(void)
{
    struct radio r;
    static uint8_t on[TALK];
    static const struct { int peak, least; } c[] = { { 25, 60 }, { 50, 85 }, { 100, 90 } };
    for (unsigned i = 0; i < 3; i++)
        for (int p = 0; p < 4; p++) {
            speak(c[i].peak);
            reset(&r); r.in.threshold = 10;
            uint32_t at = 0;
            while (at < TALK - 100) {
                const uint32_t a = at;
                talk_pass(&r, next_ms(p, at), &at);
                memset(on + a, r.in.tx_on, at - a);
            }
            int loud = 0, out = 0;
            for (int k = 0; k + 100 < TALK; k += 50) {
                int m = 0;
                for (int q = 0; q < 50; q++) if (talk[k + q] > m) m = talk[k + q];
                loud += m > 10; out += m > 10 && on[k + 25];
            }
            CHECK(loud > 300 && out * 100 >= loud * c[i].least, "a voice of peak %d, pass %u ms: %d %% of its loud parts sent, not %d",
                  c[i].peak, pass_ms[p], loud ? out * 100 / loud : 0, c[i].least);
        }
}

/* review-353-3 M2: ms, however long a pass of the main loop takes */
static void real_time(void)
{
    struct radio r;
    uint8_t hi[VOX_HEAR], lo[VOX_HEAR];
    memset(hi, 100, sizeof hi); memset(lo, 0, sizeof lo);
    for (unsigned ms = 1; ms <= 95; ms += 2) {
        start(&r);
        uint32_t t = r.in.ms;
        while (vox_locked(&r.v)) pass(&r, ms, ms, lo);
        t = r.in.ms - t;
        CHECK(t >= VOX_START_QUIET && t < VOX_START_QUIET + ms, "passes of %u ms: the start's wait took %u ms", ms, (unsigned)t);
        t = r.in.ms;
        while (!r.in.tx_on && r.in.ms - t < 1000u) pass(&r, ms, ms, hi);
        t = r.in.ms - t;
        CHECK(t >= VOX_ATTACK && t < VOX_ATTACK + ms, "passes of %u ms: keyed after %u ms", ms, (unsigned)t);
        t = r.in.ms;
        while (r.in.tx_on && r.in.ms - t < 5000u) pass(&r, ms, ms, lo);
        t = r.in.ms - t;
        CHECK(t >= VOX_HANG && t < VOX_HANG + VOX_HOLD + 1u + ms, "passes of %u ms: released after %u ms", ms, (unsigned)t);
        start(&r);                               /* 1 ms in the middle of a pass: still a click */
        for (int i = 0; i < 400; i++) pass(&r, ms, ms, lo);
        lo[ms / 2] = 100; pass(&r, ms, ms, lo); lo[ms / 2] = 0;
        for (int i = 0; i < 100; i++) pass(&r, ms, ms, lo);
        CHECK(r.keys == 0, "passes of %u ms: a 1 ms click never keys", ms);
    }
    start(&r);                                   /* passes longer than VOX hears: what it missed isn't quiet */
    for (int i = 0; i < 100; i++) pass(&r, 400, 400, lo);
    CHECK(vox_locked(&r.v), "packets missed: not taken for quiet");
    reset(&r);                                   /* but they hold no TX either */
    pass(&r, 100, 100, hi); pass(&r, 100, 100, hi);
    CHECK(r.in.tx_on, "keyed");
    for (int i = 0; i < 3; i++) pass(&r, 400, 400, lo);
    CHECK(!r.in.tx_on, "packets missed: TX released");
}

/* review-353-3 M3: the PC's sound becomes what is sent, by a change of mode or of TX source */
static void mode_change(void)
{
    struct radio r;
    reset(&r);
    r.in.usb_source = 0; ticks(&r, 500, 10, 100);
    r.in.usb_source = 1; ticks(&r, 6000, 10, 100);
    CHECK(r.keys == 0 && vox_locked(&r.v) == VOX_LOCK_START, "sound playing at the change: never keys (%d)", r.keys);
    ticks(&r, T(VOX_START_QUIET), 10, 0);
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0, "short of 3 s of quiet: nor then");
    ticks(&r, T(VOX_START_QUIET) + 2, 10, 0);
    ticks(&r, 10, 10, 100);
    CHECK(r.keys == 1 && r.in.tx_on, "3 s of quiet, then sound: keys");
    r.in.usb_source = 0; tick(&r, 10, 100);      /* and out of VOX's own over, then back */
    CHECK(!r.in.tx_on && r.unkeys == 1, "a change to CW ends VOX's over");
    r.in.usb_source = 1; ticks(&r, 300, 10, 100);
    CHECK(r.keys == 1, "back again with the sound going on: never keys");
    reset(&r);                                   /* silent for 3 s before the change: the send after it keys */
    r.in.usb_source = 0; ticks(&r, 310, 10, 0);
    r.in.usb_source = 1; tick(&r, 10, 0); ticks(&r, 10, 10, 100);
    CHECK(r.keys == 1, "quiet before the change counts");
}

/* review-353-2 M3: the sound must last; a click never keys, whatever its level, alone in a stream or opening one */
static void click(void)
{
    struct radio r;
    for (unsigned pk = 1; pk <= 10; pk++)            /* USB sends one a ms */
        for (int open = 0; open < 2; open++) {
            reset(&r); r.in.threshold = 1;
            if (open) ticks(&r, 100, 10, 0);
            tick(&r, pk, 100);
            ticks(&r, 200, open ? 10 : 0, 0);
            CHECK(r.keys == 0, "one loud tick of %u packets, stream %s: never keys", pk, open ? "open" : "new");
        }
    for (unsigned n = 1; n < 12; n++) {
        reset(&r); ticks(&r, 100, 10, 0);
        ticks(&r, (int)n, 10, 100); ticks(&r, 100, 10, 0);
        CHECK(r.keys == (10u * n + VOX_HOLD >= VOX_ATTACK), "%u ms of sound: keyed %d", 10 * n, r.keys);
    }
    reset(&r); ticks(&r, 100, 10, 0);            /* as long for a sound just over the level, average and all */
    ticks(&r, T(VOX_ATTACK), 10, 21);
    CHECK(r.keys == 1, "a sound just over the level takes no longer");
    CHECK(VOX_ATTACK >= 50 && VOX_ATTACK <= 100, "50 to 100 ms");
    reset(&r); ticks(&r, 100, 10, 0);            /* a low tone: every other packet falls under the level */
    for (int i = 0; i < 20 && !r.keys; i++) { tick(&r, 10, 60); tick(&r, 10, 5); }
    CHECK(r.keys == 1, "a low tone, its packets' peaks up and down: keys");
    for (unsigned wpm = 12; wpm <= 30; wpm += 3) {   /* CW by sound: dits alone key by the third */
        const unsigned dit = 1200u / wpm;
        const uint8_t full = 100, none = 0;
        reset(&r); ticks(&r, 100, 10, 0);
        for (unsigned ms = 0; ms < 5 * dit; ms++) pass(&r, 1, 1, ms / dit % 2 ? &none : &full);
        CHECK(r.keys == 1, "three dits at %u WPM: keys", wpm);
    }
}

/* review-353-2 M4: the TX timer off and sound that never stops */
static void run_out(void)
{
    struct radio r;
    reset(&r);
    ticks(&r, 10, 10, 100);
    const uint32_t t0 = r.in.ms;
    ticks(&r, 17900, 10, 100);
    CHECK(r.in.tx_on && r.unkeys == 0, "179 s: still on");
    while (r.unkeys == 0 && r.in.ms - t0 < 400000u) tick(&r, 10, 100);
    CHECK(r.in.ms - t0 <= VOX_RUN_MS && VOX_RUN_MS == 180000u && !r.in.tx_on, "ended by 180 s (%u ms)", (unsigned)(r.in.ms - t0));
    CHECK(vox_locked(&r.v) == VOX_LOCK_RUN, "and locked until quiet");
    ticks(&r, 360000, 10, 100);
    CHECK(r.keys == 1 && !r.in.tx_on, "an hour more of it: never keys again (%d)", r.keys);
    ticks(&r, T(VOX_START_QUIET) + 2, 10, 0);
    ticks(&r, 10, 10, 100);
    CHECK(r.keys == 2 && r.in.tx_on, "quiet once, then sound: keys");
    ticks(&r, 17900, 10, 100);
    CHECK(r.in.tx_on && r.unkeys == 1, "the 3 min start again at each key-up");

    reset(&r);                                   /* review-353-3 L1: a second's gap doesn't start the 3 min again */
    int air = 0;
    for (int i = 0; i < 360000; i++) { tick(&r, 10, i % 17100 < 17000 ? 100 : 0); air += r.in.tx_on; }
    CHECK(r.keys == 2 && air <= T(VOX_RUN_MS), "170 s on and 1 s off for an hour: %d s on the air, %d key-ups", air / 100, r.keys);

    reset(&r);                                   /* sends with a gap between: never cut */
    for (int i = 0; i < 40; i++) { ticks(&r, 1300, 10, 100); ticks(&r, 200, 10, 0); }
    CHECK(r.keys == 40 && r.unkeys == 40, "40 sends of 13 s: each whole (%d, %d)", r.keys, r.unkeys);

    reset(&r);                                   /* ticks that come late, 25 ms apart: still 3 min by the clock */
    ticks(&r, 10, 10, 100);
    const uint32_t t1 = r.in.ms;
    while (r.unkeys == 0 && r.in.ms - t1 < 400000u) { r.in.ms += 15; tick(&r, 25, 100); }
    CHECK(r.in.ms - t1 <= VOX_RUN_MS + 25u, "late ticks: ended by the clock (%u ms)", (unsigned)(r.in.ms - t1));
}

/* review-353-2 L3: the level is what the peak must pass, at both ends of the setting */
static void levels(void)
{
    struct radio r;
    for (int th = 1; th <= 100; th++) {
        const int16_t at = (int16_t)(th * 32768 / 100 > 32767 ? 32767 : th * 32768 / 100);
        const int16_t up = (int16_t)(at > 32767 - 330 ? 32767 : at + 330);
        reset(&r); r.in.threshold = (uint8_t)th;
        ticks(&r, 50, 10, vox_peak_level(&at, 1));
        CHECK(r.keys == 0, "level %d: a peak at it doesn't key", th);
        ticks(&r, 50, 10, vox_peak_level(&up, 1));
        CHECK(r.keys == (th < 100), "level %d: a peak 1 %% over it %s", th, th < 100 ? "keys" : "doesn't exist");
    }
}

/* VOX's release leaves TX up for FreeDV's last words, longer than VOX_TAIL: they lock nothing, and sound that
 * came back in them keys the next over. TX of another path as long does lock */
static enum vox_act step10(struct vox *v, struct vox_in *in, int loud)
{
    uint8_t lv[10];
    memset(lv, loud ? 100 : 0, sizeof lv);
    in->ms += 10;
    return vox_tick(v, in, 10, lv);
}
static void test_last_words(void)
{
    for (int ending = 1; ending >= 0; ending--) {
        struct radio r;
        int n = 0;
        reset(&r);
        while (n < 100 && step10(&r.v, &r.in, 1) != VOX_KEY) n++;
        CHECK(n < 100, "VOX doesn't key");
        r.in.tx_on = 1;
        for (int i = 0; i < 50; i++) (void)step10(&r.v, &r.in, 1);
        for (n = 0; n < 100 && step10(&r.v, &r.in, 0) != VOX_UNKEY; n++) ;
        CHECK(n < 100 && vox_locked(&r.v) == VOX_OPEN, "VOX doesn't let go");
        r.in.ending = ending != 0;
        for (int i = 0; i < 49; i++) CHECK(step10(&r.v, &r.in, 1) == VOX_NONE, "VOX acts in the last words");
        r.in.ending = 0; r.in.tx_on = 0;
        int keyed = 0;
        for (int i = 0; i < 20 && !keyed; i++) keyed = step10(&r.v, &r.in, 1) == VOX_KEY;
        CHECK(keyed == ending, "TX up for 490 ms after VOX let go, ending %d: keyed again %d", ending, keyed);
    }
}

int main(void)
{
    test_last_words();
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
    ticks(&r, 10, 10, 100);
    CHECK(r.in.tx_on, "keyed");
    r.in.enable = 0;
    tick(&r, 10, 100);
    CHECK(!r.in.tx_on && r.unkeys == 1, "VOX off while keyed: released at once");

    reset(&r);                                   /* source leaves USB while keyed */
    ticks(&r, 10, 10, 100);
    r.in.usb_source = 0;
    tick(&r, 10, 100);
    CHECK(!r.in.tx_on && r.unkeys == 1, "source changed: released");

    reset(&r);                                   /* USB drops while keyed */
    ticks(&r, 10, 10, 100);
    r.in.usb_up = 0;
    tick(&r, 0, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1, "USB down: released");

    reset(&r);                                   /* the stream stops while keyed */
    ticks(&r, 10, 10, 100);
    ticks(&r, T(VOX_STALL + VOX_HANG) + 1, 0, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1, "stream stopped: released after the hang");

    reset(&r);                                   /* TX check refuses (RX-only, TX lock) */
    r.refuse = 1;
    ticks(&r, 200, 10, 100);
    CHECK(r.keys == 1 && !r.in.tx_on, "refused: asked once, not retried (%d)", r.keys);
    CHECK(r.v.keyed == 0, "refused: request cleared");
    r.refuse = 0;
    stuck(&r, 1, "refused");                     /* the level falling no longer unlocks it */
    off_on(&r, 2, "refused");

    reset(&r);                                   /* a trip or the TX timer ends TX */
    ticks(&r, 10, 10, 100);
    r.in.tx_on = 0;
    ticks(&r, 100, 10, 100);
    CHECK(r.keys == 1 && !r.in.tx_on && r.v.keyed == 0, "trip: cleared, no re-key while audio stays");
    stuck(&r, 1, "trip");
    off_on(&r, 2, "trip");

    reset(&r);                                   /* a stuck source keyed into the TX timer */
    ticks(&r, 10, 10, 100);
    ticks(&r, 3000, 10, 100);                    /* 30 s keyed, then the TOT ends TX */
    r.in.tx_on = 0;
    stuck(&r, 1, "TOT");
    off_on(&r, 2, "TOT");
    ticks(&r, 60, 10, 0);
    CHECK(!r.in.tx_on && r.unkeys == 1 && !vox_locked(&r.v), "TOT: own release after off and on does not lock");

    reset(&r);                                   /* PTT or CAT already transmitting */
    r.in.tx_on = 1;
    ticks(&r, 20, 10, 100);
    CHECK(r.keys == 0 && r.unkeys == 0, "another path's TX: left alone");

    start_up();
    command();
    command_in_pause();
    mic_talk();
    voice();
    real_time();
    mode_change();
    usb_gone();
    after_other();
    other_goes_on();
    click();
    run_out();
    levels();

    printf("test_vox: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
