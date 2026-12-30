/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/uikeys: the main screen's map against the stock and the mockup,
 * each panel and mic key to its key, the band list, the typed frequency, the step, the
 * key line and sleep. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uikeys.h"
#include "txpolicy.h"
#include "txp_pmr171.h"
#include "txprotect.h"
#include "rxpanel.h"
#include "cwpanel.h"
#include "keys.h"

static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* Expected, written from docs/stock-firmware.md § 1 and the mockup's MAIN. */
static const struct { unsigned key; uint8_t s, sp, l, lp, ltx; } want[] = {
    {UK_TURN,  UK_A_TUNE,        UK_P_NONE,  UK_A_TUNE,      UK_P_NONE,  0},
    {UK_ENC,   UK_A_NEXT_STEP,   UK_P_NONE,  UK_A_APPS,      UK_P_NONE,  0},
    {UK_MENU,  UK_A_APPS,        UK_P_NONE,  UK_A_PANEL,     UK_P_KEYDIR, 0},   /* menus-fix */
    {UK_UD,    UK_A_TUNE10,      UK_P_NONE,  UK_A_TUNE10,    UK_P_NONE,  0},
    {UK_LR,    UK_A_TUNE,        UK_P_NONE,  UK_A_SCAN,      UK_P_NONE,  0},
    {UK_NUM,   UK_A_ENTRY,       UK_P_NONE,  UK_A_AUTOCALL,  UK_P_NONE,  1},
    {UK_MODE,  UK_A_MODE_LIST,   UK_P_MODES, UK_A_PANEL,     UK_P_M_SSB, 0},   /* hold: the mode heard's page (LSB here) */
    {UK_BAND,  UK_A_PANEL,       UK_P_BAND,  UK_A_CHANNELS,  UK_P_NONE,  0},
    {UK_BW,    UK_A_BW_OPEN,     UK_P_NONE,  UK_A_PANEL,     UK_P_SPAN,  0},   /* bw-cycle part 2 */
    {UK_AB,    UK_A_SWAP_AB,     UK_P_NONE,  UK_A_COPY_AB,   UK_P_NONE,  0},
    {UK_SPLIT, UK_A_SPLIT,       UK_P_NONE,  UK_A_PANEL,     UK_P_CTCSS, 0},
    {UK_AF,    UK_A_PANEL,       UK_P_AF,    UK_A_MUTE,      UK_P_NONE,  0},
    {UK_RF,    UK_A_PANEL,       UK_P_RF,    UK_A_PANEL,     UK_P_USBA,  0},
    {UK_RX,    UK_A_RIT,         UK_P_NONE,  UK_A_PANEL,     UK_P_RIT,   0},
    {UK_NR,    UK_A_NR,          UK_P_NONE,  UK_A_DISPLAY,   UK_P_NONE,  0},
    {UK_DSP,   UK_A_PANEL,       UK_P_DSP,   UK_A_NR_OFF,    UK_P_NONE,  0},
    {UK_PA,    UK_A_PANEL,       UK_P_PA,    UK_A_TX_LOCK,   UK_P_NONE,  0},   /* keys-ind: hold, TX off or on */
    {UK_TUNE,  UK_A_TUNER,       UK_P_NONE,  UK_A_TUNE_TX,   UK_P_NONE,  1},
    {UK_DOT,   UK_A_DMR,         UK_P_NONE,  UK_A_NONE,      UK_P_NONE,  0},   /* dot-carrier: hold sends nothing */
    {UK_PWR,   UK_A_METER,       UK_P_NONE,  UK_A_POWER_OFF, UK_P_NONE,  0},
};

/* keys-ind (the owner, 15 Dec 2026): PA's TX power rows, PA hold's TX off, volume 0 as mute,
 * and the lasting notices */
static void test_keys_ind(void)
{
    static const struct { const char *label; unsigned ctl; unsigned key; int lo, hi, def; } want[] = {
        {"Watt protection", UK_SET_WATT, 673, 1, 50, 20}, {"TX range", UK_SET_TX_RANGE, 490, 0, 2, 0},   /* watt-protect: one watt row */
        {"Tune power", UK_SET_TUNE_PWR, 313, 0, 30, 30} };   /* steps-30 */   /* settings.c's Transmit rows */
    const uk_panel_t *pp = uk_panel(UK_P_PA);
    CHECK(pp != NULL && pp->nrows == 11 && pp->row[0].src == UK_SRC_PWR);
    for (unsigned i = 0; pp != NULL && i < 3; i++) {
        const uk_row_t *r = &pp->row[i + 1];
        CHECK(r->label != NULL && strcmp(r->label, want[i].label) == 0 && r->src == UK_SRC_SET && r->ctl == want[i].ctl
              && uk_set_key(r->ctl) == want[i].key && r->lo == want[i].lo && r->hi == want[i].hi && r->def == want[i].def);
    }
    CHECK(pp != NULL && pp->row[1].def == 20 && pp->row[1].def == TXPR_WATT_HF_DEFAULT);
    {   /* menus-fix (the owner, 21 Dec 2026): the protections and the tuner, the Settings rows' own config ids and ranges */
        static const struct { const char *label; unsigned ctl, key; int lo, hi; } add[] = {
            {"SWR trip", UK_SET_SWR_TRIP, 426, 2, 10}, {"TX timer", UK_SET_TX_TIMER, 437, 40, 65},
            {"PA temp limit", UK_SET_PA_TEMP, 878, 40, 70}, {"PA throttle from", UK_SET_PA_THROTTLE, 637, 40, 66}, {"Antenna tuner", UK_SET_ATU, 566, 0, 1},
            {"Auto tune at SWR", UK_SET_ATU_AUTO, 567, 14, 80}, {"Tuner accepts SWR", UK_SET_ATU_ACCEPT, 568, 15, 80} };
        for (unsigned i = 0; pp != NULL && i < 7; i++) {
            const uk_row_t *r = &pp->row[i + 4];
            CHECK(strcmp(r->label, add[i].label) == 0 && r->src == UK_SRC_SET && r->ctl == add[i].ctl && uk_set_key(r->ctl) == add[i].key
                  && r->lo == add[i].lo && r->hi == add[i].hi && r->lo <= r->def && r->def <= r->hi);
        }
        for (unsigned a = 0; a < UK_SETS; a++)   /* one row per config id */
            for (unsigned b = a + 1; b < UK_SETS; b++) CHECK(uk_set_key(a) != uk_set_key(b));
    }
    char t[24];
    uk_row_text(&pp->row[1], 21, t, sizeof t); CHECK(strcmp(t, "21 W") == 0);
    uk_row_text(&pp->row[2], 2, t, sizeof t); CHECK(strcmp(t, "wide open") == 0);
    uk_row_text(&pp->row[3], 0, t, sizeof t); CHECK(strcmp(t, "30") == 0);   /* steps-30 */
    uk_row_text(&pp->row[3], 5, t, sizeof t); CHECK(strcmp(t, "25") == 0);
    uk_row_text(&pp->row[3], 29, t, sizeof t); CHECK(strcmp(t, "1") == 0);
    uk_row_text(&pp->row[3], 30, t, sizeof t); CHECK(strcmp(t, "as TX power") == 0);
    CHECK(strlen(UK_NOTE_TX) <= 36 && strlen(UK_NOTE_MUTE) <= 36 && strlen(UK_NOTE_BOTH) <= 36);   /* the line's longest message: 36 */

    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    uk_out_t o = uk_press(&s, UK_PA, 0, 0);
    CHECK(o.act == UK_A_PANEL && s.panel == UK_P_PA);
    (void)uk_press(&s, UK_MENU, 1, 0);
    CHECK(s.panel == UK_P_NONE);
    /* PA hold: TX off asked for; the notice once the glue reads the TX lock row back */
    txp_settings_t pol;
    txp_pmr171_default(&pol);
    CHECK(txp_check(&pol, 14200000u, TXP_MODE_USB) != TXP_REFUSED_TX_LOCK);
    o = uk_press(&s, UK_PA, 1, 0);
    CHECK(o.act == UK_A_TX_LOCK && o.arg == 1 && o.tx == 0 && uk_notice(&s) == NULL);
    CHECK(txp_set_tx_lock(&pol, o.arg) == TXP_OK);   /* the TX lock row, as the glue sets it */
    s.tx_off = pol.tx_lock;
    CHECK(txp_check(&pol, 14200000u, TXP_MODE_USB) == TXP_REFUSED_TX_LOCK);   /* the key-up refused */
    CHECK(uk_notice(&s) != NULL && strcmp(uk_notice(&s), UK_NOTE_TX) == 0);
    uk_tick(&s, 60000u);   /* kept: past the key line's time, a panel open and closed, other keys */
    CHECK(s.msg == NULL && uk_notice(&s) != NULL && strcmp(uk_notice(&s), UK_NOTE_TX) == 0);
    (void)uk_press(&s, UK_AF, 0, 0);
    CHECK(s.panel == UK_P_AF && uk_notice(&s) != NULL);
    (void)uk_press(&s, UK_MENU, 1, 0);
    uk_tick(&s, 60000u);
    CHECK(s.panel == UK_P_NONE && uk_notice(&s) != NULL && strcmp(uk_notice(&s), UK_NOTE_TX) == 0);
    /* held again, with the power panel up: TX on asked for */
    (void)uk_press(&s, UK_PA, 0, 0);
    o = uk_press(&s, UK_PA, 1, 0);
    CHECK(o.act == UK_A_TX_LOCK && o.arg == 0);
    CHECK(txp_set_tx_lock(&pol, o.arg) == TXP_OK);
    s.tx_off = pol.tx_lock;
    CHECK(txp_check(&pol, 14200000u, TXP_MODE_USB) != TXP_REFUSED_TX_LOCK && uk_notice(&s) == NULL);

    /* volume 0 is mute: the notice stays; AF hold unmutes to the volume before */
    uk_init(&s, 100000, 2000000000u);
    uk_vol_seen(&s, 12);
    CHECK(!s.muted && uk_notice(&s) == NULL);
    uk_vol_seen(&s, 0);
    CHECK(s.muted && uk_unmute_vol(&s) == 12 && uk_notice(&s) != NULL && strcmp(uk_notice(&s), UK_NOTE_MUTE) == 0);
    uk_tick(&s, 60000u);
    (void)uk_press(&s, UK_RF, 0, 0);
    (void)uk_press(&s, UK_MENU, 1, 0);   /* menus-fix: held, back to the main screen */
    uk_tick(&s, 60000u);
    CHECK(s.panel == UK_P_NONE && uk_notice(&s) != NULL && strcmp(uk_notice(&s), UK_NOTE_MUTE) == 0);
    o = uk_press(&s, UK_AF, 1, 0);
    CHECK(o.act == UK_A_MUTE && o.arg == 0 && !s.muted);   /* unmute: the glue sets uk_unmute_vol */
    uk_vol_seen(&s, uk_unmute_vol(&s));
    CHECK(!s.muted && uk_unmute_vol(&s) == 12 && uk_notice(&s) == NULL);
    o = uk_press(&s, UK_AF, 1, 0);   /* AF hold mutes: the glue sets 0 */
    CHECK(o.act == UK_A_MUTE && o.arg == 1 && s.muted);
    uk_vol_seen(&s, 0);
    CHECK(s.muted && uk_unmute_vol(&s) == 12);
    uk_vol_seen(&s, 3);   /* the volume turned up from 0 unmutes */
    CHECK(!s.muted && uk_unmute_vol(&s) == 3 && uk_notice(&s) == NULL);
    uk_init(&s, 100000, 2000000000u);   /* none kept: the default */
    uk_vol_seen(&s, 0);
    CHECK(s.muted && uk_unmute_vol(&s) == UK_VOL_DEFAULT);
    s.tx_off = 1;
    CHECK(uk_notice(&s) != NULL && strcmp(uk_notice(&s), UK_NOTE_BOTH) == 0);
}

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
#ifdef PMR171_RX_ONLY
        if (want[i].ltx) CHECK(s.msg != NULL && strcmp(s.msg, UK_MSG_TX) == 0);
#else
        if (want[i].ltx) CHECK(s.msg == NULL);   /* the TX image: the glue sends it and says what happened */
#endif
    }
    /* digits held: only 1-4 send (and do nothing here); the rest have no job */
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    uk_out_t o = uk_press(&s, UK_NUM, 1, 5);
    CHECK(o.act == UK_A_NONE && o.tx == 0 && s.entry_on == 0);
    for (int d = 0; d <= 9; d++) {   /* 7 held: onto the carrier, receive only (the stock's) */
        o = uk_press(&s, UK_NUM, 1, d);
        CHECK((o.act == UK_A_SNAP) == (d == 7) && o.tx == (d >= 1 && d <= 4) && s.entry_on == 0);
    }
    o = uk_press(&s, UK_NUM, 0, 7);
    CHECK(o.act == UK_A_ENTRY);   /* pressed: a digit, as before */
    o = uk_press(&s, UK_NUM, 1, 7);
    CHECK(o.act == UK_A_SNAP && !s.entry_on);
    o = uk_press(&s, UK_NUM, 1, 4);
    CHECK(o.act == UK_A_AUTOCALL && o.tx == 1 && s.entry_on == 0);
    CHECK(uk_map(UK_SCREENS, 0) == NULL && uk_map(0, UK_KEYS) == NULL);
}

static void test_codes(void)
{
    static const struct { uint8_t code; unsigned key; int arg; } c[] = {
        {KEY_RF, UK_RF, 0}, {KEY_PA, UK_PA, 0}, {KEY_BAND, UK_BAND, 0}, {KEY_BW, UK_BW, 0},
        {KEY_RIGHT, UK_LR, 1}, {KEY_LEFT, UK_LR, -1}, {KEY_AF, UK_AF, 0}, {KEY_MENU, UK_MENU, 0}, {KEY_KNOB, UK_ENC, 0},
        {KEY_MODE, UK_MODE, 0}, {KEY_UP, UK_UD, 1}, {KEY_DOWN, UK_UD, -1}, {11, UK_NR, 0},
        {14, UK_TUNE, 0}, {KEY_DIGIT0, UK_NUM, 0}, {KEY_DIGIT0 + 9, UK_NUM, 9},
        {2, UK_DSP, 0}, {5, UK_RX, 0}, {9, UK_SPLIT, 0}, {12, UK_AB, 0}, {29, UK_DOT, 0},
        {16, UK_PWR, 0}, {30, UK_KEYS, 0},
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        int a = 99;
        CHECK(uk_key_of_code(c[i].code, &a) == c[i].key && a == c[i].arg);
    }
    /* the hand mic (p. 6): each key repeats a panel key, so it gets that key's job */
    static const unsigned mic_key[KEYS_MIC_KEYS] = {
        UK_NUM, UK_NUM, UK_NUM, UK_BAND, UK_NUM, UK_NUM, UK_NUM, UK_MODE, UK_NUM, UK_NUM, UK_NUM,
        UK_AF, UK_TUNE, UK_NUM, UK_NR, UK_RF, UK_BW, UK_MENU, UK_LR,   /* P2 is MENU's code 10: MENU now */ UK_LR, UK_UD, UK_UD,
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

/* The power key (code 16, docs/reports/hold-trace.md): ours on the main screen and in
 * UHSDR's menu; a short press is the meter choice and never powers off, in any state. */
static void test_power_key(void)
{
    int a = 9;
    CHECK(uk_key_of_code(16, &a) == UK_PWR && a == 0);
    CHECK(uk_route(UK_S_MAIN, 16, 0) == UK_R_OURS && uk_route(UK_S_MAIN, 16, 1) == UK_R_OURS);
    CHECK(uk_route(UK_S_UHSDR, 16, 0) == UK_R_OURS);
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    uk_out_t o = uk_press(&s, UK_PWR, 0, 0);
    CHECK(o.act == UK_A_METER && o.tx == 0);
    for (unsigned v = 0; v < 4; v++) {   /* main, a panel up, digit entry, asleep */
        uk_init(&s, 100000, 2000000000u);
        if (v == 1) (void)uk_press(&s, UK_PA, 0, 0);
        if (v == 2) (void)uk_press(&s, UK_NUM, 0, 7);
        if (v == 3) s.asleep = 1;
        o = uk_press(&s, UK_PWR, 0, 0);
        CHECK(o.act != UK_A_POWER_OFF && o.tx == 0);
        uk_init(&s, 100000, 2000000000u);
        if (v == 1) (void)uk_press(&s, UK_PA, 0, 0);
        if (v == 2) (void)uk_press(&s, UK_NUM, 0, 7);
        if (v == 3) s.asleep = 1;
        o = uk_double(&s, UK_PWR, 0);
        CHECK(o.act != UK_A_POWER_OFF && o.tx == 0);
    }
    uk_init(&s, 100000, 2000000000u);
    CHECK((uk_double_codes(&s) & (1ul << 16)) == 0);   /* no double press on it either */
}

/* DSP (code 2) reaches UK_DSP on the main screen and its short press opens the DSP panel */
static void test_dsp_key(void)
{
    int a = 9;
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    const unsigned k = uk_key_of_code(2, &a);
    CHECK(k == UK_DSP && uk_route(UK_S_MAIN, 2, 0) == UK_R_OURS);
    const uk_out_t o = uk_press(&s, k, 0, a);
    CHECK(o.act == UK_A_PANEL && o.panel == UK_P_DSP && s.panel == UK_P_DSP);
}

static void test_bands(void)
{
    uint8_t idx[UK_LIST_MAX];
    unsigned n = uk_band_list(100000, 2000000000u, idx, UK_LIST_MAX);
    CHECK(n == uk_band_count);
    n = uk_band_list(100000, 74000000, idx, UK_LIST_MAX);   /* an HF-only model */
    CHECK(n == 12 && idx[11] == 11);   /* band-4m: 4 m is the table's twelfth row */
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
    CHECK(s.row == s.nb - 1 && s.nb == uk_band_count - 1);   /* band-4m: 4 m not listed without the region */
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
    CHECK(o.act == UK_A_MODE_LIST && o.closed == 1 && s.panel == UK_P_MODES);
}

/* rx-band: the mode each band starts in, and a mode set on a band kept there. */
static void test_band_mode(void)
{
    const uint8_t m = 0, a = 1;   /* the PMR-171, variant A 1 */
    CHECK(uk_band_mode(m, a, 7074000) == UK_BM_LSB);        /* 40 m */
    CHECK(uk_band_mode(m, a, 3573000) == UK_BM_LSB);        /* 80 m */
    CHECK(uk_band_mode(m, a, 14074000) == UK_BM_USB);       /* 20 m */
    CHECK(uk_band_mode(m, a, 50313000) == UK_BM_USB);       /* 6 m */
    CHECK(uk_band_mode(m, a, 145000000) == UK_BM_FM);       /* 2 m */
    CHECK(uk_band_mode(m, a, 433000000) == UK_BM_FM);       /* 70 cm */
    CHECK(uk_band_mode(5, UK_BM_ANY, 145000000) == UK_BM_FM); /* another model: the stand-in rows */
    CHECK(uk_band_mode(m, a, 121500000) == UK_BM_AM);       /* the air band */
    {   /* sb-rtty: the start side before a pick: RTTY on LSB on 160 m to 10 m, USB above; the others USB; a pick wins */
        uint8_t mem[UK_MODES] = { 0 };
        CHECK(uk_sb_side(mem, UK_MD_RTTY, 1840000u) == 1 && uk_sb_side(mem, UK_MD_RTTY, 7085000u) == 1);
        CHECK(uk_sb_side(mem, UK_MD_RTTY, 29990000u) == 1 && uk_sb_side(mem, UK_MD_RTTY, 50300000u) == 0);
        CHECK(uk_sb_side(mem, UK_MD_RTTY, 145000000u) == 0 && uk_sb_side(mem, UK_MD_RTTY, 0u) == 0);
        CHECK(uk_sb_side(mem, UK_MD_PSK, 7040000u) == 0 && uk_sb_side(mem, UK_MD_DIGI, 7040000u) == 0);
        CHECK(uk_sb_side(mem, UK_MD_FDV, 7040000u) == 0 && uk_sb_side(mem, UK_MODES, 7085000u) == 0);
        mem[UK_MD_RTTY] = 1u; CHECK(uk_sb_side(mem, UK_MD_RTTY, 7085000u) == 0);   /* the user's USB */
        mem[UK_MD_PSK] = 2u;  CHECK(uk_sb_side(mem, UK_MD_PSK, 14070000u) == 1);   /* the user's LSB */
    }
    CHECK(uk_band_mode(m, a, 118000000) == UK_BM_AM && uk_band_mode(m, a, 137000000) == UK_BM_AM);
    CHECK(uk_band_mode(m, a, 117999999) == UK_BM_USB && uk_band_mode(m, a, 137000001) == UK_BM_USB);
    /* vhf-ui: FM over VHF and UHF; 60 m USB */
    CHECK(uk_band_mode(m, a, 146520000) == UK_BM_FM && uk_band_mode(m, a, 144000000) == UK_BM_FM && uk_band_mode(m, a, 148000000) == UK_BM_FM);
    CHECK(uk_band_mode(m, a, 151880000) == UK_BM_FM && uk_band_mode(m, a, 156800000) == UK_BM_FM && uk_band_mode(m, a, 162550000) == UK_BM_FM);
    CHECK(uk_band_mode(m, a, 223500000) == UK_BM_FM && uk_band_mode(m, a, 446006250) == UK_BM_FM && uk_band_mode(m, a, 462562500) == UK_BM_FM);
    CHECK(uk_band_mode(m, a, 430000000) == UK_BM_FM && uk_band_mode(m, a, 174000001) == UK_BM_USB && uk_band_mode(m, a, 143999999) == UK_BM_USB);
    CHECK(uk_band_mode(m, a, 5330500) == UK_BM_USB && uk_band_mode(m, a, 5250000) == UK_BM_USB && uk_band_mode(m, a, 7000000) == UK_BM_LSB);
    CHECK(uk_band_mode(m, a, 3500000) == UK_BM_LSB && uk_band_mode(m, a, 1810000) == UK_BM_LSB && uk_band_mode(m, a, 70000000) == UK_BM_USB);
    /* every band in the list gets a default from the rows */
    for (unsigned i = 0; i < uk_band_count; i++)
        CHECK(uk_band_mode(m, a, uk_bands[i].hz) <= UK_BM_AM);
    /* The band memory as the radio keeps it (UHSDR's vfo band table, read from the store
     * with uk_band_mode as the default for a band it holds nothing for): a band change saves
     * the mode heard on the old band and loads the new band's. */
    enum { NONE = 0xFF };
    uint8_t mem[UK_LIST_MAX];
    memset(mem, NONE, sizeof mem);
    unsigned b20 = 0, b40 = 0;
    for (unsigned i = 0; i < uk_band_count; i++) {
        if (strcmp(uk_bands[i].name, "20m") == 0) b20 = i;
        if (strcmp(uk_bands[i].name, "40m") == 0) b40 = i;
    }
    #define LOAD(b) (mem[b] != NONE ? mem[b] : uk_band_mode(m, a, uk_bands[b].hz))
    uint8_t mode = LOAD(b20);
    CHECK(mode == UK_BM_USB);
    mode = UK_BM_LSB;                      /* the owner sets LSB on 20 m */
    mem[b20] = mode; mode = LOAD(b40);     /* to 40 m */
    CHECK(mode == UK_BM_LSB);
    mode = UK_BM_FM;                       /* FM on 40 m */
    mem[b40] = mode; mode = LOAD(b20);     /* back to 20 m */
    CHECK(mode == UK_BM_LSB);
    mem[b20] = mode; mode = LOAD(b40);
    CHECK(mode == UK_BM_FM);
    /* mode-band: CW set on 20 m, left for the air band (general coverage: no memory, AM on
     * entering it) and back by the band list: still CW, as band_to keeps the old band's
     * mode on any move off it. */
    enum { CW = 0x10 };                     /* a mode no default row gives, as DEMOD_CW */
    mem[b40] = mode; mode = LOAD(b20);
    CHECK(mode == UK_BM_LSB);
    mode = CW;
    mem[b20] = mode; mode = uk_band_mode(m, a, 121500000);
    CHECK(mode == UK_BM_AM);
    mode = LOAD(b20);
    CHECK(mode == CW);
    /* a typed frequency goes the same way (UK_A_SET_FREQ to band_to): a new band takes its own mode */
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    static const struct { const char *keys; uint32_t hz; uint8_t mode; } typed[] = {
        {"21074", 21074000, UK_BM_USB},    /* 15 m, new */
        {"3700", 3700000, UK_BM_LSB},      /* 80 m, new */
        {"145500", 145500000, UK_BM_FM},   /* 2 m, new */
        {"14200", 14200000, CW},           /* 20 m, kept */
        {"7100", 7100000, UK_BM_FM},       /* 40 m, kept */
    };
    unsigned cur = b20;
    for (unsigned t = 0; t < sizeof typed / sizeof typed[0]; t++) {
        for (const char *k = typed[t].keys; *k; k++)
            uk_press(&s, UK_NUM, 0, *k - '0');
        uk_out_t o = uk_press(&s, UK_ENC, 0, 0);
        CHECK(o.act == UK_A_SET_FREQ && o.hz == typed[t].hz);
        unsigned nb = UK_LIST_MAX;
        for (unsigned i = 0; i < uk_band_count; i++)
            if (o.hz >= uk_bands[i].lo && o.hz <= uk_bands[i].hi) nb = i;
        CHECK(nb < uk_band_count);
        if (nb >= uk_band_count) break;
        mem[cur] = mode; mode = LOAD(nb); cur = nb;
        CHECK(mode == typed[t].mode);
    }
    #undef LOAD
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
    CHECK(o.act == UK_A_BW_OPEN && o.closed == 2 && !s.entry_on);   /* bw-cycle part 2: BW opens the width */
    o = uk_press(&s, UK_DOT, 1, 0);    /* dot-carrier: a held DOT (closing the width BW opened) sends nothing */
    CHECK(!o.tx && o.act == UK_A_NONE);
}

/* dot-carrier (the owner, 21 Dec 2026): a held DOT never asks for TX, in every mode, on every
 * screen, with a panel, the Modes list or an entry open first. */
static void test_dot_hold_no_tx(void)
{
    for (unsigned scr = 0; scr < UK_SCREENS; scr++)
        for (unsigned m = 0; m < UK_MODES; m++)
            for (int pre = 0; pre < 4; pre++)
            {
                uk_state_t s;
                uk_init(&s, 1800000u, 54000000u);
                s.screen = (uint8_t)scr;
                s.mode_now = (uint8_t)m;
                if (pre == 1) uk_press(&s, UK_MODE, 0, 0);        /* the Modes list open */
                if (pre == 2) uk_press(&s, UK_AF, 0, 0);          /* a panel open */
                if (pre == 3) uk_press(&s, UK_NUM, 0, 7);         /* an entry under way */
                const uk_out_t o = uk_press(&s, UK_DOT, 1, 0);
                CHECK(!o.tx && o.act != UK_A_CARRIER && o.act != UK_A_TUNE_TX && o.act != UK_A_AUTOCALL);
            }
}

static void test_step_bar_sleep(void)
{
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    CHECK(uk_steps[s.step] == 100 && uk_step_index(10000) == 5 && uk_step_index(500) == -1);
    CHECK(UK_STEPS == 8 && uk_steps[7] == 1000000 && uk_step_index(1000000) == 7 && uk_steps[2] == 50);
    uk_state_t m;
    uk_init(&m, 100000, 2000000000u);
    for (unsigned i = 0; i < 4; i++) uk_press(&m, UK_ENC, 0, 0);
    CHECK(uk_steps[m.step] == 1000000);                 /* enc-step: 100 Hz, 1 kHz, 10 kHz, 100 kHz, 1 MHz */
    uk_press(&m, UK_ENC, 0, 0);
    CHECK(uk_steps[m.step] == 1);                       /* then round to 1 Hz */
    uk_press(&m, UK_ENC, 0, 0); uk_press(&m, UK_ENC, 0, 0);
    CHECK(uk_steps[m.step] == 50);                      /* enc-step: 10 Hz, then 50 Hz, then 100 Hz */
    for (unsigned i = 0; i < UK_STEPS; i++) uk_press(&s, UK_ENC, 0, 0);
    CHECK(uk_steps[s.step] == 100);
    uk_out_t o = uk_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UK_A_NEXT_STEP && o.arg == 4);
    const uk_pair_t *p;
    CHECK(uk_bar(&s, &p) == 4 && strcmp(p[3].key, "BAND") == 0);
    uk_press(&s, UK_NUM, 0, 1);
    CHECK(uk_bar(&s, &p) == 4 && strcmp(p[0].key, "0-9") == 0);
    uk_press(&s, UK_BAND, 0, 0);
    CHECK(uk_bar(&s, &p) == 3 && strcmp(p[2].key, "hold BAND") == 0 && strcmp(p[2].what, "channels") == 0);   /* fix-359: the first Band list says the way into channel mode */
    CHECK(strcmp(p[0].key, "press") == 0 && strcmp(p[0].what, "go") == 0 && strcmp(p[1].key, "hold") == 0 && strcmp(p[1].what, "back") == 0);   /* fix-359-2: and out */
    unsigned w = 4;                          /* and fits: mv_keys_gap at 9 px a byte */
    for (unsigned i = 0; i < 3; i++) w += 9u * (unsigned)(strlen(p[i].key) + strlen(p[i].what)) + 8u;
    CHECK(w - 4u <= 320u);
    uk_press(&s, UK_TURN, 0, 1);
    CHECK(uk_bar(&s, &p) == 3 && strcmp(p[2].what, "channels") == 0);   /* while that list is up */
    uk_press(&s, UK_BAND, 0, 0);
    CHECK(s.panel == UK_P_NONE && uk_bar(&s, &p) == 4);
    uk_press(&s, UK_BAND, 0, 0);
    CHECK(uk_bar(&s, &p) == 3 && strcmp(p[1].key, "press") == 0 && strcmp(p[1].what, "go") == 0 && strcmp(p[2].what, "back") == 0);   /* menus-fix; the note only once; a press goes there */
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
    CHECK(o.act == UK_A_MODE_LIST && s.panel == UK_P_MODES);
}

/* ui-fix item 1: each key, short and long, reaches exactly one handler. The handlers
 * are our map (uk_press), channel mode and UHSDR's buttons; UHSDR's raw key read gets
 * the same mask as its buttons (pmr171_keys_glue.c), so it is not a fourth. */
/* uk_menu_key for a stock code, its arg read after uk_key_of_code sets it */
static unsigned menu_of(uint8_t code, int lg, int *d)
{
    int a = 0;
    const unsigned k = uk_key_of_code(code, &a);
    return uk_menu_key(k, lg, a, d);
}

static void test_route(void)
{
    for (unsigned who = UK_S_MAIN; who <= UK_S_UHSDR; who++)
        for (unsigned code = 0; code < 32; code++)
            for (int lg = 0; lg < 2; lg++) {
                const unsigned r = uk_route(who, (uint8_t)code, lg);
                const uint32_t bit = 1ul << code;
                int a = 0;
                const int mapped = uk_key_of_code((uint8_t)code, &a) < UK_KEYS;
                const int n = (r == UK_R_OURS) + (r == UK_R_CHAN)
                            + (r == UK_R_CHAN_MAP);
                if (who == UK_S_MAIN) {
                    CHECK(r == (mapped ? UK_R_OURS : UK_R_NONE) && n == mapped);   /* fix-359-2: BAND held too */
                } else if (who == UK_S_OPENING) {
                    CHECK(n == 0);   /* the key that opened UHSDR's menu does nothing more */
                } else if (who == UK_S_UHSDR) {
                    /* UHSDR's menu: our keys, through uk_menu_key; no raw button */
                    CHECK(r == (mapped ? UK_R_OURS : UK_R_NONE) && n == mapped);
                } else {
                    CHECK(n <= 1);
                    CHECK(r != UK_R_OURS);
                    if (r == UK_R_CHAN_MAP) CHECK(!(bit & uk_chan_codes()));
                }
            }
    /* code 10, MENU and the knob press: short is the step only, long the menu only */
    CHECK(uk_route(UK_S_MAIN, KEY_MENU, 0) == UK_R_OURS);
    CHECK(uk_route(UK_S_MAIN, KEY_MENU, 1) == UK_R_OURS);
    uk_state_t s;
    uk_init(&s, 1800000u, 54000000u);
    int a = 0;
    const unsigned k = uk_key_of_code(KEY_KNOB, &a);
    const uint8_t step0 = s.step;
    uk_out_t o = uk_press(&s, k, 0, a);
    CHECK(o.act == UK_A_NEXT_STEP);
    CHECK(s.step != step0);
    o = uk_press(&s, k, 1, a);
    CHECK(o.act == UK_A_APPS);
    /* BAND held: our map's, which closes what is open first, then channel mode (fix-359-2); AF held is ours (mute) */
    CHECK(uk_route(UK_S_MAIN, KEY_BAND, 1) == UK_R_OURS && uk_route(UK_S_MAIN, KEY_BAND, 0) == UK_R_OURS);
    CHECK(uk_route(UK_S_MAIN, KEY_AF, 1) == UK_R_OURS);
    /* a scan: every key goes to it, UHSDR sees none */
    for (unsigned c = 0; c < 32u; c++) CHECK(uk_route(UK_S_SCAN, (uint8_t)c, (int)(c & 1u)) == UK_R_CHAN);
    CHECK((uk_chan_codes() & 1ul << KEY_BAND) && !(uk_chan_codes() & 1ul << KEY_AF));
    /* A/B: pressed in channel mode or the list, back to the VFO; on the main screen swap and copy as before */
    CHECK(uk_route(UK_S_CHAN, KEY_AB, 0) == UK_R_CHAN && uk_route(UK_S_LIST, KEY_AB, 0) == UK_R_CHAN);
    CHECK(uk_route(UK_S_MAIN, KEY_AB, 0) == UK_R_OURS && uk_route(UK_S_MAIN, KEY_AB, 1) == UK_R_OURS);
    CHECK(uk_key_of_code(KEY_AB, &a) == UK_AB && uk_press(&s, UK_AB, 0, 0).act == UK_A_SWAP_AB);
    CHECK(uk_press(&s, UK_AB, 1, 0).act == UK_A_COPY_AB);
    /* the list: its codes (the knob press is MENU's code) go to it, every other key, press or hold, nowhere */
    CHECK(uk_route(UK_S_LIST, KEY_MENU, 0) == UK_R_CHAN);
    for (unsigned c = 0; c < 32u; c++)
        for (int lg = 0; lg < 2; lg++)
            CHECK(uk_route(UK_S_LIST, (uint8_t)c, lg) == ((uk_chan_codes() & 1ul << c) || (!lg && c >= KEY_DIGIT0 && c <= KEY_DIGIT0 + 9) ? UK_R_CHAN : UK_R_NONE));   /* world-list: a digit pressed is a number */
    CHECK(uk_route(UK_S_LIST, KEY_MODE, 0) == UK_R_NONE && uk_route(UK_S_LIST, KEY_AF, 1) == UK_R_NONE);
    uk_init(&s, 1800000u, 54000000u);
    CHECK(uk_press(&s, UK_AF, 1, 0).arg == 1 && s.muted && uk_press(&s, UK_AF, 1, 0).arg == 0 && !s.muted);
    CHECK(uk_press(&s, UK_LR, 1, -1).arg == -1 && uk_press(&s, UK_LR, 0, 1).act == UK_A_TUNE);
    for (unsigned k = 0; k < UK_KEYS; k++) {   /* only the two holds that send (dot-carrier: no longer DOT) */
        uk_init(&s, 1800000u, 54000000u);
        CHECK(uk_press(&s, k, 0, 2).tx == 0 && uk_press(&s, k, 1, 2).tx == (k == UK_NUM || k == UK_TUNE));
    }
    /* up and down held: our fast step, not channel mode's band scan as well */
    CHECK(uk_route(UK_S_MAIN, KEY_UP, 1) == UK_R_OURS);
    CHECK(uk_route(UK_S_CHAN, KEY_UP, 1) == UK_R_CHAN);
    CHECK(uk_route(UK_S_CHAN, KEY_MODE, 0) == UK_R_CHAN_MAP);   /* our channel map, no longer UHSDR's G1 */
    /* UHSDR's menu: the knob and up/down move rows, left/right change, the knob press
     * changes (opens a group), held it closes */
    int d = 0;
    CHECK(uk_route(UK_S_UHSDR, KEY_UP, 0) == UK_R_OURS && uk_route(UK_S_UHSDR, KEY_MENU, 1) == UK_R_OURS);
    CHECK(uk_menu_key(UK_TURN, 0, 3, &d) == UK_M_ROW && d == 3);
    CHECK(uk_menu_key(UK_TURN, 0, -1, &d) == UK_M_ROW && d == -1);
    CHECK(menu_of(KEY_UP, 0, &d) == UK_M_ROW && d == -1);
    CHECK(menu_of(KEY_DOWN, 0, &d) == UK_M_ROW && d == 1);
    CHECK(menu_of(KEY_RIGHT, 0, &d) == UK_M_VALUE && d == 1);
    CHECK(menu_of(KEY_LEFT, 0, &d) == UK_M_VALUE && d == -1);
    CHECK(menu_of(KEY_KNOB, 0, &d) == UK_M_VALUE && d == 1);
    CHECK(menu_of(KEY_MENU, 0, &d) == UK_M_CLOSE);   /* MENU has its own code now: it closes */
    CHECK(menu_of(KEY_MENU, 1, &d) == UK_M_CLOSE);
    CHECK(uk_menu_key(UK_MENU, 0, 0, &d) == UK_M_CLOSE);
    CHECK(uk_menu_key(UK_MODE, 0, 0, &d) == UK_M_NONE && d == 0);
    CHECK(uk_menu_key(UK_NUM, 0, 5, &d) == UK_M_NONE);
}

/* Opens panel p as the radio does: a mode's (the CW keyer too) from the Modes list, on its row, with right; the rest by their key. */
static uk_out_t open_panel(uk_state_t *s, unsigned p, unsigned key, int lng)
{
    for (unsigned m = 0; m < UK_MODES; m++)
        if (uk_mode_panel(m) == p) {
            s->mode_now = (uint8_t)m;
            uk_modes_open(s);
            return uk_press(s, UK_LR, 0, 1);
        }
    return uk_press(s, key, lng, 0);
}

/* The quick panels: each panel's rows and ranges (the bound ones equal to rxpanel's and
 * cwpanel's), the keys inside a panel, and the closing rules. */
static void test_panels(void)
{
    static const struct { uint8_t p, key, rows, open_key, open_long; } want[] = {
        { UK_P_AF, UK_AF, 4, UK_AF, 0 },    { UK_P_RF, UK_RF, 5, UK_RF, 0 },
        { UK_P_SPAN, UK_BW, 3, UK_BW, 1 },  { UK_P_DSP, UK_DSP, 10, UK_DSP, 0 },
        { UK_P_PA, UK_PA, 11, UK_PA, 0 },   { UK_P_CW, UK_BAND, 4, UK_LR, 0 },   /* right on CW in the Modes list (open_panel) */
        { UK_P_CTCSS, UK_SPLIT, 4, UK_SPLIT, 1 }, { UK_P_USBA, UK_RF, 2, UK_RF, 1 },
        { UK_P_RIT, UK_RX, 2, UK_RX, 1 },
        { UK_P_M_SSB, UK_BAND, 3, UK_LR, 0 }, { UK_P_M_AM, UK_BAND, 2, UK_LR, 0 }, { UK_P_M_FM, UK_BAND, 5, UK_LR, 0 },
        { UK_P_M_RTTY, UK_BAND, 1, UK_LR, 0 }, { UK_P_M_PSK, UK_BAND, 1, UK_LR, 0 }, { UK_P_M_FT8, UK_BAND, 1, UK_LR, 0 },
        { UK_P_M_JS8, UK_BAND, 1, UK_LR, 0 },
        { UK_P_M_WSPR, UK_BAND, 1, UK_LR, 0 },
    };
    CHECK(uk_panel(UK_P_NONE) == NULL && uk_panel(UK_P_BAND) == NULL && uk_panel(UK_P_SPLIT) == NULL);
    {   /* the Spectrum panel: bound, its defaults (magnify 0, DB_DIV_20 as drawSpec's scale, speed 10) */
        const uk_panel_t *sp = uk_panel(UK_P_SPAN);
        CHECK(sp != NULL && sp->nrows == 3);
        for (unsigned i = 0; sp != NULL && i < sp->nrows; i++) CHECK(sp->row[i].src == UK_SRC_SPEC);
        CHECK(sp != NULL && uk_spec_to_uhsdr(UK_SPEC_SPAN, sp->row[0].def) == 0);
        CHECK(sp != NULL && uk_spec_to_uhsdr(UK_SPEC_RANGE, sp->row[1].def) == 5);
        CHECK(sp != NULL && uk_spec_to_uhsdr(UK_SPEC_WFSPEED, sp->row[2].def) == 10);
        CHECK(uk_spec_from_uhsdr(UK_SPEC_WFSPEED, 0) == 0 && uk_spec_from_uhsdr(UK_SPEC_RANGE, 0) == 4);
    }
    CHECK(uk_panel(UK_PANELS) == NULL);
    const rxp_row_t *rx = rxp_row(0, RXP_ANY);
    const cwp_row_t *cw = cwp_row(0, RXP_ANY);
    uk_state_t s;
    for (unsigned w = 0; w < sizeof want / sizeof want[0]; w++) {
        const uk_panel_t *p = uk_panel(want[w].p);
        CHECK(p != NULL);
        if (p == NULL) continue;
        CHECK(p->key == want[w].key && p->nrows == want[w].rows && p->title && p->title[0]);
        uk_init(&s, 1800000u, 54000000u);
        for (unsigned i = 0; i < p->nrows; i++) {
            const uk_row_t *r = &p->row[i];
            CHECK(r->label && r->label[0] && r->lo <= r->def && r->def <= r->hi && r->step > 0);
            CHECK(s.val[want[w].p][i] == r->def);
            for (int32_t v = r->lo; v <= r->hi; v += r->step) {
                char b[32];
                uk_row_text(r, v, b, sizeof b);
                CHECK(b[0] != 0 && b[0] != '?');
                for (int d = -1; d <= 1; d += 2) {
                    const int32_t got = uk_row_step(&s, want[w].p, i, v, d);
                    if (r->src == UK_SRC_RX) CHECK(got == rxp_step(rx, (rxp_ctl_t)r->ctl, RXP_AB_A, v, d));
                    if (r->src == UK_SRC_CW) CHECK(got == cwp_step(cw, (cwp_ctl_t)r->ctl, v, d));
                    CHECK(got >= r->lo && got <= r->hi);
                }
                if (r->src == UK_SRC_RX) {
                    char want_t[32];
                    rxp_show(rx, (rxp_ctl_t)r->ctl, v, want_t, sizeof want_t);
                    if (r->opt) CHECK(strcmp(b, want_t) == 0);
                    else if (!r->unit[0]) CHECK(strcmp(b, want_t) == 0);
                }
            }
            if (r->src == UK_SRC_RX) {
                CHECK(rxp_clamp(rx, (rxp_ctl_t)r->ctl, RXP_AB_A, -30000) == r->lo);
                CHECK(rxp_clamp(rx, (rxp_ctl_t)r->ctl, RXP_AB_A, 30000) == r->hi);
            }
            if (r->src == UK_SRC_SPEC) {   /* UHSDR's ranges: magnify 0-5, DB_DIV_5-S_3_DIV 1-8, speed 1-30 */
                const int32_t ulo = r->ctl == UK_SPEC_RANGE ? 1 : r->ctl == UK_SPEC_WFSPEED ? 1 : 0;
                const int32_t uhi = r->ctl == UK_SPEC_RANGE ? 8 : r->ctl == UK_SPEC_WFSPEED ? 30 : 5;
                for (int32_t v = r->lo; v <= r->hi; v++) {
                    const int32_t u = uk_spec_to_uhsdr(r->ctl, v);
                    CHECK(u >= ulo && u <= uhi && uk_spec_from_uhsdr(r->ctl, u) == v);
                }
                for (int32_t u = -2; u <= uhi + 2; u++) {
                    const int32_t v = uk_spec_from_uhsdr(r->ctl, u);
                    CHECK(v >= r->lo && v <= r->hi);
                }
                CHECK(r->opt != NULL && uk_spec_to_uhsdr(r->ctl, -5) == uk_spec_to_uhsdr(r->ctl, r->lo));
                CHECK(uk_spec_to_uhsdr(r->ctl, 99) == uk_spec_to_uhsdr(r->ctl, r->hi));
            }
            if (r->src == UK_SRC_CW) {
                CHECK(cwp_clamp(cw, (cwp_ctl_t)r->ctl, -30000) == r->lo);
                CHECK(cwp_clamp(cw, (cwp_ctl_t)r->ctl, 30000) == r->hi);
            }
        }
        if (want[w].open_key == UK_KEYS)
            continue;
        /* opened by its key; the panel's own key short closes it, MENU or the knob held goes back a page (menus-fix) */
        for (unsigned c = 0; c < 3; c++) {
            uk_out_t o = open_panel(&s, want[w].p, want[w].open_key, want[w].open_long);
            CHECK(o.act == UK_A_PANEL && o.panel == want[w].p && s.panel == want[w].p && s.row == 0);
            const unsigned k = c == 0 ? want[w].key : c == 1 ? UK_MENU : UK_ENC;
            const int to_modes = c != 0 && s.back == UK_P_MODES;
            o = uk_press(&s, k, c != 0, 0);
            if (to_modes) { CHECK(o.act == UK_A_MODE_LIST && o.closed == 3 && s.panel == UK_P_MODES); s.panel = UK_P_NONE; continue; }
            CHECK(o.act == UK_A_CLOSE && o.closed == 3 && s.panel == UK_P_NONE);
        }
        /* rows: down moves on and stops at the last, up stops at the first */
        open_panel(&s, want[w].p, want[w].open_key, want[w].open_long);
        uk_out_t o = uk_press(&s, UK_UD, 0, 1);
        CHECK(o.act == UK_A_PANEL_ROW && s.row == 0);
        for (unsigned i = 0; i + 1 < UK_ROWS_MAX; i++) o = uk_press(&s, UK_UD, 0, -1);
        CHECK(o.act == UK_A_PANEL_ROW && s.row == p->nrows - 1 && o.arg == (int32_t)s.row);
        /* the knob, once the row is entered, and left/right change the value, never tune */
        const int16_t v0 = s.val[want[w].p][s.row];
        o = uk_press(&s, UK_TURN, 0, 1);   /* menus-fix: not entered, the knob moves rows, never the value */
        CHECK(o.act == UK_A_PANEL_ROW && s.row == p->nrows - 1 && s.val[want[w].p][s.row] == v0);
        if (p->nrows > 1) {
            o = uk_press(&s, UK_TURN, 0, -1);
            CHECK(o.act == UK_A_PANEL_ROW && s.row == p->nrows - 2);
            o = uk_press(&s, UK_TURN, 0, 1);
            CHECK(s.row == p->nrows - 1);
        }
        o = uk_press(&s, UK_ENC, 0, 0);   /* a press enters the row */
        CHECK(o.act == UK_A_PANEL_EDIT && s.edit == 1 && o.arg == (int32_t)s.row && s.panel == want[w].p);
        o = uk_press(&s, UK_TURN, 0, 1);
        CHECK(o.act == UK_A_PANEL_SET && o.arg == (int32_t)s.row && o.panel == want[w].p);
        CHECK(s.val[want[w].p][s.row] == uk_row_step(&s, want[w].p, s.row, v0, 1));
        CHECK((p->row[s.row].src == UK_SRC_NONE) == (s.msg != NULL && strcmp(s.msg, UK_MSG_STORED) == 0));
        o = uk_press(&s, UK_LR, 0, -1);
        CHECK(o.act == UK_A_PANEL_SET && s.val[want[w].p][s.row] == uk_row_step(&s, want[w].p, s.row, uk_row_step(&s, want[w].p, s.row, v0, 1), -1));
        o = uk_press(&s, UK_MENU, 0, 0);   /* menus-fix: another press leaves the row, the panel stays */
        CHECK(o.act == UK_A_PANEL_EDIT && s.edit == 0 && s.panel == want[w].p);
        /* any other key closes and does its own job */
        o = uk_press(&s, UK_MODE, 0, 0);
        CHECK(o.closed == 3 && o.act == UK_A_MODE_LIST && s.panel == UK_P_MODES);
        s.panel = UK_P_NONE;
        open_panel(&s, want[w].p, want[w].open_key, want[w].open_long);
        o = uk_press(&s, UK_NUM, 0, 7);
        CHECK(o.closed == 3 && o.act == UK_A_ENTRY && s.entry_on == 1 && s.panel == UK_P_NONE);
        uk_press(&s, UK_MENU, 1, 0);
    }
    /* the own key held closes and does its held job; another panel's key opens that one */
    uk_init(&s, 1800000u, 54000000u);
    uk_press(&s, UK_AF, 0, 0);
    uk_out_t o = uk_press(&s, UK_AF, 1, 0);
    CHECK(o.closed == 3 && o.act == UK_A_MUTE && s.panel == UK_P_NONE);
    uk_press(&s, UK_AF, 0, 0);
    o = uk_press(&s, UK_DSP, 0, 0);
    CHECK(o.closed == 3 && o.act == UK_A_PANEL && o.panel == UK_P_DSP && s.panel == UK_P_DSP);
    o = uk_press(&s, UK_BAND, 0, 0);
    CHECK(o.closed == 3 && s.panel == UK_P_BAND);
    o = uk_press(&s, UK_AF, 0, 0);
    CHECK(o.closed == 1 && s.panel == UK_P_AF);
    /* the AF volume stops at its ends (menus-fix: once its row is entered) */
    o = uk_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UK_A_PANEL_EDIT && s.edit == 1);
    o = uk_press(&s, UK_TURN, 0, 100);
    CHECK(s.val[UK_P_AF][0] == 30 && s.msg == NULL);
    o = uk_press(&s, UK_TURN, 0, -100);
    CHECK(s.val[UK_P_AF][0] == 0);
    /* SPLIT pressed: split on or off (dead-keys), no panel */
    uk_init(&s, 1800000u, 54000000u);
    o = uk_press(&s, UK_SPLIT, 0, 0);
    CHECK(o.act == UK_A_SPLIT && o.tx == 0 && s.panel == UK_P_NONE);
    /* PA (pa-panel): one row, the real power step 1-25 (the glue's RadioManagement_SetPowerStep, as the
     * link's STATE_SET), starting at a fresh store's step 5; each turn applied, never "stored only" */
    {
        const uk_panel_t *pp = uk_panel(UK_P_PA);
        CHECK(pp != NULL && pp->nrows == 11 && strcmp(pp->row[0].label, "Power step") == 0 && pp->row[0].src == UK_SRC_PWR
              && pp->row[0].ctl == UK_PWR_STEP && pp->row[0].lo == 1 && pp->row[0].hi == 30 && pp->row[0].step == 1 && !pp->row[0].wrap);
        char t[24];
        uk_row_text(&pp->row[0], 17, t, sizeof t);
        CHECK(strcmp(t, "17") == 0);
    }
    o = uk_press(&s, UK_PA, 0, 0);
    CHECK(o.act == UK_A_PANEL && s.panel == UK_P_PA && s.val[UK_P_PA][0] == 5);
    o = uk_press(&s, UK_ENC, 0, 0);   /* menus-fix: the row entered */
    CHECK(o.act == UK_A_PANEL_EDIT && s.edit == 1 && o.arg == 0);
    o = uk_press(&s, UK_TURN, 0, 100);
    CHECK(o.act == UK_A_PANEL_SET && o.arg == 0 && s.val[UK_P_PA][0] == 30 && s.msg == NULL);   /* steps-30 */
    o = uk_press(&s, UK_TURN, 0, 1);
    CHECK(o.act == UK_A_PANEL_SET && s.val[UK_P_PA][0] == 30);   /* held at 30, no wrap to 1 */
    o = uk_press(&s, UK_TURN, 0, -100);
    CHECK(o.act == UK_A_PANEL_SET && s.val[UK_P_PA][0] == 1 && s.msg == NULL);
    o = uk_press(&s, UK_TURN, 0, 9);
    CHECK(s.val[UK_P_PA][0] == 10);
    o = uk_press(&s, UK_UD, 0, -1);   /* keys-ind: six rows now, the arrows move off the step and keep it */
    CHECK(s.row != 0 && s.val[UK_P_PA][0] == 10);
    CHECK(uk_row_step(&s, UK_P_PA, 0, 0, 0) == 1 && uk_row_step(&s, UK_P_PA, 0, 40, 0) == 30);   /* the radio's 0 (not in steps) shows as 1 */
    uk_press(&s, UK_MENU, 1, 0);   /* menus-fix: held, back to the main screen */
    o = uk_press(&s, UK_PA, 1, 0);   /* the hold: TX off asked for (keys-ind) */
    CHECK(o.act == UK_A_TX_LOCK && o.arg == 1 && s.panel == UK_P_NONE);
    uk_press(&s, UK_PA, 0, 0);
    /* the key line names the panel's keys */
    const uk_pair_t *bp;
    CHECK(uk_bar(&s, &bp) == 3 && strcmp(bp[0].what, "row") == 0 && strcmp(bp[1].key, "press") == 0 && strcmp(bp[2].what, "back") == 0);   /* menus-fix */
    { uk_state_t m = s; m.edit = 1; CHECK(uk_bar(&m, &bp) == 3 && strcmp(bp[0].what, "value") == 0 && strcmp(bp[1].what, "done") == 0); }
    { uk_state_t m = s; m.panel = UK_P_KEYDIR; CHECK(uk_bar(&m, &bp) == 2 && strcmp(bp[1].key, "MENU") == 0); }
    { uk_state_t m = s; m.panel = UK_P_MODES; const uk_pair_t *mp; CHECK(uk_bar(&m, &mp) == 3 && strcmp(mp[0].key, "▶") == 0 && strcmp(mp[2].key, "hold") == 0 && strcmp(mp[2].what, "back") == 0); }   /* fix-359-2: the way out */
}

/* fix-359-2 (review-359 H1): a hold that leaves the screen it is given on leaves nothing open under what it
 * opens: every key held, over every list, panel, the typed frequency and the open width. BAND held gets to
 * channel mode from each of them. */
static void test_holds(void)
{
    enum { OV_ENTRY = UK_PANELS, OV_BW, OV_N };
    for (unsigned ov = 0; ov < OV_N; ov++)
        for (unsigned k = 0; k < UK_KEYS; k++) {
            uk_state_t s;
            uk_init(&s, 100000u, 2000000000u);
            s.hz_now = 7074000u;
            if (ov == UK_P_NONE || k == UK_TURN) continue;
            if (ov == OV_ENTRY) uk_press(&s, UK_NUM, 0, 7);
            else if (ov == OV_BW) uk_press(&s, UK_BW, 0, 0);
            else if (ov == UK_P_BAND) uk_press(&s, UK_BAND, 0, 0);
            else if (ov == UK_P_MODES) uk_press(&s, UK_MODE, 0, 0);
            else if (ov == UK_P_KEYDIR) uk_press(&s, UK_MENU, 1, 0);
            else if (uk_panel(ov) != NULL) uk_panel_open(&s, ov);
            else continue;
            CHECK(uk_covered(&s) || uk_bw_open(&s));
            const uk_out_t o = uk_press(&s, k, 1, k == UK_NUM ? 2 : 1);
            switch (o.act) {
            case UK_A_LIST_ROW: case UK_A_PANEL_ROW: case UK_A_PANEL_SET: case UK_A_PANEL_EDIT:
                CHECK(k != UK_BAND && uk_covered(&s));   /* the open one's own key */
                break;
            case UK_A_PANEL: case UK_A_MODE_LIST:
                CHECK(k != UK_BAND && s.panel == o.panel && !s.entry_on && !uk_bw_open(&s));   /* another in its place */
                break;
            default:
                CHECK(!uk_covered(&s) && !uk_bw_open(&s) && o.closed != 0);   /* the glue draws the main view again */
                break;
            }
            if (k == UK_BAND) CHECK(o.act == UK_A_CHANNELS && !uk_covered(&s));
        }
}

/* menus-fix (the owner, 21 Dec 2026): MENU held opens the key directory; the knob moves, MENU closes it. */
static void test_keydir(void)
{
    uk_state_t s;
    uk_init(&s, 1800000u, 54000000u);
    CHECK(uk_keydir_count >= 20 && uk_panel(UK_P_KEYDIR) == NULL);
    {   /* menus: over a mode's own screen MENU held stays the Apps grid (its key line says so); every other key as it is */
        uk_state_t m; uk_init(&m, 100000, 2000000000u);
        CHECK(uk_press(&m, uk_over_mode(UK_MENU, 1), 1, 0).act == UK_A_APPS && m.panel == UK_P_NONE);
        for (unsigned k = 0; k < UK_KEYS; k++) CHECK(uk_over_mode(k, 0) == k && (k == UK_MENU || uk_over_mode(k, 1) == k));
    }
    unsigned sends = 0;   /* fix-359-2: PTT, TUNE held and 1-4 held say TX, and no other row but PA's TX lock */
    for (unsigned i = 0; i < uk_keydir_count; i++) {
        const char *key = uk_keydir[i].key, *what = uk_keydir[i].what;
        CHECK(key != NULL && what && what[0]);
        CHECK(strlen(key) + strlen(what) <= 28u);   /* 9 px each on the row's 260 */
        const int tx = !strcmp(key, "PTT") || !strcmp(key, "TUNE") || !strcmp(key, "0-9");
        if (strcmp(key, "PA") != 0) CHECK((strstr(what, "TX") != NULL) == tx);
        sends += (unsigned)tx;
    }
    CHECK(sends == 3);
    uk_out_t o = uk_press(&s, UK_MENU, 1, 0);
    CHECK(o.act == UK_A_PANEL && o.panel == UK_P_KEYDIR && s.panel == UK_P_KEYDIR && s.row == 0 && uk_covered(&s));
    o = uk_press(&s, UK_TURN, 0, 3);
    CHECK(o.act == UK_A_LIST_ROW && s.row == 3);
    o = uk_press(&s, UK_TURN, 0, 100);
    CHECK(s.row == uk_keydir_count - 1);
    o = uk_press(&s, UK_UD, 0, 1);
    CHECK(o.act == UK_A_LIST_ROW && s.row == uk_keydir_count - 2);
    o = uk_press(&s, UK_MENU, 0, 0);
    CHECK(o.act == UK_A_CLOSE && o.closed == 1 && s.panel == UK_P_NONE);
    uk_press(&s, UK_MENU, 1, 0);
    o = uk_press(&s, UK_AF, 0, 0);   /* any other key closes it and does its own job */
    CHECK(o.closed == 1 && o.act == UK_A_PANEL && s.panel == UK_P_AF);
    o = uk_press(&s, UK_MENU, 0, 0);   /* MENU short on the main screen: the Apps grid */
    uk_init(&s, 1800000u, 54000000u);
    o = uk_press(&s, UK_MENU, 0, 0);
    CHECK(o.act == UK_A_APPS && s.panel == UK_P_NONE);
}

/* mode-key: the stored press list's bits, id 523, the default. */
static void test_mode_key(void)
{
    CHECK(UK_MODE_KEYS_DEF == 0xFFFu && UK_MODES == 20 && UK_MD_DIGI == 11);
    CHECK(UK_ID_MODE_KEYS == 553u);
    /* id 523: FT8 keeps FT4, JS8 its submode, every other mode off */
    CHECK(uk_mode_523(UK_MD_FT8, 0, 0) == 1 && uk_mode_523(UK_MD_FT8, 2, 0) == 1 && uk_mode_523(UK_MD_FT4, 1, 0) == 2 && uk_mode_523(UK_MD_OLIVIA, 1, 3) == 8 && uk_mode_523(UK_MD_FT8, 1, 5) == 1);
    CHECK(uk_mode_523(UK_MD_JS8, 2, 0) == 3 && uk_mode_523(UK_MD_JS8, 2, 5) == 5 && uk_mode_523(UK_MD_JS8, 0, 7) == 3);
    for (unsigned i = 0; i < UK_MODES; i++)
        if (i != UK_MD_FT8 && i != UK_MD_JS8 && i != UK_MD_WSPR && i != UK_MD_FT4 && i != UK_MD_OLIVIA) CHECK(uk_mode_523(i, 2, 5) == 0);
    /* WSPR: id 523's 7, bit 10, after FT8 in the list, its own panel, and its dial by band */
    CHECK(uk_mode_523(UK_MD_WSPR, 2, 5) == 7 && uk_mode_of(UK_MD_USB, 7) == UK_MD_WSPR && uk_mode_of(UK_MD_LSB, 7) == UK_MD_WSPR);
    CHECK(UK_MD_WSPR == 10 && strcmp(uk_mode_name[UK_MD_WSPR], "WSPR") == 0 && uk_mode_panel(UK_MD_WSPR) == UK_P_M_WSPR);
    CHECK(uk_mode_row(UK_MD_WSPR) == uk_mode_row(UK_MD_FT8) + 1 && uk_mode_list[9] == UK_MD_WSPR && uk_mode_list[10] == UK_MD_JS8);
    CHECK(uk_wspr_dial(10136000) == 10138700 && uk_wspr_dial(14074000) == 14095600 && uk_wspr_dial(1840000) == 1836600);
    CHECK(uk_wspr_dial(50313000) == 50293000 && uk_wspr_dial(145000000) == 144489000 && uk_wspr_dial(28074000) == 28124600);
    CHECK(uk_wspr_dial(5357000) == 0 && uk_wspr_dial(433000000) == 0 && uk_wspr_dial(9000000) == 0);
    CHECK(uk_ft8_dial(7150000) == 7074000 && uk_ft8_dial(145000000) == 144174000 && uk_ft8_dial(5357000) == 5357000);
    CHECK(uk_ft8_dial(1999000) == 1840000 && uk_ft8_dial(433000000) == 0 && uk_ft8_dial(9000000) == 0);
    {   /* app-text: the BAND list in FT8 picks the band's FT8 dial; 70 cm, with none, and other modes the default */
        const uint32_t from[] = { 7150000, 145500000, 433500000, 145500000, 146000000 };
        const uint8_t md[] = { UK_MD_FT8, UK_MD_FT8, UK_MD_FT8, UK_MD_USB, UK_MD_CW };
        const uint32_t want[] = { 7074000, 144174000, 433000000, 145000000, 145000000 };
        for (unsigned j = 0; j < 5; j++) {
            uk_state_t s;
            uk_init(&s, 100000, 2000000000u);
            s.hz_now = from[j];
            s.mode_now = md[j];
            uk_press(&s, UK_BAND, 0, 0);
            const uk_out_t o = uk_press(&s, UK_ENC, 0, 0);
            CHECK(o.act == UK_A_SET_BAND && o.hz == want[j]);
        }
        CHECK(uk_band_hz(0, UK_MD_FT8) == 1840000 && uk_band_hz(uk_band_count, UK_MD_FT8) == 0 && uk_band_hz(uk_band_count - 1u, UK_MD_FT8) == uk_bands[uk_band_count - 1u].hz);
    }
    for (unsigned b = 0; b < uk_band_count; b++)   /* each dial in its own band, its 200 Hz too */
        if (uk_wspr_dial_hz[b]) CHECK(uk_wspr_dial(uk_wspr_dial_hz[b]) == uk_wspr_dial_hz[b] && uk_wspr_dial(uk_wspr_dial_hz[b] + 1600) == uk_wspr_dial_hz[b]);
    {
        uk_state_t w; uk_init(&w, 1800000u, 54000000u); w.mode_now = UK_MD_WSPR;
        uk_out_t o = uk_press(&w, UK_MODE, 1, 0);   /* hold MODE: WSPR's settings */
        CHECK(o.act == UK_A_PANEL && o.panel == UK_P_M_WSPR && w.panel == UK_P_M_WSPR);
    }
    CHECK(uk_mode_of(UK_MD_USB, 2) == UK_MD_FT4 && uk_mode_of(UK_MD_USB, 1) == UK_MD_FT8 && uk_mode_of(UK_MD_USB, 8) == UK_MD_OLIVIA && uk_mode_of(UK_MD_USB, 6) == UK_MD_JS8);
    CHECK(uk_mode_of(UK_MD_USB, 0) == UK_MD_USB && uk_mode_of(UK_MD_LSB, 1) == UK_MD_FT8);
    CHECK(uk_mode_of(UK_MD_RTTY, 0) == UK_MD_RTTY && uk_mode_of(UK_MODES, 0) == UK_MODES);
    /* freedv-out: number 9 was FreeDV: no name, no panel, no row in the Modes list; every other mode has its row, once */
    CHECK(UK_MD_FDV == 9 && strcmp(uk_mode_name[UK_MD_FDV], "-") == 0 && uk_panel(uk_mode_panel(UK_MD_FDV)) == NULL);
    for (unsigned m = 0; m < UK_MODES; m++) {
        unsigned n = 0;
        for (unsigned r = 0; r < UK_MODE_ROWS; r++) n += uk_mode_list[r] == m;
        CHECK(n == (m != UK_MD_FDV));
    }
    /* masks an older image stored (nine modes, bits 0-8) give the same modes now */
    {
        static const char *const old_bit[9] = { "LSB", "USB", "CW", "AM", "FM", "RTTY", "PSK31", "FT8", "JS8" };
        const unsigned old_all = 0x1FFu, old_nortty = 0x1FFu & ~(1u << 5);
        for (unsigned b = 0; b < 9; b++) CHECK(strcmp(uk_mode_name[b], old_bit[b]) == 0);
        CHECK(!((old_all >> UK_MD_FDV) & 1u) && !((old_nortty >> UK_MD_RTTY) & 1u));
        for (unsigned r = 0; r < UK_MODE_ROWS; r++) CHECK(uk_mode_row(uk_mode_list[r]) == r);
        CHECK(uk_mode_list[5] == UK_MD_DIGI && uk_mode_list[6] == UK_MD_RTTY);
        uk_state_t t;
        uk_init(&t, 1800000u, 54000000u);
        t.modes = (uint16_t)old_nortty; t.mode_now = UK_MD_DIGI;
        uk_modes_open(&t);
        CHECK(t.row == 5);
        uk_out_t q = uk_press(&t, UK_TURN, 0, 1);    /* to RTTY's row */
        q = uk_press(&t, UK_MODE, 0, 0);             /* MODE again: closes, no change */
        CHECK(t.row == 6 && q.act == UK_A_CLOSE && q.closed == 1 && t.panel == UK_P_NONE && t.modes == old_nortty);
    }
    uk_state_t s;
    {   /* review-next-image L2: a mode's page opened from the list's last row, the list shorter when it is left */
        uk_init(&s, 1800000u, 54000000u);
        s.mode_now = UK_MD_USB;
        uk_modes_open(&s);
        s.row = (uint8_t)(s.nm - 1u);
        const unsigned long was = s.nm;
        uk_out_t b = uk_press(&s, UK_LR, 0, 1);
        CHECK(b.act == UK_A_PANEL && s.back == UK_P_MODES && s.back_row == was - 1u);
        s.mode_hide = uk_mode_hidden(0, 0);
        b = uk_press(&s, UK_MENU, 1, 0);
        CHECK(b.act == UK_A_MODE_LIST && s.panel == UK_P_MODES && s.nm < was && s.row < s.nm && s.md[s.row] == UK_MD_USB);
    }
    uk_init(&s, 1800000u, 54000000u);
    CHECK(s.modes == UK_MODE_KEYS_DEF);
    s.mode_now = UK_MD_USB;
    CHECK(uk_double_codes(&s) == 0);   /* no double press left on the main screen: MODE acts at once */
    uk_out_t o = uk_press(&s, UK_MODE, 0, 0);   /* press: the Modes list on the mode heard */
    CHECK(o.act == UK_A_MODE_LIST && o.panel == UK_P_MODES && s.panel == UK_P_MODES && s.row == uk_mode_row(UK_MD_USB));
    o = uk_press(&s, UK_MODE, 0, 0);   /* again: closed, no pick */
    CHECK(o.act == UK_A_CLOSE && o.closed == 1 && s.panel == UK_P_NONE);
    for (unsigned m = 0; m < UK_MODES; m++) if (m != UK_MD_FDV) {   /* held: the mode heard's settings, the page right opens from its row */
        s.mode_now = (uint8_t)m;
        o = uk_press(&s, UK_MODE, 1, 0);
        CHECK(o.act == UK_A_PANEL && o.panel == uk_mode_panel(m) && s.panel == uk_mode_panel(m) && s.row == 0 && uk_panel(s.panel) != NULL);
        CHECK(s.back == UK_P_NONE && s.edit == 0);
        o = uk_press(&s, UK_MENU, 1, 0);   /* menus-fix: opened from the main screen, held goes back to it */
        CHECK(o.act == UK_A_CLOSE && o.closed == 3 && s.panel == UK_P_NONE);
    }
    s.mode_now = UK_MD_FDV;   /* freedv-out: no mode, no page */
    o = uk_press(&s, UK_MODE, 1, 0);
    CHECK(o.act == UK_A_NONE && s.panel == UK_P_NONE);
    s.mode_now = UK_MODES;   /* SAM and the like: no page */
    o = uk_press(&s, UK_MODE, 1, 0);
    CHECK(o.act == UK_A_NONE && s.panel == UK_P_NONE);
    /* DIGI: after FM, its own name and page, sideband first (USB), no id 523 */
    CHECK(uk_mode_row(UK_MD_DIGI) == uk_mode_row(UK_MD_FM) + 1 && strcmp(uk_mode_name[UK_MD_DIGI], "DIGI") == 0);
    CHECK(uk_mode_of(UK_MD_DIGI, 0) == UK_MD_DIGI && uk_mode_523(UK_MD_DIGI, 2, 5) == 0 && uk_mode_panel(UK_MD_DIGI) == UK_P_M_DIGI);
    {
        const uk_panel_t *d = uk_panel(UK_P_M_DIGI);
        CHECK(d && strcmp(d->title, "DIGI") == 0 && strcmp(d->row[0].label, "Sideband") == 0 && d->row[0].src == UK_SRC_MENU
              && d->row[0].ctl == UK_MENU_DIGI_SB && strcmp(d->row[0].opt[0], "USB") == 0 && d->row[0].def == 0);
    }
    {   /* the DSP panel: the noise tools' menu items, the RX rows, no AFC (no setting yet) */
        static const struct { const char *l; uint8_t src, ctl; } dw[] = {
            { "NR", UK_SRC_MENU, UK_MENU_NR }, { "NR type", UK_SRC_MENU, UK_MENU_NR_TYPE }, { "NR strength", UK_SRC_RX, RXP_NR },
            { "NB", UK_SRC_MENU, UK_MENU_NB_ON }, { "NB threshold", UK_SRC_RX, RXP_NB },
            { "Auto notch", UK_SRC_MENU, UK_MENU_ANOTCH }, { "Manual notch", UK_SRC_MENU, UK_MENU_MNOTCH },
            { "Notch", UK_SRC_MENU, UK_MENU_NOTCH_F }, { "Notch width", UK_SRC_MENU, UK_MENU_NOTCH_W },
            { "TONE", UK_SRC_MENU, UK_MENU_PEAK } };
        const uk_panel_t *d = uk_panel(UK_P_DSP);
        CHECK(d && d->nrows == sizeof dw / sizeof dw[0] && d->nrows <= UK_ROWS_MAX);
        for (unsigned i = 0; d && i < d->nrows; i++)
            CHECK(strcmp(d->row[i].label, dw[i].l) == 0 && d->row[i].src == dw[i].src && d->row[i].ctl == dw[i].ctl);
        CHECK(d && d->row[7].lo == 200 && d->row[7].hi == 5000 && d->row[7].step == 5 && d->row[8].lo == 10 && d->row[8].hi == 600 && d->row[8].step == 10);
        CHECK(d && strcmp(d->row[1].opt[1], "LMS") == 0);
    }
    /* the view, from SET: the knob moves, right opens a mode's settings, MENU closes */
    s.mode_now = UK_MD_CW;
    uk_modes_open(&s);
    CHECK(s.panel == UK_P_MODES && s.row == UK_MD_CW);
    o = uk_press(&s, UK_LR, 0, 1);   /* right on CW: the CW keyer panel, the list closed */
    CHECK(o.act == UK_A_PANEL && o.panel == UK_P_CW && o.closed == 1 && s.panel == UK_P_CW && s.row == 0);
    uk_modes_open(&s);
    o = uk_press(&s, UK_LR, 0, -1);   /* left still moves the row */
    CHECK(o.act == UK_A_LIST_ROW && s.row == UK_MD_USB && s.panel == UK_P_MODES);
    for (unsigned m = 0; m < UK_MODES; m++) if (m != UK_MD_FDV) {   /* right on each row: that mode's own panel; in it, left and right change the value, as on CW */
        uk_modes_open(&s);
        s.row = (uint8_t)uk_mode_row(m);   /* mode m's row */
        o = uk_press(&s, UK_LR, 0, 1);
        CHECK(o.act == UK_A_PANEL && o.panel == uk_mode_panel(m) && o.closed == 1 && s.panel == uk_mode_panel(m) && s.row == 0);
        CHECK(uk_panel(s.panel) != NULL);
        o = uk_press(&s, UK_ENC, 0, 0);    /* menus-fix: a press enters the row */
        CHECK(o.act == UK_A_PANEL_EDIT && s.edit == 1);
        o = uk_press(&s, UK_TURN, 0, 1);   /* the knob then changes the row's value */
        CHECK(o.act == UK_A_PANEL_SET && s.panel == uk_mode_panel(m));
        o = uk_press(&s, UK_LR, 0, -1);
        CHECK(o.act == UK_A_PANEL_SET && s.panel == uk_mode_panel(m));
        o = uk_press(&s, UK_MENU, 1, 0);   /* menus-fix: MENU held goes back a page, to the Modes list it came from */
        CHECK(o.act == UK_A_MODE_LIST && o.closed == 3 && s.panel == UK_P_MODES && s.edit == 0);
        s.panel = UK_P_NONE;
    }
    CHECK(uk_mode_panel(UK_MODES) == UK_P_NONE && uk_mode_panel(UK_MD_LSB) == uk_mode_panel(UK_MD_USB));
    uk_modes_open(&s);
    const uk_pair_t *bar;
    CHECK(uk_bar(&s, &bar) == 3 && bar[0].what[0] == 's' && bar[1].what[0] == 'p');
    o = uk_press(&s, UK_TURN, 0, 1);
    CHECK(o.act == UK_A_LIST_ROW && s.row == UK_MD_AM);
    o = uk_press(&s, UK_MODE, 0, 0);   /* MODE closes the list, no tick */
    CHECK(o.act == UK_A_CLOSE && s.modes == UK_MODE_KEYS_DEF && s.panel == UK_P_NONE);
    uk_modes_open(&s);
    uk_press(&s, UK_TURN, 0, 99);
    CHECK(s.row == UK_MODE_ROWS - 1);
    o = uk_press(&s, UK_ENC, 0, 0);   /* the knob press picks the row's mode and closes */
    CHECK(o.act == UK_A_SET_MODE && o.arg == uk_mode_list[UK_MODE_ROWS - 1] && o.closed == 1 && s.panel == UK_P_NONE);   /* decoders-mode: WeFax last */
    uk_modes_open(&s);
    o = uk_press(&s, UK_MENU, 0, 0);   /* MENU the same */
    CHECK(o.act == UK_A_SET_MODE && o.arg == UK_MD_CW && o.closed == 1 && s.panel == UK_P_NONE);
    uk_modes_open(&s);
    o = uk_press(&s, UK_MENU, 1, 0);   /* held: closes, no pick */
    CHECK(o.act == UK_A_CLOSE && o.closed == 1 && s.panel == UK_P_NONE);
    /* no double press left: MODE acts at once; a double given anyway is its short */
    int a = 0;
    CHECK(uk_double_codes(&s) == 0 && uk_key_of_code(KEY_MODE, &a) == UK_MODE);
    o = uk_double(&s, UK_MODE, 0);
    CHECK(o.act == UK_A_MODE_LIST && s.panel == UK_P_MODES && s.row == UK_MD_CW && uk_double_codes(&s) == 0);
    o = uk_press(&s, UK_MENU, 0, 0);
    s.entry_on = 1;
    CHECK(uk_double_codes(&s) == 0);
    s.entry_on = 0;
    o = uk_double(&s, UK_BAND, 0);   /* no double action: its short */
    CHECK(o.act == UK_A_PANEL && s.panel == UK_P_BAND);
    uk_press(&s, UK_MENU, 1, 0);
    s.panel = UK_P_NONE;
    s.modes = 1u << UK_MD_AM; s.mode_now = UK_MD_AM;   /* MODE in the list closes it; the stored mask stays */
    uk_modes_open(&s);
    o = uk_press(&s, UK_MODE, 0, 0);
    CHECK(o.act == UK_A_CLOSE && s.modes == (1u << UK_MD_AM) && s.panel == UK_P_NONE);
    uk_modes_open(&s);
    o = uk_press(&s, UK_BAND, 0, 0);   /* another key: closes and does its job */
    CHECK(o.closed == 1 && o.act == UK_A_PANEL && s.panel == UK_P_BAND);
}

/* The DSP panel turns NR on: its first row is NR's switch (dsp-fix: no row did, so NR never came on) */
static void test_dsp_nr_row(void)
{
    const uk_panel_t* p = uk_panel(UK_P_DSP);
    CHECK(p != NULL && p->nrows >= 1 && p->row[0].src == UK_SRC_MENU && p->row[0].ctl == UK_MENU_NR);
}

static void test_carrier(void)
{
    uk_carrier_t c = { 0 };
    CHECK(UK_CARRIER_MAX_MS == 30000u);
    CHECK(uk_carrier_tick(&c, 10, 0, 1, 1) == UK_CAR_KEEP);   /* none started: nothing to end */
    uk_carrier_start(&c, 7);
    CHECK(uk_carrier_tick(&c, 10, 7, 0, 1) == UK_CAR_KEEP);
    CHECK(uk_carrier_tick(&c, 0, 7, 1, 1) == UK_CAR_KEY && !c.on);
    CHECK(uk_carrier_tick(&c, 10, 7, 1, 1) == UK_CAR_KEEP);   /* told once */
    uk_carrier_start(&c, 7);
    CHECK(uk_carrier_tick(&c, 10, 8, 0, 1) == UK_CAR_PTT);
    uk_carrier_start(&c, 8);
    CHECK(uk_carrier_tick(&c, 10, 8, 0, 0) == UK_CAR_GONE);
    uk_carrier_start(&c, 8);
    uint32_t t = 0;
    int r = UK_CAR_KEEP;
    while (r == UK_CAR_KEEP && t < 100000u) { t += 10u; r = uk_carrier_tick(&c, 10, 8, 0, 1); }
    CHECK(r == UK_CAR_TIME && t == UK_CARRIER_MAX_MS);   /* 30 s whatever the TX timer says */
    uk_carrier_start(&c, 8);
    CHECK(uk_carrier_tick(&c, 0xFFFFFFF0u, 8, 0, 1) == UK_CAR_TIME);   /* a long gap doesn't wrap */
}

/* legacy-keys: every key and hold of map_main is reached from a code and lands in our map;
 * no code on any screen falls through to UHSDR's old key path, which is gone. */
/* dead-keys: R/X (RIT, XIT, off), its offsets panel, SPLIT's CTCSS panel, RF's USB audio panel, the
 * Audio panel's Line out: each row bound, none left with nothing behind it */
static void test_dead_keys(void)
{
    uk_state_t s;
    uk_out_t o;
    char t[16];
    uk_init(&s, 1800000u, 54000000u);
    s.rx.rit = 120;
    s.rx.xit = -200;
    o = uk_press(&s, UK_RX, 0, 0);
    CHECK(o.act == UK_A_RIT && o.tx == 0 && o.arg == UK_RX_RIT && s.rx.sel == UK_RX_RIT);
    CHECK(uk_rx_rit_steps(&s.rx) == 6 && uk_rx_xit_hz(&s.rx) == 0);
    uk_rx_text(&s.rx, t, sizeof t);
    CHECK(strcmp(t, "RIT +120") == 0);
    o = uk_press(&s, UK_RX, 0, 0);
    CHECK(o.arg == UK_RX_XIT && uk_rx_rit_steps(&s.rx) == 0 && uk_rx_xit_hz(&s.rx) == -200);
    uk_rx_text(&s.rx, t, sizeof t);
    CHECK(strcmp(t, "XIT -200") == 0);
    o = uk_press(&s, UK_RX, 0, 0);
    CHECK(o.arg == UK_RX_OFF && uk_rx_rit_steps(&s.rx) == 0 && uk_rx_xit_hz(&s.rx) == 0);
    uk_rx_text(&s.rx, t, sizeof t);
    CHECK(t[0] == 0 && s.rx.rit == 120 && s.rx.xit == -200);   /* off keeps both offsets */
    CHECK(uk_rx_hz(1300) == 1200 && uk_rx_hz(-5000) == -1200 && uk_rx_hz(29) == 20 && uk_rx_hz(31) == 40);
    CHECK(uk_rx_hz(-31) == -40 && uk_rx_hz(-9) == 0 && uk_rx_hz(0) == 0);
    s.rx.sel = UK_RX_XIT;
    s.rx.xit = 5000;                                            /* a stored value past the range is held to it */
    CHECK(uk_rx_xit_hz(&s.rx) == 1200);
    const uk_panel_t *p = uk_panel(UK_P_RIT);
    CHECK(p->nrows == 2 && p->row[0].src == UK_SRC_RXO && p->row[1].src == UK_SRC_RXO);
    CHECK(p->row[0].ctl == UK_RXO_RIT && p->row[1].ctl == UK_RXO_XIT);
    CHECK(p->row[0].lo == -UK_RX_MAX_HZ && p->row[0].hi == UK_RX_MAX_HZ && p->row[0].step == UK_RX_STEP_HZ);
    CHECK(p->row[1].lo == -UK_RX_MAX_HZ && p->row[1].hi == UK_RX_MAX_HZ && p->row[1].step == UK_RX_STEP_HZ);
    p = uk_panel(UK_P_CTCSS);
    CHECK(p->row[0].src == UK_SRC_MENU && p->row[0].ctl == UK_MENU_TONE_TX);
    CHECK(p->row[1].src == UK_SRC_MENU && p->row[1].ctl == UK_MENU_TONE_RX);
    CHECK(p->row[2].src == UK_SRC_SET && p->row[2].ctl == UK_SET_BURST && p->row[2].hi == 2);
    CHECK(p->nrows == 4 && p->row[3].src == UK_SRC_SET && p->row[3].ctl == UK_SET_BURST_T && p->row[3].lo == 50 && p->row[3].hi == 300);
    {   /* stock-small M15: the stock's L-Time, in 10 ms units, shown in ms */
        char t[16];
        uk_row_text(&p->row[3], 100, t, sizeof t); CHECK(!strcmp(t, "1000 ms"));
        uk_row_text(&p->row[3], 50, t, sizeof t);  CHECK(!strcmp(t, "500 ms"));
        CHECK(uk_set_key(UK_SET_BURST_T) == 508);
    }
    {   /* the CTCSS panel's tone rows are the FM panel's, range and all */
        const uk_panel_t *fm = uk_panel(UK_P_M_FM);
        CHECK(p->row[0].lo == fm->row[2].lo && p->row[0].hi == fm->row[2].hi && fm->row[2].ctl == UK_MENU_TONE_TX);
        CHECK(p->row[1].lo == fm->row[3].lo && p->row[1].hi == fm->row[3].hi && fm->row[3].ctl == UK_MENU_TONE_RX);
    }
    p = uk_panel(UK_P_USBA);
    CHECK(p->row[0].src == UK_SRC_SET && p->row[0].ctl == UK_SET_USB_FMT && p->row[0].hi == 1);
    CHECK(p->row[1].src == UK_SRC_SET && p->row[1].ctl == UK_SET_LINE_IN);
    CHECK(strcmp(p->row[1].label, "Line in gain") == 0);   /* settings-app-fix: USB TX takes the computer's level (usb-gain-fix) */
    p = uk_panel(UK_P_AF);
    CHECK(p->row[1].src == UK_SRC_SET && p->row[1].ctl == UK_SET_LINE_OUT);
    CHECK(uk_set_key(UK_SET_LINE_OUT) == 372 && uk_set_key(UK_SET_BURST) == 303);
    CHECK(uk_set_key(UK_SET_USB_FMT) == 436 && uk_set_key(UK_SET_LINE_IN) == 79 && uk_set_key(UK_SETS) == 0);
    static const uint8_t bound[] = { UK_P_AF, UK_P_RF, UK_P_CTCSS, UK_P_USBA, UK_P_RIT };
    for (unsigned i = 0; i < sizeof bound; i++) {
        p = uk_panel(bound[i]);
        for (unsigned r = 0; r < p->nrows; r++)
            CHECK(p->row[r].src != UK_SRC_NONE);
    }
    /* long 1-4: A-CALL's slot, a TX job; long 5: nothing */
    uk_init(&s, 1800000u, 54000000u);
    o = uk_press(&s, UK_NUM, 1, 4);
    CHECK(o.act == UK_A_AUTOCALL && o.arg == 4 && o.tx == 1);
    o = uk_press(&s, UK_NUM, 1, 5);
    CHECK(o.act == UK_A_NONE && o.tx == 0);
}

static void test_every_key(void)
{
    unsigned seen[UK_KEYS] = {0};
    for (unsigned c = 0; c < 32u; c++) {
        int a = 0;
        const unsigned k = uk_key_of_code((uint8_t)c, &a);
        if (k < UK_KEYS) seen[k]++;
        for (int lg = 0; lg < 2; lg++) {
            for (unsigned who = UK_S_MAIN; who <= UK_S_LIST; who++)
                CHECK(uk_route(who, (uint8_t)c, lg) <= UK_R_CHAN_MAP);
            const unsigned r = uk_route(UK_S_MAIN, (uint8_t)c, lg);
            if (k < UK_KEYS) {
                const uk_entry_t *e = uk_map(UK_SCR_MAIN, k);
                CHECK(e != NULL);
                if (c == KEY_BAND && lg) CHECK(e->l == UK_A_CHANNELS);
                CHECK(r == UK_R_OURS);
            } else
                CHECK(r == UK_R_NONE);
        }
    }
    for (unsigned k = 0; k < UK_KEYS; k++) {
        const uk_entry_t *e = uk_map(UK_SCR_MAIN, k);
        if (k == UK_TURN) continue;   /* the knob turn: the encoder, no code */
        if (e->s != UK_A_NONE || e->l != UK_A_NONE) CHECK(seen[k] > 0);
    }
    CHECK(uk_key_of_code(KEY_MENU, NULL) == UK_MENU && uk_key_of_code(KEY_KNOB, NULL) == UK_ENC);
    CHECK(uk_map(UK_SCR_MAIN, UK_MENU)->s == UK_A_APPS && uk_map(UK_SCR_MAIN, UK_MENU)->l == UK_A_PANEL
          && uk_map(UK_SCR_MAIN, UK_MENU)->lp == UK_P_KEYDIR);   /* menus-fix: MENU short the Apps grid, held the key directory */
    CHECK(uk_map(UK_SCR_MAIN, UK_ENC)->s == UK_A_NEXT_STEP && uk_map(UK_SCR_MAIN, UK_ENC)->l == UK_A_APPS);
    CHECK(uk_route(UK_S_CHAN, KEY_MODE, 0) == UK_R_CHAN_MAP && uk_route(UK_S_CHAN, KEY_MODE, 1) == UK_R_CHAN_MAP);
    CHECK(uk_route(UK_S_CHAN, KEY_BW, 0) == UK_R_CHAN_MAP && uk_route(UK_S_CHAN, KEY_BW, 1) == UK_R_CHAN_MAP);
    CHECK(uk_route(UK_S_CHAN, KEY_AF, 0) == UK_R_NONE && uk_route(UK_S_LIST, KEY_MODE, 0) == UK_R_NONE);
    CHECK(uk_route(UK_S_CHAN, 16, 0) == UK_R_CHAN_MAP && uk_map(UK_SCR_CHAN, UK_PWR)->s == UK_A_METER);   /* fix-359-2: Power pressed: the next meter on a channel too */
    CHECK(uk_route(UK_S_CHAN, 16, 1) == UK_R_NONE && uk_route(UK_S_LIST, 16, 0) == UK_R_NONE);   /* held: the power glue's; no meter shows under the list */
    CHECK(uk_route(UK_S_CHAN, KEY_KNOB, 0) == UK_R_CHAN && uk_route(UK_S_LIST, KEY_KNOB, 1) == UK_R_CHAN);
    CHECK(uk_map(UK_SCR_CHAN, UK_MODE)->s == UK_A_NEXT_MODE && uk_map(UK_SCR_CHAN, UK_MODE)->l == UK_A_SIDEBAND);
    CHECK(uk_map(UK_SCR_CHAN, UK_BW)->s == UK_A_NEXT_FILTER && uk_map(UK_SCR_CHAN, UK_BW)->l == UK_A_TONE_BURST);
}

/* dial-fix-3: general coverage files under the nearest band; the band list recalls the memory */
static void test_band_file(void)
{
    /* region 2's 80, 40, 20, 17 m and 2 m, in UHSDR's order (80 m before 160 m) */
    const uk_edge_t b[] = { {3500000, 4000000}, {7000000, 7300000}, {14000000, 14350000},
                            {18068000, 18168000}, {144000000, 148000000}, {1800000, 2000000} };
    const unsigned n = sizeof b / sizeof b[0];
    CHECK(uk_band_file(b, 0, 14360000) == -1);
    CHECK(uk_band_file(b, n, 7123000) == 1);       /* inside 40 m */
    CHECK(uk_band_file(b, n, 7300000) == 1);       /* the top edge is inside */
    CHECK(uk_band_file(b, n, 14360000) == 2);      /* radio-check-9's G: 20 m, not 40 m */
    CHECK(uk_band_file(b, n, 13990000) == 2);      /* just below 20 m */
    CHECK(uk_band_file(b, n, 16000000) == 2);      /* 1.65 MHz above 20 m, 2.068 MHz below 17 m */
    CHECK(uk_band_file(b, n, 17000000) == 3);      /* 2.65 above 20 m, 1.068 below 17 m */
    CHECK(uk_band_file(b, n, 125000000) == 4);     /* the air band: 2 m */
    CHECK(uk_band_file(b, n, 500000) == 5);        /* below 160 m, though listed last */
    CHECK(uk_band_file(b, n, 5000000) == 0);       /* 1 MHz above 80 m, 2 MHz below 40 m */
    CHECK(uk_band_file(b, 2, 5500000) == 0);       /* a tie, 1.5 MHz each: the first */
    /* the pick of 20 m (index 2): its memory when inside or filed there, else the list's */
    CHECK(uk_band_pick(b, n, 2, 14230000, 14074000, 100000, 500000000) == 14230000);
    CHECK(uk_band_pick(b, n, 2, 14360000, 14074000, 100000, 500000000) == 14360000);
    CHECK(uk_band_pick(b, n, 2, 7123000, 14074000, 100000, 500000000) == 14074000);   /* 40 m's */
    CHECK(uk_band_pick(b, n, 5, 0, 1840000, 0, 500000000) == 1840000);                   /* empty, nearest 160 m */
    CHECK(uk_band_pick(b, n, 4, 125000000, 145000000, 100000, 120000000) == 145000000); /* untunable */
    CHECK(uk_band_pick(b, n, 5, 1800000, 1840000, 1900000, 500000000) == 1840000);      /* below lo */
    CHECK(uk_band_pick(b, n, 9, 14230000, 14074000, 100000, 500000000) == 14074000);  /* no such band */
    CHECK(uk_band_pick(b, n, 4, 125000000, 145000000, 100000, 500000000) == 125000000);
    /* the mode after the move: a jump keeps LSB (radio-check-9 row 4: 80 m LSB to 14.230 MHz came up USB) */
    const uk_modes_t lsb = { 1, 0 }, usb = { 0, 0 }, digi = { 5, 2 };
    uk_modes_t m = uk_move_modes(1, lsb, usb);
    CHECK(m.mode == 1 && m.digital == 0);
    m = uk_move_modes(1, digi, usb);
    CHECK(m.mode == 5 && m.digital == 2);
    m = uk_move_modes(0, lsb, digi);              /* the band list: the band memory's */
    CHECK(m.mode == 5 && m.digital == 2);
}

/* encoder-fix: a turn that closes the linked view tunes by its count; a list keeps the turn */
/* enc-step: 100 Hz at start; a band or mode change keeps the step, the default or the user's */
static void test_step_default(void)
{
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    CHECK(s.step == UK_STEP_DEF && uk_steps[s.step] == 100u);
    CHECK(uk_step_kept(500) == 100u && uk_step_kept(5000) == 100u && uk_step_kept(9000) == 100u);
    CHECK(uk_step_kept(1000) == 1000u && uk_step_kept(1) == 1u && uk_step_kept(100) == 100u);
    s.hz_now = 3503000;
    for (int pick = 0; pick < 2; pick++) {
        const uint8_t want = s.step;
        uk_out_t o = uk_press(&s, UK_BAND, 0, 0);    /* the band list */
        CHECK(o.act == UK_A_PANEL && s.panel == UK_P_BAND);
        o = uk_press(&s, UK_ENC, 0, 0);              /* its pick */
        CHECK(s.panel == UK_P_NONE && s.step == want);
        o = uk_press(&s, UK_MODE, 0, 0);             /* the mode list */
        CHECK(s.panel == UK_P_MODES);
        o = uk_press(&s, UK_ENC, 0, 0);              /* its pick */
        CHECK(s.panel == UK_P_NONE && s.step == want);
        o = uk_press(&s, UK_ENC, 0, 0);              /* the user's pick: the next step, 1 kHz */
        CHECK(o.act == UK_A_NEXT_STEP && s.step == (uint8_t)((want + 1u) % UK_STEPS));
    }
    CHECK(uk_steps[s.step] == 10000u);
}

static void test_turn_taken(void)
{
    uk_state_t s;
    uk_init(&s, 100000, 2000000000u);
    s.hz_now = 14074000;
    int32_t dial = 0;
    if (!uk_turn_taken(&s, 1, 1, 0)) dial += 3;   /* the linked view up: the dial takes the 3 steps */
    CHECK(dial == 3);
    CHECK(!uk_turn_taken(&s, 0, 0, 0));           /* nothing covering: the dial */
    CHECK(uk_turn_taken(&s, 1, 0, 0));            /* any other apps screen keeps the knob */
    CHECK(uk_turn_taken(&s, 0, 0, 1));            /* a mode's list */
    uk_out_t o = uk_press(&s, UK_BAND, 0, 0);     /* the band list up */
    CHECK(o.act == UK_A_PANEL && s.panel == UK_P_BAND && s.row == 5);
    dial = 0;
    if (uk_turn_taken(&s, 0, 0, 0)) o = uk_press(&s, UK_TURN, 0, 2); else dial += 2;
    CHECK(dial == 0 && o.act == UK_A_LIST_ROW && s.row == 7);   /* the list moves, the dial doesn't */
    CHECK(uk_turn_taken(&s, 1, 1, 0));            /* a list of ours keeps it whatever is under it */
}

static void test_uncover_staged(void)
{   /* linked-off-2: the main view put back a part a main-loop pass */
    uk_uncover_t u = { .part = UK_UC_NONE };
    int y = -1, h = -1, r, bands = 0, ok = 1;
    CHECK(uk_uncover_step(&u, 40, 240, 0, 0, &y, &h) == UK_UC_NONE);   /* nothing staged */
    uk_uncover_start(&u, 1, 7);
    while ((r = uk_uncover_step(&u, 40, 240, 7, 0, &y, &h)) == UK_UC_CLEAR) { ok &= y == 40 * bands && h == 40; bands++; }
    CHECK(ok && bands == 6);   /* the clear a band a pass */
    CHECK(r == UK_UC_FRAME);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_SCALE);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_REFRESH);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_FREQ);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_SPEC_START);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_SPECTRUM);   /* no window rows set: no fill */
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_NONE && u.part == UK_UC_NONE);   /* done, once */
    uk_uncover_start(&u, 0, 7);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_FRAME);   /* no clear: the frame first */
    uk_uncover_start(&u, 1, 7);
    for (int i = 0; i < 4; i++) (void)uk_uncover_step(&u, 50, 240, 7, 0, &y, &h);
    CHECK(uk_uncover_step(&u, 50, 240, 7, 0, &y, &h) == UK_UC_CLEAR && y == 200 && h == 40);   /* the last band cut to the screen */
    CHECK(uk_uncover_step(&u, 50, 240, 7, 0, &y, &h) == UK_UC_FRAME);
    uk_uncover_start(&u, 1, 7);
    CHECK(uk_uncover_step(&u, 0, 240, 7, 0, &y, &h) == UK_UC_CLEAR && y == 0 && h == 240);   /* no band size: one clear */
    CHECK(uk_uncover_step(&u, 0, 240, 7, 0, &y, &h) == UK_UC_FRAME);
    uk_uncover_start(&u, 1, 7);   /* a start mid-way starts over */
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_CLEAR && y == 0);
    CHECK(uk_uncover_step(&u, 40, 240, 8, 0, &y, &h) == UK_UC_NONE && u.part == UK_UC_NONE);   /* a screen opened: cancelled */
    CHECK(uk_uncover_step(&u, 40, 240, 8, 0, &y, &h) == UK_UC_NONE);
    uk_uncover_start(&u, 0, 255);
    (void)uk_uncover_step(&u, 40, 240, 255, 0, &y, &h);
    CHECK(uk_uncover_step(&u, 40, 240, 0, 0, &y, &h) == UK_UC_NONE && u.part == UK_UC_NONE);   /* after the frame too, the count wrapped */
    uk_uncover_start(&u, 1, 7);
    (void)uk_uncover_step(&u, 40, 240, 7, 0, &y, &h);
    (void)uk_uncover_step(&u, 40, 240, 7, 0, &y, &h);
    CHECK(uk_uncover_step(&u, 40, 240, 7, 1, &y, &h) == UK_UC_NONE && u.part == UK_UC_CLEAR);   /* UHSDR's menu: nothing while up */
    CHECK(uk_uncover_step(&u, 40, 240, 7, 0, &y, &h) == UK_UC_CLEAR && y == 0);   /* then the whole of it again */
}

static void test_uncover_parts(void)
{   /* linked-off-3: the frame in two parts, the spectrum's init in three, its window a band a pass */
    uk_uncover_t u = { .part = UK_UC_NONE };
    int y = -1, h = -1, r, ok = 1, n = 0;
    static const int want[] = { UK_UC_FRAME, UK_UC_SCALE, UK_UC_REFRESH, UK_UC_FREQ, UK_UC_SPEC_START };
    uk_uncover_start(&u, 0, 3);
    for (int i = 0; i < 5; i++) { ok &= uk_uncover_step(&u, 40, 240, 3, 0, &y, &h) == want[i]; }
    CHECK(ok);   /* in order */
    uk_uncover_rows(&u, 150);
    while ((r = uk_uncover_step(&u, 40, 240, 3, 0, &y, &h)) == UK_UC_SPEC_FILL) { ok &= y == 40 * n && h == (n < 3 ? 40 : 30); n++; }
    CHECK(ok && n == 4);   /* the window's 150 rows: 40 40 40 30, from its row 0 */
    CHECK(r == UK_UC_SPECTRUM);
    CHECK(uk_uncover_step(&u, 40, 240, 3, 0, &y, &h) == UK_UC_NONE && u.part == UK_UC_NONE);
    uk_uncover_start(&u, 1, 3);   /* after a clear the fill still starts at the window's row 0 */
    while (uk_uncover_step(&u, 40, 240, 3, 0, &y, &h) != UK_UC_SPEC_START) { }
    uk_uncover_rows(&u, 100);
    CHECK(uk_uncover_step(&u, 40, 240, 3, 0, &y, &h) == UK_UC_SPEC_FILL && y == 0 && h == 40);
    /* a knob turn between passes opens nothing (the cover count stays): the next band */
    CHECK(uk_uncover_step(&u, 40, 240, 3, 0, &y, &h) == UK_UC_SPEC_FILL && y == 40 && h == 40);
    /* a key that opens a screen between passes: the rest cancelled */
    CHECK(uk_uncover_step(&u, 40, 240, 4, 0, &y, &h) == UK_UC_NONE && u.part == UK_UC_NONE);
    CHECK(uk_uncover_step(&u, 40, 240, 4, 0, &y, &h) == UK_UC_NONE);
    uk_uncover_start(&u, 0, 4);
    CHECK(uk_uncover_step(&u, 40, 240, 4, 0, &y, &h) == UK_UC_FRAME);
    CHECK(uk_uncover_step(&u, 40, 240, 5, 0, &y, &h) == UK_UC_NONE && u.part == UK_UC_NONE);   /* a screen between the frame's parts */
    uk_uncover_start(&u, 0, 5);
    for (int i = 0; i < 5; i++) { (void)uk_uncover_step(&u, 40, 240, 5, 0, &y, &h); }
    uk_uncover_rows(&u, 100);
    (void)uk_uncover_step(&u, 40, 240, 5, 0, &y, &h);
    CHECK(uk_uncover_step(&u, 40, 240, 5, 1, &y, &h) == UK_UC_NONE && u.part == UK_UC_FRAME && u.rows == 0);   /* UHSDR's menu mid-fill */
    CHECK(uk_uncover_step(&u, 40, 240, 5, 0, &y, &h) == UK_UC_FRAME);   /* then the whole of it again */
    uk_uncover_start(&u, 0, 5);
    for (int i = 0; i < 5; i++) { (void)uk_uncover_step(&u, 0, 240, 5, 0, &y, &h); }
    uk_uncover_rows(&u, 100);
    CHECK(uk_uncover_step(&u, 0, 240, 5, 0, &y, &h) == UK_UC_SPEC_FILL && y == 0 && h == 100);   /* no band size: one fill */
    CHECK(uk_uncover_step(&u, 0, 240, 5, 0, &y, &h) == UK_UC_SPECTRUM);
    uk_uncover_rows(&u, -5);
    CHECK(u.rows == 0);
}

/* sideband-free: each way in, then the mode heard (the Mode row) and the sideband */
static void test_sideband(void)
{
    static const uint8_t m[5] = { UK_MD_FT8, UK_MD_FT4, UK_MD_JS8, UK_MD_WSPR, UK_MD_OLIVIA };
    uint8_t mem[UK_MODES];
    memset(mem, 0, sizeof mem);
    for (int k = 0; k < 5; k++) {
        const uint8_t v = uk_mode_523(m[k], 1, 4);
        CHECK(uk_sb_mode(m[k]) && uk_sb_pick(mem, m[k]) == 0);          /* fresh: USB */
        /* STATE_SET or CAT sets LSB: the demod changes, 523 stays; the Mode row stays on the mode */
        CHECK(uk_mode_of(UK_MD_LSB, v) == m[k] && uk_mode_heard(UK_MD_LSB, v, 0) == m[k]);
        CHECK(uk_mode_of(UK_MD_USB, v) == m[k]);
        /* the MODE key or the Mode row: LSB picked on USB flips, LSB again leaves for plain LSB */
        CHECK(uk_sb_flip(m[k], 0, UK_MD_LSB) == 1 && uk_sb_flip(m[k], 1, UK_MD_USB) == 0);
        CHECK(uk_sb_flip(m[k], 1, UK_MD_LSB) == -1 && uk_sb_flip(m[k], 0, UK_MD_USB) == -1);
        CHECK(uk_sb_flip(m[k], 0, UK_MD_CW) == -1 && uk_sb_flip(m[k], 1, UK_MD_FT8) == -1);
        uk_sb_note(mem, m[k], 1);
        CHECK(uk_sb_pick(mem, m[k]) == 1);                              /* the last pick kept */
        uk_sb_note(mem, m[k], 0);
        CHECK(uk_sb_pick(mem, m[k]) == 0);
        uk_sb_note(mem, m[k], 1);
    }
    CHECK(uk_sb_pick(mem, UK_MD_FT8) == 1 && uk_sb_pick(mem, UK_MD_RTTY) == 0);
    uk_sb_note(mem, UK_MD_LSB, 1);   /* plain SSB is its own mode: nothing kept */
    CHECK(mem[UK_MD_LSB] == 0 && !uk_sb_mode(UK_MD_LSB) && !uk_sb_mode(UK_MD_USB) && uk_sb_mode(UK_MD_RTTY));   /* part 3: RTTY keeps its mode on either side */
    CHECK(uk_sb_flip(UK_MD_LSB, 1, UK_MD_USB) == -1 && uk_sb_flip(UK_MD_RTTY, 0, UK_MD_LSB) == 1);
    CHECK(uk_mode_of(UK_MD_LSB, 0) == UK_MD_LSB && uk_mode_of(UK_MD_CW, 1) == UK_MD_CW);
}

/* bw-cycle part 2: BW opens the width, the knob turns it either way and never tunes, BW, another key
 * or UK_BW_MS with no turn closes it; BW held is still the Spectrum panel */
static void bw_knob_tests(void)
{
    uk_state_t s;
    uk_out_t o;
    const uk_pair_t *bar;
    uk_init(&s, 100000, 2000000000u);
    CHECK(!uk_bw_open(&s) && !uk_turn_taken(&s, 0, 0, 0));
    o = uk_press(&s, UK_BW, 0, 0);
    CHECK(o.act == UK_A_BW_OPEN && uk_bw_open(&s) && uk_turn_taken(&s, 0, 0, 0));
    CHECK(uk_bar(&s, &bar) == 2 && bar[0].what[0] == 'w');   /* knob: width, BW: close */
    o = uk_press(&s, UK_TURN, 0, 1);
    CHECK(o.act == UK_A_BW_STEP && o.arg == 1 && uk_bw_open(&s));
    o = uk_press(&s, UK_TURN, 0, -3);
    CHECK(o.act == UK_A_BW_STEP && o.arg == -3 && uk_bw_open(&s));
    o = uk_press(&s, UK_BW, 0, 0);
    CHECK(o.act == UK_A_BW_CLOSE && !uk_bw_open(&s) && !uk_turn_taken(&s, 0, 0, 0));
    o = uk_press(&s, UK_TURN, 0, 2);
    CHECK(o.act == UK_A_TUNE && o.arg == 2);   /* closed: the knob tunes again */
    uk_press(&s, UK_BW, 0, 0);
    uk_tick(&s, UK_BW_MS - 1);
    CHECK(uk_bw_open(&s));
    uk_press(&s, UK_TURN, 0, 1);              /* a turn starts the time again */
    uk_tick(&s, UK_BW_MS - 1);
    CHECK(uk_bw_open(&s));
    uk_tick(&s, 1);
    CHECK(!uk_bw_open(&s) && !uk_turn_taken(&s, 0, 0, 0));
    uk_press(&s, UK_BW, 0, 0);
    o = uk_press(&s, UK_BW, 1, 0);
    CHECK(o.act == UK_A_PANEL && o.panel == UK_P_SPAN && o.closed == 4 && !uk_bw_open(&s));
    uk_init(&s, 100000, 2000000000u);
    uk_press(&s, UK_BW, 0, 0);
    o = uk_press(&s, UK_ENC, 0, 0);           /* another key closes it and does its own job */
    CHECK(!uk_bw_open(&s) && o.closed == 4 && o.act != UK_A_BW_STEP && o.act != UK_A_BW_CLOSE && o.act != UK_A_NONE);
}

/* sideband-free part 3: RTTY, PSK and the decoders on SSB audio keep their mode on either side; each mode's
 * side lives where UHSDR keeps it (the demod, ts.digi_lsb); a pick is noted and comes back. Round 5: CW has none */
static void test_sideband3(void)
{
    static const struct { uint8_t m; int kind; } t[] = {
        { UK_MD_RTTY, UK_SB_DIGI }, { UK_MD_PSK, UK_SB_DIGI }, { UK_MD_DIGI, UK_SB_DIGI }, { UK_MD_FDV, UK_SB_DIGI },
        { UK_MD_NAVTEX, UK_SB_DMOD }, { UK_MD_DSC, UK_SB_DMOD }, { UK_MD_HELL, UK_SB_DMOD },
        { UK_MD_SSTV, UK_SB_DMOD }, { UK_MD_WEFAX, UK_SB_DMOD }, { UK_MD_FT8, UK_SB_DMOD } };
    uint8_t mem[UK_MODES];
    memset(mem, 0, sizeof mem);
    for (unsigned k = 0; k < sizeof t / sizeof t[0]; k++) {
        const uint8_t m = t[k].m;
        CHECK(uk_sb_kind(m) == t[k].kind && uk_sb_mode(m));
        CHECK(uk_sb_pick(mem, m) == 0);                                   /* nothing picked yet */
        CHECK(uk_sb_flip(m, 0, UK_MD_LSB) == 1 && uk_sb_flip(m, 1, UK_MD_USB) == 0);   /* the other side: flips, keeps the mode */
        CHECK(uk_sb_flip(m, 1, UK_MD_LSB) == -1 && uk_sb_flip(m, 0, UK_MD_USB) == -1); /* the side it has: leaves for SSB */
        uk_sb_note(mem, m, 1);
        CHECK(uk_sb_pick(mem, m) == 1 && mem[m] == 2u);
        uk_sb_note(mem, m, 0);
        CHECK(uk_sb_pick(mem, m) == 0 && mem[m] == 1u);
    }
    /* no side: CW (its own mode, round 5), AM, FM, APRS (FM audio), plain LSB and USB (sb-digi: DIGI has one
     * now, above) */
    static const uint8_t none[] = { UK_MD_CW, UK_MD_AM, UK_MD_FM, UK_MD_APRS, UK_MD_LSB, UK_MD_USB };
    for (unsigned k = 0; k < sizeof none; k++) {
        CHECK(uk_sb_kind(none[k]) == UK_SB_NONE && uk_sb_flip(none[k], 0, UK_MD_LSB) == -1);
        uk_sb_note(mem, none[k], 1);
        CHECK(mem[none[k]] == 0);
    }
    /* sb-digi: plain DIGI's pick, and FreeDV's old one (read once, at the start), are packed with the rest and come back; an empty store: none (USB) */
    {
        uint16_t keep[UK_SB_KEEP_IDS];
        uint8_t back[UK_MODES];
        memset(mem, 0, sizeof mem);
        uk_sb_note(mem, UK_MD_DIGI, 1); uk_sb_note(mem, UK_MD_FDV, 1); uk_sb_note(mem, UK_MD_RTTY, 0);
        uk_sb_keep(keep, mem); memset(back, 0, sizeof back); uk_sb_restore(back, keep);
        CHECK(memcmp(back, mem, sizeof mem) == 0 && uk_sb_pick(back, UK_MD_DIGI) && uk_sb_pick(back, UK_MD_FDV));
        CHECK(!uk_sb_pick(back, UK_MD_RTTY) && back[UK_MD_RTTY] == 1u);
        memset(keep, 0, sizeof keep); uk_sb_restore(back, keep);
        CHECK(back[UK_MD_DIGI] == 0 && back[UK_MD_FDV] == 0 && !uk_sb_pick(back, UK_MD_DIGI) && !uk_sb_pick(back, UK_MD_FDV));
        for (unsigned i = 0; i < UK_SB_KEEP_IDS; i++) keep[i] = 0xaaaau;   /* every pair LSB */
        uk_sb_restore(back, keep);
        CHECK(back[UK_MD_DIGI] == 2u && back[UK_MD_FDV] == 2u);
        CHECK(back[UK_MD_CW] == 0 && back[UK_MD_AM] == 0 && back[UK_MD_FM] == 0 && back[UK_MD_APRS] == 0);
    }
    /* the decoders on LSB stay the decoder heard */
    CHECK(uk_mode_heard(UK_MD_LSB, 0, 1) == UK_MD_NAVTEX && uk_mode_heard(UK_MD_LSB, 0, 4) == UK_MD_HELL);
}

/* mode-rows (the owner's Q111): on a fresh store's mode bits (ui_configuration.c's default) the Modes list shows AM;
 * am-fm-always (the owner, 22 Dec 2026): and on a radio upgraded with AM on Mode saved off (DEMOD_AM_DISABLE set) */
static void test_mode_list_fresh(void)
{
    static char cf[262144];
    static const char key[] = "EEPROM_AM_MODE_DISABLE,&ts.demod_mode_disable,";
    FILE *f = fopen("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c", "rb");
    const size_t n = f ? fread(cf, 1, sizeof cf - 1, f) : 0;
    if (f) fclose(f);
    cf[n] = 0;
    const char *p = strstr(cf, key);
    CHECK(p != NULL);
    if (!p) return;
    for (int up = 0; up < 2; up++) {
        const int d = atoi(p + strlen(key)) | up;   /* up: DEMOD_AM_DISABLE (bit 0) saved by an earlier version */
        uk_state_t s;
        uk_init(&s, 1800000u, 54000000u);
        s.mode_now = UK_MD_USB;
        s.mode_hide = uk_mode_hidden(!(d & 2), !(d & 4));   /* DEMOD_CW_DISABLE, _DIGI_ (uhsdr_board.h) */
        uk_modes_open(&s);
        int am = 0, fm = 0;
        for (unsigned i = 0; i < s.nm; i++) { am |= s.md[i] == UK_MD_AM; fm |= s.md[i] == UK_MD_FM; }
        CHECK(am && fm);
        CHECK(s.nm == UK_MODE_ROWS);
    }
}

/* mode-list-hide: the Modes list leaves out each mode whose "on Mode" row is off, keeps the mode heard,
 * and the knob, a pick and right act on the rows shown (radio-325-326: the list still offered CW and DIGI) */
static void test_mode_list_hide(void)
{
    const uint32_t digi = 1u << UK_MD_DIGI | 1u << UK_MD_RTTY | 1u << UK_MD_PSK;
    CHECK(uk_mode_hidden(1, 1) == 0);
    CHECK(uk_mode_hidden(0, 1) == 1u << UK_MD_CW && uk_mode_hidden(1, 0) == digi);
    CHECK(!((uk_mode_hidden(0, 0) >> UK_MD_AM) & 1u) && !((uk_mode_hidden(0, 0) >> UK_MD_FM) & 1u));   /* am-fm-always */
    for (unsigned c = 0; c < 4; c++) {   /* each combination of the two rows off, from USB */
        const int cw = c & 1, dg = (c >> 1) & 1;
        uk_state_t s;
        uk_init(&s, 1800000u, 54000000u);
        s.mode_now = UK_MD_USB;
        s.mode_hide = uk_mode_hidden(cw, dg);
        const uk_out_t o = uk_press(&s, UK_MODE, 0, 0);
        CHECK(o.act == UK_A_MODE_LIST && s.panel == UK_P_MODES && s.md[s.row] == UK_MD_USB);
        unsigned want = 0, last = 0;
        for (unsigned r = 0; r < UK_MODE_ROWS; r++) {
            const unsigned m = uk_mode_list[r];
            const int hid = (m == UK_MD_CW && !cw) || (((digi >> m) & 1u) && !dg);
            if (hid) continue;
            CHECK(want < s.nm && s.md[want] == m);   /* every mode shown, in the list's order */
            want++;
        }
        CHECK(s.nm == want);
        for (unsigned i = 0; i < s.nm; i++) {
            CHECK(!((s.mode_hide >> s.md[i]) & 1u));
            CHECK(i == 0 || uk_mode_row(s.md[i]) > last);
            last = uk_mode_row(s.md[i]);
        }
        for (int i = 0; i < 40; i++) {   /* the knob never lands on a hidden mode, and stops at the ends */
            uk_press(&s, UK_TURN, 0, 1);
            CHECK(s.row < s.nm && !((s.mode_hide >> s.md[s.row]) & 1u));
        }
        CHECK(s.row == s.nm - 1 && s.md[s.row] == UK_MD_WEFAX);
    }
    /* the review's case: CW and Digital off (AM always shown since am-fm-always); from FM the knob goes to AM down
     * and FT8 two up from there */
    uk_state_t s;
    uk_init(&s, 1800000u, 54000000u);
    s.mode_now = UK_MD_FM;
    s.mode_hide = uk_mode_hidden(0, 0);
    uk_modes_open(&s);
    CHECK(s.nm == UK_MODE_ROWS - 4 && s.md[s.row] == UK_MD_FM);
    uk_out_t o = uk_press(&s, UK_TURN, 0, -1);
    CHECK(o.act == UK_A_LIST_ROW && s.md[s.row] == UK_MD_AM);
    o = uk_press(&s, UK_TURN, 0, 2);
    CHECK(s.md[s.row] == UK_MD_FT8);
    o = uk_press(&s, UK_MENU, 0, 0);
    CHECK(o.act == UK_A_SET_MODE && o.arg == UK_MD_FT8 && o.closed == 1);
    uk_modes_open(&s);
    o = uk_press(&s, UK_TURN, 0, 1);
    o = uk_press(&s, UK_LR, 0, 1);   /* right: the shown row's own panel */
    CHECK(o.act == UK_A_PANEL && o.panel == uk_mode_panel(UK_MD_FT8));
    /* the mode in use hidden: still in the list, shown on its row, and picked again */
    uk_init(&s, 1800000u, 54000000u);
    s.mode_now = UK_MD_CW;
    s.mode_hide = uk_mode_hidden(0, 0);
    uk_modes_open(&s);
    CHECK(s.nm == UK_MODE_ROWS - 3 && s.md[s.row] == UK_MD_CW && s.md[s.row + 1] == UK_MD_AM && s.md[s.row - 1] == UK_MD_USB);
    o = uk_press(&s, UK_TURN, 0, 1);
    CHECK(s.md[s.row] == UK_MD_AM);
    o = uk_press(&s, UK_TURN, 0, -1);
    o = uk_press(&s, UK_ENC, 0, 0);
    CHECK(o.act == UK_A_SET_MODE && o.arg == UK_MD_CW);
    s.mode_now = UK_MD_RTTY;   /* a hidden digital mode in use: it alone of the four */
    uk_modes_open(&s);
    CHECK(s.nm == UK_MODE_ROWS - 3 && s.md[s.row] == UK_MD_RTTY && s.md[s.row - 1] == UK_MD_FM && s.md[s.row + 1] == UK_MD_FT8);
    s.mode_hide = 0;   /* all rows on: the whole list, as before */
    uk_modes_open(&s);
    CHECK(s.nm == UK_MODE_ROWS && s.row == uk_mode_row(UK_MD_RTTY));
    for (unsigned r = 0; r < UK_MODE_ROWS; r++) CHECK(s.md[r] == uk_mode_list[r]);
}

static uint8_t test_top;
uint8_t uk_step_top(void) { return test_top; }   /* steps-30-fix-4: the glue's hook */

/* steps-30-fix-4 (#214 review point 6): the PA panel's step row and Tune power stop at the board's top */
static void test_step_top_rows(void)
{
    uk_state_t s;
    uk_init(&s, 0, 0);
    const uk_panel_t *p = uk_panel(UK_P_PA);
    unsigned tune = 99;
    for (unsigned i = 0; p != NULL && i < p->nrows; i++)
        if (p->row[i].src == UK_SRC_SET && p->row[i].ctl == UK_SET_TUNE_PWR) tune = i;
    CHECK(tune != 99);
    test_top = 25;
    CHECK(uk_row_step(&s, UK_P_PA, 0, 25, 1) == 25 && uk_row_step(&s, UK_P_PA, 0, 28, 0) == 25 && uk_row_step(&s, UK_P_PA, 0, 24, 1) == 25);
    CHECK(uk_row_step(&s, UK_P_PA, tune, 30, 1) == 5 && uk_row_step(&s, UK_P_PA, tune, 2, 0) == 5
          && uk_row_step(&s, UK_P_PA, tune, 5, -1) == 30 && uk_row_step(&s, UK_P_PA, tune, 5, 1) == 6);
    test_top = 30;
    CHECK(uk_row_step(&s, UK_P_PA, 0, 29, 1) == 30 && uk_row_step(&s, UK_P_PA, tune, 30, 1) == 0);
    test_top = 0;
    CHECK(uk_row_step(&s, UK_P_PA, 0, 29, 1) == 30 && uk_row_step(&s, UK_P_PA, tune, 30, 1) == 0);
}
#include <stdbool.h>
#include "alertline.h"
/* chan-draw-2: a trip's text on an open page stays until a key or the next key-up; "TX is on" while keyed */
/* watts-screen: the power row in watts: a turn's value is the glue's next stop, 0 for none, whatever the steps' range is */
static int test_watts, asked_dir;
static int32_t test_next;
int uk_pwr_watts(void) { return test_watts; }
int32_t uk_pwr_next(int dir) { asked_dir = dir; return test_next; }
static void test_watts_row(void)
{
    uk_state_t s;
    uk_init(&s, 0, 0);
    uk_press(&s, UK_PA, 0, 0);
    uk_press(&s, UK_ENC, 0, 0);
    CHECK(s.panel == UK_P_PA && s.edit == 1 && s.row == 0);
    test_watts = 1; test_top = 25;
    s.val[UK_P_PA][0] = 0x1032;                        /* the glue's own number for "5W", no step */
    CHECK(uk_row_step(&s, UK_P_PA, 0, 0x1032, 0) == 0x1032);   /* shown as loaded, not held to the steps' range */
    test_next = 200;
    uk_out_t o = uk_press(&s, UK_TURN, 0, 3);
    CHECK(o.act == UK_A_PANEL_SET && o.arg == 0 && s.val[UK_P_PA][0] == 200 && asked_dir == 3 && s.msg == NULL);
    test_next = 0;
    o = uk_press(&s, UK_TURN, 0, -1);
    CHECK(o.act == UK_A_PANEL_SET && s.val[UK_P_PA][0] == 0 && asked_dir == -1);
    /* the panel's other rows keep their own steps */
    test_next = 77;
    for (unsigned i = 1; i < uk_panel(UK_P_PA)->nrows; i++) {
        const uk_row_t *r = &uk_panel(UK_P_PA)->row[i];
        const int32_t v = uk_row_step(&s, UK_P_PA, i, r->lo, 1);
        CHECK(v >= r->lo && v <= r->hi && v != 77);
    }
    test_watts = 0;                                     /* in steps again: the steps' range */
    CHECK(uk_row_step(&s, UK_P_PA, 0, 24, 3) == 25);
    test_top = 0;
}

static void test_alertline(void)
{
    uk_alert_t a = { 0 };
    CHECK(uk_alert_text(&a, false) == NULL && uk_alert_main(&a, true) == UK_AM_NONE);
    /* layout-11: the lost settings' note, whole in a page's line, each of its two lines whole on the main screen */
    CHECK(strlen(UK_ALERT_LOST_LINE) <= UK_ALERT_MAX && strchr(UK_ALERT_LOST, '\n') - UK_ALERT_LOST <= 32 && strlen(strchr(UK_ALERT_LOST, '\n') + 1) <= 32);
    CHECK(uk_alert_note(&a, "SWR TRIP", false, 1000));
    CHECK(!uk_alert_note(&a, "SWR TRIP", false, 1900));   /* the same again: not drawn again */
    uk_alert_tx(&a, false);
    CHECK(strcmp(uk_alert_text(&a, false), "SWR TRIP") == 0 && strcmp(uk_alert_text(&a, true), "SWR TRIP") == 0);
    uk_alert_key(&a, 1000 + UK_ALERT_SEEN_MS - 1u);       /* the refused press itself, stable a debounce later */
    CHECK(uk_alert_text(&a, false) != NULL);
    uk_alert_key(&a, 1000 + UK_ALERT_SEEN_MS);
    CHECK(uk_alert_text(&a, false) == NULL);
    CHECK(uk_alert_note(&a, "SWR TRIP", false, 5000));    /* refused again: up again */
    uk_alert_tx(&a, true);                                /* the next key-up */
    CHECK(strcmp(uk_alert_text(&a, false), "TX is on") == 0 && uk_alert_text(&a, true) == NULL);
    CHECK(uk_alert_note(&a, "PASS", true, 5100) && strcmp(uk_alert_text(&a, true), "PASS") == 0);
    uk_alert_key(&a, 9000);                               /* the warning is the key-up's, not a key's */
    CHECK(strcmp(uk_alert_text(&a, false), "PASS") == 0);
    CHECK(uk_alert_note(&a, "TX LOCK", false, 9100) && !uk_alert_note(&a, "PASS", true, 9200));
    uk_alert_tx(&a, true);                                /* still the same key-up */
    CHECK(strcmp(uk_alert_text(&a, false), "TX LOCK") == 0);
    uk_alert_tx(&a, false);
    CHECK(strcmp(uk_alert_text(&a, false), "TX LOCK") == 0);
    uk_alert_tx(&a, true);
    CHECK(uk_alert_text(&a, true) == NULL);
    CHECK(uk_alert_note(&a, "PASS", true, 9300));
    uk_alert_tx(&a, false);
    CHECK(uk_alert_text(&a, false) == NULL);
    CHECK(uk_alert_note(&a, "a text longer than the line takes, cut at its end, never past it", false, 0) && strlen(uk_alert_text(&a, false)) == UK_ALERT_MAX);
    uk_alert_key(&a, 0xFFFFFFFFu);                        /* the tick's wrap */
    CHECK(uk_alert_text(&a, false) == NULL);
}
/* chan-draw-3: the main screen holds the same text by the same rule: until a key or the next key-up, not 1 s */
static void test_alert_main(void)
{
    uk_alert_t a = { 0 };
    CHECK(uk_alert_main(&a, true) == UK_AM_NONE && !a.main);
    uk_alert_note(&a, "SWR TRIP", false, 1000);
    CHECK(uk_alert_main(&a, true) == UK_AM_DRAW && a.main);
    int drawn = 0;
    for (uint32_t t = 1010; t < 61000; t += 10) {         /* a minute: up, and not drawn again */
        uk_alert_note(&a, "SWR TRIP", false, t);
        uk_alert_tx(&a, false);
        drawn += uk_alert_main(&a, true) != UK_AM_NONE;
    }
    CHECK(drawn == 0 && a.main && uk_alert_text(&a, true) != NULL);
    uk_alert_wiped(&a);                                   /* a mode change starts the spectrum: again, once */
    CHECK(uk_alert_main(&a, true) == UK_AM_DRAW && uk_alert_main(&a, true) == UK_AM_NONE);
    CHECK(uk_alert_note(&a, "HIGH_TEMP", false, 61000) && uk_alert_main(&a, true) == UK_AM_DRAW);   /* another trip */
    CHECK(uk_alert_main(&a, false) == UK_AM_GONE && !a.main && uk_alert_main(&a, false) == UK_AM_NONE);   /* a page opens: in its line */
    CHECK(strcmp(uk_alert_text(&a, false), "HIGH_TEMP") == 0);
    CHECK(uk_alert_main(&a, true) == UK_AM_DRAW);         /* it closed by itself: back here */
    uk_alert_key(&a, 61000 + UK_ALERT_SEEN_MS);
    CHECK(uk_alert_main(&a, true) == UK_AM_GONE && uk_alert_main(&a, true) == UK_AM_NONE && !a.main);
    uk_alert_note(&a, "TX LOCK", false, 70000);
    CHECK(uk_alert_main(&a, true) == UK_AM_DRAW);
    uk_alert_tx(&a, true);                                /* the next key-up; the main screen has its own TX mark */
    CHECK(uk_alert_main(&a, true) == UK_AM_GONE);
    uk_alert_note(&a, "PASS", true, 70100);
    CHECK(uk_alert_main(&a, true) == UK_AM_DRAW);
    uk_alert_tx(&a, false);                               /* the keyed warning ends with the key-up */
    CHECK(uk_alert_main(&a, true) == UK_AM_GONE);
}

int main(void)
{
    test_alertline();
    test_alert_main();
    test_step_default();
    test_watts_row();
    test_step_top_rows();
    bw_knob_tests();
    test_turn_taken();
    test_band_file();
    test_dead_keys();
    test_carrier();
    test_dot_hold_no_tx();
    test_mode_key();
    test_dsp_key();
    test_power_key();
    test_map();
    test_sideband();
    test_sideband3();
    test_codes();
    test_bands();
    test_band_mode();
    test_entry();
    test_step_bar_sleep();
    test_route();
    test_every_key();
    test_panels();
    test_dsp_nr_row();
    test_uncover_staged();
    test_uncover_parts();
    test_keydir();
    test_holds();
    test_keys_ind();
    test_mode_list_hide();
    test_mode_list_fresh();
    {   /* fix-364c (review-364-2, medium 2): the key line drawn again when an open panel's note comes, changes or ends */
        static uk_state_t s;
        uk_init(&s, 100000u, 1300000000u);
        char last[48] = "", t[48] = "Low power: no SWR, no auto tune";
        CHECK(!uk_note_new(&s, last, sizeof last));
        s.msg = t;
        CHECK(!uk_note_new(&s, last, sizeof last));   /* no panel: the alert line has it */
        s.panel = UK_P_PA;
        CHECK(uk_note_new(&s, last, sizeof last) && !uk_note_new(&s, last, sizeof last));
        strcpy(t, "Tuner's lowest; see Low power");   /* the same buffer, another text */
        CHECK(uk_note_new(&s, last, sizeof last) && !uk_note_new(&s, last, sizeof last));
        s.bar_always = 1;                             /* key labels always on: the note's end draws the hints again */
        s.bar_ms = UK_BAR_MS;
        uk_tick(&s, UK_BAR_MS - 1u);
        CHECK(s.msg == t && !uk_note_new(&s, last, sizeof last));
        uk_tick(&s, 1u);
        CHECK(s.msg == NULL && uk_bar_on(&s) && uk_note_new(&s, last, sizeof last) && !uk_note_new(&s, last, sizeof last));
    }
    printf("uikeys: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
