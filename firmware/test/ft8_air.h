/* SPDX-License-Identifier: GPL-3.0-or-later
 * The FT8 glue with something to hear: made slots through its audio tap, its own engine, decoder and sequencer, part of
 * test_send_glue.c (the receive-only build has the lists' part of it). */
#include <math.h>
#include "fx.h"

struct air_sig { const char *text; float hz; uint32_t lead_ms; float amp; };
static int air_ft4;
static int64_t air_slot = -1;
static float air_x[15 * 12000], air_one[15 * 12000];
/* what is heard in a slot: up to 60 signals into s, how many. sends: what we have sent since the case began */
static int (*air_script)(int64_t slot, int sends, struct air_sig *s);
static char air_sent[64];                              /* a letter a send: C a CQ, G a grid, R a report, r an R-report, 7 RR73, 3 73 */
static int air_sends, air_gaps, air_lates;             /* sends that skipped a slot of ours; that keyed later than fx_run_late_ms */
static int64_t air_last;
static uint64_t air_rs = 88172645463325252ull;
static double air_uni(void) { air_rs ^= air_rs << 13; air_rs ^= air_rs >> 7; air_rs ^= air_rs << 17; return ((double)(air_rs >> 11) + 0.5) / 9007199254740992.0; }
static uint32_t air_per(void) { return air_ft4 ? 7500u : 15000u; }
static void air_fill(int64_t slot)
{
    static struct air_sig s[60];
    static struct fx_tx t;
    const uint32_t len = air_per() * 12u;
    const int n = air_script ? air_script(slot, air_sends, s) : 0;
    memset(air_x, 0, sizeof air_x);
#ifndef AIR_NOISE                                      /* a slot nobody sends in: noise too, slower */
    if (n)
#endif
        for (uint32_t i = 0; i < len; i++) air_x[i] = (float)(0.001 * sqrt(-2.0 * log(air_uni())) * cos(6.283185307179586 * air_uni()));
    for (int k = 0; k < n; k++) {
        CHECK(fx_tx_prepare(&t, air_ft4 ? FX_FT4 : FX_FT8, s[k].text, s[k].hz, 12000, s[k].lead_ms) == 0, "%s encodes", s[k].text);
        memset(air_one, 0, sizeof air_one);
        fx_tx_fill(&t, air_one, len);
        for (uint32_t i = 0; i < len; i++) air_x[i] += s[k].amp * air_one[i];
    }
}
#ifndef PMR171_RX_ONLY
static void air_note(bool was, uint32_t at)            /* the pass at that time: what it keyed, if it did */
{
    if (was || ts.txrx_mode != TRX_MODE_TX) return;
    struct oproto_msg m;
    Pmr171Ft8_TxMsg(&m);
    const char *const text = (const char *)m.u.ft8_tx.text, *const x = strrchr(text, ' ') + 1;
    if (air_sends < 60) air_sent[air_sends] = !strncmp(text, "CQ ", 3) ? 'C' : !strcmp(x, "RR73") ? '7' : !strcmp(x, "73") ? '3' : x[0] == 'R' ? 'r' : x[0] == '-' || x[0] == '+' ? 'R' : 'G';
    air_sent[++air_sends < 63 ? air_sends : 63] = 0;
    if (air_last >= 0 && air_slot != air_last + 2) air_gaps++;
    if (at % air_per() > air_per() / 10u) air_lates++;
    air_last = air_slot;
}
#endif
static void air_pass(void)                             /* 10 ms on the air, and a pass */
{
    if (now_ms / air_per() != (uint64_t)air_slot) air_fill(air_slot = now_ms / air_per());
    Pmr171Ft8_AudioTap(air_x + now_ms % air_per() * 12u, 120, 12000);
#ifndef PMR171_RX_ONLY
    const bool was = ts.txrx_mode == TRX_MODE_TX;
#endif
    pass(10);
#ifndef PMR171_RX_ONLY
    air_note(was, now_ms - 10u);
#endif
}
/* a main loop that takes `other` ms a pass beside the decode, and a decode step air_step cycles: a pass is as long as both, and
 * the audio of that time waits for the next one */
static uint32_t air_len, air_rest, air_longest;
static void air_loaded(uint32_t other)
{
    static float x[1000 * 12];
    uint32_t n = 0;
    for (uint32_t t = now_ms - air_len; t != now_ms; t++, n += 12) {
        if (t / air_per() != (uint64_t)air_slot) air_fill(air_slot = t / air_per());
        memcpy(x + n, air_x + t % air_per() * 12u, 12 * sizeof *x);
    }
    for (uint32_t i = 0; i < n; i += 120) Pmr171Ft8_AudioTap(x + i, n - i < 120 ? n - i : 120, 12000);
#ifndef PMR171_RX_ONLY
    const bool was = ts.txrx_mode == TRX_MODE_TX;
#endif
    const uint32_t at = now_ms, c0 = stub_reg.CYCCNT;
    pass(10);
    air_rest += (stub_reg.CYCCNT - c0) / 400u;         /* us */
    air_len = ts.txrx_mode == TRX_MODE_TX ? 10u : other + air_rest / 1000u;
    if (air_len > air_longest) air_longest = air_len;
    air_rest %= 1000u;
    if (!air_len) air_len = 1u;
    now_ms = at + air_len;
#ifndef PMR171_RX_ONLY
    air_note(was, at);
#endif
}
static void air_until(int64_t slot, uint32_t into) { while (now_ms < (uint64_t)slot * air_per() + into) air_pass(); }
/* the mode anew, silence up to the next even slot's start: that slot */
static int64_t air_open(int ft4)
{
    air_script = NULL;
    ts.dmod_mode = DEMOD_USB;
    ts.tx_audio_source = TX_AUDIO_MIC;   /* the default: own-source */
    pmr171_ft8_mode = 0; pass(50);
    while (now_ms % 30000u != 1000u) pass(10);         /* always the same time into a slot, so the same audio gives the same list */
    air_ft4 = ft4; air_slot = -1;
    Pmr171Ft8_AudioTap(air_x, 0, 12000);
    pmr171_ft8_mode = ft4 ? 2 : 1; pass(50);
    const int64_t s = now_ms / air_per() / 2u * 2 + 2;
    air_until(s, 0);
    air_sends = air_gaps = air_lates = 0; air_sent[0] = 0; air_last = -1;
    return s;
}

/* the lists as the links get them: the lines of each slot, by the number it goes by */
static struct { uint16_t slot; int n, last, parts; char text[80][FX_TEXT_LEN]; } air_told[4];   /* the latest first */
static bool air_full;                                  /* no room on the link */
static int air_room = -1;                              /* full after this many frames; -1 never */
static int air_empty;                                  /* frames with no line in them */
static int air_list(const struct oproto_msg *m)
{
    if (air_full || !air_room) return 0;
    if (air_room > 0) air_room--;
    if (!air_told[0].parts || air_told[0].slot != m->u.ft8_list.slot) {
        memmove(air_told + 1, air_told, sizeof air_told - sizeof air_told[0]);
        memset(air_told, 0, sizeof air_told[0]);
        air_told[0].slot = m->u.ft8_list.slot;
    }
    air_told[0].parts++;
    air_empty += !m->u.ft8_list.n;
    air_told[0].last += (m->u.ft8_list.flags & OPROTO_FT8_LAST) != 0;
    size_t at = 0;
    for (int i = 0; i < m->u.ft8_list.n && air_told[0].n < 80; i++) {
        struct oproto_ft8_line l;
        const int w = oproto_ft8_line_get(m->u.ft8_list.lines + at, m->u.ft8_list.len - at, &l);
        CHECK(w > 0, "a line reads");
        if (w <= 0) break;
        at += (size_t)w;
        snprintf(air_told[0].text[air_told[0].n++], FX_TEXT_LEN, "%.*s", l.len, l.text);
    }
    return 1;
}
static int air_told_of(int64_t slot, const char *text)     /* how often that slot's lists had it */
{
    int k = 0;
    for (int i = 0; i < 4; i++) for (int j = 0; j < air_told[i].n; j++) k += air_told[i].slot == slot && !strcmp(air_told[i].text[j], text);
    return k;
}
static int64_t air_when;
static char air_texts[60][FX_TEXT_LEN];
/* twelve stations (or air_many), and one 16 dB under the first: the second pass's */
static int air_many = 12;
static int air_dozen(int64_t slot, int sends, struct air_sig *s)
{
    (void)sends;
    if (slot < air_when) return 0;
    const float step = (air_ft4 ? 2160.0f : 1800.0f) / (float)air_many;
    for (int i = 0; i < air_many; i++) {
        snprintf(air_texts[i], FX_TEXT_LEN, "CQ K%dA%c%c FN42", (int)(slot % 10), 'A' + (int)(slot / 10 % 26), 'A' + i);
        s[i] = (struct air_sig){ air_texts[i], 400.0f + step * (float)i, 500, 0.02f };
    }
    snprintf(air_texts[air_many], FX_TEXT_LEN, "CQ W%dA%cZ EN37", (int)(slot % 10), 'A' + (int)(slot / 10 % 26));
    s[air_many] = (struct air_sig){ air_texts[air_many], 400.0f + (air_ft4 ? 33.0f : 11.0f), 620, 0.02f / 6.3f };
    return air_many + 1;
}
static void air_told_once(const char *what, int64_t slot, int n)
{
    int right = 0;
    for (int i = 0; i < n; i++) right += air_told_of(slot, air_texts[i]) == 1;
    CHECK(right == n, "%s, %s: slot %lld: %d of %d lines told once", air_ft4 ? "FT4" : "FT8", what, (long long)slot, right, n);
}
static void test_ft8_told(void)
{
    for (int ft4 = 0; ft4 < 2; ft4++)
        for (int full = 0; full < 2; full++) {         /* full: the link has no room until the whole list is in */
            const int64_t s = air_open(ft4);
            air_when = s; air_script = air_dozen;
            memset(air_told, 0, sizeof air_told);
            air_until(s, air_per() - 20u);
            CHECK(full || (air_told_of(s, air_texts[0]) == 1 && !air_told_of(s, air_texts[12])), "the first lines before the slot ends");
            air_full = full;
            if (full) memset(air_told, 0, sizeof air_told);
            air_until(s + 1, 1000);
            air_full = false;
            air_pass(); air_pass(); air_pass(); air_pass();
            air_script(s, 0, (struct air_sig[13]){ { 0 } });   /* that slot's texts again */
            if (!full) air_told_once("told in two parts", s, 13);
            else CHECK(air_told_of(s, air_texts[12]) == 1, "the last line waits for room");
            CHECK(air_told[0].last >= 1, "and the end is said");
        }
    pmr171_ft8_mode = 0; pass(50);
}
/* a slot whose decode is given up after its first lines were told (FT4, a slow main loop): the next slot's lines are all told */
static void test_ft8_lost_slot(void)
{
    const int64_t s = air_open(1);
    static struct air_sig x[60];
    air_many = 24; air_when = s; air_script = air_dozen;
    memset(air_told, 0, sizeof air_told);
    air_until(s + 1, 0);
    CHECK(air_told[0].n >= 20, "the first slot's first lines: %d", air_told[0].n);
    stub_cycles = 4u * 480000u;                        /* a step a pass: not done when the next slot is in */
    air_until(s + 1, 6000);
    stub_cycles = 0;
    air_until(s + 1, air_per() - 20u);
    (void)air_dozen(s + 1, 0, x);
    int first = 0;
    for (int i = 0; i < 24; i++) first += air_told_of(s + 1, air_texts[i]) == 1;
    CHECK(first >= 20, "after a lost slot the next one's first lines are told before it ends: %d of 24", first);
    air_until(s + 2, 1000);
    (void)air_dozen(s + 1, 0, x);
    air_told_once("after a lost slot", s + 1, 24);
    air_many = 12;
    pmr171_ft8_mode = 0; pass(50);
}
/* a link with room for one frame of a long list until the next list is there: that one is told from its first line */
static void test_ft8_slow_link(void)
{
    /* the first lines still going out while later passes add to them: none twice, and no empty frame after them */
    for (int ft4 = 0; ft4 < 2; ft4++) {
        const int64_t s0 = air_open(ft4);
        air_many = 24; air_when = s0; air_script = air_dozen;
        memset(air_told, 0, sizeof air_told);
        air_empty = 0;
        air_room = 0;
        const uint32_t end = ft4 ? 3000u : 5000u;
        int n0 = 0; uint32_t g0;
        while (!(Pmr171Ft8_Decodes(&n0, &g0) && n0 >= 24)) air_pass();
        stub_cycles = 400000u;                         /* a step or two a pass */
        while (now_ms < (uint64_t)(s0 + 1) * air_per() + end && Pmr171Ft8_Decodes(&n0, &g0) && n0 < 25) air_pass();
        CHECK(n0 == 25 && !air_told[0].n, "%s: the later pass's line is in the list, none told: %d lines, %d told", ft4 ? "FT4" : "FT8", n0, air_told[0].n);
        air_room = -1;
        air_pass(); air_pass(); air_pass(); air_pass();
        stub_cycles = 0;
        air_until(s0 + 1, end);
        static struct air_sig y[60];
        (void)air_dozen(s0, 0, y);
        air_told_once("the list grew while it went out", s0, 25);
        CHECK(!air_empty, "%s: %d empty frames after it", ft4 ? "FT4" : "FT8", air_empty);
        CHECK(air_told[0].last >= 1, "and its end is said");
    }
    static struct air_sig x[60];
    int n; uint32_t gen;
    const int64_t s = air_open(0);
    air_many = 24; air_when = s; air_script = air_dozen;
    memset(air_told, 0, sizeof air_told);
    air_room = 1;
    air_until(s + 1, 0);
    CHECK(air_told[0].n > 5 && air_told[0].n < 24, "one frame of the list: %d lines", air_told[0].n);
    air_empty = 0;
    air_until(s + 1, 13000);
    stub_cycles = 4u * 480000u;                        /* a step a pass: room again just after the next decode has started */
    while (Pmr171Ft8_Decodes(&n, &gen) && n) air_pass();
    air_room = -1;
    for (int i = 0; i < 20; i++) air_pass();
    CHECK(!air_empty && air_told[0].slot == (uint16_t)(s % 5760), "a list cut short sends nothing under the next slot's number: %d empty frames", air_empty);
    stub_cycles = 0;
    air_until(s + 2, 1000);
    (void)air_dozen(s + 1, 0, x);
    air_told_once("after a list cut short", s + 1, 25);
    air_many = 12;
    pmr171_ft8_mode = 0; pass(50);
}

/* how long the main loop is kept by one pass of the decode: steps of half a ms, 400,000 cycles a ms */
static void test_ft8_slice(void)                       /* the rest of the main loop short, as on the FT8 screen: no longer slice */
{
    static struct air_sig x[60];
    uint8_t clock;
    uint32_t ms, cycles;
    const int64_t s = air_open(0);
    air_many = 12; air_when = s; air_script = air_dozen;
    air_until(s, 13000);
    stub_cycles = 200000u; air_len = 10; air_rest = 0;
    while (now_ms < (uint64_t)(s + 1) * air_per() + 3000u) air_loaded(0);
    now_ms += 10u - now_ms % 10u;
    stub_cycles = 0;
    (void)Pmr171Ft8_State(&clock, &ms, &cycles);
    CHECK(cycles >= 400000u && cycles <= 1200000u, "a pass gives the decode 2 ms, and the step under way ends: %u cycles", (unsigned)cycles);
    air_until(s + 2, 0);
    (void)air_dozen(s, 0, x);
    air_told_once("in short slices", s, 13);
    pmr171_ft8_mode = 0; pass(50);
}

/* 55 stations in a slot, 50 Hz apart, one of them to us: five more than the list holds. The first time finds a line that
 * went; picked on the screen, the same slot keeps it */
static int air_crowd(int64_t slot, int sends, struct air_sig *s)
{
    (void)sends;
    if (slot != air_when) return 0;
    air_rs = 88172645463325252ull;                     /* the same noise each time */
    for (int i = 0; i < 55; i++) {
        snprintf(air_texts[i], FX_TEXT_LEN, i == 20 ? "VE1ABC K1ABC FN42" : "CQ K1A%c%c FN42", 'A' + i / 26, 'A' + i % 26);
        s[i] = (struct air_sig){ air_texts[i], 210.0f + 50.0f * (float)i, 500, i == 20 ? 0.0015f : 0.006f + 0.0002f * (float)(i * 7 % 55) };
    }
    return 55;
}
static void test_ft8_full(void)
{
    static char went[FX_TEXT_LEN];
    pmr171_ft8_station[0] = 'V' | 'E' << 8; pmr171_ft8_station[1] = '1' | 'A' << 8; pmr171_ft8_station[2] = 'B' | 'C' << 8;
    for (int again = 0; again < 2; again++) {          /* again: the link has room for one frame, then none until the list is whole */
        const int64_t s = air_open(0);
        air_when = s; air_script = air_crowd;
        picked = again ? went : NULL;
        memset(air_told, 0, sizeof air_told);
        air_room = again ? 1 : -1;
        air_until(s + 1, 4000);
        air_room = -1;
        air_until(s + 1, 5000);
        int n, missed = 0, told = 0, more = 0, us = 0, pick = 0; uint32_t gen;
        const struct fx_decode *const l = Pmr171Ft8_Decodes(&n, &gen);
        for (int i = 0; i < n; i++) { missed += !air_told_of(s, l[i].text); us += !strcmp(l[i].text, air_texts[20]); pick += !strcmp(l[i].text, went); }
        for (int i = 0; i < 55; i++) {
            const int k = air_told_of(s, air_texts[i]);
            bool in = false;
            for (int j = 0; j < n; j++) in |= !strcmp(l[j].text, air_texts[i]);
            told += k >= 1; more += k > 1;
            if (!again && k && !in) memcpy(went, air_texts[i], sizeof went);
        }
        CHECK(n == FX_MAX_DECODES && (again || told > n), "more stations than lines: %d told, %d listed", told, n);
        CHECK(!missed, "each listed line was told: %d of %d not", missed, n);
        CHECK(more <= 3, "told twice: only one that went and was read again, stronger: %d", more);
        CHECK(us == 1 && went[0] && pick == again, "the line to us (%d) is listed, '%s' only when picked (%d)", us, went, pick);
    }
    picked = NULL;
    pmr171_ft8_mode = 0; pass(50);
}

#ifndef PMR171_RX_ONLY
static int air_state(void) { struct oproto_msg m; Pmr171Ft8_TxMsg(&m); return m.u.ft8_tx.step; }
static int air_say(struct air_sig *s, const char *text) { s[0] = (struct air_sig){ text, 1200.0f, 500, 0.01f }; return 1; }
/* the last of the panel's five CQs is answered, once */
static int air_fifth(int64_t slot, int n, struct air_sig *s) { return (slot & 1) && n == 5 ? air_say(s, "VE1ABC K1ABC FN42") : 0; }
/* an answer, then nothing */
static int air_silent(int64_t slot, int n, struct air_sig *s) { return (slot & 1) && n == 1 ? air_say(s, "VE1ABC K1ABC FN42") : 0; }
/* they send R-10 a second time: they missed our RR73 */
static int air_again(int64_t slot, int n, struct air_sig *s)
{
    return !(slot & 1) || !n ? 0 : air_say(s, n == 1 ? "VE1ABC K1ABC FN42" : n < 4 ? "VE1ABC K1ABC R-10" : "VE1ABC K1ABC 73");
}
/* their R-10 comes only after our third report */
static int air_third(int64_t slot, int n, struct air_sig *s)
{
    return !(slot & 1) || (n != 1 && n != 4) ? 0 : air_say(s, n == 1 ? "VE1ABC K1ABC FN42" : "VE1ABC K1ABC R-10");
}
/* a contact of ours, a slot at a time: each step is sent as often as with the whole list told at once */
static void test_ft8_contacts(void)
{
    static const struct { const char *name; int (*script)(int64_t, int, struct air_sig *); int port; int slots; const char *sent; int end; } T[] = {
        { "only the panel's fifth CQ is answered", air_fifth, -1, 21, "CCCCCRRRR", FXS_STOPPED },
        { "an answer, then silence", air_silent, 0, 13, "CRRRR", FXS_STOPPED },
        { "R-10 again: they missed our RR73", air_again, 0, 11, "CR77", FXS_DONE },
        { "R-10 only after our third report", air_third, 0, 13, "CRRR7", FXS_DONE } };
    for (int ft4 = 0; ft4 < 2; ft4++)
        for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
            const int64_t s = air_open(ft4);
            air_script = T[i].script;
            CHECK(Pmr171Ft8_Send(T[i].port, OPROTO_FT8_CQ, 0, 1500, (const uint8_t *)"", 0) == 0, "CQ taken");
            air_until(s + T[i].slots, 0);
            CHECK(!strcmp(air_sent, T[i].sent), "%s, %s: sent %s, wanted %s", ft4 ? "FT4" : "FT8", T[i].name, air_sent, T[i].sent);
            CHECK(ft8_run() == FXR_IDLE && ft8_stop() == FXR_S_DONE && air_state() == T[i].end, "%s, %s: ended: run %d stop %d step %d", ft4 ? "FT4" : "FT8", T[i].name, ft8_run(), ft8_stop(), air_state());
            CHECK(!air_gaps && !air_lates, "%s, %s: each slot of ours (%d not), in time (%d not)", ft4 ? "FT4" : "FT8", T[i].name, air_gaps, air_lates);
        }
}

/* a partner with another station sending close beside, in their slots: only the first pass's lines are in time for our next
 * send, so it must hear both. Our CQ, their grid, our report, R-10, our RR73, 73: no send twice */
static float air_by_hz, air_by_amp, air_p_hz, air_p_amp;
static int air_beside(int64_t slot, int n, struct air_sig *s)
{
    if (!(slot & 1) || !n) return 0;
    const char c = air_sent[n - 1];
    s[0] = (struct air_sig){ c == 'C' ? "VE1ABC K1ABC FN42" : c == 'R' ? "VE1ABC K1ABC R-10" : "VE1ABC K1ABC 73", air_p_hz, 440, air_p_amp };
    s[1] = (struct air_sig){ "CQ N0XYZ EN37", air_p_hz + air_by_hz, 560, air_p_amp * air_by_amp };
    return 2;
}
static void test_ft8_beside(void)
{
    static const struct { float hz, amp; const char *name; } T[] = { { 20.0f, 1.0f, "20 Hz beside, as strong" }, { 30.0f, 1.41f, "30 Hz beside, 3 dB stronger" } };
    for (int ft4 = 0; ft4 < 2; ft4++) {
        int done = 0;
        for (unsigned i = 0; i < sizeof T / sizeof *T; i++)
            for (int k = 0; k < 6; k++) {
                air_rs = 88172645463325252ull + (uint64_t)k;
                const int64_t s = air_open(ft4);
                air_by_hz = T[i].hz; air_by_amp = T[i].amp; air_p_hz = 1410.0f + 53.0f * (float)k; air_p_amp = 0.004f + 0.001f * (float)k;
                air_script = air_beside;
                CHECK(ft8_cq() == 0, "CQ taken");
                air_until(s + 7, 0);
                const bool ok = !strcmp(air_sent, "CR7") && air_state() == FXS_DONE && !air_lates;
                if (!ok) printf("  %s, a station %s, contact %d: sent %s\n", ft4 ? "FT4" : "FT8", T[i].name, k, air_sent);
                done += ok;
                if (ft8_run() != FXR_IDLE) (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
                pass(1000);
            }
        /* FT4: one in some twenty such pairs shows no trace of the partner in the first search */
        CHECK(done >= (ft4 ? 11 : 12), "%s, a station close beside: %d of 12 contacts done with no send twice", ft4 ? "FT4" : "FT8", done);
    }
}

/* a partner among 24 stations */
static int air_among(int64_t slot, int n, struct air_sig *s)
{
    if (!(slot & 1)) return 0;
    const int k = air_dozen(slot, n, s);
    if (!n) return k;
    const char c = air_sent[n - 1];
    s[k] = (struct air_sig){ c == 'C' ? "VE1ABC K1ABC FN42" : c == 'R' ? "VE1ABC K1ABC R-10" : "VE1ABC K1ABC 73", air_ft4 ? 2650.0f : 2400.0f, 440, air_p_amp };
    return k + 1;
}
/* the first pass is done before a reply must go out, however long the rest of the main loop takes (2, 4 and 8 ms a pass), and one
 * that can't be (a step takes 2.5 ms) still gives what it has in time: no send twice. A step's 1.65 ms makes
 * the first pass of 24 stations 1.2 to 1.4 s long, as counted for the radio */
#define AIR_STEP 660000u
static void test_ft8_busy(void)
{
    static const struct { uint32_t other, step; } T[] = { { 2, AIR_STEP }, { 4, AIR_STEP }, { 8, AIR_STEP }, { 8, 1000000u } };
    static struct air_sig x[60];
    for (int ft4 = 0; ft4 < 2; ft4++)
        for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
            const int64_t s = air_open(ft4);
            const char *const m = ft4 ? "FT4" : "FT8";
            air_many = 24; air_when = s; air_script = air_among; air_p_amp = i == 3 ? 0.04f : 0.012f;
            memset(air_told, 0, sizeof air_told);
            CHECK(ft8_cq() == 0, "CQ taken");
            stub_cycles = T[i].step; air_len = 10; air_rest = air_longest = 0;
            int first = 0;
            for (int64_t k = 1; k < 6; k += 2) {
                while (now_ms < (uint64_t)(s + k + 1) * air_per() + air_per() / 20u) air_loaded(T[i].other);
                (void)air_dozen(s + k, 0, x);
                for (int j = 0; j < 24; j++) first += air_told_of(s + k, air_texts[j]) == 1;
            }
            while (now_ms < (uint64_t)(s + 7) * air_per()) air_loaded(T[i].other);
            stub_cycles = 0;
            printf("  %s, %u ms of other work, a step %u: sent %s, %d of 72 lines in time, longest pass %u ms\n", m, (unsigned)T[i].other, (unsigned)T[i].step, air_sent, first, (unsigned)air_longest);
            CHECK(!strcmp(air_sent, "CR7") && !air_lates, "%s, %u ms of other work a pass: a contact with no send twice: %s, %d late", m, (unsigned)T[i].other, air_sent, air_lates);
            CHECK(i == 3 || first >= 70, "%s, %u ms of other work a pass: the first lines in time for a reply: %d of 72", m, (unsigned)T[i].other, first);
            CHECK(air_longest <= T[i].other + 16u + 3u * T[i].step / 400000u + 1u, "%s, %u ms of other work: the longest pass %u ms", m, (unsigned)T[i].other, (unsigned)air_longest);
            if (ft8_run() != FXR_IDLE) (void)Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0);
            now_ms += 10u - now_ms % 10u;
            pass(1000);
        }
    air_many = 12;
    pmr171_ft8_mode = 0; pass(50);
}

/* a caller 16 dB under another station: heard by the second pass, after the first lines were told */
static int air_under(int64_t slot, int n, struct air_sig *s)
{
    (void)n;
    if (slot != air_when) return 0;
    s[0] = (struct air_sig){ "CQ W9XYZ EN37", 1200.0f, 500, 0.02f };
    s[1] = (struct air_sig){ "VE1ABC K1ABC FN42", 1200.0f + (air_ft4 ? 33.0f : 11.0f), 620, 0.02f / 6.3f };
    return 2;
}
static void test_ft8_late_line(void)
{
    for (int ft4 = 0; ft4 < 2; ft4++) {
        const char *const m = ft4 ? "FT4" : "FT8";
        int64_t s = air_open(ft4);                     /* our slot held up by a flash erase: the line comes before our key-up */
        air_script = air_under; air_when = s + 1;
        CHECK(ft8_cq() == 0, "CQ taken");
        air_until(s + 2, 0);
        CHECK(!strcmp(air_sent, "C") && air_state() == FXS_CQ, "%s: the first lines have no answer: %s step %d", m, air_sent, air_state());
        stop_for(10, ft4 ? 500 : 1000);
        air_until(s + 3, 0);
        CHECK(!strcmp(air_sent, "CR") && !air_lates, "%s: the late line is answered in the same slot, in time: %s, %d late", m, air_sent, air_lates);
        CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0) == 0, "stop");
        pass(1000);

        s = air_open(ft4);                             /* a run started since the first lines: what came before it isn't its answer */
        air_script = air_under; air_when = s + 1;
        air_until(s + 1, air_per() - 10u);
        stub_cycles = 4u * 480000u / 8u;               /* 8 steps a pass from here: the second pass takes a while */
        air_until(s + 2, 20);
        CHECK(ft8_cq() == 0, "CQ taken");
        stop_for(10, air_per());
        air_until(s + 2, air_per() * 3u / 4u);
        stub_cycles = 0;
        int n; uint32_t gen;
        CHECK(Pmr171Ft8_Decodes(&n, &gen) && n == 2, "%s: the hidden line came: %d lines", m, n);
        CHECK(air_state() == FXS_CQ && ft8_run() == FXR_WAIT, "%s: the new CQ stands: step %d run %d", m, air_state(), ft8_run());
        CHECK(Pmr171Ft8_Send(0, OPROTO_FT8_STOP, 0, 0, NULL, 0) == 0, "stop");
        pass(1000);
    }
}
#endif
