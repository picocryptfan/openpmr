/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/uiapps: the apps grid against the mockup's APPS and APK, SET's rows
 * through their ids and ranges, Links, VSWR (nothing sends) and the linked view. */
#include <stdio.h>
#include <string.h>
#include "uiapps.h"
#include "uikeys.h"

static int failed, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* the mockup's APPS, in its order, less Q-CHAT and MESSAGE (removed 3 Dec 2026) */
static const char *const m_name[] = { "DMR", "A-CALL", "GPS", "HFSS", "MUSIC", "VSWR",
                                      "APRS", "SET", "ABOUT", "LINKS", "FT8", "TEXT", "KEYS" };
static const char *const m_code[] = { "DMR", "ACL", "GPS", "FHS", "MUS", "SWR", "APR", "SET",
                                      "ABT", "LNK", "FT8", "TXT", "KEY" };

/* a fake store: each row's value by its config id */
static const unsigned row_id[UA_SET_ROWS] = { UA_ID_BACKLIGHT, UA_ID_SLEEP, UA_ID_KEY_LABELS, UA_ID_LAYOUT, 0xB1, 0,
                                              UA_ID_LINKED_VIEW, UA_ID_APPS_ORDER, 0xB2, 0xB3, 0xB4, UA_ID_CLOCK,
                                              0, UA_ID_SCAN_RANGE, UA_ID_SCAN_FROM, UA_ID_SCAN_TO, UA_ID_SCAN_ON_SIG,
                                              UA_ID_SCAN_WAIT, UA_ID_SCAN_TIME, UA_ID_SCAN_LEVEL, UA_ID_SCAN_PRIO, 0 };
static int32_t store[1024];
static int refuse_row = -1, sets;
static int32_t get(void *ctx, unsigned row) { (void)ctx; return store[row_id[row] ? row_id[row] : 1000]; }
static int set(void *ctx, unsigned row, int32_t v)
{
    (void)ctx;
    sets++;
    if ((int)row == refuse_row)
        return 1;
    CHECK(v >= ua_rows[row].lo && v <= ua_rows[row].hi, "row %u set %ld out of range", row, (long)v);
    store[row_id[row] ? row_id[row] : 1000] = v;
    return 0;
}
static const ua_io_t io = { get, set, NULL };

static void test_apps(void)
{
    ua_state_t s;
    ua_init(&s);
    ua_open_apps(&s);
    for (unsigned i = 0; i < UA_APPS; i++) {
        CHECK(strcmp(ua_apps[i].name, m_name[i]) == 0 && strcmp(ua_apps[i].code, m_code[i]) == 0, "app %u", i);
        CHECK(ua_apps[i].what && ua_apps[i].what[0], "app %u text", i);
        /* MENU opens it; hold MENU goes back to the apps */
        s.view = UA_V_APPS; s.app = (uint8_t)i;
        ua_out_t o = ua_press(&s, UK_MENU, 0, 0, &io);
        const uint8_t want = !strcmp(m_name[i], "SET") ? UA_V_SET : !strcmp(m_name[i], "LINKS") ? UA_V_LINKS
                           : !strcmp(m_name[i], "VSWR") ? UA_V_SWR : !strcmp(m_name[i], "KEYS") ? UA_V_KEYS : UA_V_APP;
        CHECK(o.act == UA_A_DRAW && s.view == want && o.tx == 0, "app %u opens %u", i, s.view);
        o = ua_press(&s, UK_MENU, 1, 0, &io);
        CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS && s.app == i, "app %u back", i);
        /* the knob press does the same */
        ua_press(&s, UK_ENC, 0, 0, &io);
        CHECK(s.view == want, "app %u knob", i);
        ua_press(&s, UK_ENC, 1, 0, &io);
        CHECK(s.view == UA_V_APPS, "app %u knob back", i);
        /* digits: 1-9 on the app's page */
        s.app = (uint8_t)((i / UA_PER_PAGE) * UA_PER_PAGE);
        const unsigned d = i % UA_PER_PAGE + 1;
        o = ua_press(&s, UK_NUM, 0, (int)d, &io);
        if (d <= 9)
            CHECK(s.view == want && s.app == i, "digit %u opens app %u", d, i);
        else
            CHECK(s.view == UA_V_APPS && o.act == UA_A_MSG, "digit %u", d);
        s.view = UA_V_APPS;
    }
    /* page 2 has app 13 only */
    CHECK(sizeof m_name / sizeof *m_name == UA_APPS && sizeof m_code / sizeof *m_code == UA_APPS, "the list's length");
    s.app = 12;
    ua_out_t o = ua_press(&s, UK_NUM, 0, 2, &io);
    CHECK(s.view == UA_V_APPS && o.act == UA_A_MSG && s.msg, "no app 2 on page 2");
    o = ua_press(&s, UK_NUM, 0, 0, &io);
    CHECK(o.act == UA_A_UHSDR_MENU && s.view == UA_V_APPS, "0: UHSDR's menu");
    /* arrows: one, wrapping; up and down a row of 4; a page change draws whole */
    s.app = 0;
    o = ua_press(&s, UK_LR, 0, -1, &io);
    CHECK(s.app == UA_APPS - 1 && o.act == UA_A_DRAW, "left wraps %u", s.app);
    o = ua_press(&s, UK_LR, 0, 1, &io);
    CHECK(s.app == 0 && o.act == UA_A_DRAW, "right wraps");
    o = ua_press(&s, UK_TURN, 0, 2, &io);
    CHECK(s.app == 2 && o.act == UA_A_SEL && o.arg == 0, "knob");
    o = ua_press(&s, UK_UD, 0, -1, &io);
    CHECK(s.app == 6 && o.act == UA_A_SEL, "down a row %u", s.app);
    o = ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(s.app == 2, "up a row %u", s.app);
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(o.act == UA_A_HOME && s.view == UA_V_NONE, "hold MENU: home");
    s.view = UA_V_APPS;
    o = ua_press(&s, UK_BAND, 0, 0, &io);
    CHECK(o.act == UA_A_MSG && s.view == UA_V_APPS, "other keys do nothing");
    const ua_pair_t *p;
    CHECK(ua_bar(&s, &p) == 4 && !strcmp(p[0].key, "knob") && !strcmp(p[3].what, "hold: back"), "apps bar");
}

/* The SET rows the menu shows as items: each row's range fits the menu's byte, its text the
 * menu's 32-byte field, each choice its own text; the step's list is uikeys' step table. */
static void test_menu_rows(void)
{
    const unsigned want[UA_MENU_ROWS] = { UA_R_KEYLABELS, UA_R_LINKED, UA_R_APPS, UA_R_CLOCK, UA_R_STEP };
    const char *label[UA_MENU_ROWS] = { "Key labels", "Linked view", "Apps shown", "Clock", "Tuning step" };
    for (unsigned i = 0; i < UA_MENU_ROWS; i++) {
        const unsigned r = ua_menu_rows[i];
        CHECK(r == want[i] && !strcmp(ua_rows[r].label, label[i]), "menu row %u is SET's %s", i, label[i]);
        CHECK(ua_rows[r].lo >= 0 && ua_rows[r].hi <= 255 && ua_rows[r].opt != NULL, "menu row %u: a byte of choices", i);
        const int32_t d = ua_menu_row_default(r);
        CHECK(d >= ua_rows[r].lo && d <= ua_rows[r].hi, "menu row %u default %d in range", i, (int)d);
        for (int32_t v = ua_rows[r].lo; v <= ua_rows[r].hi; v++) {
            char t[64], u[64];
            ua_row_text(r, v, t, sizeof t);
            CHECK(t[0] && strlen(t) < 32, "menu row %u value %d text '%s' fits", i, (int)v, t);
            CHECK(!strcmp(t, ua_rows[r].opt[v]), "menu row %u value %d text is the choice's", i, (int)v);
            for (int32_t w = ua_rows[r].lo; w < v; w++) {
                ua_row_text(r, w, u, sizeof u);
                CHECK(strcmp(t, u) != 0, "menu row %u values %d %d differ", i, (int)w, (int)v);
            }
        }
    }
    CHECK(ua_rows[UA_R_STEP].hi + 1 == UK_STEPS && ua_rows[UA_R_STEP].lo == 0, "the step row is uikeys' step table");
    for (unsigned i = 0; i < UK_STEPS; i++)
        CHECK(uk_step_index(uk_steps[i]) == (int)i, "step %u", i);
    CHECK(uk_steps[ua_menu_row_default(UA_R_STEP)] == 100u, "the step's default is 100 Hz");
}

static void test_set(void)
{
    /* the new ids: from the first unused one up, each its own */
    const unsigned ids[] = { UA_ID_KEY_LABELS, UA_ID_LINKED_VIEW, UA_ID_APPS_ORDER, UA_ID_CLOCK };
    for (unsigned i = 0; i < 4; i++) {
        CHECK(ids[i] >= UA_ID_FIRST_NEW && ids[i] < UA_ID_END, "id %u", ids[i]);
        for (unsigned j = 0; j < i; j++)
            CHECK(ids[i] != ids[j], "ids %u %u", i, j);
    }
    CHECK(UA_ID_END - UA_ID_FIRST_NEW == 4, "four new ids");
    ua_state_t s;
    ua_init(&s);
    s.view = UA_V_SET;
    for (unsigned r = 0; r < UA_SET_ROWS; r++) {
        const ua_row_t *w = &ua_rows[r];
        CHECK(w->label && w->lo <= w->hi, "row %u", r);
        CHECK(ua_row_help(r, w->lo) && ua_row_help(r, w->lo)[0], "row %u help", r);
        for (int32_t v = w->lo; v <= w->hi; v++) {
            char t[40];
            ua_row_text(r, v, t, sizeof t);
            CHECK(t[0], "row %u value %ld text", r, (long)v);
            for (int dir = -1; dir <= 1; dir += 2) {
                const int32_t n = ua_row_step(r, v, dir);
                CHECK(n >= w->lo && n <= w->hi, "row %u step from %ld", r, (long)v);
                if (w->opt)
                    CHECK(n == (dir > 0 ? (v == w->hi ? w->lo : v + 1) : (v == w->lo ? w->hi : v - 1)), "row %u wraps", r);
            }
            /* the row reads and sets its id */
            s.row = (uint8_t)r;
            store[row_id[r] ? row_id[r] : 1000] = v;
            const int32_t before = get(NULL, r);
            /* the knob press steps up, but on the CW keyer row it opens its panel: right there */
            ua_out_t o = (r == UA_R_CWKEYER || r == UA_R_FWUPDATE) ? ua_press(&s, UK_LR, 0, 1, &io) : ua_press(&s, UK_ENC, 0, 0, &io);
            CHECK(o.act == UA_A_VALUE && o.arg == (int32_t)r && get(NULL, r) == ua_row_step(r, before, 1), "row %u set", r);
            o = ua_press(&s, UK_LR, 0, -1, &io);
            CHECK(get(NULL, r) == ua_row_step(r, ua_row_step(r, before, 1), -1), "row %u left", r);
            CHECK((s.msg != NULL) == (w->stored_only != 0), "row %u stored-only note", r);
        }
        CHECK(ua_row_clamp(r, w->hi + 5) == w->hi && ua_row_clamp(r, w->lo - 5) == w->lo, "row %u clamp", r);
    }
    /* shown values */
    char t[40];
    ua_row_text(UA_R_BRIGHT, 0, t, sizeof t);
    CHECK(!strcmp(t, "5"), "brightness 0 stored is 5 shown: %s", t);
    CHECK(ua_row_step(UA_R_BRIGHT, 1, 1) == 0, "brightness up is brighter");
    ua_row_text(UA_R_SLEEP, 0, t, sizeof t);
    CHECK(!strcmp(t, "off"), "sleep off");
    ua_row_text(UA_R_SLEEP, 6, t, sizeof t);
    CHECK(!strcmp(t, "60 s"), "sleep 60 s: %s", t);
    ua_row_text(UA_R_TXRANGE, 0, t, sizeof t);
    CHECK(!strcmp(t, "filters"), "TX range default filters");
    ua_row_text(UA_R_TXLOCK, 0, t, sizeof t);
    CHECK(!strcmp(t, "off"), "TX lock off at 0");
    /* a refused set leaves the value and says why through the glue */
    s.row = UA_R_TXRANGE;
    store[0xB3] = 0;
    refuse_row = UA_R_TXRANGE;
    ua_out_t o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(o.act == UA_A_MSG && store[0xB3] == 0, "refused");
    refuse_row = -1;
    /* rows: knob and up/down, stopping at the ends */
    s.row = 0;
    o = ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(s.row == 0 && o.act == UA_A_ROW, "up at the top");
    ua_press(&s, UK_TURN, 0, 40, &io);
    CHECK(s.row == UA_SET_ROWS - 1, "knob to the end");
    ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(s.row == UA_SET_ROWS - 2, "up one");
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(s.view == UA_V_APPS && o.act == UA_A_DRAW, "SET back");
    /* no io: nothing set */
    s.view = UA_V_SET;
    sets = 0;
    ua_press(&s, UK_MENU, 0, 0, NULL);
    CHECK(sets == 0, "no io");
    for (unsigned r = 0; r < UA_SET_ROWS; r++)   /* SET has no MODE key row: the MODE key opens the Modes list itself */
        CHECK(strcmp(ua_rows[r].label, "MODE key") != 0, "no MODE key row");
    s.row = UA_R_CWKEYER;   /* the CW keyer row opens its panel */
    o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_CW_PANEL && sets == 0, "CW keyer row opens the panel");
    s.row = UA_R_FWUPDATE;   /* the firmware update row asks for the confirm, and sets nothing */
    o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_FWUPDATE && sets == 0, "firmware update row asks for the confirm");
    CHECK(UA_ID_LAYOUT == UA_ID_SCAN_END && ua_rows[UA_R_LAYOUT].hi == 4 && ua_rows[UA_R_LAYOUT].opt != NULL, "the layout id after the scan's, five layouts");
    CHECK(UA_ID_SCAN_FIRST == UA_ID_END + 1 && UA_ID_SCAN_END - UA_ID_SCAN_FIRST == 7, "seven scan ids after the MODE key's");
    s.row = UA_R_CLOCK;
    o = ua_press(&s, UK_LR, 0, 1, &io);
    CHECK(o.act == UA_A_VALUE && sets == 1, "right steps");
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(s.view == UA_V_APPS, "held: back");
}

static void test_links_swr_linked(void)
{
    ua_state_t s;
    ua_init(&s);
    s.view = UA_V_LINKS;
    ua_out_t o = ua_press(&s, UK_LR, 0, 1, &io);
    CHECK(o.act == UA_A_ALLOW, "right: the link code's accept");
    o = ua_press(&s, UK_LR, 0, -1, &io);
    CHECK(o.act == UA_A_REFUSE, "left: refuse or take back");
    o = ua_press(&s, UK_LR, 1, 1, &io);
    CHECK(o.act == UA_A_MSG, "held right grants nothing");
    o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(o.act == UA_A_MSG && s.view == UA_V_LINKS, "MENU short names the keys");
    for (unsigned k = 0; k < UK_KEYS; k++)
        for (int l = 0; l < 2; l++) {
            s.view = UA_V_LINKS;
            o = ua_press(&s, k, l, 1, &io);
            CHECK(o.act != UA_A_ALLOW || (k == UK_LR && !l), "only a short right accepts (key %u)", k);
        }
    /* VSWR: nothing sends; the marker stays in the band */
    s.view = UA_V_SWR;
    s.band_lo = 7000000; s.band_hi = 7300000; s.mk = 0;
    o = ua_press(&s, UK_TURN, 0, -3, &io);
    CHECK(s.mk == 0 && o.act == UA_A_MARKER, "marker low end");
    ua_press(&s, UK_LR, 0, 3, &io);
    CHECK(s.mk == 15000, "marker 5 kHz a step");
    ua_press(&s, UK_TURN, 0, 100, &io);
    CHECK(s.mk == 300000, "marker high end %lu", (unsigned long)s.mk);
    o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(o.tx == 1 && o.act == UA_A_MSG && !strcmp(s.msg, UA_MSG_SWEEP) && s.view == UA_V_SWR, "sweep off");
    for (int d = 0; d <= 9; d++) {
        o = ua_press(&s, UK_NUM, d & 1, d, &io);
        CHECK(o.act == UA_A_MSG && s.view == UA_V_SWR, "slot %d", d);
    }
    o = ua_press(&s, UK_ENC, 1, 0, &io);
    CHECK(s.view == UA_V_APPS, "VSWR back");
    /* not built: only back */
    s.view = UA_V_APP;
    o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(s.view == UA_V_APP && o.act == UA_A_MSG, "app page MENU short");
    ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(s.view == UA_V_APPS, "app page back");
    /* the linked view */
    ua_links_t l = { { UA_L_UP, 0 }, 0 };
    s.view = UA_V_NONE;
    CHECK(ua_linked_poll(&s, &l, 0) == 0 && s.view == UA_V_NONE, "no control, no view");
    l.bits[1] = UA_L_UP | UA_L_CONTROL;
    CHECK(ua_links_holder(&l) == 1, "holder");
    CHECK(ua_linked_poll(&s, &l, 1) == 0 && s.view == UA_V_NONE, "setting never");
    CHECK(ua_linked_poll(&s, &l, 0) == 1 && s.view == UA_V_LINKED, "linked shows");
    o = ua_press(&s, UK_BAND, 0, 0, &io);
    CHECK(o.act == UA_A_PASS && s.view == UA_V_NONE, "any key takes the screen back");
    CHECK(ua_linked_poll(&s, &l, 0) == 0 && s.view == UA_V_NONE, "stays back while the same control holds");
    l.bits[1] = UA_L_UP;
    ua_linked_poll(&s, &l, 0);
    l.bits[1] |= UA_L_CONTROL;
    CHECK(ua_linked_poll(&s, &l, 0) == 1 && s.view == UA_V_LINKED, "shows again on the next control");
    CHECK(ua_linked_poll(&s, &l, 1) == 1 && s.view == UA_V_NONE, "setting off closes it");
    s.view = UA_V_APPS;
    CHECK(ua_linked_poll(&s, &l, 0) == 0 && s.view == UA_V_APPS, "never over the apps");
}

int main(void)
{
    test_apps();
    test_set();
    test_menu_rows();
    test_links_swr_linked();
    printf("test_uiapps: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
