/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/uikeys: the main screen's map against the stock and the mockup,
 * each panel and mic key to its key, the band list, the typed frequency, the step, the
 * key line and sleep. */
#include <stdio.h>
#include <string.h>
#include "uikeys.h"
#include "keys.h"

static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* Expected, written from docs/stock-firmware.md § 1 and the mockup's MAIN. */
static const struct { unsigned key; uint8_t s, sp, l, lp, ltx; } want[] = {
    {UK_TURN,  UK_A_TUNE,        UK_P_NONE,  UK_A_TUNE,      UK_P_NONE,  0},
    {UK_ENC,   UK_A_NEXT_STEP,   UK_P_NONE,  UK_A_APPS,      UK_P_NONE,  0},
    {UK_MENU,  UK_A_NONE,        UK_P_NONE,  UK_A_APPS,      UK_P_NONE,  0},
    {UK_UD,    UK_A_TUNE10,      UK_P_NONE,  UK_A_TUNE100,   UK_P_NONE,  0},
    {UK_LR,    UK_A_TUNE,        UK_P_NONE,  UK_A_TUNE,      UK_P_NONE,  0},
    {UK_NUM,   UK_A_ENTRY,       UK_P_NONE,  UK_A_AUTOCALL,  UK_P_NONE,  1},
    {UK_MODE,  UK_A_NEXT_MODE,   UK_P_NONE,  UK_A_SIDEBAND,  UK_P_NONE,  0},
    {UK_BAND,  UK_A_PANEL,       UK_P_BAND,  UK_A_PANEL,     UK_P_CW,    0},
    {UK_BW,    UK_A_NEXT_FILTER, UK_P_NONE,  UK_A_PANEL,     UK_P_SPAN,  0},
    {UK_AB,    UK_A_SWAP_AB,     UK_P_NONE,  UK_A_COPY_AB,   UK_P_NONE,  0},
    {UK_SPLIT, UK_A_PANEL,       UK_P_SPLIT, UK_A_PANEL,     UK_P_CTCSS, 0},
    {UK_AF,    UK_A_PANEL,       UK_P_AF,    UK_A_VFO_MEM,   UK_P_NONE,  0},
    {UK_RF,    UK_A_PANEL,       UK_P_RF,    UK_A_PANEL,     UK_P_USBA,  0},
    {UK_RX,    UK_A_RIT,         UK_P_NONE,  UK_A_PANEL,     UK_P_RIT,   0},
    {UK_NR,    UK_A_NR,          UK_P_NONE,  UK_A_DISPLAY,   UK_P_NONE,  0},
    {UK_DSP,   UK_A_PANEL,       UK_P_DSP,   UK_A_NR_OFF,    UK_P_NONE,  0},
    {UK_PA,    UK_A_PANEL,       UK_P_PA,    UK_A_PA_RANGE,  UK_P_NONE,  0},
    {UK_TUNE,  UK_A_TUNER,       UK_P_NONE,  UK_A_TUNE_TX,   UK_P_NONE,  1},
    {UK_DOT,   UK_A_DMR,         UK_P_NONE,  UK_A_CARRIER,   UK_P_NONE,  1},
    {UK_PWR,   UK_A_METER,       UK_P_NONE,  UK_A_POWER_OFF, UK_P_NONE,  0},
};

static void test_map(void)
{
    CHECK(sizeof want / sizeof want[0] == UK_KEYS);
    for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
        uk_state_t s;
        uk_init(&s, 100000, 2000000000u);
        s.hz_now = 7074000;
        int arg = want[i].key == UK_NUM ? 2 : 1;
        uk_out_t o = uk_press(&s, want[i].key, 0, arg);
        CHECK(o.act == want[i].s && o.tx == 0);
        if (want[i].sp != UK_P_NONE) CHECK(o.panel == want[i].sp);
        uk_init(&s, 100000, 2000000000u);
        o = uk_press(&s, want[i].key, 1, arg);
        CHECK(o.act == want[i].l && o.tx == want[i].ltx);
        if (want[i].lp != UK_P_NONE) CHECK(o.panel == want[i].lp);
        if (want[i].ltx) CHECK(s.msg != NULL && strcmp(s.msg, UK_MSG_TX) == 0);
    }
    /* digits held: only 1-4 send (and do nothing here); the rest have no job */
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    uk_out_t o = uk_press(&s, UK_NUM, 1, 5);
    CHECK(o.act == UK_A_NONE && o.tx == 0 && s.entry_on == 0);
    o = uk_press(&s, UK_NUM, 1, 4);
    CHECK(o.act == UK_A_AUTOCALL && o.tx == 1 && s.entry_on == 0);
    CHECK(uk_map(UK_SCREENS, 0) == NULL && uk_map(0, UK_KEYS) == NULL);
}

static void test_codes(void)
{
    static const struct { uint8_t code; unsigned key; int arg; } c[] = {
        {KEY_RF, UK_RF, 0}, {KEY_PA, UK_PA, 0}, {KEY_BAND, UK_BAND, 0}, {KEY_BW, UK_BW, 0},
        {KEY_RIGHT, UK_LR, 1}, {KEY_LEFT, UK_LR, -1}, {KEY_AF, UK_AF, 0}, {KEY_MENU, UK_ENC, 0},
        {KEY_MODE, UK_MODE, 0}, {KEY_UP, UK_UD, 1}, {KEY_DOWN, UK_UD, -1}, {11, UK_NR, 0},
        {14, UK_TUNE, 0}, {KEY_DIGIT0, UK_NUM, 0}, {KEY_DIGIT0 + 9, UK_NUM, 9},
        {2, UK_KEYS, 0}, {5, UK_KEYS, 0}, {16, UK_KEYS, 0}, {29, UK_KEYS, 0},
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        int a = 99;
        CHECK(uk_key_of_code(c[i].code, &a) == c[i].key && a == c[i].arg);
    }
    /* the hand mic (p. 6): each key repeats a panel key, so it gets that key's job */
    static const unsigned mic_key[KEYS_MIC_KEYS] = {
        UK_NUM, UK_NUM, UK_NUM, UK_BAND, UK_NUM, UK_NUM, UK_NUM, UK_MODE, UK_NUM, UK_NUM, UK_NUM,
        UK_AF, UK_TUNE, UK_NUM, UK_NR, UK_RF, UK_BW, UK_ENC, UK_LR, UK_LR, UK_UD, UK_UD,
    };
    static const int mic_arg[KEYS_MIC_KEYS] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0, 0, 0, 0, 0, 0, 0, -1, 1, 1, -1};
    for (unsigned m = 0; m < KEYS_MIC_KEYS; m++) {
        int a = 99;
        unsigned k = uk_key_of_code(keys_pmr171_mic[m].code, &a);
        CHECK(k == mic_key[m] && a == mic_arg[m]);
        uk_state_t s1, s2;
        uk_init(&s1, 100000, 2000000000u);
        uk_init(&s2, 100000, 2000000000u);
        int pa = 0;
        unsigned pk = uk_key_of_code(keys_pmr171_mic[m].code, &pa);
        uk_out_t a1 = uk_press(&s1, k, 0, a), a2 = uk_press(&s2, pk, 0, pa);
        CHECK(a1.act == a2.act && a1.panel == a2.panel);
    }
    /* a mic key decoded from its ladder levels reaches the same key: P2 is MENU */
    CHECK(keys_mic_raw(3500, 1400) == (1u << KEY_MENU));
}

static void test_bands(void)
{
    uint8_t idx[UK_LIST_MAX];
    unsigned n = uk_band_list(100000, 2000000000u, idx, UK_LIST_MAX);
    CHECK(n == uk_band_count);
    n = uk_band_list(100000, 74000000, idx, UK_LIST_MAX);   /* an HF-only model */
    CHECK(n == 11 && idx[10] == 10);
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    s.hz_now = 14074000;
    uk_out_t o = uk_press(&s, UK_BAND, 0, 0);
    CHECK(o.act == UK_A_PANEL && s.panel == UK_P_BAND && s.row == 5);
    o = uk_press(&s, UK_TURN, 0, 2);
    CHECK(o.act == UK_A_LIST_ROW && s.row == 7);
    o = uk_press(&s, UK_UD, 0, 1);   /* up: one row back */
    CHECK(o.act == UK_A_LIST_ROW && s.row == 6);
    o = uk_press(&s, UK_TURN, 0, 100);
    CHECK(s.row == uk_band_count - 1);
    o = uk_press(&s, UK_TURN, 0, -100);
    CHECK(s.row == 0);
    o = uk_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UK_A_SET_BAND && o.hz == 1840000 && o.closed == 1 && s.panel == UK_P_NONE);
    uk_press(&s, UK_BAND, 0, 0);
    o = uk_press(&s, UK_BAND, 0, 0);   /* its own key closes */
    CHECK(o.act == UK_A_CLOSE && s.panel == UK_P_NONE);
    uk_press(&s, UK_BAND, 0, 0);
    o = uk_press(&s, UK_ENC, 1, 0);    /* held: closes, no tune */
    CHECK(o.act == UK_A_CLOSE);
    uk_press(&s, UK_BAND, 0, 0);
    o = uk_press(&s, UK_MODE, 0, 0);   /* any other key closes and does its job */
    CHECK(o.act == UK_A_NEXT_MODE && o.closed == 1 && s.panel == UK_P_NONE);
}

static void test_entry(void)
{
    CHECK(uk_entry_hz("7074") == 7074000);
    CHECK(uk_entry_hz("14074.5") == 14074500);
    CHECK(uk_entry_hz("145000.125") == 145000125);
    CHECK(uk_entry_hz(".") == 0 && uk_entry_hz("1.2.3") == 0);
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    uk_out_t o = uk_press(&s, UK_NUM, 0, 7);
    CHECK(o.act == UK_A_ENTRY && s.entry_on && strcmp(s.entry, "7") == 0);
    uk_press(&s, UK_NUM, 0, 0);
    uk_press(&s, UK_NUM, 0, 7);
    uk_press(&s, UK_DOT, 0, 0);
    uk_press(&s, UK_DOT, 0, 0);
    o = uk_press(&s, UK_NUM, 0, 4);
    CHECK(o.act == UK_A_ENTRY_EDIT && strcmp(s.entry, "707.4") == 0);
    o = uk_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UK_A_SET_FREQ && o.hz == 707400 && !s.entry_on && o.closed == 2);
    for (int i = 0; i < 12; i++) uk_press(&s, UK_NUM, 0, 1);   /* at most 8 digits */
    CHECK(strcmp(s.entry, "11111111") == 0);
    o = uk_press(&s, UK_ENC, 1, 0);
    CHECK(o.act == UK_A_ENTRY_CANCEL && !s.entry_on);
    uk_press(&s, UK_NUM, 0, 5);
    o = uk_press(&s, UK_ENC, 0, 0);    /* 5 kHz: below the limits */
    CHECK(o.act == UK_A_BAD_FREQ && s.msg != NULL);
    uk_press(&s, UK_NUM, 0, 5);
    o = uk_press(&s, UK_BW, 0, 0);     /* another key cancels and does its job */
    CHECK(o.act == UK_A_NEXT_FILTER && o.closed == 2 && !s.entry_on);
    o = uk_press(&s, UK_DOT, 1, 0);    /* the carrier: nothing, said on the key line */
    CHECK(o.tx && strcmp(s.msg, UK_MSG_TX) == 0);
}

static void test_step_bar_sleep(void)
{
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    CHECK(uk_steps[s.step] == 1000 && uk_step_index(10000) == 4 && uk_step_index(500) == -1);
    CHECK(UK_STEPS == 7 && uk_steps[6] == 1000000 && uk_step_index(1000000) == 6);
    uk_state_t m;
    uk_init(&m, 100000, 2000000000u);
    for (unsigned i = 0; i < 3; i++) uk_press(&m, UK_ENC, 0, 0);
    CHECK(uk_steps[m.step] == 1000000);                 /* 1 kHz, 10 kHz, 100 kHz, 1 MHz */
    uk_press(&m, UK_ENC, 0, 0);
    CHECK(uk_steps[m.step] == 1);                       /* then round to 1 Hz */
    for (unsigned i = 0; i < UK_STEPS; i++) uk_press(&s, UK_ENC, 0, 0);
    CHECK(uk_steps[s.step] == 1000);
    uk_out_t o = uk_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UK_A_NEXT_STEP && o.arg == 4);
    const uk_pair_t *p;
    CHECK(uk_bar(&s, &p) == 4 && strcmp(p[3].key, "BAND") == 0);
    uk_press(&s, UK_NUM, 0, 1);
    CHECK(uk_bar(&s, &p) == 4 && strcmp(p[0].key, "0-9") == 0);
    uk_press(&s, UK_BAND, 0, 0);
    CHECK(uk_bar(&s, &p) == 3 && strcmp(p[2].what, "close") == 0);
    CHECK(uk_bar_on(&s));
    uk_tick(&s, 4999);
    CHECK(uk_bar_on(&s));
    uk_tick(&s, 1);
    CHECK(!uk_bar_on(&s));
    s.bar_always = 1;
    CHECK(uk_bar_on(&s));
    s.bar_always = 0;
    s.panel = UK_P_NONE;
    s.asleep = 1;
    o = uk_press(&s, UK_MODE, 0, 0);   /* asleep: the first key only wakes */
    CHECK(o.act == UK_A_WAKE && !s.asleep && uk_bar_on(&s));
    o = uk_press(&s, UK_MODE, 0, 0);
    CHECK(o.act == UK_A_NEXT_MODE);
}

/* ui-fix item 1: each key, short and long, reaches exactly one handler. The handlers
 * are our map (uk_press), channel mode and UHSDR's buttons; UHSDR's raw key read gets
 * the same mask as its buttons (pmr171_keys_glue.c), so it is not a fourth. */
static void test_route(void)
{
    /* the glue's km_buttons: MENU, BAND, MODE, BW, LEFT, RIGHT */
    const uint32_t uh = 1ul << KEY_MENU | 1ul << KEY_BAND | 1ul << KEY_MODE | 1ul << KEY_BW
                      | 1ul << KEY_LEFT | 1ul << KEY_RIGHT;
    for (unsigned who = UK_S_MAIN; who <= UK_S_UHSDR; who++)
        for (unsigned code = 0; code < 32; code++)
            for (int lg = 0; lg < 2; lg++) {
                const unsigned r = uk_route(who, (uint8_t)code, lg, uh);
                const uint32_t bit = 1ul << code;
                int a = 0;
                const int mapped = uk_key_of_code((uint8_t)code, &a) < UK_KEYS;
                const int n = (r == UK_R_OURS) + (r == UK_R_CHAN)
                            + ((uk_uhsdr_mask(who, uh) & bit) != 0);
                if (who == UK_S_MAIN) {
                    CHECK(n == (mapped || (code == KEY_AF && lg)));
                    CHECK(uk_uhsdr_mask(who, uh) == 0);   /* UHSDR sees no key at all */
                } else if (who == UK_S_OPENING) {
                    CHECK(n == 0);   /* the key that opened UHSDR's menu does nothing more */
                } else {
                    CHECK(n <= 1);
                    CHECK(r != UK_R_OURS);
                    if (r == UK_R_UHSDR) CHECK(uk_uhsdr_mask(who, uh) & bit);
                }
            }
    /* code 10, MENU and the knob press: short is the step only, long the menu only */
    CHECK(uk_route(UK_S_MAIN, KEY_MENU, 0, 1ul << KEY_MENU) == UK_R_OURS);
    CHECK(uk_route(UK_S_MAIN, KEY_MENU, 1, 1ul << KEY_MENU) == UK_R_OURS);
    uk_state_t s;
    uk_init(&s, 1800000u, 54000000u);
    int a = 0;
    const unsigned k = uk_key_of_code(KEY_MENU, &a);
    const uint8_t step0 = s.step;
    uk_out_t o = uk_press(&s, k, 0, a);
    CHECK(o.act == UK_A_NEXT_STEP);
    CHECK(s.step != step0);
    o = uk_press(&s, k, 1, a);
    CHECK(o.act == UK_A_APPS);
    /* AF held: channel mode, not our map's VFO/MEM as well */
    CHECK(uk_route(UK_S_MAIN, KEY_AF, 1, uh) == UK_R_CHAN);
    CHECK(uk_route(UK_S_MAIN, KEY_AF, 0, uh) == UK_R_OURS);
    /* up and down held: our fast step, not channel mode's band scan as well */
    CHECK(uk_route(UK_S_MAIN, KEY_UP, 1, uh) == UK_R_OURS);
    CHECK(uk_route(UK_S_CHAN, KEY_UP, 1, uh) == UK_R_CHAN);
    CHECK(uk_route(UK_S_CHAN, KEY_MODE, 0, uh) == UK_R_UHSDR);
}

int main(void)
{
    test_map();
    test_codes();
    test_bands();
    test_entry();
    test_step_bar_sleep();
    test_route();
    printf("uikeys: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
