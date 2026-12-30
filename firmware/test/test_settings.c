/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/settings: the Settings table's keys, ranges, steps and choices; each label
 * in 180 px of P171_FONT_16 and each help in 3 lines of 308 px of P171_FONT_14 (with the fork's
 * fonts); the TX flag on TX lock, TX range, Region and the SWR trip, and their defaults and meaning
 * unchanged (with the fork, read from the store's descriptor). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
#include "txpolicy.h"
#include "txprotect.h"   /* txpr_tot_s */
#include "uimodes.h"
#include "uikeys.h"   /* uk_mode_name: the Mode row (usb-control) */
#include "opctl.h"    /* OPCTL_USB_DEFAULT */
#ifdef ST_FORK
#include "pmr171_font_tables.h"
#endif

static int failed, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void test_table(void)
{
    unsigned in_groups = 0;
    for (unsigned g = 0; g < ST_GROUPS; g++) {
        uint16_t idx[ST_ROWS];
        const unsigned n = st_rows(g, ST_M_PMR171, idx, ST_ROWS);
        in_groups += n;
        CHECK(st_groups[g].name[0] && st_groups[g].desc[0], "group %u named and described", g);
        for (unsigned i = 1; i < n; i++)
            CHECK(idx[i] > idx[i - 1], "group %u in table order", g);
    }
    unsigned hidden = 0;   /* decoders-mode: 523 and 540 on no page, their store ids kept; decoders-own: 410 and the 3 Goertzel row; fix-130-2: 173, CW offset; mode-rows: SAM on Mode; fm-recall: FM on Mode; am-fm-always: AM on Mode; freqcal-hide: 75 */
    for (unsigned r = 0; r < ST_ROWS; r++) hidden += st_table[r].models == ST_M_NONE;
    CHECK(hidden == 11u && in_groups == ST_ROWS - hidden, "every row but the eleven kept ids in a group on the PMR-171: %u", in_groups);
    for (unsigned r = 0; r < ST_ROWS; r++) {
        const st_entry_t *e = &st_table[r];
        CHECK(e->label && e->unit && e->zero && e->help && strlen(e->label) < ST_LABEL_W && strlen(e->unit) < ST_UNIT_W
              && strlen(e->zero) < ST_ZERO_W && strlen(e->help) < ST_HELP_W, "row %u: text set and within its limits", r);   /* st-pack */
        for (unsigned i = 0; e->opt && e->opt[i] && e->opt[i][0]; i++)
            CHECK(strlen(e->opt[i]) < ST_OPT_W, "row %u choice %u under %u bytes", r, i, ST_OPT_W);
        for (int32_t v = e->lo; e->helps && v <= e->hi; v++)
            CHECK(e->helps[v - e->lo] && strlen(e->helps[v - e->lo]) < ST_HELP_W, "row %u choice %ld help under %u bytes", r, (long)v, ST_HELP_W);
        CHECK(e->label[0], "row %u label", r);
        CHECK(st_find(e->key) == (int)r, "row %u: key %u its own", r, e->key);
        CHECK((e->key < 879u && e->key != 876u) || e->key == 988u || e->key == 989u || e->key == 997u /* js8-keypad: JS8 INFO text */ || e->key == 1012u /* spur-guard */ || e->key == 1013u /* tune-outside */ || e->key == 1014u /* watts-power */ || e->key == 1015u /* watts-screen */ ||   /* acall: 675-813; usb-control: 817; small-fixes: 874-875; meter-fit-2: 988 the meter scale (876 not read); tuner-stock-search: 877; pa-temp-limit: 878; pwr-watts: 989 */ (e->key > ST_KEY_NONE && e->key < ST_KEY_NONE + 0x100u), "row %u: a store id or 0x1000 + n", r);
        CHECK(e->group < ST_GROUPS && (r == 0 || e->group >= st_table[r - 1].group), "row %u group in order", r);
        CHECK(e->key != ST_KEY_NONE + 50u || !strcmp(e->label, "Reset store"), "row %u: 0x1000 + 50 is store-v3's Reset store (PR #6)", r);
        CHECK((e->key != ST_KEY_NONE + 58u || !strcmp(e->label, "Volume")) && (e->key != ST_KEY_NONE + 59u || !strcmp(e->label, "RF gain")),
              "row %u: 0x1000 + 58 and 59 are ctl-rx's Volume and RF gain (PR #78)", r);   /* fix-66-9 */
        CHECK((e->models & ST_M_ALL) == ST_M_ALL || (e->models == ST_M_NONE && (e->key == 523u || e->key == 540u || e->key == 410u || e->key == ST_KEY_NONE + 37u || e->key == 173u || e->key == ST_KEY_NONE + 47u || e->key == ST_KEY_NONE + 46u || e->key == 152u || e->key == 75u || e->key == 178u || e->key == 379u)), "row %u on every model", r);   /* am-fm-always: 152 AM on Mode */
        CHECK(e->step >= 1 && e->mul >= 1, "row %u step and multiplier", r);
        CHECK(e->kind <= ST_INFO, "row %u kind", r);
        if (e->kind == ST_ACTION || e->kind == ST_INFO)   /* settings-move-8: an info row shows its one choice */
            CHECK((e->lo == 0 && e->hi == 0 && (st_choices(r) == 1 || (e->kind == ST_INFO && e->opt == NULL && (r == ST_R_TUNER_STATE || r >= ST_R_INFO_FW))))
                  || (r == ST_R_CALIB && e->hi == 1 && st_choices(r) == 2), "action or info row %u: one choice", r);   /* settings-g89: the tuner state's text from the glue */
        else
            CHECK(e->lo < e->hi, "row %u: lo below hi", r);
        if (e->kind == ST_NUM)
            CHECK(e->opt == NULL && e->helps == NULL, "number row %u: no choices", r);
        if (e->kind == ST_LIST || e->kind == ST_ONOFF) {
            CHECK(e->opt != NULL && st_choices(r) == (unsigned)(e->hi - e->lo + 1), "row %u: choices match the range", r);
            for (int32_t a = e->lo; a <= e->hi && e->opt; a++)
                for (int32_t b = e->lo; b < a; b++)
                    CHECK(strcmp(e->opt[a - e->lo], e->opt[b - e->lo]) != 0, "row %u choices %d %d differ", r, (int)a, (int)b);
        }
        if (e->kind == ST_ONOFF)
            CHECK(e->lo == 0 && e->hi == 1 && !strcmp(e->opt[0], "off") && !strcmp(e->opt[1], "on"), "on/off row %u", r);
        for (int32_t v = e->lo; v <= e->hi; v++) {
            char t[48];
            st_text(r, v, t, sizeof t);
            CHECK(t[0] && st_help(r, v)[0], "row %u value %d: text and help", r, (int)v);
            for (int dir = -1; dir <= 1; dir += 2) {
                const int32_t n = st_step(r, v, dir);
                CHECK(n >= e->lo && n <= e->hi, "row %u step from %d", r, (int)v);
                if (r == ST_R_MODE && v + dir == ST_MODE_GONE)
                    CHECK(n == v + 2 * dir, "the Mode row goes past 9 from %d: %d", (int)v, (int)n);   /* freedv-out */
                else if (e->opt)
                    CHECK(n == (dir > 0 ? (v == e->hi ? e->lo : v + 1) : (v == e->lo ? e->hi : v - 1)), "row %u wraps", r);
            }
        }
        CHECK(st_clamp(r, e->hi + 5) == e->hi && st_clamp(r, e->lo - 5) == e->lo, "row %u clamp", r);
    }
    CHECK(st_find(0xFFFFu) < 0, "no such key");
}

/* preamp-row: A and B beside RF gain, a row for the link and the app with no store id of its own */
static void test_preamp(void)
{
    char t[48];
    const int r = st_find(ST_KEY_NONE + 62);
    CHECK(r > 0 && strcmp(st_table[r].label, "Preamp") == 0, "0x1000 + 62 is Preamp");
    if (r <= 0)
        return;
    CHECK(st_table[r - 1].key == ST_KEY_NONE + 59 && st_table[r].group == st_table[r - 1].group, "beside RF gain");
    CHECK(st_table[r].kind == ST_LIST && st_choices((unsigned)r) == 2 && st_table[r].flags == 0, "a list of two, not a TX row");
    st_text((unsigned)r, 0, t, sizeof t);
    CHECK(!strcmp(t, "A"), "0 is A: %s", t);
    st_text((unsigned)r, 1, t, sizeof t);
    CHECK(!strcmp(t, "B"), "1 is B: %s", t);
}

/* app-noise: the DSP panel's NB, state and notch frequency, rows for the link and the app */
static void test_dsp_rows(void)
{
    char t[48];
    const st_entry_t *nb = &st_table[ST_R_NB_ON], *m = &st_table[ST_R_DSP_MODE], *f = &st_table[ST_R_NOTCH_F];
    CHECK(nb->key == ST_KEY_NONE + 65 && nb->kind == ST_ONOFF && nb->lo == 0 && nb->hi == 1 && !strcmp(nb->label, "NB"), "0x1000 + 65 is NB");
    CHECK(m->key == ST_KEY_NONE + 66 && m->kind == ST_LIST && m->lo == 0 && m->hi == 5 && st_choices(ST_R_DSP_MODE) == 6u, "0x1000 + 66 is DSP mode");
    CHECK(f->key == 356 && f->kind == ST_NUM && f->lo == 200 && f->hi == 5000 && f->step == 5, "356 is the notch's frequency, in the panel's bounds");
    static const char *const w[] = { "off", "NR", "auto notch", "NR and auto notch", "manual notch", "TONE" };
    for (int i = 0; i <= 5; i++) {
        st_text(ST_R_DSP_MODE, i, t, sizeof t);
        CHECK(!strcmp(t, w[i]), "DSP mode %d: %s", i, t);
    }
    CHECK(nb->flags == 0 && m->flags == 0 && f->flags == 0 && nb->group == st_table[ST_R_NB].group && m->group == nb->group && f->group == nb->group, "beside the others, no TX rows");
    CHECK(ST_R_NB_ON < ST_R_NB, "a restore turns NB on first, which may move its level");
}

static void test_text(void)
{
    char t[48];
    st_text(ST_R_BRIGHT, 0, t, sizeof t);
    CHECK(!strcmp(t, "5"), "brightness 0 stored is 5 shown: %s", t);
    CHECK(st_step(ST_R_BRIGHT, 1, 1) == 0, "brightness up is brighter");
    CHECK(st_from_shown(ST_R_BRIGHT, 2) == 3 && st_from_shown(ST_R_BRIGHT, 9) == 0, "brightness typed");
    st_text(ST_R_SLEEP, 0, t, sizeof t);
    CHECK(!strcmp(t, "off"), "sleep off");
    st_text(ST_R_SLEEP, 6, t, sizeof t);
    CHECK(!strcmp(t, "60 s"), "sleep 60 s: %s", t);
    CHECK(st_from_shown(ST_R_SLEEP, 30) == 3 && st_from_shown(ST_R_SLEEP, 999) == 15, "sleep typed");
    st_text(ST_R_SCAN_PRIO, 0, t, sizeof t);
    CHECK(!strcmp(t, "off"), "priority off");
    st_text(ST_R_SWR, 3, t, sizeof t);
    CHECK(!strcmp(t, "3:1"), "SWR trip 3:1: %s", t);
    st_text(ST_R_STEP, 3, t, sizeof t);   /* enc-step: 50 Hz before it */
    CHECK(!strcmp(t, "100 Hz"), "step 100 Hz");
}

/* TX lock, TX range, Region and the SWR trip: TX-related, their values and meaning as the TX policy's */
/* settings-move-5: the model's names come from the fork's model table (st_model_name), none written into the table */
static int model_names;
const char *st_model_name(unsigned id) { return model_names && id == 6 ? "Model six" : NULL; }
static void test_model_name(void)
{
    char t[48];
    for (unsigned i = 0; i < 8; i++) {
        const char d[2] = { (char)('0' + i), 0 };
        CHECK(strcmp(st_table[ST_R_RX_MODEL].opt[i], d) == 0, "model name");
    }
    st_text(ST_R_RX_MODEL, 6, t, sizeof t);
    CHECK(strcmp(t, "6") == 0, "model name");
    model_names = 1;
    st_text(ST_R_RX_MODEL, 6, t, sizeof t);
    CHECK(strcmp(t, "6: Model six") == 0, "model name");
    st_text(ST_R_RX_MODEL, 5, t, sizeof t);
    CHECK(strcmp(t, "5") == 0, "model name");
    struct st_desc d;
    st_desc(ST_R_RX_MODEL, 6, 0, 255, &d);
    CHECK(d.count == 9 && d.names_len > 12, "model name");
    int found = 0;
    for (unsigned i = 0; i + 12 <= d.names_len; i++)
        if (d.names[i] == 12 && memcmp(d.names + i + 1, "6: Model six", 12) == 0) found = 1;
    CHECK(found, "model name");
    model_names = 0;
}

/* settings-move-8: the text kind: the FT8 station row, the entry's characters, its text, an empty one shown as none */
static char tval[24];
void st_text_value(unsigned row, char *buf, size_t n) { snprintf(buf, n, "%s", row == ST_R_FT8_STATION ? tval : ""); }
static void test_text_kind(void)
{
    CHECK(st_table[ST_R_FT8_STATION].kind == ST_TEXT && st_table[ST_R_FT8_STATION].hi == 16, "FT8 station: a text row of 16");
    CHECK(st_text_step('a', 1) == 'B' && st_text_step('-', 1) == ' ' && st_text_step(' ', -1) == '-' && st_text_step(0, 1) == 'A', "the text entry's steps");
    char t[24];
    st_text(ST_R_FT8_STATION, 0, t, sizeof t);
    CHECK(!strcmp(t, "none"), "an empty text shows none: %s", t);
    snprintf(tval, sizeof tval, "VE1ABC FN85");
    st_text(ST_R_FT8_STATION, 0, t, sizeof t);
    CHECK(!strcmp(t, "VE1ABC FN85"), "a text row shows its text: %s", t);
    tval[0] = 0;
}

static void test_tx(void)
{
    for (unsigned r = 0; r < ST_ROWS; r++) {
        const int tx = r == ST_R_TXLOCK || r == ST_R_TXRANGE || r == ST_R_REGION || r == ST_R_SWR || r == ST_R_TOT || r == ST_R_TUNE_PWR || r == ST_R_SPUR_TX
                       || r == ST_R_WATT   /* power-limit, watt-protect */
                       || r == ST_R_METER_SCALE   /* tx-meter */
                       || (r >= ST_R_PT_SLOT && r <= ST_R_PT_SAVE) || r == ST_R_PWR_W   /* pwr-table: the power table's rows; pwr-watts */
                       || r == ST_R_PA_TEMP || r == ST_R_PA_THROTTLE   /* pa-temp-limit, full-power */
                       || r == ST_R_MIC_SRC || r == ST_R_MIC_GAIN || r == ST_R_LINE_GAIN
                       || r == ST_R_RX_MODEL || r == ST_R_CW_PITCH || r == ST_R_CW_DELAY
                       || r == ST_R_FM_DEV || r == ST_R_FM_TONE_TX || r == ST_R_FM_BURST || r == ST_R_FM_BURST_T
                       || r == ST_R_FT8_WD || r == ST_R_OLIVIA_PAIR || r == ST_R_OLIVIA_CENTRE
                       || r == ST_R_FT8_STATION || r == ST_R_ACL_MODE   /* acall */
                       || r == ST_R_PTT_RTS || (r >= ST_R_TUNER_ON && r <= ST_R_TUNER_CLEAR)   /* settings-g89; tuner-memory: the clear row */
                       || r == ST_R_MODEL_ASK
                       || r == ST_R_MIC_TYPE || r == ST_R_CW_OFFSET || (r >= ST_R_BEACON_ON && r <= ST_R_BEACON_DOT)   /* menu-out-fix */
                       || r == ST_R_FREQ_CAL || r == ST_R_USER_TXF || r == ST_R_IQ_MODE || r == ST_R_TX_MUTE || r == ST_R_ALC_REL || r == ST_R_ALC_GAIN
                       || r == ST_R_XVTR_MULT || (r >= ST_R_TXIQ0 && r <= ST_R_TXIQ19)
                       || r == ST_R_TX_FILTER || r == ST_R_PWR_PCT || r == ST_R_PWR_BY   /* watts-power */
                       || (r >= ST_R_SSB_TXF && r <= ST_R_MUTE_LO_TX);   /* menu-out-fix-7: the TX filter disables, line out on TX (fix-8: the band power scales are HELD, no rows) */     /* menu-out-fix-5: the TX audio filter; integ-11: the TCXO rows out */   /* owner-asks: the model question's answer gates TX */   /* settings-move-8 */   /* settings-move-7 */   /* settings-move-6 */   /* settings-move-5: the link's TX items */   /* settings-move-2: the link's TX items; VOX: the glue refuses only arming it; settings-move-4: the filter wiring */
        CHECK(((st_table[r].flags & ST_F_TX) != 0) == tx, "row %u TX flag", r);
    }
    char t[48];
    st_text(ST_R_TXLOCK, 0, t, sizeof t);
    CHECK(!strcmp(t, "off") && st_table[ST_R_TXLOCK].kind == ST_ONOFF, "TX lock: 0 is off");
    CHECK(st_table[ST_R_TXRANGE].lo == 0 && st_table[ST_R_TXRANGE].hi == TXP_RANGE_COUNT - 1, "TX range: the policy's range");
    CHECK(!strcmp(st_table[ST_R_TXRANGE].opt[TXP_RANGE_FILTERS], "filters") && !strcmp(st_table[ST_R_TXRANGE].opt[TXP_RANGE_REGIONAL], "regional")
          && !strcmp(st_table[ST_R_TXRANGE].opt[TXP_RANGE_WIDE], "wide open"), "TX range: the policy's choices");
    CHECK(strstr(st_help(ST_R_TXRANGE, TXP_RANGE_FILTERS), "The default") != NULL, "TX range: filters, the default");
    CHECK(strstr(st_help(ST_R_TXRANGE, TXP_RANGE_WIDE), "protections still hold") != NULL, "wide open: the protections hold");
    CHECK(st_table[ST_R_REGION].lo == 0 && st_table[ST_R_REGION].hi == TXP_REGION_COUNT - 1, "Region: the policy's range");
    CHECK(!strcmp(st_table[ST_R_REGION].opt[TXP_REGION_NONE], "not set") && !strcmp(st_table[ST_R_REGION].opt[TXP_REGION_CANADA], "Canada")
          && !strcmp(st_table[ST_R_REGION].opt[TXP_REGION_US], "United States"), "Region: the policy's order");
    CHECK(strstr(st_help(ST_R_REGION, 0), "1 Europe") && strstr(st_help(ST_R_REGION, 0), "2 Americas") && strstr(st_help(ST_R_REGION, 0), "3 Asia"),
          "Region: the help says which to pick");
    CHECK(st_table[ST_R_SWR].lo == 2 && st_table[ST_R_SWR].hi == 10, "SWR trip 2-10: never off");
    CHECK(st_table[ST_R_TXLOCK].key == 169 && st_table[ST_R_TXRANGE].key == 490 && st_table[ST_R_REGION].key == 433
          && st_table[ST_R_SWR].key == 426, "the TX rows' store ids");
}

#ifdef ST_FORK
static int font_w(const char *s, size_t n, void *ctx)
{
    const p171_font_t *f = p171_fonts[*(const int *)ctx];
    uint32_t c = 0;
    for (size_t i = 0; i < n && s[i]; i++)
        if (((unsigned char)s[i] & 0xC0u) != 0x80u)
            c++;
    return (int)((c * f->adv16 + 8u) >> 4);
}

static void test_fonts(void)
{
    int f16 = P171_FONT_16, f14 = P171_FONT_14;
    for (unsigned r = 0; r < ST_ROWS; r++) {
        const st_entry_t *e = &st_table[r];
        CHECK(font_w(e->label, strlen(e->label), &f16) <= ST_LABEL_PX, "row %u label '%s' in 180 px", r, e->label);
        for (int32_t v = e->lo; v <= e->hi && v <= e->lo + 10; v++) {
            const char *h = st_help(r, v);
            um_span_t sp[8];
            const unsigned n = um_wrap(h, ST_HELP_PX, font_w, &f14, sp, 8);
            CHECK(n >= 1 && n <= ST_HELP_LINES, "row %u value %d: help in %u lines of 3", r, (int)v, n);
            for (unsigned k = 0; k < n; k++)
                CHECK(font_w(h + sp[k].at, sp[k].n, &f14) <= ST_HELP_PX, "row %u help line %u in 308 px", r, k);
        }
    }
    for (unsigned g = 0; g < ST_GROUPS; g++)
        CHECK(font_w(st_groups[g].desc, strlen(st_groups[g].desc), &f14) <= ST_HELP_PX, "group %u description in one line", g);
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    if (b) b[n] = 0;
    fclose(f);
    return b;
}

/* "#define NAME <n>" in t, the name ending there; -1 when none */
static long define_of(const char *t, const char *name)
{
    char pat[96];
    snprintf(pat, sizeof pat, "#define %s", name);
    for (const char *p = strstr(t, pat); p; p = strstr(p + 1, pat)) {
        const char *q = p + strlen(pat);
        if (*q == ' ' || *q == '\t')
            return strtol(q, NULL, 0);
    }
    return -1;
}

/* the store's ids and the defaults in its descriptor (defaults live there alone) */
/* settings-g7-10: the hop rate steps through the hop glue's rates alone; Hop start and end step by the hop step (25 kHz with no glue) */
static void test_hop(void)
{
    CHECK(st_step(ST_R_HOP_RATE, 10, 1) == 20 && st_step(ST_R_HOP_RATE, 10, -1) == 8 && st_step(ST_R_HOP_RATE, 50, 1) == 50
          && st_step(ST_R_HOP_RATE, 1, -1) == 1 && st_step(ST_R_HOP_RATE, 3, 1) == 4 && st_step(ST_R_HOP_RATE, 3, -1) == 2, "hop rate steps");
    CHECK(st_hop_rate(3, 0) == 2 && st_hop_rate(0, 0) == 1 && st_hop_rate(99, 0) == 50, "hop rate snaps down to a rate");
    CHECK(st_step(ST_R_HOP_START, 0, 1) == 25 && st_step(ST_R_HOP_END, 100, -1) == 75 && st_step(ST_R_HOP_STEP, 25, 1) == 26, "hop start, end: the hop step");
    char t[48];
    st_text(ST_R_HOP_START, 145000, t, sizeof t);
    CHECK(strcmp(t, "145000 kHz") == 0, "hop start shown in kHz: %s", t);
}

static void test_fork(void)
{
    char *h = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.h");
    char *c = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c");
    CHECK(h && c, "the store's descriptor read");
    if (h == NULL || c == NULL)
        return;
    CHECK(strstr(c, "EEPROM_PMR171_WATT, &pmr171_watt_w, TXPR_WATT_HF_DEFAULT,") != NULL, "store 673 defaults to TXPR_WATT_HF_DEFAULT (20 W)");
    /* review finding 3: every row with a store id, its range, mul, reverse and zero text pinned, and its range
       inside the store descriptor's where that is a number */
    static const struct { unsigned row; const char *id; int lo, hi, mul, rev; const char *zero; } all[] = {
        { ST_R_BRIGHT, "EEPROM_PMR171_BACKLIGHT", 0, 5, 1, 1, "" }, { ST_R_SLEEP, "EEPROM_LCD_BLANKING_CONFIG", 0, 15, 10, 0, "off" },
        { ST_R_KEYLABELS, "EEPROM_PMR171_KEY_LABELS", 0, 1, 1, 0, "" }, { ST_R_LINKED, "EEPROM_PMR171_LINKED_VIEW", 0, 1, 1, 0, "" },
        { ST_R_LAYOUT, "EEPROM_PMR171_SCREEN_LAYOUT", 0, 4, 1, 0, "" }, { ST_R_APPS, "EEPROM_PMR171_APPS_ORDER", 0, 1, 1, 0, "" },
        { ST_R_BEEP, "EEPROM_BEEP_LOUDNESS", 0, 20, 1, 0, "off" }, { ST_R_TXLOCK, "EEPROM_TX_DISABLE", 0, 1, 1, 0, "" },
        { ST_R_TXRANGE, "EEPROM_PMR171_TX_RANGE", 0, 2, 1, 0, "" }, { ST_R_REGION, "EEPROM_PMR171_REGION", 0, 5, 1, 0, "" },
        { ST_R_SWR, "EEPROM_VSWR_PROTECTION_THRESHOLD", 2, 10, 1, 0, "" }, { ST_R_STEP, "EEPROM_FREQ_STEP", 0, 7, 1, 0, "" },
        { ST_R_SCAN_RANGE, "EEPROM_PMR171_SCAN_RANGE", 0, 2, 1, 0, "" }, { ST_R_SCAN_FROM, "EEPROM_PMR171_SCAN_FROM", 1, 1000, 1, 0, "" },
        { ST_R_SCAN_TO, "EEPROM_PMR171_SCAN_TO", 1, 1000, 1, 0, "" }, { ST_R_SCAN_ON_SIG, "EEPROM_PMR171_SCAN_ON_SIG", 0, 2, 1, 0, "" },
        { ST_R_SCAN_WAIT, "EEPROM_PMR171_SCAN_WAIT", 1, 10, 1, 0, "" }, { ST_R_SCAN_TIME, "EEPROM_PMR171_SCAN_TIME", 1, 30, 1, 0, "" },
        { ST_R_SCAN_LEVEL, "EEPROM_PMR171_SCAN_SLEVEL", 1, 15, 1, 0, "" }, { ST_R_SCAN_PRIO, "EEPROM_PMR171_SCAN_PRIO", 0, 1000, 1, 0, "off" },
        { ST_R_CLOCK, "EEPROM_PMR171_CLOCK_SRC", 0, 2, 1, 0, "" },
        { ST_R_KEYLED, "EEPROM_PMR171_KEY_LED", 0, 1, 1, 0, "" }, { ST_R_LEDLVL, "EEPROM_PMR171_LED_LEVEL", 0, 5, 1, 1, "" },
        { ST_R_DBM, "EEPROM_DISPLAY_DBM", 0, 2, 1, 0, "" }, { ST_R_SPEC_SPEED, "EEPROM_SPEC_SCOPE_SPEED", 0, 30, 1, 0, "off" },
        { ST_R_WF_SPEED, "EEPROM_WATERFALL_SPEED", 0, 30, 1, 0, "off" }, { ST_R_WF_COLOURS, "EEPROM_WATERFALL_COLOR_SCHEME", 0, 4, 1, 0, "" },
        { ST_R_BEEP_HZ, "EEPROM_KEYBOARD_BEEP_FREQ", 200, 3000, 1, 0, "" }, { ST_R_VOL_MAX, "EEPROM_MAX_VOLUME", 8, 30, 1, 0, "" },
        { ST_R_HVOL, "EEPROM_PMR171_HVOL", 50, 80, 1, 0, "" }, { ST_R_LINEOUT, "EEPROM_LINEOUT_GAIN", 1, 80, 1, 0, "" },
        { ST_R_BASS, "EEPROM_BASS_GAIN", -20, 20, 1, 0, "" }, { ST_R_TREBLE, "EEPROM_TREBLE_GAIN", -20, 20, 1, 0, "" },
        { ST_R_EQ500, "EEPROM_PMR171_EQ_RX_500", -20, 20, 1, 0, "" }, { ST_R_EQ1K, "EEPROM_PMR171_EQ_RX_1K", -20, 20, 1, 0, "" },
        { ST_R_EQ2K, "EEPROM_PMR171_EQ_RX_2K", -20, 20, 1, 0, "" }, { ST_R_BT_VOL, "EEPROM_PMR171_BT_VOL", 0, 15, 1, 0, "" },
        { ST_R_BT_MIC, "EEPROM_PMR171_BT_MIC", 0, 15, 1, 0, "" }, { ST_R_BT_MUSIC, "EEPROM_PMR171_BT_MUSIC_VOL", 0, 15, 1, 0, "" },
        { ST_R_TOT, "EEPROM_PMR171_TOT_TIMER", 40, 65, 1, 0, "" },
        { ST_R_SPUR_TX, "EEPROM_PMR171_SPUR_TX", 0, 1, 1, 0, "" },
        { ST_R_WATT, "EEPROM_PMR171_WATT", 1, 50, 1, 0, "" },
        { ST_R_PA_TEMP, "EEPROM_PMR171_PA_TEMP_LIMIT", 40, 70, 1, 0, "" }, { ST_R_PA_THROTTLE, "EEPROM_PMR171_PA_THROTTLE", 40, 66, 1, 0, "" }, { ST_R_METER_SCALE, "EEPROM_PMR171_METER_SCALE", 50, 5000, 1, 0, "" }, { ST_R_PWR_W, "EEPROM_PMR171_PWR_W", 0, 500, 1, 0, "steps" },   /* pwr-watts */   /* power-limit */ { ST_R_TUNE_PWR, "EEPROM_TUNE_POWER_LEVEL", 0, 30, 1, 0, "" },
        { ST_R_MIC_SRC, "EEPROM_TX_AUDIO_SRC", 0, 4, 1, 0, "" }, { ST_R_MIC_GAIN, "EEPROM_MIC_GAIN", 2, 99, 1, 0, "" },
        { ST_R_LINE_GAIN, "EEPROM_LINE_GAIN", 3, 31, 1, 0, "" }, { ST_R_TX_COMP, "EEPROM_PMR171_TX_COMP", 0, 10, 1, 0, "off" },
        { ST_R_TX_BASS, "EEPROM_TX_BASS_GAIN", -20, 5, 1, 0, "" }, { ST_R_TX_TREBLE, "EEPROM_TX_TREBLE_GAIN", -20, 5, 1, 0, "" },
        { ST_R_TX_EQ500, "EEPROM_PMR171_EQ_TX_500", -20, 20, 1, 0, "" }, { ST_R_TX_EQ1K, "EEPROM_PMR171_EQ_TX_1K", -20, 20, 1, 0, "" },
        { ST_R_TX_EQ2K, "EEPROM_PMR171_EQ_TX_2K", -20, 20, 1, 0, "" }, { ST_R_VOX, "EEPROM_PMR171_VOX_EN", 0, 1, 1, 0, "" },
        { ST_R_VOX_LEVEL, "EEPROM_PMR171_VOX_THRESHOLD", 0, 100, 1, 0, "off" },
        { ST_R_AGC, "EEPROM_AGC_WDSP_MODE", 0, 5, 1, 0, "" }, { ST_R_AGC_THRESH, "EEPROM_AGC_WDSP_THRESH", -20, 120, 1, 0, "" },
        { ST_R_NB, "EEPROM_NB_SETTING", 0, 15, 1, 0, "" }, { ST_R_NB_TIME, "EEPROM_PMR171_NB_TC", 0, 1000, 1, 0, "" },
        { ST_R_NR, "EEPROM_DSP_NR_STRENGTH", 1, 200, 1, 0, "" }, { ST_R_NR_TYPE, "EEPROM_PMR171_NR_TYPE", 0, 1, 1, 0, "" },
        { ST_R_NOTCH_F, "EEPROM_MANUAL_NOTCH", 200, 5000, 1, 0, "" },   /* app-noise */
        { ST_R_LMS_GAIN, "EEPROM_PMR171_LMS_GAIN", 1, 1000, 1, 0, "" }, { ST_R_NOTCH_W, "EEPROM_PMR171_NOTCH_BW", 10, 600, 1, 0, "" },
        { ST_R_EDGE_SSB_LO, "EEPROM_PMR171_RX_EDGE_LO", 0, 1000, 1, 0, "" }, { ST_R_EDGE_SSB_HI, "EEPROM_PMR171_RX_EDGE_HI", 1000, 5000, 1, 0, "" },
        { ST_R_EDGE_CW_LO, "EEPROM_PMR171_CW_EDGE_LO", 0, 1500, 1, 0, "" }, { ST_R_EDGE_CW_HI, "EEPROM_PMR171_CW_EDGE_HI", 200, 2000, 1, 0, "" },
        { ST_R_BAND_PULL, "EEPROM_PMR171_BAND_PULL", 0, 1, 1, 0, "" }, { ST_R_CHAN_LEVELS, "EEPROM_PMR171_CHAN_LEVELS", 0, 1, 1, 0, "" }, { ST_R_RX_MODEL, "EEPROM_PMR171_RFPATH_MODEL", 0, 8, 1, 0, "" },
        { ST_R_CW_SPEED, "EEPROM_CW_KEYER_SPEED", 5, 48, 1, 0, "" }, { ST_R_CW_KEYER_MODE, "EEPROM_CW_KEYER_MODE", 0, 4, 1, 0, "" },   /* settings-move-5 */
        { ST_R_CW_WEIGHT, "EEPROM_CW_KEYER_WEIGHT", 50, 150, 1, 0, "" }, { ST_R_CW_PITCH, "EEPROM_SIDETONE_FREQ", 400, 2000, 1, 0, "" },
        { ST_R_CW_ST_GAIN, "EEPROM_CW_SIDETONE_GAIN", 0, 15, 1, 0, "off" }, { ST_R_CW_PADDLE_REV, "EEPROM_PADDLE_REVERSE", 0, 1, 1, 0, "" },
        { ST_R_CW_DELAY, "EEPROM_CW_RX_DELAY", 0, 50, 40, 0, "" },
        { ST_R_CW_DECODER, "EEPROM_CW_DECODER_ENABLE", 0, 1, 1, 0, "" }, { ST_R_FM_SQL, "EEPROM_FM_SQUELCH_SETTING", 0, 20, 1, 0, "open" },   /* settings-move-6 */
        { ST_R_FM_TONE_TX, "EEPROM_FM_SUBAUDIBLE_TONE_GEN", 0, 56, 1, 0, "" }, { ST_R_FM_TONE_RX, "EEPROM_FM_SUBAUDIBLE_TONE_DET", 0, 56, 1, 0, "" },
        { ST_R_FM_BURST, "EEPROM_FM_TONE_BURST_MODE", 0, 2, 1, 0, "" }, { ST_R_FM_BURST_T, "EEPROM_PMR171_BURST_TIME", 50, 300, 10, 0, "" },
        { ST_R_CW_THRESH, "EEPROM_CW_DECODER_THRESH", 1000, 50000, 1, 0, "" },   /* settings-move-7: past int16 */
        { ST_R_FT8, "EEPROM_PMR171_FT8", 0, 8, 1, 0, "" }, { ST_R_FT8_WD, "EEPROM_PMR171_FT8_WD", 1, 30, 1, 0, "" },
        { ST_R_OLIVIA_PAIR, "EEPROM_PMR171_OLIVIA_PAIR", 0, 15, 1, 0, "" }, { ST_R_OLIVIA_CENTRE, "EEPROM_PMR171_OLIVIA_CENTRE", 500, 2500, 1, 0, "" },
        { ST_R_DECODER, "EEPROM_PMR171_DECODER", 0, 7, 1, 0, "" }, { ST_R_WEFAX_LPM, "EEPROM_PMR171_WEFAX_LPM", 0, 3, 1, 0, "" },
        { ST_R_WEFAX_IOC, "EEPROM_PMR171_WEFAX_IOC", 0, 1, 1, 0, "" },
        { ST_R_CW_PRACTICE, "EEPROM_PMR171_CW_PRACTICE", 0, 1, 1, 0, "" },   /* settings-move-8 */
        { ST_R_FT8_STATION, "EEPROM_PMR171_FT8_STATION", 0, 16, 1, 0, "none" },
        { ST_R_JS8_INFO, "EEPROM_PMR171_JS8_INFO", 0, 30, 1, 0, "factory" },   /* js8-keypad */
        { ST_R_OUT_NEEDS, "EEPROM_PMR171_OUT_NEEDS", 0, 3, 1, 0, "" },   /* tune-wire; 7 W: tune-out-two */
        { ST_R_JS8_ALL, "EEPROM_PMR171_JS8_ALL", 0, 1, 1, 0, "" },   /* js8-all-speeds */
        { ST_R_METER, "EEPROM_PMR171_METER", 0, 2, 1, 0, "" }, { ST_R_TZ, "EEPROM_PMR171_TZ", -48, 56, 15, 0, "UTC" },   /* settings-finish */
        { ST_R_DST, "EEPROM_PMR171_DST", 0, 1, 1, 0, "" }, { ST_R_SECS, "EEPROM_PMR171_CLOCK_SECS", 0, 1, 1, 0, "" },   /* small-fixes */
        { ST_R_USB_SDR, "EEPROM_PMR171_USB_SDR", 0, 1, 1, 0, "" }, { ST_R_RS232, "EEPROM_PMR171_RS232", 0, 7, 1, 0, "" },   /* settings-g89 */
        { ST_R_PTT_RTS, "EEPROM_ENABLE_PTT_RTS", 0, 1, 1, 0, "" },
        { ST_R_TXLINE_COL, "EEPROM_SPECTRUM_CENTRE_LINE_COLOUR", 0, 18, 1, 0, "" },   /* menu-out-fix-5 */
        { ST_R_SM_ATTACK, "EEPROM_SMETER_ALPHAS", 1, 100, 1, 0, "" }, { ST_R_TX_METER, "EEPROM_METER_MODE", 0, 2, 1, 0, "" },
        { ST_R_AM_ON, "EEPROM_AM_MODE_DISABLE", 0, 1, 1, 0, "" }, { ST_R_CWD_NOISE, "EEPROM_CW_DECODER_FLAGS", 0, 1, 1, 0, "" },
        { ST_R_SSB_TXF, "EEPROM_FLAGS1", 0, 1, 1, 0, "" },   /* menu-out-fix-7; fix-8: FLAGS2 has no row of its id (the scale rows are HELD) */
        { ST_R_DYN_SMOOTH, "EEPROM_EXPFLAGS1", 0, 1, 1, 0, "" },
        { ST_R_TX_FILTER, "EEPROM_TX_FILTER", 0, 3, 1, 0, "" },
        { ST_R_FAN_TEMP, "EEPROM_PMR171_FAN_TEMP", 30, 70, 1, 0, "" }, { ST_R_FAN_AUTO, "EEPROM_PMR171_FAN_AUTO", 0, 1, 1, 0, "" },
        { ST_R_TUNER_ON, "EEPROM_PMR171_TUNER_ON", 0, 1, 1, 0, "" }, { ST_R_TUNER_AUTO, "EEPROM_PMR171_TUNER_AUTO", 14, 80, 1, 0, "" },
        { ST_R_TUNER_ACCEPT, "EEPROM_PMR171_TUNER_ACCEPT", 15, 80, 1, 0, "" }, { ST_R_TUNER_SEARCH, "EEPROM_PMR171_TUNER_SEARCH", 0, 1, 1, 0, "" },
        { ST_R_TUNE_HOLD, "EEPROM_PMR171_TUNE_HOLD", 0, 1, 1, 0, "" }, { ST_R_PWR_PCT, "EEPROM_PMR171_PWR_PCT", 0, 1, 1, 0, "" }, { ST_R_PWR_BY, "EEPROM_PMR171_PWR_BY", 0, 1, 1, 0, "" }, { ST_R_TUNER_TIME, "EEPROM_PMR171_TUNER_TIME", 2, 40, 1, 0, "" },
        { ST_R_TUNER_STEPS, "EEPROM_PMR171_TUNER_STEPS", 2, 100, 10, 0, "" }, { ST_R_TUNER_STATE, "EEPROM_PMR171_TUNER_MATCH", 0, 0, 1, 0, "none" },
        { ST_R_LOWV_AT, "EEPROM_LOW_POWER_CONFIG", 30, 156, 100, 0, "" },   /* 0.1 V: the stored threshold + 30 */
        { ST_R_MODEL_ASK, "EEPROM_PMR171_MODEL_ASK", 0, 3, 1, 0, "" },   /* owner-asks */
        { ST_R_GPS, "EEPROM_PMR171_GPS", 0, 1, 1, 0, "" }, { ST_R_GPS_CLOCK, "EEPROM_PMR171_GPS_CLOCK", 0, 1, 1, 0, "" },   /* settings-g7-10 */
        { ST_R_GPS_GRID, "EEPROM_PMR171_GPS_GRID", 0, 1, 1, 0, "" }, { ST_R_GPS_OUT, "EEPROM_PMR171_GPS_OUT", 0, 1, 1, 0, "" }, { ST_R_APRS_INT, "EEPROM_PMR171_APRS_INT", 0, 60, 1, 0, "off" },
        { ST_R_APRS_SSID, "EEPROM_PMR171_APRS_SSID", 0, 15, 1, 0, "" }, { ST_R_APRS_PATH, "EEPROM_PMR171_APRS_PATH", 0, 2, 1, 0, "" },
        { ST_R_APRS_SYM, "EEPROM_PMR171_APRS_SYM", 0, 5, 1, 0, "" }, { ST_R_KISS, "EEPROM_PMR171_KISS_TNC", 0, 1, 1, 0, "" }, { ST_R_USB_CONTROL, "EEPROM_PMR171_USB_CONTROL", 0, 1, 1, 0, "" },
        { ST_R_CRYPT, "EEPROM_PMR171_CRYPT", 0, 1, 1, 0, "" }, { ST_R_CRYPT_SLOT, "EEPROM_PMR171_CRYPT_KEY", 1, 4, 1, 0, "" },
        { ST_R_CRYPT_RX, "EEPROM_PMR171_CRYPT_RX", 0, 1, 1, 0, "" }, { ST_R_OWN_ID, "EEPROM_PMR171_OWN_ID", 1, 255, 1, 0, "" },
        { ST_R_TARGET_ID, "EEPROM_PMR171_TARGET_ID", 0, 255, 1, 0, "all" }, { ST_R_HOP_ON, "EEPROM_PMR171_HOP", 0, 1, 1, 0, "" },
        { ST_R_HOP_SET, "EEPROM_PMR171_HOP_SET", 0, 1, 1, 0, "" }, { ST_R_HOP_START, "EEPROM_PMR171_HOP_START", 0, 999999, 1, 0, "dial" },   /* kHz: the glue stores Hz */
        { ST_R_HOP_END, "EEPROM_PMR171_HOP_END", 0, 999999, 1, 0, "auto" }, { ST_R_HOP_STEP, "EEPROM_PMR171_HOP_STEP", 1, 1000, 1, 0, "" },
        { ST_R_HOP_FIRST, "EEPROM_PMR171_HOP_MEM_FIRST", 1, 1000, 1, 0, "" }, { ST_R_HOP_LAST, "EEPROM_PMR171_HOP_MEM_LAST", 1, 1000, 1, 0, "" },
        { ST_R_HOP_RATE, "EEPROM_PMR171_HOP_RATE", 1, 50, 1, 0, "" }, { ST_R_HOP_PATTERN, "EEPROM_PMR171_HOP_PATTERN", 0, 1, 1, 0, "" },
        { ST_R_HOP_TIME, "EEPROM_PMR171_HOP_TIME", 0, 2, 1, 0, "" }, { ST_R_HOP_HOLD, "EEPROM_PMR171_HOP_HOLD", 5, 300, 1, 0, "" },
        { ST_R_CALIB, "EEPROM_PMR171_CALIB_IMPORTED", 0, 1, 1, 0, "" },   /* settings-g11: read only */
        /* menu-out-fix */
        { ST_R_FM_FREQ, "EEPROM_PMR171_FM_FREQ", 8750, 10800, 10, 0, "" },
        { ST_R_FM_VOL, "EEPROM_PMR171_FM_VOL", 0, 15, 1, 0, "" },
        { ST_R_MIC_TYPE, "EEPROM_MIC_BOOST", 0, 1, 1, 0, "" },
        { ST_R_CW_OFFSET, "EEPROM_CW_OFFSET_MODE", 0, 2, 1, 0, "" },
        { ST_R_BEACON_MODE, "EEPROM_PMR171_CW_BEACON_MODE", 0, 2, 1, 0, "" },
        { ST_R_BEACON_DOT, "EEPROM_PMR171_CW_BEACON_DOT", 1, 120, 1, 0, "" },
        { ST_R_KOCH_LESSON, "EEPROM_PMR171_KOCH_LESSON", 1, 39, 1, 0, "" },
        { ST_R_KOCH_WPM, "EEPROM_PMR171_KOCH_WPM", 5, 60, 1, 0, "" },
        { ST_R_KOCH_EFF, "EEPROM_PMR171_KOCH_EFF", 0, 60, 1, 0, "none" },
        { ST_R_FREQ_CAL, "EEPROM_FREQ_CAL", -1499, 1499, 1, 0, "" },
        { ST_R_DBM_CAL, "EEPROM_DBM_CALIBRATE", -100, 100, 1, 0, "" },
        { ST_R_VOLT_CAL, "EEPROM_VOLTMETER_CALIBRATE", 0, 200, 1, 0, "" },
        { ST_R_USER_RXF, "EEPROM_PMR171_USER_RX_FREQ", -200, 200, 1, 0, "factory" },
        { ST_R_USER_TXF, "EEPROM_PMR171_USER_TX_FREQ", -200, 200, 1, 0, "factory" },
        { ST_R_USER_VOLT, "EEPROM_PMR171_USER_VOLT", -30, 30, 1, 0, "factory" },
        { ST_R_USER_DBM, "EEPROM_PMR171_USER_DBM", -30, 30, 1, 0, "factory" },
        { ST_R_RX_SQL, "EEPROM_PMR171_RXSQL", 0, 20, 1, 0, "off" },
        { ST_R_IQ_MODE, "EEPROM_FREQ_CONV_MODE", 0, 4, 1, 0, "" },
        { ST_R_RX_CODEC, "EEPROM_RX_CODEC_GAIN", 0, 9, 1, 0, "auto" },
        { ST_R_TX_MUTE, "EEPROM_TXRX_SWITCH_AUDIO_MUTE_DELAY", 0, 25, 10, 0, "" },
        { ST_R_ALC_REL, "EEPROM_ALC_DECAY_TIME", 0, 20, 1, 0, "" },
        { ST_R_ALC_GAIN, "EEPROM_ALC_POSTFILT_TX_GAIN", 1, 25, 1, 0, "" },
        { ST_R_XVTR_MULT, "EEPROM_XVERTER_DISP", 0, 10, 1, 0, "off" },
        { ST_R_IQ_AUTO, "EEPROM_IQ_AUTO_CORRECTION", 0, 1, 1, 0, "" },
        { ST_R_RXIQ0, "EEPROM_RX_IQ_80M_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_RXIQ1, "EEPROM_RX_IQ_80M_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_RXIQ2, "EEPROM_RX_IQ_10M_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_RXIQ3, "EEPROM_RX_IQ_10M_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ0, "EEPROM_TX_IQ_80M_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ1, "EEPROM_TX_IQ_80M_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ2, "EEPROM_TX_IQ_80M_GAIN_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ3, "EEPROM_TX_IQ_80M_PHASE_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ4, "EEPROM_TX_IQ_20M_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ5, "EEPROM_TX_IQ_20M_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ6, "EEPROM_TX_IQ_20M_GAIN_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ7, "EEPROM_TX_IQ_20M_PHASE_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ8, "EEPROM_TX_IQ_15M_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ9, "EEPROM_TX_IQ_15M_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ10, "EEPROM_TX_IQ_15M_GAIN_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ11, "EEPROM_TX_IQ_15M_PHASE_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ12, "EEPROM_TX_IQ_10M_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ13, "EEPROM_TX_IQ_10M_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ14, "EEPROM_TX_IQ_10M_GAIN_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ15, "EEPROM_TX_IQ_10M_PHASE_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ16, "EEPROM_TX_IQ_10M_UP_GAIN_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ17, "EEPROM_TX_IQ_10M_UP_PHASE_BALANCE", -128, 127, 1, 0, "" },
        { ST_R_TXIQ18, "EEPROM_TX_IQ_10M_UP_GAIN_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        { ST_R_TXIQ19, "EEPROM_TX_IQ_10M_UP_PHASE_BALANCE_TRANS_OFF", -128, 127, 1, 0, "" },
        /* menu-out-fix-2 */
        { ST_R_SCOPE_FILT, "EEPROM_SPECTRUM_FILTER", 1, 20, 1, 0, "" },
        { ST_R_SCOPE_AGC, "EEPROM_SPECTRUM_AGC_RATE", 1, 50, 1, 0, "" },
        { ST_R_WF_CONTRAST, "EEPROM_WATERFALL_CONTRAST", 10, 225, 1, 0, "" },
        { ST_R_WF_STEP, "EEPROM_WATERFALL_VERTICAL_STEP_SIZE", 1, 5, 1, 0, "" },
        { ST_R_AGC_HANG, "EEPROM_AGC_WDSP_HANG", 0, 1, 1, 0, "" },
        { ST_R_AGC_SLOPE, "EEPROM_AGC_WDSP_SLOPE", 0, 200, 1, 0, "" },
        { ST_R_AGC_DEC0, "EEPROM_AGC_WDSP_TAU_DECAY_0", 100, 5000, 1, 0, "" },
        { ST_R_AGC_DEC1, "EEPROM_AGC_WDSP_TAU_DECAY_1", 100, 5000, 1, 0, "" },
        { ST_R_AGC_DEC2, "EEPROM_AGC_WDSP_TAU_DECAY_2", 100, 5000, 1, 0, "" },
        { ST_R_AGC_DEC3, "EEPROM_AGC_WDSP_TAU_DECAY_3", 100, 5000, 1, 0, "" },
        { ST_R_AGC_DEC4, "EEPROM_AGC_WDSP_TAU_DECAY_4", 100, 5000, 1, 0, "" },
        { ST_R_AGC_HANG_DEC, "EEPROM_AGC_WDSP_TAU_HANG_DECAY", 100, 5000, 1, 0, "" },
        { ST_R_NOTCH_MU, "EEPROM_DSP_NOTCH_CONV_RATE", 0, 40, 1, 0, "" },
        { ST_R_SAM_RANGE, "EEPROM_SAM_PLL_LOCKING_RANGE", 50, 8000, 1, 0, "" },
        { ST_R_SAM_ZETA, "EEPROM_SAM_PLL_STEP_RESPONSE", 1, 100, 1, 0, "" },
        { ST_R_SAM_BW, "EEPROM_SAM_PLL_BANDWIDTH", 15, 1000, 1, 0, "" },
        { ST_R_SAM_FADE, "EEPROM_SAM_FADE_LEVELER", 0, 1, 1, 0, "" },
        { ST_R_LSB_USB, "EEPROM_LSB_USB_AUTO_SELECT", 0, 2, 1, 0, "" },
        { ST_R_CW_BLOCK, "EEPROM_CW_DECODER_BLOCKSIZE", 8, 128, 1, 0, "" },
        { ST_R_RTC_CAL, "EEPROM_RTC_CALIB", -487, 488, 1, 0, "" },
        { ST_R_CAT_XLAT, "EEPROM_CAT_XLAT", 0, 1, 1, 0, "" },
        { ST_R_ACL_MODE, "EEPROM_PMR171_ACL_MODE", 0, 3, 1, 0, "" },
        { ST_R_ACL_COUNT, "EEPROM_PMR171_ACL_COUNT", 1, 99, 1, 0, "" },
        { ST_R_ACL_DELAY, "EEPROM_PMR171_ACL_DELAY", 1, 60, 1, 0, "" },
    };
    unsigned stored = 0, ranged = 0;
    for (unsigned r = 0; r < ST_ROWS; r++)
        stored += st_table[r].key < ST_KEY_NONE;
    unsigned acl = 0;   /* apps-join: A-CALL's slot rows, pinned by their base ids: on 678 + n, text 686 + 16 n */
    for (unsigned n = 0; n < 8; n++) {
        const st_entry_t *on = &st_table[ST_R_ACL_ON1 + 2u * n], *tx = &st_table[ST_R_ACL_TEXT1 + 2u * n];
        CHECK((long)on->key == define_of(h, "EEPROM_PMR171_ACL_ON") + (long)n && on->kind == ST_ONOFF && on->lo == 0 && on->hi == 1
              && on->group == st_table[ST_R_ACL_MODE].group && !(on->flags & ST_F_TX), "A-CALL slot %u on: id, range, group", n + 1);
        CHECK((long)tx->key == define_of(h, "EEPROM_PMR171_ACL_TEXT") + 16L * n && tx->kind == ST_TEXT && tx->hi == (int32_t)ST_TEXT_MAX
              && tx->group == st_table[ST_R_ACL_MODE].group && !(tx->flags & ST_F_TX) && !strcmp(tx->zero, "empty"), "A-CALL slot %u text: id, length, group", n + 1);
        acl += 2u;
    }
    CHECK(stored == sizeof all / sizeof all[0] + acl, "every row with a store id is pinned here: %u", stored);
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++) {
        const st_entry_t *e = &st_table[all[i].row];
        CHECK(define_of(h, all[i].id) == (long)e->key, "%s is row %u's key", all[i].id, all[i].row);
        CHECK(e->lo == all[i].lo && e->hi == all[i].hi && e->mul == all[i].mul && !!(e->flags & ST_F_REV) == all[i].rev
              && strcmp(e->zero, all[i].zero) == 0, "row %u: range, mul, reverse and zero text as before", all[i].row);
        char pat[64];
        snprintf(pat, sizeof pat, "%s,", all[i].id);
        const char *p = strstr(c, pat), *q = p ? strchr(p, '}') : NULL;
        if (p == NULL || q == NULL || q - p > 200)
            continue;
        char line[208];
        memcpy(line, p, (size_t)(q - p)); line[q - p] = 0;
        char *hi_s = strrchr(line, ','), *lo_s = NULL;
        if (hi_s) { *hi_s = 0; lo_s = strrchr(line, ','); }
        char *x, *y;
        const long lo = lo_s ? strtol(lo_s + 1, &x, 0) : 0, hi = hi_s ? strtol(hi_s + 1, &y, 0) : 0;
        if (lo_s == NULL || x == lo_s + 1 || y == hi_s + 1 || (*x && *x != ' ') || (*y && *y != ' '))
            continue;                          /* a symbolic bound: the TX rows' lines are pinned below */
        ranged++;
        CHECK(e->lo >= lo && e->hi <= hi, "row %u's range %d-%d inside the store's %ld-%ld", all[i].row, e->lo, e->hi, lo, hi);
    }
    CHECK(ranged >= 10, "store ranges compared: %u", ranged);
    CHECK(strstr(c, "{ ConfigEntry_UInt8, EEPROM_TX_DISABLE,&ts.tx_disable,PMR171_TX_LOCK_DEFAULT,0,1},") != NULL,
          "TX lock's default: PMR171_TX_LOCK_DEFAULT, as before");
    CHECK(strstr(c, "{ ConfigEntry_UInt8, EEPROM_PMR171_USB_CONTROL, &pmr171_usb_control, OPCTL_USB_DEFAULT, 0, 1},") != NULL
          && OPCTL_USB_DEFAULT == OPCTL_USB_ALLOW && OPCTL_USB_ALLOW == 1 && strcmp(st_table[ST_R_USB_CONTROL].opt[1], "Allow") == 0,
          "usb-control: a fresh store comes up USB control Allow, stored at id 817");
    for (unsigned m = 0; m < UK_MODES; m++)    /* usb-control: the Mode row's choices are uk_mode's, by number */
        CHECK(strcmp(st_table[ST_R_MODE].opt[m], uk_mode_name[m]) == 0, "Mode row choice %u: %s", m, st_table[ST_R_MODE].opt[m]);
    /* freedv-out: choice 9 was FreeDV: "-", and the steps go past it both ways, one or many at a time; every other choice is reached */
    CHECK(ST_MODE_GONE == UK_MD_FDV && strcmp(st_table[ST_R_MODE].opt[ST_MODE_GONE], "-") == 0, "Mode choice 9 is offered");
    CHECK(st_step(ST_R_MODE, 8, 1) == 10 && st_step(ST_R_MODE, 10, -1) == 8, "Mode stepped to %d and %d", (int)st_step(ST_R_MODE, 8, 1), (int)st_step(ST_R_MODE, 10, -1));
    for (int m = 0; m <= UK_MODES; m++)
        for (int d = -1; d <= 1; d += 2) CHECK(st_step(ST_R_MODE, m, d) != ST_MODE_GONE, "Mode %d, %d: stands on 9", m, d);
    for (unsigned k = 0; k < ST_ROWS; k++) CHECK(!strstr(st_table[k].label, "FreeDV") && !strstr(st_table[k].label, "700D"), "row %u: %s", k, st_table[k].label);
    CHECK(st_table[ST_R_MODE].hi == UK_MODES && strcmp(st_table[ST_R_MODE].opt[UK_MODES], "other") == 0, "Mode row: every mode, then other");
    CHECK(strstr(c, "{ ConfigEntry_UInt8, EEPROM_PMR171_TX_RANGE, &pmr171_tx_range, TXP_RANGE_FILTERS, 0, TXP_RANGE_COUNT - 1},") != NULL,
          "TX range's default: filters, as before");
    CHECK(strstr(c, "{ ConfigEntry_UInt8, EEPROM_PMR171_REGION, &pmr171_region, TXP_REGION_NONE, 0, TXP_REGION_COUNT - 1},") != NULL,
          "Region's default: not set, as before");
    CHECK(strstr(c, "{ ConfigEntry_UInt8, EEPROM_VSWR_PROTECTION_THRESHOLD,&ts.vswr_protection_threshold,3,2,10},") != NULL,
          "SWR trip's default 3, 2-10, as before");
    CHECK(strstr(c, "{ ConfigEntry_UInt8, EEPROM_PMR171_TUNER_AUTO, &pmr171_tuner_auto, PMR171_TUNER_AUTO_DEFAULT, PMR171_TUNER_AUTO_OFF, 80},") != NULL,
          "Auto tune at SWR: the store's default is PMR171_TUNER_AUTO_DEFAULT, 14-80");
    char *tg = slurp("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.h");
    char *tgc = slurp("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c");
    CHECK(tg && define_of(tg, "PMR171_TUNER_AUTO_OFF") == 14 && define_of(tg, "PMR171_TUNER_AUTO_DEFAULT") == 20
          && tgc && strstr(tgc, "uint8_t pmr171_tuner_auto = PMR171_TUNER_AUTO_DEFAULT;") != NULL,
          "Auto tune at SWR: 2.0 by default, in the store and at start-up (tune-arms-auto)");
    free(tg);
    free(tgc);
    char *rel = slurp("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h");
    CHECK(rel && define_of(rel, "PMR171_TX_LOCK_DEFAULT") >= 0 && define_of(rel, "PMR171_TX_LOCK_DEFAULT") <= 1, "PMR171_TX_LOCK_DEFAULT 0 or 1");
    free(rel);
    free(h);
    free(c);
}
#endif

/* SET_DESC_R's text at a client's longest payload of 64: every choice in order, each reply inside 64 */
static void test_desc(void)
{
    {   /* settings-move-7: the CW threshold's real value, past int16, on the page and in SET_DESC_R's step */
        struct st_desc d7; char t7[32];
        st_desc(ST_R_CW_THRESH, 32000, 0, 240, &d7);
        st_text(ST_R_CW_THRESH, 50000, t7, sizeof t7);
        CHECK(d7.step == 500 && strcmp(t7, "50000") == 0 && st_step(ST_R_CW_THRESH, 49800, 1) == 50000,
              "the CW threshold: step %ld, text %s", (long)d7.step, t7);
    }
    for (unsigned row = 0; row < ST_ROWS; row++) {
        const st_entry_t *e = &st_table[row];
        const unsigned count = e->opt ? st_choices(row) : 0u;
        unsigned from = 0, rounds = 0;
        do {
            struct st_desc d;
            st_desc(row, e->lo, from, 64, &d);
            const size_t size = ST_DESC_FIXED + (from == 0 ? 2u + d.unit_len + d.help_len : 0u) + d.names_len;
            CHECK(size <= 64 && d.count == count && d.step == e->step, "row %u from %u: %zu bytes", row, from, size);
            if (from == 0)
                CHECK(d.unit_len == strlen(e->unit) && d.help_len > 0 && strncmp(d.help, st_help(row, e->lo), d.help_len) == 0,
                      "row %u: its unit and help", row);
            unsigned k = 0;
            for (unsigned i = 0; i < d.names_len; i += 1u + d.names[i], k++)
                CHECK(from + k < count && d.names[i] == strlen(e->opt[from + k]) && memcmp(d.names + i + 1, e->opt[from + k], d.names[i]) == 0,
                      "row %u: choice %u", row, from + k);
            CHECK(k > 0 || count == 0, "row %u from %u: at least one choice", row, from);
            from += k;
        } while (from < count && ++rounds < 64);
        CHECK(from == count, "row %u: all %u choices", row, count);
    }
    struct st_desc d;
    st_desc(ST_R_TXRANGE, 0, 0, 1024, &d);
    CHECK(d.help_len == strlen(st_help(ST_R_TXRANGE, 0)) && d.count == 3, "a large payload: the whole help and all three choices");
}

/* docs/settings-app.md §1: every row of the groups moved so far, by store id, in the group the doc puts it in */
static void test_s1(void)
{
    static const struct { uint16_t key; uint8_t group; } s1[] = {
        { 497, 0 }, { 177, 0 }, { 549, 0 }, { 550, 0 }, { 561, 0 }, { 551, 0 }, { 495, 0 }, { 496, 0 }, { 359, 0 },
        { 81, 0 }, { 291, 0 }, { 179, 0 },                                                          /* 1 Display */
        { 309, 1 }, { 308, 1 }, { 10, 1 }, { 488, 1 }, { 372, 1 }, { 360, 1 }, { 361, 1 }, { 649, 1 }, { 650, 1 },
        { 651, 1 }, { 492, 1 }, { 493, 1 }, { 494, 1 },                                              /* 2 Sound */
        { 375, 3 }, { 376, 3 }, { 76, 3 }, { 565, 3 }, { 161, 3 }, { 563, 3 }, { 564, 3 }, { 648, 3 },  /* 4 Receive, part */
    };
    for (unsigned i = 0; i < sizeof s1 / sizeof s1[0]; i++) {
        const int r = st_find(s1[i].key);
        CHECK(r >= 0 && st_table[r].group == s1[i].group, "§1 row %u in the table, group %u", s1[i].key, s1[i].group + 1u);
    }
}

/* settings-finish: the time zone row (-12:00 to +14:00 in 15 minutes, UTC by default) and the meter row, and local time */
static void test_tz(void)
{
    const int z = st_find(669), mt = st_find(670);
    CHECK(z >= 0 && st_table[z].group == 6 && st_table[z].lo == -48 && st_table[z].hi == 56 && st_table[z].mul == 15, "time zone row: -12:00 to +14:00 in 15 minutes");
    CHECK(mt >= 0 && st_table[mt].group == 0 && st_table[mt].hi == 2, "meter row: S units, dBm, volts");
    static const struct { int32_t q; uint8_t h, m, wh, wm; } c[] = {
        { 0, 13, 7, 13, 7 }, { -14, 1, 0, 21, 30 }, { 56, 23, 0, 13, 0 }, { 22, 18, 45, 0, 15 }, { -48, 11, 59, 23, 59 }, { -1, 0, 0, 23, 45 },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        uint8_t h = c[i].h, m = c[i].m;
        st_local_hm(c[i].q, &h, &m);
        CHECK(h == c[i].wh && m == c[i].wm, "local time: %02u:%02u UTC at %d quarters gives %02u:%02u, want %02u:%02u", c[i].h, c[i].m, (int)c[i].q, h, m, c[i].wh, c[i].wm);
    }
}

/* the kinds the Display group adds: on/off, a reversed number, a number with "off", a list */
static void test_display(void)
{
    char t[32];
    st_text(ST_R_KEYLED, 1, t, sizeof t);
    CHECK(!strcmp(t, "on") && st_table[ST_R_KEYLED].kind == ST_ONOFF && st_table[ST_R_KEYLED].key == 495, "key light: on/off, 495");
    st_text(ST_R_LEDLVL, 0, t, sizeof t);
    CHECK(!strcmp(t, "5") && st_step(ST_R_LEDLVL, 1, 1) == 0 && st_from_shown(ST_R_LEDLVL, 2) == 3, "LED brightness: 0 stored is 5 shown: '%s'", t);
    st_text(ST_R_SPEC_SPEED, 0, t, sizeof t);
    CHECK(!strcmp(t, "off") && st_clamp(ST_R_SPEC_SPEED, 99) == 30 && st_table[ST_R_SPEC_SPEED].key == 81, "spectrum speed: 0 off, 30 the top: '%s'", t);
    st_text(ST_R_WF_SPEED, 10, t, sizeof t);
    CHECK(!strcmp(t, "10") && st_table[ST_R_WF_SPEED].key == 291, "waterfall speed: '%s'", t);
    CHECK(st_choices(ST_R_WF_COLOURS) == 5u && !strcmp(st_table[ST_R_WF_COLOURS].opt[0], "grey")
          && !strcmp(st_table[ST_R_WF_COLOURS].opt[4], "grey inverted"), "waterfall colours: WFALL_* order");
    CHECK(st_choices(ST_R_DBM) == 3u && st_step(ST_R_DBM, 2, 1) == 0 && st_table[ST_R_DBM].key == 359, "signal in dBm: three, wrapping");
}

/* the kinds the Sound group adds: a number in Hz by 25, by 2, and a signed one in dB */
static void test_sound(void)
{
    char t[32];
    st_text(ST_R_BEEP_HZ, 750, t, sizeof t);
    CHECK(!strcmp(t, "750 Hz") && st_step(ST_R_BEEP_HZ, 750, 1) == 775 && st_step(ST_R_BEEP_HZ, 3000, 1) == 3000, "beep pitch: '%s'", t);
    CHECK(st_step(ST_R_HVOL, 72, 1) == 74 && st_clamp(ST_R_HVOL, 99) == 80 && !(st_table[ST_R_HVOL].flags & ST_F_STORED), "handset volume: by 2, acting (dead-settings)");
    CHECK(!(st_table[ST_R_CW_PRACTICE].flags & (ST_F_STORED | ST_F_TX)), "CW practice: stored only or a TX row");
    st_text(ST_R_BASS, -6, t, sizeof t);
    CHECK(strstr(t, "-6") != NULL && strstr(t, "dB") != NULL && st_step(ST_R_BASS, -20, -1) == -20, "RX bass: signed, in dB: '%s'", t);
    CHECK(st_table[ST_R_EQ1K].key == st_table[ST_R_EQ500].key + 1 && st_table[ST_R_EQ2K].key == st_table[ST_R_EQ500].key + 2, "RX EQ: three store ids in a row");
    CHECK(st_clamp(ST_R_VOL_MAX, 0) == 8 && st_clamp(ST_R_BT_MUSIC, 16) == 15, "volume limit 8 up, Bluetooth 0-15");
}

static void test_transmit(void)   /* settings-move-2: group 3 */
{
    char t[32];
    unsigned tx = 0;
    for (unsigned r = ST_R_TXLOCK; r <= ST_R_VOX_LEVEL; r++) {
        CHECK(st_table[r].group == 2, "row %u in Transmit", r);
        tx += !!(st_table[r].flags & ST_F_TX);
    }
    CHECK(st_step(ST_R_NR, 0, -1) == 1 && st_step(ST_R_NR, 1, 1) == 2 && st_step(ST_R_NR, 10, 1) == 15 && st_step(ST_R_NR, 15, -1) == 10
          && st_step(ST_R_NR, 185, 1) == 190 && st_step(ST_R_NR, 190, -1) == 185 && st_step(ST_R_NR, 195, 1) == 196
          && st_step(ST_R_NR, 200, 1) == 200 && st_step(ST_R_NR, 12, 1) == 17, "NR strength: UHSDR's range and steps");
    CHECK(tx == 22, "TX rows: power set by (watts-screen), the percent as watts (watts-power), 10 m and 6 m TX (spur-guard), lock, range, region, SWR, timer, the watt protection (watt-protect: one row), the PA temp limit and throttle, the meter scale, power in watts, the power table's five rows (#66: Save point), tune power, audio source, mic and line gain: %u", tx);
    CHECK(st_table[ST_R_PA_THROTTLE].key == 637 && st_lo(ST_R_PA_THROTTLE) == TXPR_THROTTLE_MIN && st_hi(ST_R_PA_THROTTLE) == TXPR_THROTTLE_OFF
          && st_choices(ST_R_PA_THROTTLE) == TXPR_THROTTLE_OFF - TXPR_THROTTLE_MIN + 1u, "PA throttle from: id 637, a name for each value");
    for (unsigned v = TXPR_THROTTLE_MIN; v <= TXPR_THROTTLE_OFF; v++) {
        char w[8]; snprintf(w, sizeof w, "%u C", v);
        st_text(ST_R_PA_THROTTLE, (int32_t)v, t, sizeof t);
        CHECK(!strcmp(t, v == TXPR_THROTTLE_OFF ? "off" : w), "PA throttle from %u: '%s'", v, t);
    }
    st_text(ST_R_TOT, 61, t, sizeof t);
    CHECK(!strcmp(t, "off"), "TX timer: 61 is off: '%s'", t);
    st_text(ST_R_TOT, 60, t, sizeof t);
    CHECK(!strcmp(t, "60 s") && st_clamp(ST_R_TOT, 0) == 40 && st_step(ST_R_TOT, 60, 1) == 61, "TX timer: 40-60 s, then off: '%s'", t);
    /* tx-timer-long: every stored value's words are the seconds the protection reads in it */
    CHECK(st_lo(ST_R_TOT) == TXPR_TOT_MIN && st_hi(ST_R_TOT) == TXPR_TOT_TOP && st_choices(ST_R_TOT) == TXPR_TOT_TOP - TXPR_TOT_MIN + 1u,
          "TX timer: a name for each value: %u", st_choices(ST_R_TOT));
    for (unsigned v = TXPR_TOT_MIN; v <= TXPR_TOT_TOP; v++) {
        char want[16];
        const unsigned s = (unsigned)txpr_tot_s((uint8_t)v);
        if (s == 0) snprintf(want, sizeof want, "off");
        else if (s <= 60) snprintf(want, sizeof want, "%u s", s);
        else snprintf(want, sizeof want, "%u min", s / 60u);
        st_text(ST_R_TOT, (int32_t)v, t, sizeof t);
        CHECK(!strcmp(t, want) && (s != 0) == (v != TXPR_TOT_OFF), "TX timer %u: '%s', want '%s'", v, t, want);
    }
    st_text(ST_R_TUNE_PWR, 30, t, sizeof t);   /* steps-30: level 30 - step */
    CHECK(!strcmp(t, "as TX power"), "tune power: 30 keeps the TX power: '%s'", t);
    st_text(ST_R_TUNE_PWR, 0, t, sizeof t);   /* power-steps: steps, never watts */
    CHECK(!strcmp(t, "30"), "tune power: 0 is step 30: '%s'", t);
    st_text(ST_R_TUNE_PWR, 5, t, sizeof t);
    CHECK(!strcmp(t, "25"), "tune power: 5 is step 25: '%s'", t);
    st_text(ST_R_TUNE_PWR, 29, t, sizeof t);
    CHECK(!strcmp(t, "1"), "tune power: 29 is step 1: '%s'", t);
    CHECK(st_table[ST_R_TUNE_PWR].hi == 30, "tune power: 0-30");
    /* power-steps-3: the watt limit right after the SWR trip, in its group, ids kept */
    /* watt-protect: one row beside the SWR trip, on the old HF limit's id 673, so an old store loads with its
     * HF value; no on/off (672, Q5) and no VHF/UHF row (674, Q6: a cap in the model table) */
    CHECK(ST_R_WATT == ST_R_SWR + 1 && st_table[ST_R_WATT].key == 673 && st_table[ST_R_WATT].group == st_table[ST_R_SWR].group
          && st_table[ST_R_WATT].lo == 1 && st_table[ST_R_WATT].hi == 50
          && st_table[ST_R_SWR].key == 426 && st_table[ST_R_TOT].key == 437, "watt protection beside the SWR trip, id 673");
    /* watt-protect fix round: the help says it needs the meter scale set (at scale 100 it acts above the setting) */
    CHECK(strstr(st_table[ST_R_WATT].help, "shown watts") && strstr(st_table[ST_R_WATT].help, "Always on")
          && !strstr(st_table[ST_R_WATT].help, "Power meter scale"),   /* meter-fit-2: the curve, no scale to set */
          "watt protection help says it acts at the shown watts: %s", st_table[ST_R_WATT].help);
    /* meter-fit-2: the scale moved to 988; a value stored at 876 for the old low meter (1300 %, say) is never read */
    CHECK(st_table[ST_R_METER_SCALE].key == 988 && !strcmp(st_table[ST_R_METER_SCALE].label, "Power meter scale"),
          "the meter scale at store id 988: %u", st_table[ST_R_METER_SCALE].key);
    for (unsigned r = 0; r < ST_ROWS; r++)
        CHECK(st_table[r].key != 876, "row %u: 876 (the old meter scale) is no row's", r);
    for (unsigned r = 0; r < ST_ROWS; r++)
        CHECK(st_table[r].key != 672 && st_table[r].key != 674, "row %u: 672 and 674 are no row's", r);
    st_text(ST_R_MIC_SRC, 3, t, sizeof t);
    CHECK(!strcmp(t, "USB audio"), "TX audio: 3 is USB: '%s'", t);
    CHECK(st_table[ST_R_TX_EQ1K].key == st_table[ST_R_TX_EQ500].key + 1 && st_table[ST_R_TX_EQ2K].key == st_table[ST_R_TX_EQ500].key + 2
          && st_table[ST_R_TX_TREBLE].key == st_table[ST_R_TX_BASS].key + 1, "TX EQ: store ids in a row");
    st_text(ST_R_TX_COMP, 0, t, sizeof t);
    CHECK(!strcmp(t, "off") && st_clamp(ST_R_TX_COMP, 11) == 10, "TX compressor: off, 1-10: '%s'", t);
}

static int32_t t_clock;
int32_t st_clock_src(void) { return t_clock; }   /* settings-time: settings.c's weak one replaced */
static void test_time(void)
{   /* settings-time: group 7's Time, UHSDR's RTC Hour, Min, Seconds; the page shows them while the clock is set by hand alone */
    static const unsigned r[] = { ST_R_TIME_H, ST_R_TIME_M, ST_R_TIME_S };
    static const int32_t hi[] = { 23, 59, 59 };
    for (unsigned k = 0; k < 3; k++) {
        const st_entry_t *e = &st_table[r[k]];
        CHECK(r[k] == ST_R_TZ + 1 + k && e->group == 6 && e->kind == ST_NUM && e->flags == ST_F_HAND && e->lo == 0 && e->hi == hi[k]
              && e->step == 1 && e->mul == 1 && e->key == ST_KEY_NONE + 27 + k && st_find(e->key) == (int)r[k], "Time row %u", k);
        for (int32_t c = 0; c < 3; c++) {
            t_clock = c;
            CHECK(st_shown(r[k]) == (c == 2) && st_shown(ST_R_CLOCK) && st_shown(ST_R_TZ), "Time row %u with the clock %d", k, (int)c);
        }
    }
    t_clock = 0;
}

/* menu-out-fix-5: the last ROW_NEXT fields as rows, found by label: store id (0: none of its own), group, kind, range,
   TX flag, choices and help */
static void test_rownext(void)
{
    static const struct { const char *label; unsigned key; uint8_t group, kind; int32_t lo, hi; int tx; unsigned n; const char *first; } w[] = {
        { "TX carrier colour", 90, 0, ST_LIST, 0, 18, 0, 19, "white" },
        { "S-meter attack", 412, 0, ST_NUM, 1, 100, 0, 0, NULL },
        { "S-meter decay", 0, 0, ST_NUM, 1, 100, 0, 0, NULL },
        { "TX meter", 156, 0, ST_LIST, 0, 2, 0, 3, "SWR" },
        { "AM on Mode", 152, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "CW on Mode", 0, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "Digital on Mode", 0, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "CW noise cut", 430, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "CW spike cut", 0, 4, ST_LIST, 0, 2, 0, 3, "off" },
        { "CW 3 Goertzel", 0, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "CW tune helper", 0, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "CW decoder LED", 0, 4, ST_ONOFF, 0, 1, 0, 0, NULL },
        { "TX audio filter", 363, 2, ST_LIST, 0, 3, 1, 4, "standard" },
    };
    for (unsigned i = 0; i < sizeof w / sizeof w[0]; i++) {
        int r = -1;
        for (unsigned j = 0; j < ST_ROWS && r < 0; j++)
            if (strcmp(st_table[j].label, w[i].label) == 0) r = (int)j;
        CHECK(r >= 0, "row \"%s\" in the table", w[i].label);
        if (r < 0)
            continue;
        const st_entry_t *e = &st_table[r];
        CHECK((w[i].key ? e->key == w[i].key : e->key >= ST_KEY_NONE) && e->group == w[i].group && e->kind == w[i].kind
              && e->lo == w[i].lo && e->hi == w[i].hi && !!(e->flags & ST_F_TX) == w[i].tx && e->help[0] != 0,
              "row \"%s\": store id, group, kind, range, TX flag, help", w[i].label);
        if (w[i].n)
            CHECK(st_choices((unsigned)r) == w[i].n && strcmp(e->opt[0], w[i].first) == 0, "row \"%s\": %u choices from %s", w[i].label, w[i].n, w[i].first);
    }
}

/* mode-rows (the owner's Q108 and Q111, 22 Dec 2026): SAM on Mode on no page of the PMR-171 (SAM is reached by
   holding MODE in AM, which doesn't read it), its bit kept; fm-recall (the owner's Q114): FM on Mode on no page either, its bit kept (channel recall
   into FM no longer reads it); AM on Mode on in a fresh store */
static void test_moderows(void)
{
    int sam = -1, fm = -1, am = -1;
    for (unsigned j = 0; j < ST_ROWS; j++) {
        if (strcmp(st_table[j].label, "AM on Mode") == 0) am = (int)j;   /* am-fm-always (the owner, 22 Dec 2026) */
        if (strcmp(st_table[j].label, "SAM on Mode") == 0) sam = (int)j;
        if (strcmp(st_table[j].label, "FM on Mode") == 0) fm = (int)j;
    }
    CHECK(sam >= 0 && st_table[sam].models == ST_M_NONE, "SAM on Mode on no model's page");
    CHECK(fm >= 0 && st_table[fm].models == ST_M_NONE, "FM on Mode on no model's page");
    CHECK(am >= 0 && st_table[am].models == ST_M_NONE, "AM on Mode on no model's page");
    uint16_t idx[ST_ROWS];
    const unsigned n = st_rows(4, ST_M_PMR171, idx, ST_ROWS);
    for (unsigned i = 0; i < n; i++)
        CHECK((int)idx[i] != sam && (int)idx[i] != fm && (int)idx[i] != am, "SAM, FM and AM on Mode not in the Modes group's rows: %u", i);
    char *c = slurp("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c");
    CHECK(c && strstr(c, "EEPROM_AM_MODE_DISABLE,&ts.demod_mode_disable,0,0,7}") != NULL,
          "the store's mode bits default to 0: AM, CW and Digital on Mode on");
}

/* menu-out-fix-7: FLAGS1, FLAGS2 and EXPFLAGS1 bits the image reads, a row each, found by label: store id (0: none of its own),
   group, on/off, TX flag, help */
static void test_flagrows(void)
{
    static const struct { const char *label; unsigned key; uint8_t group; int tx; } w[] = {
        { "Knobs follow TX", 0, 0, 0 },
        { "SSB TX filter", 170, 2, 1 }, { "AM TX filter", 0, 2, 1 }, { "TX mutes line out", 0, 2, 1 },
        { "Dynamic tuning", 0, 3, 0 }, { "Smooth tuning", 427, 3, 0 },
        { "FM on Mode", 0, 4, 0 }, { "SAM on Mode", 0, 4, 0 },
        { "CAT in sandbox", 0, 7, 0 },
    };
    for (unsigned i = 0; i < sizeof w / sizeof w[0]; i++) {
        int r = -1;
        for (unsigned j = 0; j < ST_ROWS && r < 0; j++)
            if (strcmp(st_table[j].label, w[i].label) == 0) r = (int)j;
        CHECK(r >= 0, "flag row \"%s\" in the table", w[i].label);
        if (r < 0)
            continue;
        const st_entry_t *e = &st_table[r];
        CHECK((w[i].key ? e->key == w[i].key : e->key >= ST_KEY_NONE) && e->group == w[i].group && e->kind == ST_ONOFF
              && e->lo == 0 && e->hi == 1 && !!(e->flags & ST_F_TX) == w[i].tx && e->help[0] != 0,
              "flag row \"%s\": store id, group, on/off, TX flag, help", w[i].label);
    }
    /* menu-out-fix-8: the band power scales are HELD (off, a band's calibration counts 4 times): no row by their labels
       or FLAGS2's id; the rows check fails a row for either bit by the glue naming it */
    for (unsigned j = 0; j < ST_ROWS; j++)
        CHECK(!strstr(st_table[j].label, "band scale") && st_table[j].key != 298u, "row %u: no band power scale row", j);
}

/* dead-keys: a key panel's Settings row (UK_SRC_SET) has the Settings row's range */
static void test_uk_set_rows(void)
{
    static const uint8_t ps[] = { UK_P_AF, UK_P_CTCSS, UK_P_USBA };
    unsigned n = 0;
    for (unsigned i = 0; i < sizeof ps; i++) {
        const uk_panel_t *p = uk_panel(ps[i]);
        for (unsigned r = 0; r < p->nrows; r++) {
            if (p->row[r].src != UK_SRC_SET) continue;
            const int row = st_find(uk_set_key(p->row[r].ctl));
            CHECK(row >= 0, "dead-keys");
            if (row < 0) continue;
            CHECK(st_clamp((unsigned)row, p->row[r].lo - 1000) == p->row[r].lo, "dead-keys");
            CHECK(st_clamp((unsigned)row, p->row[r].hi + 1000) == p->row[r].hi, "dead-keys");
            n++;
        }
    }
    CHECK(n == 5, "dead-keys");   /* the burst's length since stock-small M15 */
}

/* small-fixes: the daylight and seconds rows, and the clock as shown */
static void test_clock_rows(void)
{
    char t[12];
    CHECK(st_table[ST_R_DST].key == 874 && st_table[ST_R_DST].kind == ST_ONOFF && st_table[ST_R_DST].group == st_table[ST_R_TZ].group, "clock 1");
    CHECK(st_table[ST_R_SECS].key == 875 && st_table[ST_R_SECS].kind == ST_ONOFF && st_table[ST_R_TIME_H].key == ST_KEY_NONE + 27, "clock 2");
    st_clock_text(t, sizeof t, 23, 30, 5, -14, 1, 1);   /* Newfoundland -3:30, daylight: -2:30 */
    CHECK(!strcmp(t, "21:00:05"), "clock 3");
    st_clock_text(t, sizeof t, 23, 30, 5, -14, 0, 0);
    CHECK(!strcmp(t, "20:00"), "clock 4");
    st_clock_text(t, sizeof t, 0, 10, 59, -16, 1, 1);   /* west past midnight: the day before */
    CHECK(!strcmp(t, "21:10:59"), "clock 5");
    st_clock_text(t, sizeof t, 23, 50, 0, 0, 1, 1);     /* daylight past midnight, east */
    CHECK(!strcmp(t, "00:50:00"), "clock 6");
    st_clock_text(t, 6, 12, 0, 0, 0, 0, 1);              /* a 6-byte field: cut to hh:mm */
    CHECK(!strcmp(t, "12:00"), "clock 7");
    CHECK(st_zone_q(-16, 1) == -12 && st_zone_q(-16, 0) == -16, "clock 8");
}

/* usb-gain-fix: the Line in gain row's text from the glue, which shows "set by computer" with USB audio */
static void test_usb_line_gain(void)
{
    CHECK(st_table[ST_R_LINE_GAIN].flags & ST_F_GLUE, "Line in gain: its text from the glue");
    CHECK(st_table[ST_R_LINE_GAIN].flags & ST_F_TX, "Line in gain: still a TX row");
    CHECK(st_table[ST_R_LINE_GAIN].lo == 3 && st_table[ST_R_LINE_GAIN].hi == 31, "Line in gain: the codec's range");
}

static int32_t test_top;
int32_t st_step_top(void) { return test_top; }   /* steps-30-fix-4: the glue's hook */

/* steps-30-fix-4 (#214 review point 6): Tune power offers steps up to the board's top only */
static void test_tune_top(void)
{
    test_top = 25;
    CHECK(st_step(ST_R_TUNE_PWR, 30, 1) == 5 && st_step(ST_R_TUNE_PWR, 5, -1) == 30 && st_clamp(ST_R_TUNE_PWR, 2) == 5,
          "tune power held at a top of 25");
    test_top = 30;
    CHECK(st_step(ST_R_TUNE_PWR, 30, 1) == 0 && st_clamp(ST_R_TUNE_PWR, 2) == 2, "tune power to 30");
    test_top = 0;
    CHECK(st_step(ST_R_TUNE_PWR, 30, 1) == 0, "tune power, no top");
    /* fix-214-lo: the advertised range is the one st_clamp keeps; FM's top of 25 on a top-30 board advertises 5-30 */
    test_top = 25;
    CHECK(st_lo(ST_R_TUNE_PWR) == 5 && st_hi(ST_R_TUNE_PWR) == 30 && st_clamp(ST_R_TUNE_PWR, 0) == 5,
          "tune power in FM: advertised 5-30, a set of 0 reads 5");
    test_top = 30;
    CHECK(st_lo(ST_R_TUNE_PWR) == 0 && st_hi(ST_R_TUNE_PWR) == 30 && st_clamp(ST_R_TUNE_PWR, 0) == 0,
          "tune power outside FM on a top-30 board: advertised 0-30");
    static const int32_t tops[] = { 0, 25, 30 };
    for (unsigned t = 0; t < sizeof tops / sizeof tops[0]; t++) {
        test_top = tops[t];
        for (unsigned row = 0; row < ST_ROWS; row++)
            CHECK(st_clamp(row, INT32_MIN / 2) == st_lo(row) && st_clamp(row, INT32_MAX / 2) == st_hi(row)
                  && st_lo(row) <= st_hi(row), "row %u: advertised range is the clamp's at top %d", row, (int)tops[t]);
    }
    test_top = 0;
    CHECK(st_lo(ST_ROWS) == 0 && st_hi(ST_ROWS) == 0, "no row, no range");
}

/* pwr-watts-top30: the power table's point step stops at the board's top */
static int32_t test_pt_top;
int32_t st_point_step_top(void) { return test_pt_top; }
static void test_point_step_top(void)
{
    test_pt_top = 25;
    CHECK(st_clamp(ST_R_PT_STEP, 30) == 25 && st_step(ST_R_PT_STEP, 25, 1) == 25, "point step held at 25");
    test_pt_top = 30;
    CHECK(st_clamp(ST_R_PT_STEP, 30) == 30 && st_step(ST_R_PT_STEP, 30, 1) == 30 && st_clamp(ST_R_PT_STEP, 31) == 30,
          "point step to 30");
    /* fix-214-lo-2: Point step's reported top is the one st_clamp keeps (the SETTING reply's max) */
    test_pt_top = 25;
    CHECK(st_lo(ST_R_PT_STEP) == st_clamp(ST_R_PT_STEP, INT32_MIN / 2) && st_hi(ST_R_PT_STEP) == 25,
          "point step on a top-25 board: reported top 25");
    static const int32_t tops[] = { 0, 25, 30 };
    for (unsigned p = 0; p < sizeof tops / sizeof tops[0]; p++)
        for (unsigned t = 0; t < sizeof tops / sizeof tops[0]; t++) {
            test_pt_top = tops[p];
            test_top = tops[t];
            for (unsigned row = 0; row < ST_ROWS; row++)
                CHECK(st_clamp(row, INT32_MIN / 2) == st_lo(row) && st_clamp(row, INT32_MAX / 2) == st_hi(row)
                      && st_lo(row) <= st_hi(row), "row %u: reported range is the clamp's at point top %d, step top %d",
                      row, (int)tops[p], (int)tops[t]);
        }
    test_pt_top = 0;
    test_top = 0;
}

/* fix-344-3: SET_DESC's choices are the SETTING reply's range, st_lo to st_hi, so a client's choice n is the value
 * st_lo + n and its name is that value's own (Tune power in FM on a top-30 board: 5-30, choice 0 "25") */
static void test_desc_live(void)
{
    static const int32_t tops[] = { 0, 25, 30 };
    for (unsigned p = 0; p < sizeof tops / sizeof tops[0]; p++)
        for (unsigned t = 0; t < sizeof tops / sizeof tops[0]; t++) {
            test_pt_top = tops[p];
            test_top = tops[t];
            for (unsigned row = 0; row < ST_ROWS; row++) {
                const st_entry_t *e = &st_table[row];
                if (!e->opt)
                    continue;
                const int32_t lo = st_lo(row), want = st_hi(row) - lo + 1;
                unsigned from = 0, rounds = 0, count = 0;
                do {
                    struct st_desc d;
                    st_desc(row, lo, from, 64, &d);
                    count = d.count;
                    unsigned k = 0;
                    for (unsigned i = 0; i < d.names_len; i += 1u + d.names[i], k++) {
                        const char *name = e->opt[lo - e->lo + (int32_t)(from + k)];
                        CHECK(d.names[i] == strlen(name) && memcmp(d.names + i + 1, name, d.names[i]) == 0,
                              "row %u, tops %d/%d: choice %u is value %ld's name %s", row, (int)tops[p], (int)tops[t],
                              from + k, (long)(lo + (int32_t)(from + k)), name);
                    }
                    if (k == 0)
                        break;
                    from += k;
                } while (from < count && ++rounds < 64);
                CHECK((int32_t)count == want && from == count, "row %u, tops %d/%d: %u choices of %ld, %u sent", row,
                      (int)tops[p], (int)tops[t], count, (long)want, from);
            }
        }
    /* Tune power by name, as the radio shows each value: in FM (top 25) and outside it (top 30) */
    for (unsigned t = 1; t < sizeof tops / sizeof tops[0]; t++) {
        test_top = tops[t];
        struct st_desc d;
        st_desc(ST_R_TUNE_PWR, 10, 0, 1024, &d);
        const int32_t lo = st_lo(ST_R_TUNE_PWR);
        CHECK(d.count == st_hi(ST_R_TUNE_PWR) - lo + 1 && lo == 30 - tops[t], "tune power at top %d: %u choices from %ld",
              (int)tops[t], d.count, (long)lo);
        unsigned k = 0;
        for (unsigned i = 0; i < d.names_len; i += 1u + d.names[i], k++) {
            char shown[40];
            st_text(ST_R_TUNE_PWR, lo + (int32_t)k, shown, sizeof shown);
            CHECK(d.names[i] == strlen(shown) && memcmp(d.names + i + 1, shown, d.names[i]) == 0,
                  "tune power at top %d: choice %u is value %ld, shown %s", (int)tops[t], k, (long)(lo + (int32_t)k), shown);
        }
        CHECK(k == d.count && d.names[0] == strlen(tops[t] == 25 ? "25" : "30")
              && memcmp(d.names + 1, tops[t] == 25 ? "25" : "30", d.names[0]) == 0,
              "tune power at top %d: all %u choices, the first the live lowest's", (int)tops[t], k);
    }
    test_top = 0;
}

int main(void)
{
    test_desc_live();
    test_usb_line_gain();
    test_tune_top();
    test_point_step_top();
    test_clock_rows();
    test_uk_set_rows();
    test_time();
    test_sound();
    test_transmit();
    test_s1();
    test_tz();
    test_display();
    test_rownext();
    test_flagrows();
    test_moderows();
    test_desc();
    test_table();
    test_text();
    test_preamp();
    test_dsp_rows();
    test_tx();
    test_text_kind();
    test_model_name();
#ifdef ST_FORK
    test_fonts();
    test_fork();
    test_hop();
#else
    printf("test_settings: no fork: fonts and the store's descriptor not checked\n");
#endif
    printf("test_settings: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
