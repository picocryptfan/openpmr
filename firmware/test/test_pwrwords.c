/* SPDX-License-Identifier: GPL-3.0-or-later
 * watts-screen: the power's words, state by state, the same on the main screen, the PA key's Power panel, in the channel
 * editor and in Settings, and the POWER key's stops and lines. The functions are the glues' own text, cut out by the
 * Makefile (WORDS_FN); what the power table gives is made up here (test_pwrfloor_glue has the real sums). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "uikeys.h"
#include "settings.h"
#include "mainview.h"
#include "chanui.h"
#include "cat_proto.h"
#include "wattset.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL pwrwords:%d %s\n", __LINE__, #c); } } while (0)

#define PMR171_POWER_STEPS 30u
#define PA_LEVEL_TUNE_KEEP_CURRENT 30
#define TX_AUDIO_DIG 3
#define TX_AUDIO_DIGIQ 4
enum { DEMOD_CW, DEMOD_FM };
static struct { int tx_audio_source; uint8_t dmod_mode; } ts;

/* the state: what the store, the table and the tuner say */
static uint16_t pmr171_pwr_w;
static uint8_t pmr171_pwr_by;
static struct { int by_watts; const char *no; wattset_show_t show; uint16_t dw, asked; uint8_t unm, bad, step; const char *low; } now;
static uint32_t RadioManagement_GetTXDialFrequency(void) { return 14200000u; }
static uint8_t RadioManagement_PowerStepShown(void) { return now.step; }
static uint8_t RadioManagement_PowerStep(void) { return now.step; }
static uint8_t RadioManagement_PowerStepSet(void) { return now.step; }
static uint8_t RadioManagement_PowerStepUse(uint8_t s) { return s; }
static uint8_t RadioManagement_PowerStepStock(void) { return 25; }
static bool RadioManagement_PowerIsHigh(void) { return false; }
static const char *Pmr171EepromCal_PwrText(char *t, size_t n) { return now.show == WATTSET_SHOW_STEP ? NULL : wattset_text(now.show, now.dw, now.asked, t, (unsigned)n); }
static const char *Pmr171EepromCal_NoWatts(uint32_t hz) { (void)hz; return now.no; }
static int Pmr171EepromCal_PwrWBad(uint32_t hz) { (void)hz; return now.bad; }
static uint8_t Pmr171EepromCal_PwrUnmeasuredStep(void) { return now.unm; }
static uint8_t Pmr171EepromCal_WindowStep(uint8_t step) { return step; }
static const char *held;           /* full-power: why a protection holds the power now, NULL none */
static uint8_t held_step;          /* and the step it leaves, 0 none */
static uint8_t Pmr171EepromCal_HeldStep(uint8_t step) { return held_step != 0u && held_step < step ? held_step : step; }
static const char *Pmr171EepromCal_HeldWord(char *out, size_t n) { if (held == NULL) return NULL; snprintf(out, n, "%s", held); return out; }
static uint16_t Pmr171EepromCal_StepWatts(uint32_t hz, pwrtab_kind_t k, uint8_t step) { (void)hz; (void)k; return now.no == NULL ? (uint16_t)(step * 5u) : 0u; }
static const char *Pmr171EepromCal_ChanText(uint32_t hz, pwrtab_kind_t k, int chip, uint8_t w, uint8_t s, char *t, size_t n)
{
    (void)k; (void)s;
    if (now.no == NULL && w != 0u && wattset_fm10_refused(chip, hz, wattset_chan_dw(w))) return wattset_text(WATTSET_SHOW_NOTX, wattset_chan_dw(w), 0, t, (unsigned)n);
    return now.no != NULL || w == 0u ? NULL : wattset_text(WATTSET_SHOW_SET, wattset_chan_dw(w), 0, t, (unsigned)n);
}
static int Pmr171TxCarrier_NarrowFmByChip(uint32_t hz) { return hz >= 28000000u; }   /* the mic; test_txc_glue has the real one */
static uint16_t KeyedDw;
static uint16_t Pmr171EepromCal_KeyedDw(uint32_t hz, uint8_t *most) { (void)hz; *most = 0; return KeyedDw; }
static uint16_t next_dn, next_up, set_dw;
static int next_dir;
static const char *set_no;
static uint16_t Pmr171EepromCal_PwrNext(int dir) { next_dir = dir; return dir < 0 ? next_dn : next_up; }
static const char *Pmr171EepromCal_SetPwrW(uint16_t dw, char *b, size_t n) { (void)b; (void)n; set_dw = dw; if (set_no == NULL) KeyedDw = dw; return set_no; }
static const char *Pmr171Tuner_PowerNote(void) { return now.low; }
static const char *noted;
static int notes;
static void Pmr171UiKeys_Note(const char *t) { noted = t; if (t != NULL) notes++; }
int uk_pwr_watts(void) { return now.by_watts; }
static int vu_figure, vu_under;     /* vu-watts: V/UHF runs on a figure in watts, under the band's least */
static uint16_t Pmr171EepromCal_PwrSetDw(uint32_t hz) { (void)hz; return pmr171_pwr_w; }
static int Pmr171EepromCal_PwrWOn(uint32_t hz) { (void)hz; return vu_figure; }
static int Pmr171EepromCal_VuRaised(uint32_t hz) { (void)hz; return vu_under; }
static float vu_w;                 /* vu-join: 2 m and 70 cm: the watts the step gives, 0 elsewhere */
static int vu_raised;
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return 446000000u; }
static float Pmr171TxCarrier_VuW(uint32_t hz, uint8_t step, int *raised) { (void)step; *raised = vu_raised; return hz == 446000000u ? vu_w : 0.0f; }

const char *Pmr171UiKeys_PwrText(char *t, size_t n);
void Pmr171UiKeys_PowerNote(void);
int Pmr171UiKeys_PowerKey(void);
#include WORDS_FN

/* the main screen's power item, the glue's own lines */
static char strip[48], line[96];            /* the power; every item from the AGC word on that has room, "|" between */
static struct { uint16_t at; } it;
static uint16_t strip_end, colour_last;    /* the last item's colour */
static const char *agc_word, *nr_word;
static uint16_t Pmr171Font_Width(const char *s, uint8_t f) { (void)f; return (uint16_t)(8u * strlen(s)); }   /* the strip's 8 px a letter */
#define MV_F_TOPS 0
static void strip_add(void *i, const char *text, uint16_t colour)       /* the glue's rule: 7 px after each, dropped past the end */
{
    (void)i;
    const uint16_t w = Pmr171Font_Width(text, 0);
    if (text[0] == 0 || it.at + w > strip_end) return;
    it.at = (uint16_t)(it.at + w + 7u);
    colour_last = colour;
    snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s", line[0] ? "|" : "", text);
}
enum { C_amb = 1, C_dim, C_fg, C_red };
#define C(x) C_##x
#define mv_fmt_pa(h, w, o) mv_fmt_pstep(h, 0, 0, o)
static struct { int power_level, power; } tsp;
#define ts tsp
#define PA_LEVEL_FULL 0
static const char *main_words(void)
{
    static struct { uint8_t mode; } agc_wdsp_conf;
    const char *agc[6] = { agc_word };
    const bool nr = nr_word != NULL, nb = false;
    line[0] = 0;
#include STRIP_FN
    snprintf(strip, sizeof strip, "%s", pwt);
    return strip;
}
/* the line from x on, with that much room */
static const char *top_line(uint16_t room, const char *a, const char *n)
{
    it.at = 0; strip_end = room; agc_word = a; nr_word = n;
    (void)main_words();
    return line;
}
#undef ts

static const char *panel(const char **label)
{
    static char t[36];
    *label = pwr_text(&uk_panel(UK_P_PA)->row[0], now.step, t, sizeof t - 2);
    return t;
}
static const char *row(unsigned r, int32_t v) { static char t[46]; st_row_text(r, v, t, sizeof t); return t; }

/* ten-window: the main screen draws its power again when the dial, still in the band, goes over an edge of the window guard's
 * row, either way, once; and not while it is hidden (the glue's own Pmr171MainView_TunerIcon) */
static bool hidden, pwr_read = true, pwr_win, arm_drawn;
static int tun_drawn, dial_in = 1, dial_win, drawn;
static int Pmr171EepromCal_PwrRead(void) { return dial_in; }
static int Pmr171EepromCal_WindowOn(void) { return dial_win; }
static int Pmr171Tuner_Icon(void) { return 0; }
static bool Pmr171Tuner_AutoArmed(void) { return false; }
static void strip_right_now(void) { }
static uint8_t pwr_step;
static struct { bool tune; } ts_tune;
static void Pmr171MainView_Refresh(void) { drawn++; pwr_read = dial_in != 0; pwr_win = dial_win != 0; pwr_step = RadioManagement_PowerStep(); }
#define ts ts_tune
#include ICON_FN
/* tune-wire: a tune moves its step while keyed: drawn again at each new one, once; not with no tune, nor hidden */
static void a_tunes_step(void)
{
    static const struct { uint8_t step; bool tune, hid; int more; } t[] = {
        { 5, true, false, 1 }, { 5, true, false, 0 }, { 11, true, false, 1 }, { 4, true, true, 0 }, { 4, true, false, 1 }, { 20, false, false, 0 } };
    hidden = false; pwr_step = 20;
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        const int was = drawn;
        now.step = t[i].step; ts.tune = t[i].tune; hidden = t[i].hid;
        Pmr171MainView_TunerIcon();
        CHECK(drawn - was == t[i].more);
    }
    hidden = ts.tune = false;
}
#undef ts
static void over_an_edge(void)
{
    static const struct { int in, win; bool hid; int more; } t[] = {
        { 1, 0, false, 0 }, { 1, 1, false, 1 }, { 1, 1, false, 0 }, { 1, 0, false, 1 }, { 0, 0, false, 1 }, { 1, 1, true, 0 }, { 1, 1, false, 1 } };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
        const int was = drawn;
        dial_in = t[i].in; dial_win = t[i].win; hidden = t[i].hid;
        Pmr171MainView_TunerIcon();
        CHECK(drawn - was == t[i].more);
    }
}

int main(void)
{
    over_an_edge();
    a_tunes_step();
    static const struct { const char *what; uint16_t w; uint8_t by; int by_w; const char *no; wattset_show_t show; uint16_t dw, asked;
                          uint8_t unm, bad, step; const char *main, *label, *panel, *set; } want[] = {
        { "watts set", 50, 0, 1, NULL, WATTSET_SHOW_SET, 50, 0, 0, 0, 14, "PA 5W", "Power", "5W", "5W" },
        { "half watts", 15, 0, 1, NULL, WATTSET_SHOW_SET, 15, 0, 0, 0, 9, "PA 1.5W", "Power", "1.5W", "1.5W" },
        { "more than the band gives", 200, 0, 1, NULL, WATTSET_SHOW_MOST, 150, 0, 0, 0, 25, "PA 15W MAX", "Power", "15W MAX", "15W MAX (20)" },
        { "held by a protection", 100, 0, 1, NULL, WATTSET_SHOW_SET, 50, 100, 0, 0, 18, "PA 5W (10)", "Power", "5W (10)", "5W (10)" },
        { "a saved step", 0, 0, 1, NULL, WATTSET_SHOW_ABOUT, 31, 0, 0, 0, 12, "PA ~3W", "Power", "~3W", "steps, ~3W" },
        { "refused here", 50, 0, 1, NULL, WATTSET_SHOW_STEP, 0, 0, 0, 2, 14, "PA 5W, no TX", "Power", "5W, no TX", "5W, no TX" },
        { "a step, no table", 0, 0, 0, "not measured", WATTSET_SHOW_STEP, 0, 0, 0, 0, 5, "PA L 5", "Power", "step 5, not measured", "" },
        { "watts set, no table", 50, 0, 0, "not measured", WATTSET_SHOW_STEP, 0, 0, 14, 0, 14, "STEP 14, NOT MEASURED", "Power", "step 14, not measured", "5W" },
        { "watts set, the user's table blank there", 50, 0, 1, NULL, WATTSET_SHOW_STEP, 0, 0, 14, 0, 14, "STEP 14, NOT MEASURED", "Power", "step 14, not measured", "5W" },
        { "calibration not read", 0, 0, 0, "calibration not read", WATTSET_SHOW_STEP, 0, 0, 0, 0, 5, "PA L 5", "Power", "step 5, calibration not read", "" },
        { "watts, not in a measured band", 50, 0, 1, NULL, WATTSET_SHOW_SET_NEAR, 50, 0, 0, 0, 14, "PA about 5W", "Power", "about 5W", "about 5W" },
        { "the band's most, not in one", 200, 0, 1, NULL, WATTSET_SHOW_MOST_NEAR, 150, 0, 0, 0, 25, "PA about 15W MAX", "Power", "about 15W MAX", "about 15W MAX (20)" },
        { "held, not in one", 100, 0, 1, NULL, WATTSET_SHOW_SET_NEAR, 15, 100, 0, 0, 18, "PA about 1.5W (10)", "Power", "about 1.5W (10)", "about 1.5W (10)" },
        { "Power set by: Steps", 0, 1, 0, NULL, WATTSET_SHOW_STEP, 0, 0, 0, 0, 5, "PA L 5", "Power step", "5", "" },
        { "Steps, watts set before", 50, 1, 0, NULL, WATTSET_SHOW_SET, 50, 0, 0, 0, 14, "PA 5W", "Power", "5W", "5W" },
    };
    strip_end = 999; agc_word = "AGC-S";
    for (unsigned i = 0; i < sizeof want / sizeof want[0]; i++) {
        it.at = 0;
        pmr171_pwr_w = want[i].w; pmr171_pwr_by = want[i].by;
        now.by_watts = want[i].by_w; now.no = want[i].no; now.show = want[i].show; now.dw = want[i].dw; now.asked = want[i].asked;
        now.unm = want[i].unm; now.bad = want[i].bad; now.step = want[i].step;
        const char *l, *p = panel(&l), *m = main_words(), *s = row(ST_R_PWR_W, pmr171_pwr_w);
        const int ok = !strcmp(m, want[i].main) && !strcmp(l, want[i].label) && !strcmp(p, want[i].panel) && !strcmp(s, want[i].set);
        CHECK(ok);
        if (!ok) printf("  %s: main \"%s\", panel \"%s\" \"%s\", Settings \"%s\"\n", want[i].what, m, l, p, s);
        if (want[i].w != 0u)                                        /* another figure being turned to: just it */
            CHECK(strcmp(row(ST_R_PWR_W, 65), "6.5W") == 0);
    }

    /* watts-about: the main screen's top line. All of it fits, or the AGC word gives its place to the power; it stays when
     * the power has no room without it either; "about" is "~" before that */
    memset(&now, 0, sizeof now);
    pmr171_pwr_w = 50; pmr171_pwr_by = 0; now.by_watts = 1; now.show = WATTSET_SHOW_SET; now.dw = 50;
    CHECK(strcmp(top_line(87, "AGC-S", NULL), "AGC-S|PA 5W") == 0);
    CHECK(strcmp(top_line(86, "AGC-S", NULL), "PA 5W") == 0 && strcmp(top_line(40, "AGC-S", NULL), "PA 5W") == 0);
    CHECK(strcmp(top_line(39, "AGC-S", NULL), "") == 0 && strcmp(top_line(39, "AGC", NULL), "AGC") == 0);
    CHECK(strcmp(top_line(110, "AGC-S", "NR"), "AGC-S|NR|PA 5W") == 0 && strcmp(top_line(109, "AGC-S", "NR"), "NR|PA 5W") == 0);
    CHECK(strcmp(top_line(62, "AGC-S", "NR"), "AGC-S|NR") != 0 && strcmp(top_line(62, "AGC-S", "NR"), "AGC-S") == 0);
    now.show = WATTSET_SHOW_SET_NEAR;
    CHECK(strcmp(top_line(135, "AGC-S", NULL), "AGC-S|PA about 5W") == 0 && strcmp(top_line(88, "AGC-S", NULL), "PA about 5W") == 0);
    CHECK(strcmp(top_line(87, "AGC-S", NULL), "PA ~5W") == 0 && strcmp(top_line(95, "AGC-S", NULL), "PA about 5W") == 0);
    /* full-power: a hold says why, in amber; with no room for the words the power stays, and the colour says it alone */
    now.show = WATTSET_SHOW_SET; now.asked = 200; now.dw = 90; pmr171_pwr_w = 200; held = "hot 52C";
    CHECK(strcmp(top_line(191, "AGC-S", NULL), "AGC-S|PA 9W (20) hot 52C") == 0 && colour_last == C_amb);
    CHECK(strcmp(top_line(190, "AGC-S", NULL), "PA 9W (20) hot 52C") == 0 && colour_last == C_amb);
    CHECK(strcmp(top_line(144, "AGC-S", NULL), "PA 9W (20) hot 52C") == 0);
    CHECK(strcmp(top_line(143, "AGC-S", NULL), "AGC-S|PA 9W (20)") == 0 && colour_last == C_amb);
    held = NULL;
    CHECK(strcmp(top_line(191, "AGC-S", NULL), "AGC-S|PA 9W (20)") == 0 && colour_last != C_amb);
    now.asked = 0; now.dw = 50;
    now.show = WATTSET_SHOW_STEP; now.no = "not measured"; pmr171_pwr_w = 0; now.step = 5;      /* a step's words too */
    CHECK(strcmp(top_line(60, "AGC-S", NULL), "PA L 5") == 0);
    held = "hot"; held_step = 3;                                   /* and a step's hold: the step left, and why */
    CHECK(strcmp(top_line(999, "AGC-S", NULL), "AGC-S|PA L 3 (5) hot") == 0 && colour_last == C_amb);
    held = NULL; held_step = 0;
    {   /* vu-join: 2 m and 70 cm: the step and the watts that go out, MIN where the step asks for less than is keyed there */
        const char *lb;
        now.by_watts = 0;
        for (pmr171_pwr_by = 0; pmr171_pwr_by < 2u; pmr171_pwr_by++) {
            vu_w = 3.0f, vu_raised = 1; CHECK(strcmp(panel(&lb), "step 5, ~3W MIN") == 0 && strcmp(lb, "Power") == 0);
            vu_w = 3.95f; CHECK(strcmp(panel(&lb), "step 5, ~4W MIN") == 0);
            vu_w = 4.6f, vu_raised = 0; CHECK(strcmp(panel(&lb), "step 5, ~5W") == 0);
        }
        /* vu-watts: a figure set there: its own words, not the step's, "Power set by" either way */
        vu_figure = 1, now.show = WATTSET_SHOW_SET_NEAR, now.dw = 30u;
        for (pmr171_pwr_by = 0; pmr171_pwr_by < 2u; pmr171_pwr_by++) {
            vu_under = 0; CHECK(strcmp(panel(&lb), "about 3W") == 0 && strcmp(lb, "Power") == 0);
            vu_under = 1; CHECK(strcmp(panel(&lb), "about 3W MIN") == 0);
        }
        now.show = WATTSET_SHOW_RANGE, now.dw = 50u, now.asked = 30u, vu_under = 0, pmr171_pwr_by = 0;     /* vu-watts-2 */
        CHECK(strcmp(panel(&lb), "3 to 5W") == 0);
        now.asked = 0;
        vu_figure = vu_under = 0, now.show = WATTSET_SHOW_STEP;
        pmr171_pwr_by = 0, vu_w = 0.0f; CHECK(strcmp(panel(&lb), "step 5, not measured") == 0);
    }
    strip_end = 999; it.at = 0;

    /* Tune power: about what its step gives, the step and why where there is none, the number alone in steps */
    memset(&now, 0, sizeof now);
    pmr171_pwr_by = 0;
    CHECK(strcmp(row(ST_R_TUNE_PWR, 30 - 6), "~3W") == 0);
    now.no = "not measured";
    CHECK(strcmp(row(ST_R_TUNE_PWR, 30 - 6), "step 6, not measured") == 0);
    CHECK(row(ST_R_TUNE_PWR, 30)[0] == 0);                          /* as TX power: the row's own words */
    pmr171_pwr_by = 1;
    CHECK(row(ST_R_TUNE_PWR, 30 - 6)[0] == 0);
    CHECK(strcmp(row(ST_R_PT_WATTS, 123), "12.3 W") == 0);         /* the table's own point keeps its tenth */

    /* a channel's: refused on 10 m FM under 15 W, and why it is in steps */
    char c[24];
    pmr171_pwr_by = 0; now.no = NULL;
    const uint8_t w5 = wattset_chan_byte(50), w15 = wattset_chan_byte(150);
    CHECK(chanui_watts_text(29600000u, CAT_M_NFM, w5, 0, c, sizeof c) == c && strcmp(c, "5W, no TX") == 0);
    CHECK(chanui_watts_text(29600000u, CAT_M_NFM, w15, 0, c, sizeof c) == c && strcmp(c, "15W") == 0);
    CHECK(chanui_watts_text(29600000u, CAT_M_WFM, w5, 0, c, sizeof c) == c && strcmp(c, "5W") == 0);      /* wide FM goes by the IF path */
    CHECK(chanui_watts_text(29600000u, CAT_M_USB, w5, 0, c, sizeof c) == c && strcmp(c, "5W") == 0);
    CHECK(chanui_watts_text(14200000u, CAT_M_NFM, w5, 0, c, sizeof c) == c && strcmp(c, "5W") == 0);
    CHECK(chanui_watts_text(29600000u, CAT_M_NFM, 0, 5, c, sizeof c) == NULL && chanui_watts_why(29600000u) == NULL);
    now.no = "not measured";
    CHECK(chanui_watts_text(29600000u, CAT_M_NFM, w5, 0, c, sizeof c) == NULL);   /* keyed at its step there */
    CHECK(chanui_watts_why(145500000u) != NULL && strcmp(chanui_watts_why(145500000u), "not measured") == 0);
    pmr171_pwr_by = 1;
    CHECK(chanui_watts_why(145500000u) == NULL);

    /* the POWER key: a stop down, from the lowest to the most, a refusal or the low line said, nothing in steps */
    now.by_watts = 0; set_dw = 0;
    CHECK(Pmr171UiKeys_PowerKey() == 0 && set_dw == 0);
    now.by_watts = 1; next_dn = 40; next_up = 200; KeyedDw = 50; now.low = "Under 5.0 W: no auto tune";
    CHECK(Pmr171UiKeys_PowerKey() == 1 && set_dw == 40 && next_dir == -1 && noted == now.low && notes == 1);
    Pmr171UiKeys_PowerNote();
    CHECK(notes == 1);                                              /* the same power: not said again */
    next_dn = 0;
    now.low = NULL;
    CHECK(Pmr171UiKeys_PowerKey() == 1 && set_dw == 200 && next_dir == 99 && notes == 1);
    set_no = "Unkey first"; next_dn = 150;
    CHECK(Pmr171UiKeys_PowerKey() == 1 && noted == set_no && notes == 2);

    printf("test_pwrwords: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
