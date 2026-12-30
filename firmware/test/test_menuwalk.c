/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "menuwalk.h"
#include "oproto.h"   /* OPE_LISTEN_ONLY (fix-347-2) */
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* top: group 1, group 2, item 5; group 1: item 7, separator, info 2; group 2: text, group 1 again, group 2 itself */
static const struct mw_desc g0[] = { {0, MW_GROUP, 1, 0}, {0, MW_GROUP, 2, 0}, {0, MW_ITEM, 5, 0}, {0, MW_STOP, 0, 0} };
static const struct mw_desc g1[] = { {1, MW_ITEM, 7, 0}, {1, MW_SEP, 0, 0}, {1, MW_INFO, 2, 0}, {1, MW_STOP, 0, 0} };
static const struct mw_desc g2[] = { {2, MW_TEXT, 0, 0}, {2, MW_GROUP, 1, 0}, {2, MW_GROUP, 2, 0}, {2, MW_STOP, 0, 0} };
static const struct mw_desc *const gs[] = { g0, g1, g2 };

static bool get(void *ctx, uint16_t g, uint16_t i, struct mw_desc *d)
{
    (void)ctx;
    if (g > 2 || gs[g][i].kind == MW_STOP) return false;
    *d = gs[g][i];
    return true;
}

/* menu-out: the glue lists no UHSDR item, and the TX rows those items became keep the TX flag. */
static void test_lists(void)
{
    static char src[65536];
    FILE *f = fopen("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_menu_glue.c", "r");
    if (!f) { printf("menuwalk lists: skipped, no fork\n"); return; }
    src[fread(src, 1, sizeof src - 1, f)] = 0;
    fclose(f);
    /* menu-out: UHSDR's items no longer go over the link, so the glue has no tx_ids or action_ids for them;
     * the TX ones that became rows keep the TX flag, so SET_VALUE still waits for receive */
    CHECK(strstr(src, "tx_ids[]") == NULL && strstr(src, "action_ids[]") == NULL && strstr(src, "UiMenu_UpdateItem") == NULL);
    CHECK(strstr(src, "MenuDescriptor") == NULL && strstr(src, "groups[") == NULL);
    CHECK((mw_row_flags(ST_R_FM_DEV) & MW_MF_TX) && (mw_row_flags(ST_R_FM_TONE_TX) & MW_MF_TX) && (mw_row_flags(ST_R_SWR) & MW_MF_TX));
    CHECK(mw_can_change(MW_K_NUMBER, 0x03u, true) == MW_ERR_BUSY);   /* a tx_ids item (flag 2) during TX */
    CHECK(mw_can_change(MW_K_LIST, 0x03u, true) == MW_ERR_BUSY);
    CHECK(mw_can_change(MW_K_NUMBER, 0x03u, false) == 0);
    CHECK(mw_can_change(MW_K_ACTION, 0x01u, false) == MW_ERR_BAD);   /* an action_ids item: never run */
}

/* A flood of SET_VALUEs during TX, as the glue's passes run them: each pass under the caps,
 * every set done and replied, none dropped. */
static void test_flood(void)
{
    enum { SETS = 40, SPAN = 300 };
    struct mw_set s = { 0 };
    int32_t v = 0;
    unsigned sent = 0, replies = 0, passes = 0, worst_steps = 0, worst_frames = 0, total = 0;
    while (replies < SETS && passes < 100000u) {
        unsigned left = mw_pass_steps(true), steps = 0, frames = 0;
        passes++;
        for (;;) {
            if (s.on) {
                for (int d; left && (d = mw_set_next(&s, v)) != 0; left--, steps++)
                    v += d;
                if (s.on)
                    break;                      /* on next pass; the frames behind it wait */
                replies++;
                continue;
            }
            if (sent == SETS || frames == MW_PASS_FRAMES)
                break;
            frames++;
            mw_set_start(&s, v, sent++ % 2 ? 0 : SPAN);
        }
        total += steps;
        if (steps > worst_steps) worst_steps = steps;
        if (frames > worst_frames) worst_frames = frames;
    }
    CHECK(replies == SETS && total == SETS * SPAN && v == 0);
    CHECK(worst_steps <= MW_PASS_STEPS_TX && worst_frames <= MW_PASS_FRAMES);
    CHECK(passes >= SETS * SPAN / MW_PASS_STEPS_TX);   /* spread over passes */
    CHECK(mw_pass_steps(false) == MW_PASS_STEPS && MW_PASS_STEPS < MW_SET_MAX);
}

/* SET_STEP frames of 127 steps during TX (link-fixes C): each pass under the cap, the SWR
 * trip's tick (the main loop's, after the pass) never skipped, every step run. */
static void test_steps(void)
{
    enum { FRAMES = 8 };
    struct mw_set s = { 0 };
    int32_t v = 0;
    unsigned sent = 0, replies = 0, passes = 0, ticks = 0, worst = 0, first_passes = 0;
    while (replies < FRAMES && passes < 1000u) {
        unsigned left = mw_pass_steps(true), steps = 0;
        passes++;
        for (;;) {
            if (s.on) {
                for (int d; left && (d = mw_set_next(&s, v)) != 0; left--, steps++)
                    v += d;
                if (s.on)
                    break;
                if (++replies == 1)
                    first_passes = passes;
                continue;
            }
            if (sent == FRAMES)
                break;
            mw_step_start(&s, sent++ % 2 ? -127 : 127);
        }
        ticks++;                                /* Pmr171TxProtect_Tick after the pass */
        if (steps > worst) worst = steps;
    }
    CHECK(replies == FRAMES && v == 0 && worst <= MW_PASS_STEPS_TX && ticks == passes);
    CHECK(first_passes == (127 + MW_PASS_STEPS_TX - 1) / MW_PASS_STEPS_TX);   /* one frame: 8 passes */
    CHECK(passes >= FRAMES * 127 / MW_PASS_STEPS_TX);
    mw_step_start(&s, 0);
    CHECK(!s.on && mw_set_next(&s, 0) == 0);
    mw_step_start(&s, -3);
    CHECK(mw_set_next(&s, 0) == -1 && mw_set_next(&s, 0) == -1 && mw_set_next(&s, 0) == -1
          && mw_set_next(&s, 0) == 0 && !s.on);
    mw_set_start(&s, 0, 2);
    CHECK(!s.steps && mw_set_next(&s, 0) == 1);   /* a SET_VALUE after a SET_STEP: by value again */
}

/* noise-tools-4: the DSP key's states and rows 564-565 as MENU_BASE items SET_VALUE reaches */
static int read_src(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    buf[fread(buf, 1, n - 1, f)] = 0;
    fclose(f);
    return 1;
}

/* fix-376-4: the FT-817 clone is out: no row, label or link id leads to it, its rows and its code are gone, and
 * on this radio nothing opens UHSDR's own menu, whose position is kept in RAM only (0 at start) */
static void test_no_clone(void)
{
    static char b[1u << 20];
    static const char *const src[] = { "../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c", "../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu.c",
        "../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_internal.h", "../uhsdr/mchf-eclipse/drivers/cat/cat_driver.c",
        "../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_ft817.c", "../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.c" };
    struct mw_all it;
    struct mw_entry e;
    int rows = 0;
    mw_all_begin(&it, ST_M_PMR171);
    while (mw_all_next(&it, &e)) {
        const char *l = e.row >= 0 ? st_table[e.row].label : ((const st_group_t *)e.d.ref)->name;
        rows++;
        CHECK(!l || (!strstr(l, "Clone") && !strstr(l, "clone") && !strstr(l, "CLONE")));
    }
    CHECK(rows > 100);
    for (unsigned i = 0; i < sizeof src / sizeof *src; i++) {
        if (!read_src(src[i], b, sizeof b)) return;     /* no ../uhsdr */
        CHECK(!strstr(b, "CLONE") && !strstr(b, "Clone"));
    }
    if (!read_src("../uhsdr/mchf-eclipse/drivers/ui/ui_driver.c", b, sizeof b)) return;
    const char *open = strstr(b, "ts.menu_mode = true"), *gate = strstr(b, "#ifndef PMR171_BOARD   /* menu-out: hold MENU then 0 opened it");
    CHECK(open && gate && gate < open && !strstr(open + 1, "ts.menu_mode = true"));
    CHECK(open && gate && strstr(gate, "#endif") > open);
}

static void test_noise_items(void)
{
    static char st[262144], mn[262144];
    if (!read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c", st, sizeof st)
        || !read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu.c", mn, sizeof mn)) {
        printf("menuwalk noise items: skipped, no fork\n");
        return;
    }
    static const char *const item[][2] = { { "MENU_PMR171_NOTCH_FREQ", "DSP Notch Freq" },
        { "MENU_PMR171_DSP_MODE", "DSP Mode" }, { "MENU_PMR171_DSP_NB", "DSP NB" } };
    char want[128];
    for (unsigned i = 0; i < sizeof item / sizeof *item; i++) {
        snprintf(want, sizeof want, "{ MENU_BASE, MENU_ITEM, %s, NULL, \"%s\"", item[i][0], item[i][1]);
        if (!strstr(st, want)) printf("no menu item: %s\n", want);
        CHECK(strstr(st, want) != NULL);
        snprintf(want, sizeof want, "case %s:", item[i][0]);
        CHECK(strstr(mn, want) != NULL);
    }
    /* the mode goes the DSP key's way, so ts.dsp.active changes and NOISE_STATE follows */
    const char *m = strstr(mn, "case MENU_PMR171_DSP_MODE:");
    const char *e = m ? strstr(m, "break;") : NULL;
    const char *u = m ? strstr(m, "UiDriver_UpdateDSPmode(") : NULL;
    CHECK(u && e && u < e);
    const char *nb = strstr(mn, "case MENU_PMR171_DSP_NB:");
    const char *nbe = nb ? strstr(nb, "break;") : NULL;
    const char *nbf = nb ? strstr(nb, "DSP_NB_ENABLE") : NULL;
    CHECK(nbf && nbe && nbf < nbe);
    /* settings-move-3: NR type, notch width, LMS gain and NB time left the UHSDR menu for the settings
     * table (Receive); NR type's and notch width's cases stay for the mode panel, LMS gain's and NB time's go
     * (their setters, and review-25 finding 1's "no EQ band moves", are counted by panelsim's set scene) */
    CHECK(strstr(st, "MENU_ITEM, MENU_PMR171_NR_TYPE,") == NULL && strstr(st, "MENU_ITEM, MENU_PMR171_NOTCH_BW,") == NULL);
    CHECK(strstr(mn, "case MENU_PMR171_NR_TYPE:") != NULL && strstr(mn, "case MENU_PMR171_NOTCH_BW:") != NULL);
    CHECK(strstr(st, "MENU_PMR171_LMS_GAIN") == NULL && strstr(st, "MENU_PMR171_NB_TC") == NULL);
    CHECK(strstr(mn, "case MENU_PMR171_LMS_GAIN:") == NULL && strstr(mn, "case MENU_PMR171_NB_TC:") == NULL);
    static char tb[65536];
    CHECK(read_src("settings/settings.c", tb, sizeof tb));
    CHECK(strstr(tb, "{ 563, 3, ST_LIST") && strstr(tb, "\"NR type\"") && strstr(tb, "{ 648, 3, ST_NUM") && strstr(tb, "\"Notch width\"")
          && strstr(tb, "{ 564, 3, ST_NUM") && strstr(tb, "\"LMS gain\"") && strstr(tb, "{ 565, 3, ST_NUM") && strstr(tb, "\"NB time\""));
    /* settings-move-4: the edges, band pull, keep out-of-band and the RX filter model left the UHSDR menu for the
     * table (Receive), items and cases both; their setters are counted by panelsim's set scene */
    static const char *const gone[] = { "MENU_PMR171_RX_EDGE_LO", "MENU_PMR171_RX_EDGE_HI", "MENU_PMR171_CW_EDGE_LO",
        "MENU_PMR171_CW_EDGE_HI", "CONFIG_FREQ_MEM_LIMIT_RELAX", "CONFIG_PMR171_RFPATH_MODEL", "CONFIG_PMR171_BAND_PULL",
        "MENU_KEYER_SPEED", "MENU_KEYER_MODE", "MENU_KEYER_WEIGHT", "MENU_SIDETONE_GAIN", "MENU_SIDETONE_FREQUENCY", "MENU_PADDLE_REVERSE", "MENU_CW_TX_RX_DELAY",
        "MENU_CW_DECODER", "MENU_FM_TONE_BURST_MODE", "CONFIG_PMR171_FM_SQL",
        "MENU_CW_DECODER_THRESH", "CONFIG_PMR171_FT8", "CONFIG_PMR171_FT8_WD", "CONFIG_PMR171_OLIVIA_PAIR", "CONFIG_PMR171_OLIVIA_CENTRE",
        "CONFIG_PMR171_DECODER", "CONFIG_PMR171_WEFAX_LPM", "CONFIG_PMR171_WEFAX_IOC" };   /* settings-move-7 */   /* settings-move-6 */   /* settings-move-5: group 5's CW rows */
    for (unsigned i = 0; i < sizeof gone / sizeof *gone; i++) {
        snprintf(want, sizeof want, "MENU_ITEM, %s,", gone[i]);
        CHECK(strstr(st, want) == NULL);
        snprintf(want, sizeof want, "case %s:", gone[i]);
        CHECK(strstr(mn, want) == NULL);
    }
    CHECK(strstr(tb, "{ 656, 3, ST_NUM") && strstr(tb, "{ 657, 3, ST_NUM") && strstr(tb, "{ 658, 3, ST_NUM") && strstr(tb, "{ 659, 3, ST_NUM")
          && strstr(tb, "{ 505, 3, ST_ONOFF") && strstr(tb, "{ ST_KEY_NONE + 3, 3, ST_ONOFF") && strstr(tb, "{ 434, 3, ST_LIST, ST_F_TX"));
    /* settings-move-6: FM's TX tone, RX tone and deviation left the menu for the table; their cases stay, as the
     * FM panel's Deviation, TX tone and RX tone run them (pmr171_menu_glue.c mode_items) */
    static const char *const kept[] = { "MENU_FM_GEN_SUBAUDIBLE_TONE", "MENU_FM_DET_SUBAUDIBLE_TONE", "MENU_FM_DEV_MODE" };
    for (unsigned i = 0; i < sizeof kept / sizeof *kept; i++) {
        snprintf(want, sizeof want, "MENU_ITEM, %s,", kept[i]);
        CHECK(strstr(st, want) == NULL);
        snprintf(want, sizeof want, "case %s:", kept[i]);
        CHECK(strstr(mn, want) != NULL);
    }
    CHECK(strstr(tb, "{ 404, 4, ST_ONOFF") && strstr(tb, "{ 304, 4, ST_NUM") && strstr(tb, "{ ST_KEY_NONE + 4, 4, ST_LIST, ST_F_TX")
          && strstr(tb, "{ 302, 4, ST_LIST, ST_F_TX") && strstr(tb, "{ 307, 4, ST_LIST, 0,") && strstr(tb, "{ 303, 4, ST_LIST, ST_F_TX"));
    CHECK(strstr(tb, "{ 410, 4, ST_NUM, 0, ST_M_NONE, 1, 1000, 50000, 500,"));   /* settings-move-7: the CW threshold */
    CHECK(strstr(tb, "{ 523, 4, ST_LIST, 0,") && strstr(tb, "{ 524, 4, ST_NUM, ST_F_TX,") && strstr(tb, "{ 667, 4, ST_LIST, ST_F_TX,")
          && strstr(tb, "{ 668, 4, ST_NUM, ST_F_TX,") && strstr(tb, "{ 540, 4, ST_LIST, 0,") && strstr(tb, "{ 660, 4, ST_LIST, 0,")
          && strstr(tb, "{ 661, 4, ST_LIST, 0,"));   /* settings-move-7: the digital modes */
}

/* audio-eq-2: the EQ's, the compressor's and the passband's items, each with its
 * case in ui_menu.c, and each new row in the store's table */
static void test_audio_items(void)
{
    static char st[262144], mn[262144], cf[131072];
    if (!read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c", st, sizeof st)
        || !read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu.c", mn, sizeof mn)
        || !read_src("../uhsdr/mchf-eclipse/drivers/ui/ui_configuration.c", cf, sizeof cf)) {
        printf("menuwalk audio items: skipped, no fork\n");
        return;
    }
    static const char *const item[][2] = {
        { NULL, NULL }, /*ITEMS*/ };
    static const char *const row[] = {
        "EEPROM_PMR171_EQ_RX_500, &pmr171_eq_rx[0], 0, PMR171_EQ_MIN, PMR171_EQ_MAX}",
        "EEPROM_PMR171_EQ_RX_1K, &pmr171_eq_rx[1], 0, PMR171_EQ_MIN, PMR171_EQ_MAX}",
        "EEPROM_PMR171_EQ_RX_2K, &pmr171_eq_rx[2], 0, PMR171_EQ_MIN, PMR171_EQ_MAX}",
        "EEPROM_PMR171_EQ_TX_500, &pmr171_eq_tx[0], 0, PMR171_EQ_MIN, PMR171_EQ_MAX}",
        "EEPROM_PMR171_EQ_TX_1K, &pmr171_eq_tx[1], 0, PMR171_EQ_MIN, PMR171_EQ_MAX}",
        "EEPROM_PMR171_EQ_TX_2K, &pmr171_eq_tx[2], 0, PMR171_EQ_MIN, PMR171_EQ_MAX}",
        "EEPROM_PMR171_TX_COMP, &pmr171_tx_comp, 0, 0, PMR171_TX_COMP_MAX}",
        "EEPROM_PMR171_RX_EDGE_LO, &pmr171_rx_edge[0], PMR171_RX_EDGE_LO_DEF, 0, 1000}",
        "EEPROM_PMR171_RX_EDGE_HI, &pmr171_rx_edge[1], PMR171_RX_EDGE_HI_DEF, 1000, 5000}",
        "EEPROM_PMR171_CW_EDGE_LO, &pmr171_rx_edge[2], PMR171_CW_EDGE_LO_DEF, 0, 1500}",
        "EEPROM_PMR171_CW_EDGE_HI, &pmr171_rx_edge[3], PMR171_CW_EDGE_HI_DEF, 200, 2000}",
        "EEPROM_PMR171_WEFAX_LPM, &pmr171_wefax_lpm, PMR171_WEFAX_LPM_DEFAULT, 0, PMR171_WEFAX_LPM_MAX}",
        "EEPROM_PMR171_WEFAX_IOC, &pmr171_wefax_ioc, 0, 0, PMR171_WEFAX_IOC_MAX}",
        /*ROWS*/ };
    char want[160];
    for (unsigned i = 0; i < sizeof item / sizeof *item; i++) {
        if (!item[i][0]) continue;   /* the sentinel: an item added after it is still checked */
        snprintf(want, sizeof want, "{ MENU_BASE, MENU_ITEM, %s, NULL, \"%s\"", item[i][0], item[i][1]);
        if (!strstr(st, want)) printf("no menu item: %s\n", want);
        CHECK(strstr(st, want) != NULL);
        snprintf(want, sizeof want, "case %s:", item[i][0]);
        CHECK(strstr(mn, want) != NULL);
    }
    /* settings-move-1: the RX EQ's five items left the UHSDR menu for the settings table (Sound) */
    static char tb[65536];
    CHECK(strstr(st, "MENU_PMR171_EQ_RX_") == NULL);
    CHECK(read_src("settings/settings.c", tb, sizeof tb));
    CHECK(strstr(tb, "{ 649, 1, ST_NUM") && strstr(tb, "{ 650, 1, ST_NUM") && strstr(tb, "{ 651, 1, ST_NUM"));
    CHECK(strstr(tb, "\"RX bass\"") && strstr(tb, "\"RX treble\"") && strstr(tb, "\"RX EQ 500 Hz\"") && strstr(tb, "\"RX EQ 1 kHz\"") && strstr(tb, "\"RX EQ 2 kHz\""));
    /* settings-move-2: group 3's thirteen items left the UHSDR menu, and their cases with them, for the table
       (Transmit); Mic gain's case stays, the mode panel's Mic gain sets through it */
    static const char *const tx_gone[] = { "MENU_MIC_GAIN", "MENU_LINE_GAIN", "MENU_PMR171_TX_COMP", "MENU_PMR171_EQ_TX_BASS",
        "MENU_PMR171_EQ_TX_TREBLE", "MENU_PMR171_EQ_TX_500", "MENU_PMR171_EQ_TX_1K", "MENU_PMR171_EQ_TX_2K", "CONFIG_PMR171_TOT_TIMER",
        "CONFIG_TUNE_POWER_LEVEL", "MENU_MIC_LINE_MODE", "CONFIG_PMR171_VOX_EN", "CONFIG_PMR171_VOX_THRESHOLD" };
    for (unsigned i = 0; i < sizeof tx_gone / sizeof *tx_gone; i++) {
        snprintf(want, sizeof want, "MENU_ITEM, %s,", tx_gone[i]);
        if (strstr(st, want)) printf("still in the menu: %s\n", tx_gone[i]);
        CHECK(strstr(st, want) == NULL);
        snprintf(want, sizeof want, "case %s:", tx_gone[i]);
        CHECK((strstr(mn, want) != NULL) == (i == 0));
    }
    CHECK(strstr(tb, "{ 437, 2, ST_LIST") && strstr(tb, "{ 652, 2, ST_NUM") && strstr(tb, "{ 655, 2, ST_NUM") && strstr(tb, "{ 506, 2, ST_ONOFF"));
    /* settings-move-7 review finding 1: the CW threshold (to 50000) is saved unsigned, or a value over 32767
     * comes back as 32000 at the next boot */
    CHECK(strstr(cf, "{ ConfigEntry_UInt32_16, EEPROM_CW_DECODER_THRESH,") != NULL);
    for (unsigned i = 0; i < sizeof row / sizeof *row; i++) {
        if (!strstr(cf, row[i])) printf("no store row: %s\n", row[i]);
        CHECK(strstr(cf, row[i]) != NULL);
    }
}

static void test_sat_list(void)   /* SAT LIST (sat-2): after SAT TRACK, an id after the rest, DEFLT tracks, no interrupt */
{
    static char st[262144], mn[262144], ih[65536], au[524288];
    if (!read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_structure.c", st, sizeof st)
        || !read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu.c", mn, sizeof mn)
        || !read_src("../uhsdr/mchf-eclipse/drivers/ui/menu/ui_menu_internal.h", ih, sizeof ih)
        || !read_src("../uhsdr/mchf-eclipse/drivers/audio/audio_driver.c", au, sizeof au)) {
        printf("menuwalk sat list: skipped, no fork\n");
        return;
    }
    static char gl[524288];   /* settings-g11: SAT TRACK and SAT LIST are table rows; their menu entries and cases are out */
    CHECK(strstr(st, "\"SAT TRACK\"") == NULL && strstr(st, "\"SAT LIST\"") == NULL && strstr(st, "\"GPS FIX\"") == NULL);
    CHECK(strstr(mn, "case CONFIG_PMR171_SAT_LIST:") == NULL && strstr(mn, "case CONFIG_PMR171_SAT_TRACK:") == NULL);
    const char *hold = strstr(ih, "CONFIG_PMR171_HOP_HOLD,"), *id = strstr(ih, "CONFIG_PMR171_SAT_LIST,");
    CHECK(hold && id && id > hold && strstr(ih, "CONFIG_PMR171_SAT_TRACK,") < hold);   /* the ids before it keep their numbers */
    CHECK(st_table[ST_R_SAT_TRACK].kind == ST_ONOFF && st_table[ST_R_SAT_LIST].kind == ST_NUM && (st_table[ST_R_SAT_LIST].flags & ST_F_GLUE)
          && st_table[ST_R_SAT_GO].kind == ST_ACTION && ST_R_SAT_GO == ST_R_SAT_LIST + 1 && st_table[ST_R_SAT_TRACK].group == 10);
    if (read_src("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c", gl, sizeof gl)) {   /* the press tracks the set shown; the row's text its pass */
        const char *go = strstr(gl, "if (r == ST_R_SAT_GO)");
        CHECK(go && strstr(go, "Pmr171Sat_Pick(sat_row)") && strstr(gl, "Pmr171Sat_RowText((uint8_t)v, buf,") && strstr(gl, "sat_row = (uint8_t)(v < c ? v : c ? c - 1 : 0)"));
    }
    CHECK(strstr(au, "Pmr171Sat_") == NULL && strstr(au, "sat_next_pass") == NULL);   /* never in the audio interrupt */
}

/* the settings table, its ids stable, and nothing else (menu-out) */
/* menu-out-fix-9: the table's walk, at most cap entries into out; false when the cap cut it short (entries left) */
static bool walk_table(struct mw_entry *out, unsigned cap, unsigned *n)
{
    struct mw_all a;
    struct mw_entry e;
    mw_all_begin(&a, ST_M_PMR171);
    for (*n = 0; *n < cap && mw_all_next(&a, &out[*n]); (*n)++) {}
    return !mw_all_next(&a, &e);
}

static void test_table(void)
{
    static struct mw_entry all[320], cut[320];   /* menu-out-fix: 213 entries now; menu-out-fix-7: 261, the test's buffer raised */
    struct mw_all a;
    struct mw_entry e;
    unsigned n = 0, rows = 0, groups = 0, seen[ST_ROWS] = { 0 }, total = 0, part = 0;
    uint16_t ids[320], last_group = 0;
    int prev_group = -1;
    bool order = true, parents = true, unique = true;
    CHECK(walk_table(all, sizeof all / sizeof *all, &total));   /* the whole table: a walk the buffer cuts short fails */
    CHECK(total > 1 && !walk_table(cut, total - 1, &part) && part == total - 1);   /* negative: one entry short is caught */
    for (unsigned k = 0; k < total; k++) {
        e = all[k];
        CHECK(e.pos == n);
        for (unsigned j = 0; j < n; j++)
            unique &= ids[j] != e.id;
        ids[n++] = e.id;
        if (e.row == MW_ROW_GROUP) {
            groups++;
            order &= (int)e.d.number > prev_group;
            prev_group = e.d.number;
            last_group = e.id;
            CHECK(e.parent == 0 && e.id == MW_ID_SGROUP + e.d.number + 1u && e.d.kind == MW_GROUP);
        } else if (e.row >= 0) {
            rows++;
            seen[e.row]++;
            parents &= e.parent == last_group && st_table[e.row].group == prev_group;
            CHECK(e.id == (st_table[e.row].key >= ST_KEY_NONE ? st_table[e.row].key : 0x4000u + st_table[e.row].key));
        } else {
            break;
        }
    }
    CHECK(order && parents && unique);
    CHECK(rows == ST_ROWS - 11u && groups == 13);   /* the user's corrections: 178 and 379 hidden */   /* freqcal-hide: 75 hidden too */   /* am-fm-always: AM on Mode on no page */   /* fm-recall: FM on Mode on no page */   /* mode-rows: SAM on Mode on no page */   /* apps-join: Broadcast FM after A-CALL */   /* acall: A-CALL */   /* settings-g7-10: Crypt and hopping */   /* settings-g89: Links and Radio */   /* decoders-mode: 523 and 540 on no page */         /* every row on the PMR-171, once; the 3 empty groups left out */
    for (unsigned r = 0; r < ST_ROWS; r++)
        CHECK(seen[r] == (st_table[r].models ? 1 : 0));
    CHECK(n == rows + groups && n == total);   /* menu-out: the table only, no "UHSDR menu" after it (walk_table: none after) */
    CHECK(mw_all_find(ST_M_PMR171, 0x4000 + 169, &e) && e.row == ST_R_TXLOCK && e.parent == 0xD003);
    CHECK(mw_all_find(ST_M_PMR171, 0x1001, &e) && e.row == ST_R_CWKEYER && e.parent == 0xD005);
    CHECK(!mw_all_find(ST_M_PMR171, 5, &e) && !mw_all_find(ST_M_PMR171, 0xA004, &e) && !mw_all_find(ST_M_PMR171, 0xD00E, &e));   /* apps-join: 0xD00D is Broadcast FM */   /* acall: 0xD00C is A-CALL */   /* menu-out: UHSDR's item, text and group ids are gone */
    CHECK(mw_all_find(ST_M_PMR171, 0x4000 + 671, &e) && e.row == ST_R_MODEL_ASK);   /* owner-asks: the model question's answer */
    CHECK(!mw_all_find(ST_M_PMR171, 0x4000 + 816, &e));   /* apps-join: 814-815 FM presets 9-10 */   /* acall: 675-813 */
    CHECK(mw_all_find(ST_M_PMR171, 0x4000 + 513, &e) && e.row == ST_R_FM_FREQ && e.parent == 0xD00D);   /* apps-join: Broadcast FM is group 13 */
    {   /* apps-join: rows past 255 over the link, by their ids; SET_VALUE and SET_TEXT on them */
        int32_t v = 99;
        CHECK(ST_R_FM_VOL > 255u && mw_all_find(ST_M_PMR171, 0x4000 + 514, &e) && e.row == ST_R_FM_VOL && mw_row_value((unsigned)e.row, false, &v) == 0 && v == 15);
        CHECK(mw_all_find(ST_M_PMR171, 0x4000 + 798, &e) && e.row == ST_R_ACL_TEXT8 && e.parent == 0xD00C && mw_row_kind(ST_R_ACL_TEXT8) == mw_row_kind(ST_R_FT8_STATION));
        CHECK(mw_row_text(ST_R_ACL_TEXT8, true, 32) == 0 && mw_row_text(ST_R_ACL_TEXT8, false, 33) == MW_ERR_BAD);
        CHECK(mw_all_find(ST_M_PMR171, 0x4000 + 685, &e) && e.row == ST_R_ACL_ON8 && !(mw_row_flags(ST_R_ACL_ON8) & MW_MF_TX));
    }
    CHECK(mw_all_find(ST_M_PMR171, 0x4000 + 675, &e) && e.row == ST_R_ACL_MODE && e.parent == 0xD00C);   /* settings-finish: 669 (time zone) and 670 (meter) joined the table; power-limit: 672-674 (the watt limit) */
    mw_all_begin(&a, 0);                /* no row on this model: nothing (menu-out) */
    CHECK(!mw_all_next(&a, &e));

    CHECK(mw_row_kind(ST_R_TXLOCK) == MW_K_ONOFF && mw_row_kind(ST_R_TXRANGE) == MW_K_LIST);
    CHECK(mw_row_kind(ST_R_SWR) == MW_K_NUMBER && mw_row_kind(ST_R_CWKEYER) == MW_K_ACTION);
    CHECK(mw_row_flags(ST_R_TXRANGE) == (MW_MF_ON | MW_MF_TX) && mw_row_flags(ST_R_BRIGHT) == MW_MF_ON);
    int32_t v = 9;
    CHECK(mw_row_value(ST_R_TXRANGE, true, &v) == MW_ERR_BUSY && v == 9);   /* TX rows refused while TX is on or asked for */
    CHECK(mw_row_value(ST_R_TXRANGE, false, &v) == 0 && v == 2);            /* clamped to the table's range */
    v = 0;   /* VOX: off or down is never refused for TX over the link; the glue refuses arming it (settings-move-3-fix) */
    CHECK(mw_row_value(ST_R_VOX, true, &v) == 0 && v == 0 && mw_row_flags(ST_R_VOX) == MW_MF_ON);
    v = 1;
    CHECK(mw_row_value(ST_R_SWR, false, &v) == 0 && v == 2);
    v = 0;
    CHECK(mw_row_value(ST_R_CWKEYER, false, &v) == MW_ERR_BAD && mw_row_value(ST_R_FWUPDATE, false, &v) == MW_ERR_BAD);
    v = 3;
    CHECK(mw_row_steps(ST_R_SWR, false, 20, &v) == 0 && v == 10);           /* a number stops at its end */
    v = 5;
    CHECK(mw_row_steps(ST_R_BRIGHT, false, 2, &v) == 0 && v == 3);          /* reversed: up as shown */
    v = 0;
    CHECK(mw_row_steps(ST_R_TXLOCK, true, 1, &v) == MW_ERR_BUSY && v == 0);
    CHECK(mw_row_steps(ST_R_TXLOCK, false, 0, &v) == MW_ERR_BAD);
    CHECK(mw_row_steps(ST_R_TXLOCK, false, -1, &v) == 0);
    CHECK(mw_row_text(ST_R_TXLOCK, false, 3) == MW_ERR_BAD);
    CHECK(mw_row_text(ST_R_FT8_STATION, false, 16) == 0);   /* settings-move-9: the row's own length, not the wire's 32 */
    CHECK(mw_row_text(ST_R_FT8_STATION, false, 17) == MW_ERR_BAD);
}

static void t_action(void)   /* link-fix: Import channels and Clear channel sets from a link, asked twice */
{
    struct mw_arm a = { 0, 0, 0, 0 };
    const unsigned I = ST_R_CHAN_IMPORT, S = ST_R_CHAN_SETS;
    CHECK(mw_action_step(&a, I, 0, 1, false, 1000) == MW_ACT_ASK && a.on);
    CHECK(mw_action_step(&a, I, 0, 1, false, 1000 + MW_ARM_MS) == MW_ACT_RUN && !a.on);
    CHECK(mw_action_step(&a, I, 0, 1, false, 20000) == MW_ACT_ASK);        /* run once: asks again */
    CHECK(mw_action_step(&a, I, 0, 1, false, 20001 + MW_ARM_MS) == MW_ACT_ASK);   /* too late: asked anew */
    CHECK(mw_action_step(&a, I, 1, 1, false, 40000) == MW_ACT_ASK);        /* another port: its own question */
    CHECK(mw_action_step(&a, S, 1, 1, false, 40001) == MW_ACT_ASK);        /* another row: asked anew */
    CHECK(mw_action_step(&a, S, 1, 1, false, 40002) == MW_ACT_RUN);
    CHECK(mw_action_step(&a, I, 0, 1, false, 50000) == MW_ACT_ASK);
    CHECK(mw_action_step(&a, I, 0, 1, true, 50001) == MW_ERR_BUSY && !a.on);   /* TX: refused, question gone */
    CHECK(mw_action_step(&a, I, 0, 1, false, 50002) == MW_ACT_ASK);
    CHECK(mw_action_step(&a, I, 0, -1, false, 50003) == MW_ERR_BAD && !a.on);  /* down: refused, question gone */
    CHECK(mw_action_step(&a, I, 0, 2, false, 50004) == MW_ERR_BAD);
    CHECK(mw_action_step(&a, I, 0, 1, false, 50005) == MW_ACT_ASK);
    CHECK(mw_action_step(&a, ST_R_SWR, 0, 1, false, 50006) == MW_ERR_BAD && !a.on);   /* not an action a link runs */
    CHECK(mw_action_step(&a, I, 0, 1, false, 50007) == MW_ACT_ASK && a.row == I && a.port == 0 && a.at_ms == 50007);
    CHECK(strlen(mw_action_text(I)) <= 32 && strstr(mw_action_text(I), "every channel") && !*mw_action_text(S) && !*mw_action_text(ST_R_SWR));
    /* #66 round 7 (Aram's review of 8008eb39, point 2): Save point runs from a link on the first +1, refused in TX */
    const unsigned P = ST_R_PT_SAVE;
    CHECK(mw_action_step(&a, P, 0, 1, false, 60000) == MW_ACT_RUN && !a.on);
    CHECK(mw_action_step(&a, P, 0, 1, true, 60001) == MW_ERR_BUSY && !a.on);
    CHECK(mw_action_step(&a, P, 0, -1, false, 60002) == MW_ERR_BAD);
    CHECK(mw_action_step(&a, I, 0, 1, false, 60003) == MW_ACT_ASK && mw_action_step(&a, P, 0, 1, false, 60004) == MW_ACT_RUN
          && !a.on && mw_action_step(&a, I, 0, 1, false, 60005) == MW_ACT_ASK);   /* takes the question back */
    CHECK(!*mw_action_text(P));
}

/* mode-row-push part 2: two links, A (port 0) and B (port 1), both reading settings; the glue's after() and scan as
 * a model: a reply keeps mw_reply_seen's hash, the scan sends what is owed to every port but its asker, then pushes
 * any row whose hash moved to every port. got[p] counts the pushes port p took. */
static uint16_t m_seen; static struct mw_owed m_owed; static int got[2];
static void m_scan(uint16_t h)
{
    uint16_t id; int from;
    while (mw_owed_peek(&m_owed, &id, &from)) { for (int p = 0; p < 2; p++) if (p != from) got[p]++; mw_owed_drop(&m_owed); }
    if (m_seen && m_seen != h) { got[0]++; got[1]++; }
    m_seen = h;
}
static void test_owed(void)
{
    const uint16_t id = 0x1031, ft8 = mw_hash("FT8", 7), lsb = mw_hash("LSB", 0), ft4 = mw_hash("FT4", 12);
    memset(&m_owed, 0, sizeof m_owed);
    m_seen = 0; m_scan(ft8); CHECK(got[0] == 0 && got[1] == 0);            /* the first scan only notes it */
    m_seen = mw_reply_seen(&m_owed, m_seen, lsb, id, 0); m_scan(lsb);       /* A sets LSB: B gets it, A has its reply */
    CHECK(got[0] == 0 && got[1] == 1 && m_owed.n == 0);
    m_scan(ft4); CHECK(got[0] == 1 && got[1] == 2);                         /* the radio's own change: both, as before */
    m_seen = mw_reply_seen(&m_owed, m_seen, lsb, id, 1); m_scan(lsb);       /* B sets it: A gets it, B doesn't */
    CHECK(got[0] == 2 && got[1] == 2);
    m_seen = mw_reply_seen(&m_owed, m_seen, lsb, id, 0); m_scan(lsb);       /* no change: nothing owed */
    CHECK(got[0] == 2 && got[1] == 2 && m_owed.n == 0);
    m_seen = mw_reply_seen(&m_owed, m_seen, ft8, id, 0);                    /* A, then B, before a scan: A gets B's */
    m_seen = mw_reply_seen(&m_owed, m_seen, ft4, id, 1);
    CHECK(m_owed.n == 1); m_scan(ft4); CHECK(got[0] == 3 && got[1] == 2);
    m_seen = mw_reply_seen(&m_owed, m_seen, lsb, id, -1); m_scan(lsb);      /* asker not known: every port */
    CHECK(got[0] == 4 && got[1] == 3);
    for (unsigned k = 0; k < MW_OWED_MAX; k++) CHECK(mw_reply_seen(&m_owed, 1, 2, (uint16_t)(0x2000 + k), 0) == 2);
    CHECK(m_owed.n == MW_OWED_MAX && mw_reply_seen(&m_owed, 1, 2, 0x3000, 0) == 1);   /* full: seen kept, the scan pushes to all */
    CHECK(mw_reply_seen(&m_owed, 1, 3, 0x2003, 1) == 3 && m_owed.from[3] == 1);        /* full, but owed already: the newer asker */
    uint16_t oid; int ofrom; CHECK(mw_owed_peek(&m_owed, &oid, &ofrom) && oid == 0x2000 && ofrom == 0);
    mw_owed_drop(&m_owed); CHECK(m_owed.n == MW_OWED_MAX - 1 && m_owed.id[0] == 0x2001);
}

/* usb-gain-fix: the codec sets the line in gain only for the line sources; the glue's Line in gain row on USB audio */
static void test_usb_line_gain_src(void)
{
    static char cd[262144], gl[524288];
    if (read_src("../uhsdr/mchf-eclipse/drivers/audio/codec/codec.c", cd, sizeof cd))
        CHECK(strstr(cd, "else if (TX_SOURCE_NOW != TX_AUDIO_DIG && TX_SOURCE_NOW != TX_AUDIO_DIGIQ)")
              && strstr(cd, "!= TX_AUDIO_DIG ||") == NULL);
    if (read_src("../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c", gl, sizeof gl)) {
        const char *t = strstr(gl, "\nvoid st_row_text("), *te = t ? strstr(t, "\n}\n") : NULL;
        const char *x = t ? strstr(t, "row == ST_R_LINE_GAIN && n && (ts.tx_audio_source == TX_AUDIO_DIG || ts.tx_audio_source == TX_AUDIO_DIGIQ)") : NULL;
        CHECK(x && te && x < te && strstr(x, "\"set by computer\"") < te);
        const char *s = strstr(gl, "case ST_R_LINE_GAIN: /*"), *r = s ? strstr(s, "refused = \"USB audio: the computer sets the level\"; return 1;") : NULL;
        CHECK(r && r < strstr(s, "ts.tx_gain["));
    }
}

/* ft817-ee-guard: UHSDR's FT-817 EEPROM write above 0x7FFF, mw_ee_write: only a settings row's own set */
static int ee_calls, ee_ret;
static unsigned ee_row;
static int32_t ee_v;
static int ee_set(unsigned row, int32_t v) { ee_calls++; ee_row = row; ee_v = v; return ee_ret; }
static bool ee_granted = true;
static int ee(uint16_t slot, uint16_t raw, bool keyed) { ee_calls = 0; ee_v = -1; return mw_ee_write(ST_M_PMR171, slot, raw, keyed, ee_granted, ee_set); }

static void test_ee(void)
{
    const int sleep = st_find(177), cal = st_find(435);
    CHECK(sleep >= 0 && cal >= 0);
    /* keyed or a PTT asked for: refused, every row, nothing set */
    CHECK(ee(169, 1, true) == MW_ERR_BUSY && ee_calls == 0);
    CHECK(ee(177, 5, true) == MW_ERR_BUSY && ee_calls == 0);
    /* no row: a power factor (EEPROM_BAND0_5W 97), the power table (880), the PA bias (7), a tuner tune (571) */
    CHECK(ee(97, 50, false) == MW_ERR_BAD && ee_calls == 0);
    CHECK(ee(880, 0x0814, false) == MW_ERR_BAD && ee_calls == 0);
    CHECK(ee(7, 0, false) == MW_ERR_BAD && ee_calls == 0);
    CHECK(ee(571, 0, false) == MW_ERR_BAD && ee_calls == 0);
    /* the Calibration row is info only; ST_KEY_NONE + n rows (the power table's picker) have no slot */
    CHECK(ee(435, 1, false) == MW_ERR_BAD && ee_calls == 0);
    CHECK(st_find(ST_KEY_NONE + 54) >= 0 && ee(ST_KEY_NONE + 54, 3, false) == MW_ERR_BAD && ee_calls == 0);
    /* review of #347, point 2: what may transmit and which link may control, never this way: TX lock, TX range, Region,
     * the CAT sandbox (315 is CAT's IQ frequency, not it), RTS PTT, RS-232, USB to the PC, USB control */
    static const uint16_t never[] = { 169, 490, 433, 409, 438, 436, 817,
        426, 673, 878, 637, 437,        /* the SWR trip, watt protection, PA temperature limit and throttle, TX timer */
        506, 507, 675, 678, 685,        /* VOX and its level, A-CALL's mode, the first and last slot's on */
        544, 548 };                     /* the APRS beacon, the KISS TNC */
    for (unsigned k = 0; k < sizeof never / sizeof never[0]; k++)
        for (uint16_t v = 0; v < 3; v++) {
            const int r = ee(never[k], v, false);
            if (st_find(never[k]) < 0 || r != MW_ERR_BAD || ee_calls)
                printf("slot %u value %u: row %d, %d, %d sets\n", never[k], v, st_find(never[k]), r, ee_calls);
            CHECK(st_find(never[k]) >= 0 && r == MW_ERR_BAD && ee_calls == 0);
        }
    CHECK(st_table[ST_R_CAT_SANDBOX].group == st_table[ST_R_USB_CONTROL].group);
    /* ft817-supply: the calibrations (the voltmeter's, which the TX supply check reads, first) and the radio's model */
    static const uint16_t cals[] = { 535, 536, 537, 538, 387, 382, 19, 20, 141, 142, 17, 18, 139, 140, 168, 358, 300, 301,
        414, 415, 416, 417, 418, 419, 420, 421, 422, 423, 424, 425 };
    static const uint16_t model[] = { 434, 671, 524 };   /* and the FT8 TX watchdog, a send limit */
    for (unsigned k = 0; k < sizeof cals / sizeof cals[0]; k++) {
        const int row = st_find(cals[k]);
        const char *n = mw_ee_note(ST_M_PMR171, cals[k]);
        CHECK(row >= 0 && n && strstr(n, "calibration"));
        for (int32_t v = st_table[row].lo; v <= st_table[row].hi; v++)      /* every value, its own default too */
            if (ee(cals[k], (uint16_t)v, false) != MW_ERR_BAD || ee_calls) { CHECK(!"a calibration written"); break; }
    }
    for (unsigned k = 0; k < 3; k++) {
        const char *n = mw_ee_note(ST_M_PMR171, model[k]);
        CHECK(st_find(model[k]) >= 0 && n && strstr(n, "setting") && !strstr(n, "calibration"));
        for (uint16_t v = 0; v < 9; v++) CHECK(ee(model[k], v, false) == MW_ERR_BAD && ee_calls == 0);
    }
    CHECK(st_find(178) == ST_R_VOLT_CAL && st_find(387) == ST_R_LOWV_AT);
    CHECK(ee(75, 0, false) == MW_ERR_BAD && ee_calls == 0);     /* frequency calibration: hidden, no row on this model */
    CHECK(ee(178, 90, false) == MW_ERR_BAD && ee_calls == 0 && ee(379, 1, false) == MW_ERR_BAD && ee_calls == 0);   /* our copy of the factory's values: hidden, 535 to 538 go on top */
    /* the note: the refused pages have one, a kept row, a slot with no row and one with no slot have none */
    CHECK(mw_ee_note(ST_M_PMR171, 169) && mw_ee_note(ST_M_PMR171, 817) && mw_ee_note(ST_M_PMR171, 544));
    CHECK(!mw_ee_note(ST_M_PMR171, 177) && !mw_ee_note(ST_M_PMR171, 97) && !mw_ee_note(ST_M_PMR171, ST_KEY_NONE + 54));
    unsigned shut = 0, open = 0;
    for (unsigned i = 0; i < ST_ROWS; i++) {   /* every row of the three pages, and every other page's row still written */
        const st_entry_t *r = &st_table[i];
        if (r->key >= ST_KEY_NONE || !(r->models & ST_M_PMR171)) continue;
        const bool page = !strcmp(st_groups[r->group].name, "Transmit") || !strcmp(st_groups[r->group].name, "Links")
                          || r->group == st_table[ST_R_ACL_MODE].group;
        const int x = ee(r->key, (uint16_t)r->lo, false);
        bool never1 = page || r->key == 544 || r->key == 548;
        for (unsigned k = 0; k < sizeof cals / sizeof cals[0]; k++) never1 |= r->key == cals[k];
        for (unsigned k = 0; k < 3; k++) never1 |= r->key == model[k];
        const bool value = (r->kind == ST_NUM || r->kind == ST_LIST || r->kind == ST_ONOFF) && r->hi <= UINT16_MAX;   /* Hop start and end: wider */
        CHECK((mw_ee_note(ST_M_PMR171, r->key) != NULL) == never1);
        if (page) { shut++; CHECK(x == MW_ERR_BAD && ee_calls == 0); }
        else if (value && !never1) {
            if (x || ee_calls != 1 || ee_row != i) printf("slot %u (%s): %d, %d sets\n", r->key, r->label, x, ee_calls);
            CHECK(x == 0 && ee_calls == 1 && ee_row == i);
            open++;
        }
        else CHECK(x == MW_ERR_BAD && ee_calls == 0);
    }
    printf("ft-817 eeprom: %u rows on the three pages refused, %u rows written\n", shut, open);
    CHECK(shut >= 30 && open >= 100);
    /* a user setting: through the row's own set, the range clamped first, the set's refusal passed back */
    ee_ret = 7;
    CHECK(ee(177, 4, false) == 7 && ee_calls == 1 && ee_v == 4);
    ee_ret = 0;
    /* point 4: brightness and LED brightness (0 stored is the brightest, the page shows 5 less it): the raw word is the
     * row's stored value, as 0xBB reads it, so a program that writes back what it read changes nothing */
    for (uint16_t v = 0; v <= 5; v++) {
        CHECK(ee(497, v, false) == 0 && ee_row == ST_R_BRIGHT && ee_v == v && st_from_shown(ee_row, 5 - v) == v);
        CHECK(ee(496, v, false) == 0 && ee_v == v && st_from_shown(ee_row, 5 - v) == v);
    }
    /* a user setting in range: Screen sleep 0-15 */
    CHECK(ee(177, 5, false) == 0 && ee_calls == 1 && ee_row == (unsigned)sleep && ee_v == 5);
    CHECK(ee(177, 0xFFFF, false) == 0 && ee_v == 15);
    /* fix-347-2: without the USB port's grant every write is refused, before any row */
    ee_granted = false;
    CHECK(ee(177, 5, false) == MW_ERR_LISTEN && ee_calls == 0);
    CHECK(ee(169, 0, false) == MW_ERR_LISTEN && ee_calls == 0);
    CHECK(ee(817, 1, false) == MW_ERR_LISTEN && ee_calls == 0);
    CHECK(ee(177, 5, true) == MW_ERR_LISTEN && ee_calls == 0);
    ee_granted = true;
    /* the USB control row (slot 817): never this way, even with the grant */
    CHECK(st_find(817) == ST_R_USB_CONTROL);
    CHECK(ee(817, 1, false) == MW_ERR_BAD && ee_calls == 0);
    CHECK(ee(817, 0, false) == MW_ERR_BAD && ee_calls == 0);
    /* with the grant: a user row through its own set; keyed still refused */
    CHECK(ee(177, 3, false) == 0 && ee_calls == 1 && ee_row == (unsigned)sleep && ee_v == 3);
    CHECK(ee(177, 3, true) == MW_ERR_BUSY && ee_calls == 0);
    CHECK(MW_ERR_LISTEN == OPE_LISTEN_ONLY);   /* the link's own refusal of a SET_VALUE without control */
}

int main(void)
{
    test_usb_line_gain_src();
    t_action();
    test_table();
    test_sat_list();
    test_flood();
    test_steps();
    test_lists();
    test_no_clone();
    test_noise_items();
    test_audio_items();
    static const uint16_t want_id[] = { 0xC001, 7, 0x8002, 0xC002, 0xA004, 0xC001, 7, 0x8002, 0xC002, 5 };
    static const uint16_t want_par[] = { 0, 0xC001, 0xC001, 0, 0xC002, 0xC002, 0xC001, 0xC001, 0xC002, 0 };
    struct mw_iter it;
    struct mw_entry e;
    unsigned n = 0;
    mw_begin(&it, get, NULL);
    while (mw_next(&it, &e) && n < 20) {
        CHECK(n < 10 && e.id == want_id[n] && e.parent == want_par[n] && e.pos == n);
        n++;
    }
    CHECK(n == 10);                              /* the separator left out, the self-loop listed once */
    CHECK(mw_find(get, NULL, 5, &e) && e.pos == 9 && e.d.kind == MW_ITEM);
    CHECK(mw_find(get, NULL, 0x8002, &e) && e.pos == 2);
    CHECK(!mw_find(get, NULL, 6, &e));

    CHECK(mw_kind(MW_GROUP, false, 0, 0, "", false) == MW_K_GROUP);
    CHECK(mw_kind(MW_INFO, true, 0, 9, "3", false) == MW_K_INFO);
    CHECK(mw_kind(MW_TEXT, false, 0, 0, "x", false) == MW_K_INFO);
    CHECK(mw_kind(MW_ITEM, true, 0, 1, " ON", false) == MW_K_ONOFF);
    CHECK(mw_kind(MW_ITEM, true, 0, 15, "  5", false) == MW_K_NUMBER);
    CHECK(mw_kind(MW_ITEM, true, -9, 9, "-3", false) == MW_K_NUMBER);
    CHECK(mw_kind(MW_ITEM, true, 0, 5, "Canada", false) == MW_K_LIST);
    CHECK(mw_kind(MW_ITEM, false, 0, 0, "1.25 W", false) == MW_K_LIST);
    CHECK(mw_kind(MW_ITEM, true, 0, 1, "Do it", true) == MW_K_ACTION);

    CHECK(mw_can_change(MW_K_NUMBER, 0x01, false) == 0);
    CHECK(mw_can_change(MW_K_NUMBER, 0x00, false) == MW_ERR_BAD);   /* not shown now */
    CHECK(mw_can_change(MW_K_INFO, 0x01, false) == MW_ERR_BAD);
    CHECK(mw_can_change(MW_K_ACTION, 0x01, false) == MW_ERR_BAD);
    CHECK(mw_can_change(MW_K_GROUP, 0x01, false) == MW_ERR_BAD);
    CHECK(mw_can_change(MW_K_LIST, 0x03, true) == MW_ERR_BUSY);
    CHECK(mw_can_change(MW_K_LIST, 0x03, false) == 0);
    CHECK(mw_can_change(MW_K_LIST, 0x01, true) == 0);

    CHECK(mw_check_value(true, 5, 0, 15) == 0 && mw_check_value(true, 16, 0, 15) == MW_ERR_BAD);
    CHECK(mw_check_value(true, -1, 0, 15) == MW_ERR_BAD && mw_check_value(false, 0, 0, 0) == MW_ERR_BAD);

    CHECK(mw_toward(0, 0, 3, 0, 0) == 1);
    CHECK(mw_toward(5, 5, 3, 0, 0) == -1);
    CHECK(mw_toward(2, 3, 3, 1, 1) == 0);       /* there */
    CHECK(mw_toward(2, 2, 3, 1, 1) == 0);       /* stuck at an end */
    CHECK(mw_toward(2, 4, 3, 1, 1) == 0);       /* past it: a step of 2 */
    CHECK(mw_toward(0, 1, 9, 1, MW_SET_MAX) == 0);
    /* a stepping loop as the glue runs it: step 2 from 0 toward 7 stops at 8 */
    int32_t v = 0, b = 0; int first = 0; unsigned k = 0;
    for (int d; (d = mw_toward(b, v, 7, first, k)) != 0; k++) { if (!first) first = d; b = v; v += 2 * d; }
    CHECK(v == 8 && k == 4);

    CHECK(mw_hash("5", 5) != mw_hash("6", 6) && mw_hash("ON", 1) != mw_hash("ON", 0) && mw_hash("", 0) != 0);
    test_owed();
    test_ee();
    printf("test_menuwalk: %s\n", fails ? "FAIL" : "ok");
    return fails ? 1 : 0;
}
