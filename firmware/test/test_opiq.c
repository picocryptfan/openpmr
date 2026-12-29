/* The I/Q stream (oproto/opiq.c): a frame's bytes, the block scale, the ring, the room for replies, the quiet
 * times, and what 16 bits with a scale per block keep of a weak signal. */
#include "../oproto/opiq.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI 3.14159265358979323846
static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, what); } } while (0)

static uint8_t wire[8192];
static size_t used, size = 4096;
static void snd(void *ctx, const uint8_t *f, size_t n) { (void)ctx; if (used + n <= size) { memcpy(wire + used, f, n); used += n; } }
static size_t room(void *ctx) { (void)ctx; return size - used; }
static void nomsg(void *ctx, struct oproto_link *k, uint8_t seq, const struct oproto_msg *m) { (void)ctx; (void)k; (void)m; (void)seq; }
static void nodrop(void *ctx, struct oproto_link *k, uint8_t why) { (void)ctx; (void)k; (void)why; }
static const struct oproto_handlers H = { snd, nomsg, nodrop, room, NULL };
static struct opiq a;
static struct oproto_link l;
static int frames, bad;
static uint16_t nums[64];
static uint32_t centres[64];
static double out_i[1 << 16], out_q[1 << 16];
static size_t got;
static void frame(void *ctx, uint8_t type, uint8_t seq, const uint8_t *p, uint16_t len)
{
    struct oproto_msg m;
    (void)ctx; (void)seq;
    if (type != OP_IQ || len != OPIQ_PAYLOAD || oproto_msg_decode(type, p, len, &m) != OPE_OK || m.u.iq.len != OPIQ_BODY) { bad++; return; }
    if (frames < 64) { nums[frames] = m.u.iq.counter; centres[frames] = m.u.iq.centre_hz; }
    frames++;
    for (unsigned k = 0; k < OPIQ_FRAME; k++, got++) {
        const uint8_t *s = m.u.iq.body + 8 + k * 4u;
        const double by = 1.0 / (double)(1u << m.u.iq.body[k / OPIQ_BLOCK]);
        if (got < sizeof out_i / sizeof out_i[0]) {
            out_i[got] = (int16_t)(s[0] | s[1] << 8) * by;
            out_q[got] = (int16_t)(s[2] | s[3] << 8) * by;
        }
    }
}
static void reads(void)
{
    struct oproto_dec d;
    oproto_dec_init(&d);
    for (size_t k = 0; k < used; k++) oproto_dec_feed(&d, wire[k], 0, frame, NULL);
    used = 0;
}
static void fresh(void)
{
    memset(&a, 0, sizeof a);
    used = 0; frames = bad = 0; got = 0;
    opiq_set(&a, true);
}
static float bi[OPIQ_FRAME], bq[OPIQ_FRAME];
static void fill(unsigned n) { while (n--) opiq_tap(&a, bi, bq, OPIQ_FRAME); }

int main(void)
{
    uint8_t rate;
    oproto_link_init(&l, OPL_USB, 6, 0, 0, &H, NULL);
    l.client_max = 1024;
    CHECK(OPIQ_WIRE == 920u && OPIQ_WIRE + OPIQ_KEEP < 4096u - 65u, "a frame's size, and room for it beside a reply");
    CHECK(OP_IQ == 0xDC && OPS_IQ == 7 && OPROTO_CAP2_IQ == 512u && oproto_type_from(OP_IQ) == 2, "the numbers, radio to client");
    CHECK(opiq_caps(OPL_USB) == OPROTO_CAP2_IQ && opiq_caps(OPL_BT) == 0, "not on Bluetooth");
    CHECK(opiq_subscribe(OPL_USB, 1024, 1, &rate) == OPE_OK && rate == 214, "USB: 214 a second");
    CHECK(opiq_subscribe(OPL_BT, 1024, 1, &rate) == OPE_OK && rate == 0, "Bluetooth: 0");
    CHECK(opiq_subscribe(OPL_USB, 911, 1, &rate) == OPE_TOO_BIG && rate == 0, "a client too small is told");
    CHECK(opiq_subscribe(OPL_USB, 911, 0, &rate) == OPE_OK && rate == 0, "a stop always goes");

    /* the scale: the block's strongest sample decides, both ways round, and full scale never wraps */
    fresh();
    for (unsigned k = 0; k < OPIQ_FRAME; k++) { bi[k] = 0.5f; bq[k] = -0.25f; }
    bq[40] = -32768.0f; bi[70] = 40000.0f; bi[100] = 16382.0f; bi[130] = 16384.0f; bi[161] = -200.0f;
    a.centre = 14086000u;
    fill(1);
    a.centre = 7000000u;
    CHECK(opiq_pump(&a, &l, room(NULL), 24, false) == 1, "one frame sent");
    CHECK(wire[8 + 0] != 0 || wire[6] == 0, "counter first");
    reads();
    const uint8_t *sh = a.slot[0].shift;
    CHECK(sh[0] == 8 && sh[1] == 0 && sh[2] == 0 && sh[3] == 1 && sh[4] == 0 && sh[5] == 7 && sh[6] == 8 && sh[7] == 0, "shifts by block");
    CHECK(fabs(out_i[0] - 0.5) < 1e-9 && fabs(out_q[0] + 0.25) < 1e-9, "a quarter of a step comes through");
    CHECK(out_q[40] == -32768.0 && out_i[70] == 32767.0 && out_i[100] == 16382.0 && out_i[161] == -200.0, "full scale, over it, and in between");
    CHECK(frames == 1 && !bad && centres[0] == 14086000u, "the centre is the one at the frame's start");

    /* the ring, a client not reading, and the room for replies */
    memset(bi, 0, sizeof bi); memset(bq, 0, sizeof bq);
    fresh();
    fill(23);
    CHECK(a.full == 0, "107 ms wait");
    fill(3);
    CHECK(a.full == 3, "then the newest are lost");
    unsigned n = opiq_pump(&a, &l, room(NULL), 24, false);
    CHECK(n == 2 && size - used >= OPIQ_KEEP, "two frames a load, and the room kept");
    CHECK(opiq_pump(&a, &l, room(NULL), 24, false) == 0 && a.head - a.tail == 21, "a full link: they wait");
    for (int k = 0; k < 12; k++) { reads(); opiq_pump(&a, &l, room(NULL), 24, false); }
    fill(1);
    opiq_pump(&a, &l, room(NULL), 24, false);
    reads();
    CHECK(frames == 24 && nums[22] == 22 && nums[23] == 26, "the counter tells the three lost");

    /* what lost them: the main loop away, or a computer that reads late */
    fresh();
    opiq_polled(&a, 0xFFFFFFF0u); fill(26); opiq_polled(&a, 0xFFFFFFF0u + 121u);
    CHECK(a.full == 3 && a.away == 121, "a pass of 121 ms, over the clock's own wrap");
    opiq_set(&a, false);
    CHECK(a.full == 3 && a.away == 121, "kept after the stop");
    opiq_set(&a, true);
    CHECK(a.full == 0 && a.away == 0, "from nothing at a start");
    used = size - 100u;
    for (unsigned k = 0; k < 30; k++) { opiq_polled(&a, 5000u + k * 5u); opiq_pump(&a, &l, room(NULL), 24, false); fill(1); }
    CHECK(a.full == 7 && a.away == 5, "nobody reads: lost with the loop coming by");

    /* a second as the radio does it: a block each 2/3 ms, a load out every 3 ms, the loop at 100 ms once */
    fresh();
    int maxed = 0;
    for (int k = 0; k < 1500; k++) {
        opiq_tap(&a, bi, bq, OPIQ_BLOCK);
        const int stuck = k >= 600 && k < 750;
        if (!stuck) opiq_pump(&a, &l, room(NULL), 24, false);
        if (used > (size_t)maxed) maxed = (int)used;
        if (k % 4 == 3) reads();
    }
    reads();
    CHECK(frames == 214 && a.full == 0 && !bad, "214 frames in a second, none lost to a pass of 100 ms");

    /* sending, a backup, a stop */
    fill(5);
    CHECK(opiq_pump(&a, &l, room(NULL), 24, true) == 0 && a.head == a.tail && used == 0, "quiet: nothing sent, nothing kept");
    fill(2);
    opiq_set(&a, false);
    fill(2);
    CHECK(a.head == a.tail && a.counter == 214 + 5 + 2, "off: the tap does nothing");

    /* a whisper beside nothing: 0.3 of a 16-bit step, 40 dB over the codec's own last bit */
    fresh();
    const unsigned N = 224u * 64u;
    for (unsigned k = 0; k < N; k += OPIQ_FRAME) {
        for (unsigned j = 0; j < OPIQ_FRAME; j++) {
            const double w = 2 * PI * 1000.0 * (k + j) / 48000.0;
            bi[j] = (float)(0.3 * cos(w)); bq[j] = (float)(0.3 * sin(w));
        }
        fill(1);
        opiq_pump(&a, &l, room(NULL), 24, false);
        reads();
    }
    double re = 0, im = 0, all = 0;
    for (unsigned k = 0; k < N; k++) {
        const double w = 2 * PI * 1000.0 * k / 48000.0;
        re += out_i[k] * cos(w) + out_q[k] * sin(w); im += out_q[k] * cos(w) - out_i[k] * sin(w);
        all += out_i[k] * out_i[k] + out_q[k] * out_q[k];
    }
    const double sig = (re * re + im * im) / N, noise = all - sig;
    CHECK(got == N && fabs(sqrt(sig / N) - 0.3) < 0.001, "the whisper's level");
    CHECK(10 * log10(sig / noise) > 40, "and 40 dB over what the rounding adds");
    printf("opiq: %d checks, %d failed; the whisper %.1f dB over the rounding\n", checks, fails, 10 * log10(sig / noise));
    return fails != 0;
}
