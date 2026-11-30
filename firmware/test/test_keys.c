/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for keys: a model of the six-line diode matrix (a pressed key pulls
 * its sense line low when its drive line is low, through its diode, so lows chain
 * through two keys as on the real panel), the direct inputs, debounce, short and
 * long press, and the encoder decoder at slow and fast turns, with bounce and a
 * missed edge.
 */
#include <stdio.h>
#include <string.h>
#include "keys.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static int pressed[KEYS_LINES][KEYS_LINES], direct_in[KEYS_DIRECT];
static int driven = -1, drives, releases, open_drive;

static void m_drive(void *c, unsigned l) { (void)c; CHECK(driven < 0); driven = (int)l; drives++; open_drive = 1; }
static void m_release(void *c, unsigned l) { (void)c; CHECK(driven == (int)l); driven = -1; releases++; open_drive = 0; }
static int m_read(void *c, unsigned l)
{
    (void)c;
    int low[KEYS_LINES] = { 0 };
    if (driven < 0) return 1;
    low[driven] = 1;
    for (int pass = 0; pass < (int)KEYS_LINES; pass++)
        for (int d = 0; d < (int)KEYS_LINES; d++)
            for (int s = 0; s < (int)KEYS_LINES; s++)
                if (low[d] && pressed[d][s]) low[s] = 1;
    return !low[l];
}
static int m_direct(void *c, unsigned i) { (void)c; return direct_in[i]; }
static const keys_hooks_t H = { m_drive, m_release, m_read, m_direct, 0 };

static uint32_t scan(void)
{
    return keys_scan_raw(&H, keys_pmr171_matrix, keys_pmr171_matrix_count, keys_pmr171_direct, KEYS_DIRECT);
}
static const keys_matrix_key_t *find(unsigned a, unsigned c)
{
    for (unsigned k = 0; k < keys_pmr171_matrix_count; k++)
        if (keys_pmr171_matrix[k].drive == a && keys_pmr171_matrix[k].sense == c) return &keys_pmr171_matrix[k];
    return 0;
}

static void test_map(void)
{
    uint32_t seen = 0;
    CHECK(keys_pmr171_matrix_count == 28);
    for (unsigned k = 0; k < keys_pmr171_matrix_count; k++) {
        const keys_matrix_key_t *m = &keys_pmr171_matrix[k];
        CHECK(m->drive != m->sense && m->drive < KEYS_LINES && m->sense < KEYS_LINES && m->code < 31);
        CHECK(!(seen & (1ul << m->code)));
        seen |= 1ul << m->code;
    }
    CHECK(!(seen & (1ul << 3)) && !(seen & (1ul << 16)) && (seen & (1ul << KEY_MENU)));
    CHECK(keys_pmr171_direct[1].code == KEY_BAND && keys_pmr171_direct[2].code == KEY_MENU);
}

static void test_scan(void)
{
    memset(pressed, 0, sizeof pressed);
    drives = releases = 0;
    CHECK(scan() == 0 && drives == 6 && releases == 6 && !open_drive);
    for (unsigned k = 0; k < keys_pmr171_matrix_count; k++) {
        const keys_matrix_key_t *m = &keys_pmr171_matrix[k];
        pressed[m->drive][m->sense] = 1;
        CHECK(scan() == 1ul << m->code);
        pressed[m->drive][m->sense] = 0;
    }
    pressed[4][0] = 1;                       /* PE5-PD13 has no key */
    CHECK(scan() == 0);
    pressed[4][0] = 0;
    /* two keys on one drive line: both seen */
    pressed[0][2] = pressed[0][3] = 1;
    CHECK(scan() == ((1ul << 26) | (1ul << 23)));
    memset(pressed, 0, sizeof pressed);
    /* PD13-PH6 and PH6-PB4 pressed: PD13-PB4 reads low too, and is dropped */
    pressed[0][1] = pressed[1][2] = 1;
    CHECK(find(0, 2) && scan() == ((1ul << 30) | (1ul << 19)));
    memset(pressed, 0, sizeof pressed);
    direct_in[0] = direct_in[1] = direct_in[2] = 1;
    CHECK(scan() == ((1ul << 16) | (1ul << KEY_BAND) | (1ul << KEY_MENU)));
    direct_in[0] = direct_in[1] = direct_in[2] = 0;
}

static keys_event_t run(keys_state_t *s, uint32_t raw, unsigned ms, int *nev, keys_event_t *last)
{
    keys_event_t e = { KEYS_EV_NONE, KEYS_NONE };
    for (unsigned t = 0; t < ms; t += 5) {
        e = keys_step(s, &keys_default_timing, raw, 5);
        if (e.kind != KEYS_EV_NONE) { (*nev)++; *last = e; }
    }
    return e;
}

static void test_press(void)
{
    keys_state_t s;
    keys_event_t last = { KEYS_EV_NONE, KEYS_NONE };
    int n = 0;
    keys_init(&s);
    /* chatter: never 20 ms the same, never pressed */
    for (int i = 0; i < 40; i++) keys_step(&s, &keys_default_timing, (i & 1) ? (1ul << KEY_MODE) : 0, 10);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 0 && s.stable == 0);
    /* short */
    run(&s, 1ul << KEY_MODE, 300, &n, &last);
    CHECK(n == 0);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1 && last.kind == KEYS_EV_SHORT && last.code == KEY_MODE);
    /* a bounce while held does not end the press */
    n = 0;
    run(&s, 1ul << KEY_AF, 200, &n, &last);
    keys_step(&s, &keys_default_timing, 0, 5);
    run(&s, 1ul << KEY_AF, 200, &n, &last);
    CHECK(n == 0);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1 && last.kind == KEYS_EV_SHORT && last.code == KEY_AF);
    /* long fires once at 1.5 s while held, no short on release */
    n = 0;
    run(&s, 1ul << KEY_MENU, 1400, &n, &last);
    CHECK(n == 0);
    run(&s, 1ul << KEY_MENU, 2000, &n, &last);
    CHECK(n == 1 && last.kind == KEYS_EV_LONG && last.code == KEY_MENU);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1);
    /* the lowest code of two is followed */
    n = 0;
    run(&s, (1ul << KEY_MODE) | (1ul << KEY_PA), 100, &n, &last);
    run(&s, 0, 100, &n, &last);
    CHECK(n == 1 && last.code == KEY_PA);
}

/* Gray steps (A,B): 00 01 11 10, forward = B leads. One detent is four steps, two
 * of them A edges. The interrupt sees A's edges only, and reads both levels. */
static const int GA[4] = { 0, 0, 1, 1 }, GB[4] = { 0, 1, 1, 0 };
static int ph;
static void quad_cycle(keys_quad_t *q, int dir, int bounce, int drop)
{
    int edges = 0;
    for (int i = 0; i < 4; i++) {
        int olda = GA[ph];
        ph = (ph + (dir > 0 ? 1 : 3)) & 3;
        if (GA[ph] == olda) continue;
        if (drop && edges++ == 0) continue;
        keys_quad_edge(q, GA[ph], GB[ph]);
        if (bounce) { keys_quad_edge(q, !GA[ph], GB[ph]); keys_quad_edge(q, GA[ph], GB[ph]); }
    }
}

static void test_quad(void)
{
    keys_quad_t q;
    ph = 0;
    keys_quad_init(&q, GA[ph], 2, 1);
    for (int i = 0; i < 10; i++) quad_cycle(&q, +1, 0, 0);
    CHECK(keys_quad_take(&q) == 10);
    for (int i = 0; i < 7; i++) quad_cycle(&q, -1, 0, 0);
    CHECK(keys_quad_take(&q) == -7);
    /* slow, with contact bounce on every edge */
    for (int i = 0; i < 25; i++) quad_cycle(&q, +1, 1, 0);
    CHECK(keys_quad_take(&q) == 25);
    for (int i = 0; i < 25; i++) quad_cycle(&q, -1, 1, 0);
    CHECK(keys_quad_take(&q) == -25);
    /* fast: 2000 detents taken in pieces, nothing lost */
    int32_t sum = 0;
    for (int i = 0; i < 2000; i++) { quad_cycle(&q, +1, 0, 0); if (i % 37 == 0) sum += keys_quad_take(&q); }
    sum += keys_quad_take(&q);
    CHECK(sum == 2000);
    /* a missed edge loses at most one detent and the direction holds */
    quad_cycle(&q, +1, 0, 1);
    int32_t m = keys_quad_take(&q);
    CHECK(m >= 0 && m <= 1);
    for (int i = 0; i < 5; i++) quad_cycle(&q, +1, 0, 0);
    m = keys_quad_take(&q);
    CHECK(m >= 4 && m <= 5);
    for (int i = 0; i < 5; i++) quad_cycle(&q, -1, 0, 0);
    m = keys_quad_take(&q);
    CHECK(m <= -4 && m >= -5);
}

static void test_mic(void)
{
    /* the bands' edges: input 7 rows, input 10 columns */
    CHECK(keys_mic_decode(0, 500) == 1);
    CHECK(keys_mic_decode(299, 999) == 1);
    CHECK(keys_mic_decode(300, 1000) == 6);
    CHECK(keys_mic_decode(1999, 1799) == 10);
    CHECK(keys_mic_decode(2000, 1800) == 15);
    CHECK(keys_mic_decode(3999, 4049) == 20);
    CHECK(keys_mic_decode(4000, 600) == KEYS_MIC_NONE);
    CHECK(keys_mic_decode(100, 4050) == KEYS_MIC_NONE);
    CHECK(keys_mic_decode(4095, 4095) == KEYS_MIC_NONE);
    /* the side pair under 500 on input 10 */
    CHECK(keys_mic_decode(601, 0) == 21 && keys_mic_decode(999, 499) == 21);
    CHECK(keys_mic_decode(1401, 0) == 22 && keys_mic_decode(1799, 0) == 22);
    CHECK(keys_mic_decode(600, 0) == KEYS_MIC_NONE && keys_mic_decode(1000, 0) == KEYS_MIC_NONE);
    CHECK(keys_mic_decode(1400, 0) == KEYS_MIC_NONE && keys_mic_decode(1800, 0) == KEYS_MIC_NONE);
    /* each mic key gives a panel code the matrix or a direct key also has, each once */
    uint32_t seen = 0;
    for (unsigned i = 0; i < KEYS_MIC_KEYS; i++) {
        uint8_t c = keys_pmr171_mic[i].code;
        int found = 0;
        for (unsigned k = 0; k < keys_pmr171_matrix_count; k++) found |= keys_pmr171_matrix[k].code == c;
        for (unsigned k = 0; k < KEYS_DIRECT; k++) found |= keys_pmr171_direct[k].code == c;
        CHECK(found && !(seen & (1u << c)));
        seen |= 1u << c;
    }
    CHECK(keys_mic_raw(300, 600) == 1u << (KEY_DIGIT0 + 4));    /* mic 5: digit 4 */
    CHECK(keys_mic_raw(3000, 600) == 1u << KEY_BW);          /* mic 17: P1 */
    CHECK(keys_mic_raw(700, 100) == 1u << KEY_UP);
    CHECK(keys_mic_raw(4095, 4095) == 0);
    /* a mic key is pressed and long-pressed through keys_step like a panel key */
    keys_state_t s;
    keys_init(&s);
    keys_event_t e = {KEYS_EV_NONE, 0};
    uint32_t raw = keys_mic_raw(1000, 1800); /* mic 11: digit 9 */
    for (int i = 0; i < 400; i++) { e = keys_step(&s, &keys_default_timing, raw, 10); if (e.kind) break; }
    CHECK(e.kind == KEYS_EV_LONG && e.code == KEY_DIGIT0 + 9);
}

int main(void)
{
    test_map();
    test_scan();
    test_press();
    test_quad();
    test_mic();
    printf("keys: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures != 0;
}
