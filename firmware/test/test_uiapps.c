/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test of firmware/uiapps: the apps grid against the mockup's APPS and APK, SET's rows
 * through their ids and ranges, Links, VSWR (nothing sends) and the linked view. */
#include <stdio.h>
#include <string.h>
#include "musicapp.h"
#include "keyerapp.h"
#include "uiapps.h"
#include "uikeys.h"

static int failed, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* the mockup's APPS, in its order, less Q-CHAT and MESSAGE (removed 3 Dec 2026) */
static const char *const m_name[] = { "DMR", "A-CALL", "GPS", "HFSS", "MUSIC", "VSWR",
                                      "APRS", "Settings", "ABOUT", "LINKS", "FT8", "TEXT", "KEYS", "RADIO", "KEYER" };
static const char *const m_code[] = { "DMR", "ACL", "GPS", "FHS", "MUS", "SWR", "APR", "SET",
                                      "ABT", "LNK", "FT8", "TXT", "KEY", "RAD", "KYR" };

/* a fake store: each row's value by its key (a store id, or 1000 + n for the keys with none) */
static unsigned sk(unsigned row) { const unsigned k = st_table[row].key; return k < 1000u ? k : 1000u + (k & 0xFFu); }
static int32_t store[1024];
static int refuse_row = -1, sets;
static int32_t get(void *ctx, unsigned row) { (void)ctx; return store[sk(row)]; }
static int set(void *ctx, unsigned row, int32_t v)
{
    (void)ctx;
    sets++;
    if ((int)row == refuse_row)
        return 1;
    CHECK(v >= st_table[row].lo && v <= st_table[row].hi, "row %u set %ld out of range", row, (long)v);
    store[sk(row)] = v;
    return 0;
}
static const ua_io_t io = { get, set, NULL, NULL };
static int32_t ua_clock = 2;   /* settings-time: the clock set by hand, so the Time rows are on their page */
int32_t st_clock_src(void) { return ua_clock; }
/* settings-move-8: a text row's value and set */
static char tstore[ST_TEXT_MAX + 1];
static int trefuse, tsets;
static int tset(void *ctx, unsigned row, const char *t) { (void)ctx; if (trefuse || row != ST_R_FT8_STATION) return 1; snprintf(tstore, sizeof tstore, "%s", t); tsets++; return 0; }
void st_text_value(unsigned row, char *buf, size_t n) { (void)row; snprintf(buf, n, "%s", tstore); }

static void test_apps(void)
{
    ua_state_t s;
    ua_init(&s);
    ua_open_apps(&s);
    for (unsigned i = 0; i < UA_APPS; i++) {
        CHECK(strcmp(ua_apps[i].name, m_name[i]) == 0 && strcmp(ua_apps[i].code, m_code[i]) == 0, "app %u", i);
        CHECK(ua_apps[i].what && ua_apps[i].what[0], "app %u text", i);
        if (ua_apps[i].kind == UA_K_FT8 || ua_apps[i].kind == UA_K_TEXT)
            continue;   /* the FT8 and TEXT tiles open no view of ours: test_ft8, test_text */
        /* MENU opens it; hold MENU goes back to the apps */
        s.view = UA_V_APPS; s.app = (uint8_t)i;
        ua_out_t o = ua_press(&s, UK_MENU, 0, 0, &io);
        const uint8_t want = !strcmp(m_name[i], "Settings") ? UA_V_SET : !strcmp(m_name[i], "LINKS") ? UA_V_LINKS
                           : !strcmp(m_name[i], "VSWR") ? UA_V_SWR : !strcmp(m_name[i], "KEYS") ? UA_V_KEYS
                           : !strcmp(m_name[i], "ABOUT") ? UA_V_ABOUT : !strcmp(m_name[i], "GPS") ? UA_V_GPS
                           : !strcmp(m_name[i], "HFSS") ? UA_V_HOP : !strcmp(m_name[i], "APRS") ? UA_V_APRS
                           : !strcmp(m_name[i], "A-CALL") ? UA_V_ACALL
                           : !strcmp(m_name[i], "MUSIC") ? UA_V_MUSIC
                           : !strcmp(m_name[i], "KEYER") ? UA_V_KEYER
                           : !strcmp(m_name[i], "RADIO") ? UA_V_FM : UA_V_APP;
        CHECK(o.act == UA_A_DRAW && s.view == want && o.tx == 0, "app %u opens %u", i, s.view);
        if (want == UA_V_KEYER) {   /* keyerapp: every key goes to the glue (it stops a run); 1-4 and the knob */
            o = ua_press(&s, UK_NUM, 0, 3, &io);
            CHECK(o.act == UA_A_KEYER && ka_unpack(o.arg).op == KA_OP_SEND && s.view == UA_V_KEYER, "KEYER 3: SEND");
            o = ua_press(&s, UK_TURN, 0, -2, &io);
            CHECK(o.act == UA_A_KEYER && ka_unpack(o.arg).op == KA_OP_SEL && ka_unpack(o.arg).val == -1, "KEYER knob");
            o = ua_press(&s, UK_MODE, 0, 0, &io);
            CHECK(o.act == UA_A_KEYER && ka_unpack(o.arg).op == KA_OP_NONE && ka_unpack(o.arg).val == 1, "KEYER: any key");
            const ua_pair_t *b;
            CHECK(ua_bar(&s, &b) == 4 && b && !strcmp(b[0].key, "1-4"), "KEYER bar");
        }
        if (want == UA_V_MUSIC) {   /* musicapp: the press turns Bluetooth audio on or off, the knob its volume */
            o = ua_press(&s, UK_ENC, 0, 0, &io);
            CHECK(o.act == UA_A_MUSIC && mu_unpack(o.arg).op == MU_OP_TOGGLE && s.view == UA_V_MUSIC, "MUSIC press");
            o = ua_press(&s, UK_TURN, 0, 2, &io);
            CHECK(o.act == UA_A_MUSIC && mu_unpack(o.arg).op == MU_OP_VOL && mu_unpack(o.arg).val == 2, "MUSIC knob");
        }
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
    /* page 2 has apps 13 to 15 only (fmapp: RADIO is 14; keyer-ui: KEYER is 15) */
    CHECK(sizeof m_name / sizeof *m_name == UA_APPS && sizeof m_code / sizeof *m_code == UA_APPS, "the list's length");
    s.app = 12;
    ua_out_t o = ua_press(&s, UK_NUM, 0, 4, &io);
    CHECK(s.view == UA_V_APPS && o.act == UA_A_MSG && s.msg, "no app 4 on page 2");
    o = ua_press(&s, UK_NUM, 0, 0, &io);
    CHECK(o.act == UA_A_MSG && s.view == UA_V_APPS, "0: nothing (menu-out: UHSDR's menu is gone)");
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
    const unsigned want[UA_MENU_ROWS] = { ST_R_KEYLABELS, ST_R_LINKED, ST_R_APPS, ST_R_CLOCK, ST_R_STEP };
    const char *label[UA_MENU_ROWS] = { "Key labels", "Linked view", "Apps shown", "Clock", "Tuning step" };
    for (unsigned i = 0; i < UA_MENU_ROWS; i++) {
        const unsigned r = ua_menu_rows[i];
        CHECK(r == want[i] && !strcmp(st_table[r].label, label[i]), "menu row %u is SET's %s", i, label[i]);
        CHECK(st_table[r].lo >= 0 && st_table[r].hi <= 255 && st_table[r].opt != NULL, "menu row %u: a byte of choices", i);
        const int32_t d = ua_menu_row_default(r);
        CHECK(d >= st_table[r].lo && d <= st_table[r].hi, "menu row %u default %d in range", i, (int)d);
        for (int32_t v = st_table[r].lo; v <= st_table[r].hi; v++) {
            char t[64], u[64];
            ua_row_text(r, v, t, sizeof t);
            CHECK(t[0] && strlen(t) < 32, "menu row %u value %d text '%s' fits", i, (int)v, t);
            CHECK(!strcmp(t, st_table[r].opt[v]), "menu row %u value %d text is the choice's", i, (int)v);
            for (int32_t w = st_table[r].lo; w < v; w++) {
                ua_row_text(r, w, u, sizeof u);
                CHECK(strcmp(t, u) != 0, "menu row %u values %d %d differ", i, (int)w, (int)v);
            }
        }
    }
    CHECK(st_table[ST_R_STEP].hi + 1 == UK_STEPS && st_table[ST_R_STEP].lo == 0, "the step row is uikeys' step table");
    for (unsigned i = 0; i < UK_STEPS; i++)
        CHECK(uk_step_index(uk_steps[i]) == (int)i, "step %u", i);
    CHECK(uk_steps[ua_menu_row_default(ST_R_STEP)] == 100u, "the step's default is 100 Hz");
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
    ua_out_t o;
    /* the group list: moves stop at the ends, 1-9 open groups 1-9, a hold goes back a level */
    ua_init(&s);
    s.view = UA_V_SET;
    o = ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(s.group == 0 && o.act == UA_A_ROW, "up at the top");
    ua_press(&s, UK_TURN, 0, 40, &io);
    CHECK(s.group == ST_GROUPS - 1, "knob to the last group");
    ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(s.group == ST_GROUPS - 2, "up one");
    o = ua_press(&s, UK_NUM, 0, 3, &io);
    CHECK(s.view == UA_V_SETPAGE && s.group == 2 && s.row == 0 && o.act == UA_A_DRAW, "3 opens Transmit");
    CHECK(ua_set_entry(&s) == ST_R_TXLOCK, "Transmit's first row is TX lock");
    o = ua_press(&s, UK_LR, 0, -1, &io);
    CHECK(s.view == UA_V_SET && o.act == UA_A_DRAW, "left: the groups");
    ua_press(&s, UK_NUM, 0, 0, &io);
    CHECK(s.view == UA_V_SET && s.msg != NULL, "0 opens nothing");
    ua_press(&s, UK_LR, 0, 1, &io);
    CHECK(s.view == UA_V_SETPAGE, "right opens");
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(s.view == UA_V_SET && o.act == UA_A_DRAW, "held: the groups");
    o = ua_press(&s, UK_ENC, 1, 0, &io);
    CHECK(s.view == UA_V_APPS && o.act == UA_A_DRAW, "held again: the apps");
    /* every row on its group's page: the press edits, the knob and the arrows step, the press keeps,
     * the hold undoes; an action row does its job and sets nothing */
    unsigned seen = 0;
    for (unsigned g = 0; g < ST_GROUPS; g++) {
        ua_init(&s);
        s.view = UA_V_SET;
        s.group = (uint8_t)g;
        s.store_closed = 1;   /* store-v2-fix-4: Reset store shown too */
        ua_press(&s, UK_ENC, 0, 0, &io);
        uint16_t idx[ST_ROWS];
        const unsigned n = ua_set_rows(&s, idx);
        for (unsigned i = 0; i < n; i++, seen++) {
            const unsigned r = idx[i];
            const st_entry_t *w = &st_table[r];
            CHECK(ua_set_entry(&s) == (int)r && w->group == g && s.row == i, "row %u on group %u", r, g);
            if (w->kind == ST_ACTION) {
                sets = 0;
                o = ua_press(&s, UK_ENC, 0, 0, &io);
                CHECK(o.act == (r == ST_R_CWKEYER ? UA_A_CW_PANEL : r == ST_R_RESETSTORE ? UA_A_RESETSTORE : r == ST_R_FWUPDATE ? UA_A_FWUPDATE : UA_A_ACT) && sets == 0 && !s.edit, "action row %u", r);
            } else if (w->kind == ST_INFO || w->kind == ST_TEXT) {   /* settings-move-8: no edit (text: no text_set in this io) */
                sets = 0;
                o = ua_press(&s, UK_ENC, 0, 0, &io);
                CHECK(o.act == UA_A_MSG && sets == 0 && !s.edit, "info or text row %u: no edit", r);
            } else {
                for (int32_t v = w->lo; v <= w->hi && v <= w->lo + 40; v++) {
                    store[sk(r)] = v;
                    o = ua_press(&s, UK_ENC, 0, 0, &io);
                    CHECK(o.act == UA_A_VALUE && s.edit && s.undo == v, "row %u edit", r);
                    o = ua_press(&s, UK_TURN, 0, 1, &io);
                    CHECK(o.act == UA_A_VALUE && store[sk(r)] == st_step(r, v, 1), "row %u knob", r);
                    CHECK((s.msg != NULL) == ((w->flags & ST_F_STORED) != 0), "row %u stored-only note", r);
                    ua_press(&s, UK_LR, 0, -1, &io);
                    CHECK(store[sk(r)] == st_step(r, st_step(r, v, 1), -1) && s.edit, "row %u left steps in an edit", r);
                    ua_press(&s, UK_TURN, 0, 2, &io);
                    o = ua_press(&s, UK_MENU, 1, 0, &io);
                    CHECK(store[sk(r)] == v && !s.edit && s.view == UA_V_SETPAGE, "row %u hold undoes", r);
                    ua_press(&s, UK_ENC, 0, 0, &io);
                    ua_press(&s, UK_TURN, 0, 1, &io);
                    o = ua_press(&s, UK_ENC, 0, 0, &io);
                    CHECK(store[sk(r)] == st_step(r, v, 1) && !s.edit && o.act == UA_A_VALUE, "row %u press keeps", r);
                }
            }
            ua_press(&s, UK_TURN, 0, 1, &io);
        }
        CHECK(n == 0 || s.row == n - 1, "group %u: the knob stops at the last row", g);
    }
    CHECK(seen == ST_ROWS - 11u, "every row but 523 and 540 (decoders-mode), 410 and the 3 Goertzel row (decoders-own), 173 CW offset (fix-130-2), SAM on Mode (mode-rows), FM on Mode (fm-recall), AM on Mode (am-fm-always), 75 Freq. calibration (freqcal-hide) on a page: %u", seen);
    {   /* settings-time: with the clock from GPS the Time rows leave group 7's page, the rest kept */
        uint16_t ix[ST_ROWS], all[ST_ROWS]; unsigned hid = 0;
        ua_clock = 0; ua_init(&s); s.group = 6;
        const unsigned n6 = ua_set_rows(&s, ix), a6 = st_rows(6, ST_M_PMR171, all, ST_ROWS);
        for (unsigned i = 0; i < n6; i++) hid += ix[i] >= ST_R_TIME_H && ix[i] <= ST_R_TIME_S;
        CHECK(hid == 0 && n6 + 3u == a6, "the Time rows hidden unless set by hand: %u of %u", n6, a6);
        ua_clock = 2;
    }
    /* store-v2-fix-4: System's Reset store row only while the store is closed; its press asks for the confirm */
    for (int closed = 0; closed < 2; closed++) {
        ua_init(&s);
        s.view = UA_V_SET;
        s.group = 10;   /* System (settings.c st_groups) */
        s.store_closed = (uint8_t)closed;
        ua_press(&s, UK_ENC, 0, 0, &io);
        uint16_t idx[ST_ROWS];
        const unsigned n = ua_set_rows(&s, idx);
        unsigned has = 0;
        for (unsigned i = 0; i < n; i++)
            has += idx[i] == ST_R_RESETSTORE;
        CHECK(has == (unsigned)closed, "Reset store row %u times with the store %s", has, closed ? "closed" : "open");
        for (unsigned i = 0; i < n; i++) {   /* store-v3: each row from a fresh page (System has more rows on master) */
            ua_init(&s);
            s.view = UA_V_SET;
            s.group = 10;
            s.store_closed = (uint8_t)closed;
            ua_press(&s, UK_ENC, 0, 0, &io);
            s.row = (uint16_t)i;
            sets = 0;
            o = ua_press(&s, UK_ENC, 0, 0, &io);
            CHECK(closed || o.act != UA_A_RESETSTORE, "store open: no row asks for Reset store");
            if (idx[i] == ST_R_RESETSTORE)
                CHECK(o.act == UA_A_RESETSTORE && sets == 0, "store closed: the row asks for the confirm");
        }
    }
    /* a number typed as shown, clamped; up and down step by 10 */
    ua_init(&s);
    s.view = UA_V_SET;
    ua_press(&s, UK_NUM, 0, 1, &io);
    s.row = 1;
    store[UA_ID_SLEEP] = 0;
    ua_press(&s, UK_ENC, 0, 0, &io);
    ua_press(&s, UK_NUM, 0, 3, &io);
    ua_press(&s, UK_NUM, 0, 0, &io);
    CHECK(store[UA_ID_SLEEP] == 3, "30 s typed: 3 stored");
    ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(store[UA_ID_SLEEP] == 13, "up: 10 steps");
    for (int k = 0; k < 3; k++)
        ua_press(&s, UK_NUM, 0, 9, &io);
    CHECK(store[UA_ID_SLEEP] == 15, "999 s clamped: %ld", (long)store[UA_ID_SLEEP]);
    ua_press(&s, UK_ENC, 0, 0, &io);
    s.row = 0;
    store[UA_ID_BACKLIGHT] = 0;
    ua_press(&s, UK_ENC, 0, 0, &io);
    ua_press(&s, UK_NUM, 0, 2, &io);
    CHECK(store[UA_ID_BACKLIGHT] == 3, "brightness 2 typed: 3 stored");
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(store[UA_ID_BACKLIGHT] == 0, "brightness put back");
    s.row = 2;   /* a list takes no digits */
    ua_press(&s, UK_ENC, 0, 0, &io);
    o = ua_press(&s, UK_NUM, 0, 1, &io);
    CHECK(o.act == UA_A_MSG && s.edit, "a list: no digits");
    ua_press(&s, UK_ENC, 0, 0, &io);
    /* a refused set leaves the value and says why through the glue */
    ua_init(&s);
    s.view = UA_V_SET;
    ua_press(&s, UK_NUM, 0, 3, &io);
    s.row = 1;
    CHECK(ua_set_entry(&s) == ST_R_TXRANGE, "Transmit's second row is TX range");
    store[sk(ST_R_TXRANGE)] = 0;
    refuse_row = ST_R_TXRANGE;
    ua_press(&s, UK_ENC, 0, 0, &io);
    o = ua_press(&s, UK_TURN, 0, 1, &io);
    CHECK(o.act == UA_A_MSG && store[sk(ST_R_TXRANGE)] == 0, "refused");
    refuse_row = -1;
    /* a refused undo (transmitting) keeps the edit open and its undo (review finding 2) */
    ua_press(&s, UK_ENC, 0, 0, &io);
    store[sk(ST_R_TXRANGE)] = 0;
    ua_press(&s, UK_ENC, 0, 0, &io);
    ua_press(&s, UK_TURN, 0, 1, &io);
    CHECK(store[sk(ST_R_TXRANGE)] == 1 && s.edit, "edited to 1");
    refuse_row = ST_R_TXRANGE;
    o = ua_press(&s, UK_ENC, 1, 0, &io);
    CHECK(o.act == UA_A_MSG && s.edit && store[sk(ST_R_TXRANGE)] == 1, "a refused undo keeps the edit open");
    refuse_row = -1;
    o = ua_press(&s, UK_ENC, 1, 0, &io);
    CHECK(!s.edit && store[sk(ST_R_TXRANGE)] == 0, "the undo, once allowed");
    /* the key lines */
    const ua_pair_t *p;
    s.edit = 1;
    CHECK(ua_bar(&s, &p) == 3 && !strcmp(p[2].what, "undo"), "edit bar");
    s.edit = 0;
    CHECK(ua_bar(&s, &p) == 3 && !strcmp(p[2].what, "groups"), "page bar");
    s.view = UA_V_SET;
    CHECK(ua_bar(&s, &p) == 3 && !strcmp(p[1].what, "open"), "group list bar");
    /* no io: nothing set, no edit */
    ua_init(&s);
    s.view = UA_V_SETPAGE;
    sets = 0;
    ua_press(&s, UK_MENU, 0, 0, NULL);
    ua_press(&s, UK_TURN, 0, 1, NULL);
    CHECK(sets == 0 && !s.edit, "no io");
    for (unsigned r = 0; r < ST_ROWS; r++)   /* no MODE key row: the MODE key opens the Modes list itself */
        CHECK(strcmp(st_table[r].label, "MODE key") != 0, "no MODE key row");
    CHECK(UA_ID_LAYOUT == UA_ID_SCAN_END && st_table[ST_R_LAYOUT].hi == 4 && st_table[ST_R_LAYOUT].opt != NULL, "the layout id after the scan's, five layouts");
    CHECK(UA_ID_SCAN_FIRST == UA_ID_END + 1 && UA_ID_SCAN_END - UA_ID_SCAN_FIRST == 7, "seven scan ids after the MODE key's");
    /* the SET rows keep their ids */
    const unsigned keyed[][2] = { { ST_R_BRIGHT, UA_ID_BACKLIGHT }, { ST_R_SLEEP, UA_ID_SLEEP }, { ST_R_KEYLABELS, UA_ID_KEY_LABELS },
        { ST_R_LINKED, UA_ID_LINKED_VIEW }, { ST_R_APPS, UA_ID_APPS_ORDER }, { ST_R_CLOCK, UA_ID_CLOCK }, { ST_R_LAYOUT, UA_ID_LAYOUT },
        { ST_R_SCAN_RANGE, UA_ID_SCAN_RANGE }, { ST_R_SCAN_FROM, UA_ID_SCAN_FROM }, { ST_R_SCAN_TO, UA_ID_SCAN_TO },
        { ST_R_SCAN_ON_SIG, UA_ID_SCAN_ON_SIG }, { ST_R_SCAN_WAIT, UA_ID_SCAN_WAIT }, { ST_R_SCAN_TIME, UA_ID_SCAN_TIME },
        { ST_R_SCAN_PRIO, UA_ID_SCAN_PRIO }, { ST_R_SCAN_LEVEL, UA_ID_SCAN_LEVEL } };
    for (unsigned i = 0; i < sizeof keyed / sizeof keyed[0]; i++)
        CHECK(st_table[keyed[i][0]].key == keyed[i][1], "row %u key %u", keyed[i][0], keyed[i][1]);
}

/* linked-off: the linked view off by default; its page and its close drawn a band a pass */
static void test_linked_off(void)
{
    ua_state_t s;
    ua_init(&s);
    ua_links_t l;
    memset(&l, 0, sizeof l);
    l.bits[0] = UA_L_UP | UA_L_CONTROL;
    CHECK(ua_linked_poll(&s, &l, 0) == 0 && s.view == UA_V_NONE, "the default 0: no linked view with control held");
    char t[24];
    st_text(ST_R_LINKED, 0, t, sizeof t);
    CHECK(strcmp(t, "never") == 0, "store value 0 shows never: %s", t);
    ua_stage_t g = { -1, 0 };
    int y = -1, h = -1;
    CHECK(ua_stage_step(&g, 40, 240, &y, &h) == 0, "nothing staged");
    ua_stage_start(&g, 1);
    CHECK(g.clear == 1 && g.row == 0, "a staged clear starts at row 0");
    int bands = 0, ok = 1;
    while (ua_stage_step(&g, 40, 240, &y, &h) == 1) { ok &= y == 40 * bands && h == 40; bands++; }
    CHECK(bands == 6 && ok, "one 40-row band a pass, 6 for 240 rows: %d", bands);
    CHECK(g.row == -1 && ua_stage_step(&g, 40, 240, &y, &h) == 0, "finished once, then nothing");
    ua_stage_start(&g, 0);
    CHECK(g.clear == 0, "a page draw");
    for (int i = 0; i < 4; i++) (void)ua_stage_step(&g, 50, 240, &y, &h);
    CHECK(ua_stage_step(&g, 50, 240, &y, &h) == 1 && y == 200 && h == 40, "the last band cut to the screen: %d %d", y, h);
    (void)ua_stage_step(&g, 40, 240, &y, &h);
    ua_stage_start(&g, 0);
    CHECK(ua_stage_step(&g, 40, 240, &y, &h) == 1 && y == 0, "a new start draws from the top again");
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
    CHECK(ua_linked_poll(&s, &l, 1) == 0 && s.view == UA_V_NONE, "no control, no view");
    l.bits[1] = UA_L_UP | UA_L_CONTROL;
    CHECK(ua_links_holder(&l) == 1, "holder");
    CHECK(ua_linked_poll(&s, &l, 0) == 0 && s.view == UA_V_NONE, "setting never");
    CHECK(ua_linked_poll(&s, &l, 1) == 1 && s.view == UA_V_LINKED, "linked shows");
    o = ua_press(&s, UK_BAND, 0, 0, &io);
    CHECK(o.act == UA_A_PASS && s.view == UA_V_NONE, "any key takes the screen back");
    CHECK(ua_linked_poll(&s, &l, 1) == 0 && s.view == UA_V_NONE, "stays back while the same control holds");
    l.bits[1] = UA_L_UP;
    ua_linked_poll(&s, &l, 1);
    l.bits[1] |= UA_L_CONTROL;
    CHECK(ua_linked_poll(&s, &l, 1) == 1 && s.view == UA_V_LINKED, "shows again on the next control");
    CHECK(ua_linked_poll(&s, &l, 0) == 1 && s.view == UA_V_NONE, "setting off closes it");
    s.view = UA_V_APPS;
    CHECK(ua_linked_poll(&s, &l, 1) == 0 && s.view == UA_V_APPS, "never over the apps");
}

/* settings-move-8: the text entry: the knob picks, right moves on, left deletes, press sets, hold leaves it */
static void test_text_entry(void)
{
    const ua_io_t tio = { get, set, NULL, tset };
    ua_state_t s;
    memset(&s, 0, sizeof s);
    s.model = ST_M_PMR171;
    s.view = UA_V_SET;
    snprintf(tstore, sizeof tstore, "VE1AB");
    ua_press(&s, UK_NUM, 0, 5, &tio);
    uint16_t idx[ST_ROWS];
    const unsigned n = ua_set_rows(&s, idx);
    unsigned i = 0;
    while (i < n && idx[i] != ST_R_FT8_STATION)
        i++;
    CHECK(i < n, "the FT8 station row is on Modes");
    ua_press(&s, UK_TURN, 0, (int)i, &tio);
    ua_out_t o = ua_press(&s, UK_ENC, 0, 0, &tio);
    char t[48];
    ua_text_shown(&s, t, sizeof t);
    CHECK(o.act == UA_A_VALUE && s.edit && !strcmp(t, "VE1AB[_]"), "the edit opens at the end: %s", t);
    static const int keys[][2] = { { UK_TURN, 3 }, { UK_LR, 1 }, { UK_TURN, 1 }, { UK_TURN, -1 }, { UK_LR, 1 }, { UK_TURN, 6 }, { UK_LR, 1 }, { UK_TURN, 14 },
                                   { UK_LR, 1 }, { UK_TURN, 35 }, { UK_LR, 1 }, { UK_LR, -1 }, { UK_TURN, 35 }, { UK_LR, 1 }, { UK_TURN, 32 } };
    for (unsigned k = 0; k < sizeof keys / sizeof keys[0]; k++)
        ua_press(&s, (unsigned)keys[k][0], 0, keys[k][1], &tio);
    ua_text_shown(&s, t, sizeof t);
    CHECK(!strcmp(t, "VE1ABC FN8[5]") && tsets == 0, "typed, a space and a delete: %s", t);
    o = ua_press(&s, UK_ENC, 1, 0, &tio);
    CHECK(!s.edit && tsets == 0 && !strcmp(tstore, "VE1AB"), "a hold leaves it as it was");
    ua_press(&s, UK_ENC, 0, 0, &tio);
    ua_press(&s, UK_TURN, 0, 3, &tio);
    ua_press(&s, UK_LR, 0, 1, &tio);
    ua_press(&s, UK_TURN, 0, 1, &tio);
    ua_press(&s, UK_TURN, 0, -1, &tio);
    trefuse = 1;
    o = ua_press(&s, UK_ENC, 0, 0, &tio);
    CHECK(o.act == UA_A_MSG && s.edit && tsets == 0, "refused: the edit stays");
    trefuse = 0;
    o = ua_press(&s, UK_ENC, 0, 0, &tio);
    CHECK(o.act == UA_A_VALUE && !s.edit && tsets == 1 && !strcmp(tstore, "VE1ABC"), "pressed: set, the space after cut: %s", tstore);
    snprintf(tstore, sizeof tstore, "AAAAAAAAAAAAAAAA");
    ua_press(&s, UK_ENC, 0, 0, &tio);
    o = ua_press(&s, UK_TURN, 0, 1, &tio);
    CHECK(o.act == UA_A_MSG && strlen(s.text) == 16, "no character past the row's 16");
    ua_press(&s, UK_ENC, 1, 0, &tio);
}

/* About: the rows from what the glue reads, the calibration's words, the scroll and the way back */
static void test_gps(void)
{
    /* the NMEA reference fix (gps/test: JN58sc), moving at 41.4 km/h on 84.4 degrees */
    ua_gps_t g = { 1000u, 1, 8, 0x1Fu, 481173000, 115166667, 5454, 414, 844, 2094, 3, 23, 1, 12u * 3600000u + 35u * 60000u + 19000u,
                   "JN58sc28", 0, 6 * 60 + 5, 17 * 60 + 9, 0, 0, 0, 0, 0, 0 };
    ua_about_row_t r[UA_GPS_ROWS];
    int dd;
    memset(r, 0x55, sizeof r);
    CHECK(ua_gps_rows(&g, r) == UA_GPS_ROWS, "gps: row count");
    CHECK(!strcmp(r[0].label, "Status") && !strcmp(r[0].value, "GPS fix, 8 sats"), "gps: status %s", r[0].value);
    CHECK(!strcmp(r[1].label, "Latitude") && !strcmp(r[1].value, "48.1173 N") && !strcmp(r[2].value, "11.5166 E"), "gps: position %s %s", r[1].value, r[2].value);
    CHECK(!strcmp(r[3].value, "545.4 m") && !strcmp(r[4].value, "41.4 km/h"), "gps: height %s speed %s", r[3].value, r[4].value);
    CHECK(!strcmp(r[5].value, "84.4 deg") && ua_gps_heading(&g, &dd) == UA_HD_COURSE && dd == 844, "gps: heading %s", r[5].value);
    CHECK(!strcmp(r[6].value, "12:35:19") && !strcmp(r[7].value, "GPS"), "gps: utc %s from %s", r[6].value, r[7].value);
    CHECK(!strcmp(r[8].value, "06:05 UTC") && !strcmp(r[9].value, "17:09 UTC"), "gps: sun %s %s", r[8].value, r[9].value);
    for (unsigned i = 0; i < UA_GPS_ROWS; i++)
        CHECK(r[i].label && r[i].label[0] && strlen(r[i].value) > 0 && strlen(r[i].value) <= 16, "gps: row %u fits", i);
    /* south and west, below the sea; standing still: no course, so no heading without a compass */
    g.lat_e7 = -338688000; g.lon_e7 = -740060000; g.alt_dm = -25; g.speed_dkmh = UA_GPS_MOVING_DKMH - 1u;
    ua_gps_rows(&g, r);
    CHECK(!strcmp(r[1].value, "33.8688 S") && !strcmp(r[2].value, "74.0060 W") && !strcmp(r[3].value, "-2.5 m"), "gps: south west %s %s, %s", r[1].value, r[2].value, r[3].value);
    CHECK(!strcmp(r[5].value, "--") && ua_gps_heading(&g, &dd) == UA_HD_NONE, "gps: still, no compass: no heading");
    g.compass = 1; g.compass_dd = 2705;
    ua_gps_rows(&g, r);
    CHECK(!strcmp(r[5].value, "270.5 deg") && ua_gps_heading(&g, &dd) == UA_HD_COMPASS && dd == 2705, "gps: compass %s", r[5].value);
    g.speed_dkmh = UA_GPS_MOVING_DKMH;
    CHECK(ua_gps_heading(&g, &dd) == UA_HD_COMPASS && dd == 2705, "gps: moving: the compass over the course");
    {
        char cap[32];
        ua_gps_caption(&g, UA_HD_COMPASS, cap, sizeof cap);
        CHECK(!strcmp(cap, "Compass"), "gps: caption %s", cap);
        g.attitude = 1; g.pitch_dd = 25; g.roll_dd = -14;
        ua_gps_caption(&g, UA_HD_COMPASS, cap, sizeof cap);
        CHECK(!strcmp(cap, "Compass P+3 R-1"), "gps: caption with tilt %s", cap);
        g.pitch_dd = -905; g.roll_dd = 1800;
        ua_gps_caption(&g, UA_HD_NONE, cap, sizeof cap);
        CHECK(!strcmp(cap, "No compass P-91 R+180"), "gps: caption, no heading %s", cap);
        g.attitude = 0;
    }
    g.compass = 0;
    CHECK(ua_gps_heading(&g, &dd) == UA_HD_COURSE && dd == 844, "gps: moving, no compass: the course");
    /* the polar answers */
    g.sun = 1; ua_gps_rows(&g, r);
    CHECK(!strcmp(r[8].value, "up all day") && !strcmp(r[9].value, "up all day"), "gps: midnight sun");
    g.sun = 2; ua_gps_rows(&g, r);
    CHECK(!strcmp(r[8].value, "down all day") && !strcmp(r[9].value, "down all day"), "gps: polar night");
    g.sun = -1; ua_gps_rows(&g, r);
    CHECK(!strcmp(r[8].value, "--") && !strcmp(r[9].value, "--"), "gps: sun not worked out");
    /* lines but no fix: the satellites still count, every fix value gone, the clock kept */
    g.fix = 0; g.sats = 3; g.sun = 0; g.clock_src = 1;
    ua_gps_rows(&g, r);
    CHECK(!strcmp(r[0].value, "No fix, 3 sats") && !strcmp(r[1].value, "--") && !strcmp(r[2].value, "--") && !strcmp(r[3].value, "--")
          && !strcmp(r[4].value, "--") && !strcmp(r[5].value, "--") && !strcmp(r[8].value, "--"), "gps: no fix %s", r[0].value);
    CHECK(!strcmp(r[6].value, "12:35:19") && !strcmp(r[7].value, "the laptop"), "gps: no fix, the clock %s from %s", r[6].value, r[7].value);
    /* no NMEA for 5 s, or none since the start: "No GPS data", even with a fix still held */
    g.fix = 1; g.line_age_ms = UA_GPS_NODATA_MS - 1u;
    CHECK(ua_gps_data(&g), "gps: 4.999 s: still data");
    g.line_age_ms = UA_GPS_NODATA_MS;
    ua_gps_rows(&g, r);
    CHECK(!ua_gps_data(&g) && !strcmp(r[0].value, "No GPS data") && !strcmp(r[1].value, "--") && !strcmp(r[8].value, "--"), "gps: 5 s: no data %s", r[0].value);
    CHECK(ua_gps_heading(&g, &dd) == UA_HD_NONE, "gps: no data, no compass: no heading");
    memset(&g, 0, sizeof g);
    g.line_age_ms = 0xFFFFFFFFu; g.clock_src = 7;
    ua_gps_rows(&g, r);
    CHECK(!strcmp(r[0].value, "No GPS data") && !strcmp(r[6].value, "not set") && !strcmp(r[7].value, "not known"), "gps: never: %s %s %s", r[0].value, r[6].value, r[7].value);
    /* the tile opens it; nothing moves it; hold MENU or the knob goes back */
    ua_state_t s;
    ua_init(&s);
    s.view = UA_V_APPS;
    s.app = 2;
    CHECK(!strcmp(ua_apps[2].name, "GPS") && ua_apps[2].kind == UA_K_GPS, "gps: tile 3");
    ua_out_t o = ua_press(&s, UK_ENC, 0, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_GPS, "gps: opens");
    o = ua_press(&s, UK_TURN, 0, 1, NULL);
    CHECK(o.act != UA_A_DRAW && s.view == UA_V_GPS, "gps: the knob draws nothing");
    o = ua_press(&s, UK_MENU, 0, 0, NULL);
    CHECK(s.view == UA_V_GPS && o.act != UA_A_DRAW, "gps: MENU short stays");
    const ua_pair_t *p;
    CHECK(ua_bar(&s, &p) == 1 && !strcmp(p[0].key, "MENU") && !strcmp(p[0].what, "hold: back"), "gps: bar");
    o = ua_press(&s, UK_MENU, 1, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS && s.app == 2, "gps: hold MENU back");
    ua_press(&s, UK_ENC, 0, 0, NULL);
    o = ua_press(&s, UK_ENC, 1, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS, "gps: hold the knob back");
}

/* about-scroll: the sideways scroll of a picked long value: a pause, a character each STEP, a pause, again */
static void test_about_pace(void)
{
    const unsigned h = 7u;
    const uint32_t P = UA_ABOUT_PAUSE_MS, S = UA_ABOUT_STEP_MS, per = 2u * P + h * S;
    CHECK(S >= 250u && S <= 333u, "pace: %u ms a character is 3 to 4 a second", (unsigned)S);
    CHECK(P >= 1000u, "pace: a pause of %u ms at each end", (unsigned)P);
    for (uint32_t t = 0; t < 3u * per; t += 7u)
        CHECK(ua_about_offset(0, t) == 0, "pace: nothing hidden never moves, at %u", (unsigned)t);
    CHECK(ua_about_offset(h, 0) == 0 && ua_about_offset(h, P - 1u) == 0 && ua_about_offset(h, P + S - 1u) == 0, "pace: the start pause");
    CHECK(ua_about_offset(h, P + S) == 1u && ua_about_offset(h, P + 3u * S) == 3u && ua_about_offset(h, P + 4u * S - 1u) == 3u, "pace: one character each step");
    CHECK(ua_about_offset(h, P + h * S) == h && ua_about_offset(h, P + h * S + P - 1u) == h && ua_about_offset(h, per - 1u) == h, "pace: the end pause shows the last characters");
    CHECK(ua_about_offset(h, per) == 0 && ua_about_offset(h, per + P + 2u * S) == 2u && ua_about_offset(h, 5u * per + P + 2u * S) == 2u, "pace: then it starts again");
    unsigned prev = 0, last = 0;
    for (uint32_t t = 0; t < per; t++) {
        const unsigned o = ua_about_offset(h, t);
        CHECK(o >= prev && o <= h, "pace: never back or past the end, at %u", (unsigned)t);
        if (o != prev) CHECK(o == prev + 1u, "pace: never skips a character");
        prev = o; last = o;
    }
    CHECK(last == h, "pace: reaches the end");
}

static void test_about(void)
{
    ua_about_t in = { "1.0-beta1-test.6", "22f9adf8", "", "Dec  7 2026 15:40:00", NULL, { 0x00390021u, 0x3438510Au, 0x30363630u }, UA_CAL_KEPT, 0 };
    ua_about_row_t r[UA_ABOUT_ROWS];
    memset(r, 0x55, sizeof r);
    CHECK(ua_about_rows(&in, r) == UA_ABOUT_ROWS, "about: row count");
    CHECK(!strcmp(r[0].label, "Version") && !strcmp(r[0].value, "1.0-beta1-test.6"), "about: version %s", r[0].value);
    CHECK(!strcmp(r[1].value, "22f9adf8") && !strcmp(r[2].value, "not known"), "about: commits %s %s", r[1].value, r[2].value);
    CHECK(!strcmp(r[3].value, "Dec 7 2026 15:40:00"), "about: built, one space: %s", r[3].value);
    CHECK(!strcmp(r[4].value, "not known: receive only"), "about: no board %s", r[4].value);
    CHECK(!strcmp(r[5].label, "Serial number") && !strcmp(r[5].value, "003900213438510A30363630"), "about: serial %s", r[5].value);
    CHECK(!strcmp(r[6].value, "stock, serial EEPROM") && !strcmp(r[7].value, "kept from an earlier start"), "about: cal %s / %s", r[6].value, r[7].value);
    CHECK(!strcmp(r[9].value, "github.com/picocryptfan/openpmr") && !strcmp(r[10].value, "GPL-3.0-or-later; based on UHSDR"), "about: source and licence");
    CHECK(!strcmp(r[8].label, "First transmission") && !strcmp(r[8].value, "none recorded"), "about: no transmission yet: %s", r[8].value);
    in.first_tx = ua_first_tx_stamp(2026, 12, 30); ua_about_rows(&in, r);
    CHECK(!strcmp(r[8].value, "2026-12-30"), "about: the first transmission: %s", r[8].value);
    in.first_tx = ua_first_tx_stamp(2000, 1, 1); ua_about_rows(&in, r);
    CHECK(in.first_tx == UA_FIRST_TX_NO_DATE && !strcmp(r[8].value, "yes, the clock wasn't set"), "about: a clock never set gives no day: %s", r[8].value);
    for (unsigned y = 2026; y <= 2099; y++) for (unsigned m = 1; m <= 12; m++) for (unsigned d = 1; d <= 31; d++) {
        char want[24], got[UA_ABOUT_VALUE];
        snprintf(want, sizeof want, "%04u-%02u-%02u", y, m, d); ua_first_tx_text(ua_first_tx_stamp(y, m, d), got);
        CHECK(!strcmp(want, got), "about: %s read back as %s", want, got);
    }
    CHECK(ua_first_tx_stamp(2025, 12, 31) == 1u && ua_first_tx_stamp(2026, 0, 1) == 1u && ua_first_tx_stamp(2026, 13, 1) == 1u && ua_first_tx_stamp(2026, 1, 0) == 1u && ua_first_tx_stamp(2100, 1, 1) == 1u, "about: no such day");
    for (unsigned i = 0; i < UA_ABOUT_ROWS; i++)
        CHECK(r[i].label && r[i].label[0] && strlen(r[i].value) > 0 && strlen(r[i].value) <= 32, "about: row %u fits", i);
    in.board = "PMR-171, board variant A 2";
    in.release = NULL;
    in.built = "";
    ua_about_rows(&in, r);
    CHECK(!strcmp(r[4].value, "PMR-171, board variant A 2") && !strcmp(r[0].value, "not known") && !strcmp(r[3].value, "not known"), "about: board and the not-known values");
    /* every state: the unit's own only once imported or kept, a word for each, and one past the end */
    for (unsigned c = 0; c <= UA_CAL_CHECK_FAILED + 1u; c++) {
        const char *src, *st;
        ua_about_cal(c, &src, &st);
        const int own = c == UA_CAL_IMPORTED || c == UA_CAL_KEPT;
        CHECK(src && st && st[0] && strlen(st) <= 32 && !strcmp(src, own ? "stock, serial EEPROM" : "defaults, not this unit's"), "about: cal %u", c);
        CHECK(c > UA_CAL_CHECK_FAILED ? !strcmp(st, "not known") : strcmp(st, "not known") != 0, "about: cal %u words", c);
    }
    /* the pick: the knob moves the highlight a row, the list follows so it is shown; no wrap; a redraw only when it moved */
    ua_state_t s;
    ua_init(&s);
    s.view = UA_V_APPS;
    s.app = 8;
    CHECK(!strcmp(ua_apps[8].name, "ABOUT") && ua_apps[8].kind == UA_K_ABOUT, "about: tile 9");
    s.about_top = 5;
    s.about_sel = 7;
    ua_out_t o = ua_press(&s, UK_ENC, 0, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_ABOUT && s.about_top == 0 && s.about_sel == 0, "about: opens with the first row picked");
    o = ua_press(&s, UK_TURN, 0, 1, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == 1 && s.about_top == 0, "about: knob down picks the next row, list stays");
    o = ua_press(&s, UK_TURN, 0, 6, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == 7 && s.about_top == 0, "about: the last shown row, list stays");
    o = ua_press(&s, UK_TURN, 0, 1, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == 8 && s.about_top == 1, "about: past the last shown row, list follows %u", s.about_top);
    o = ua_press(&s, UK_TURN, 0, 9, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == UA_ABOUT_ROWS - 1u && s.about_top == UA_ABOUT_ROWS - UA_ABOUT_SHOWN, "about: stops at the last row %u %u", s.about_sel, s.about_top);
    o = ua_press(&s, UK_TURN, 0, 1, NULL);
    CHECK(o.act == UA_A_NONE && s.about_sel == UA_ABOUT_ROWS - 1u, "about: past the end, nothing");
    o = ua_press(&s, UK_UD, 0, 1, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == UA_ABOUT_ROWS - 2u && s.about_top == UA_ABOUT_ROWS - UA_ABOUT_SHOWN, "about: up arrow picks the row above, list stays");
    o = ua_press(&s, UK_UD, 0, (int)UA_ABOUT_ROWS - 3, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == 1 && s.about_top == 1, "about: up to the first shown row %u %u", s.about_sel, s.about_top);
    o = ua_press(&s, UK_UD, 0, 1, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == 0 && s.about_top == 0, "about: above the first shown row, list follows");
    o = ua_press(&s, UK_UD, 0, 1, NULL);
    CHECK(o.act == UA_A_NONE && s.about_sel == 0 && s.about_top == 0, "about: past the top, nothing");
    o = ua_press(&s, UK_UD, 0, -1, NULL);
    CHECK(o.act == UA_A_DRAW && s.about_sel == 1 && s.about_top == 0, "about: down arrow down");
    for (unsigned k = 0; k < 40; k++) {   /* any walk keeps the pick on screen */
        ua_press(&s, k % 3 ? UK_TURN : UK_UD, 0, (int)(k % 5) - 2, NULL);
        CHECK(s.about_sel >= s.about_top && s.about_sel < s.about_top + UA_ABOUT_SHOWN && s.about_sel < UA_ABOUT_ROWS, "about: pick shown at step %u", k);
    }
    s.about_sel = 1; s.about_top = 0;
    o = ua_press(&s, UK_MENU, 0, 0, NULL);
    CHECK(o.act == UA_A_MSG && s.view == UA_V_ABOUT && s.msg, "about: MENU short: a message, stays");
    o = ua_press(&s, UK_NUM, 0, 3, NULL);
    CHECK(o.act == UA_A_MSG && s.view == UA_V_ABOUT, "about: a number: a message");
    const ua_pair_t *p;
    CHECK(ua_bar(&s, &p) == 2 && !strcmp(p[0].what, "scroll") && !strcmp(p[1].what, "hold: back"), "about: bar");
    test_about_pace();
    o = ua_press(&s, UK_MENU, 1, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS && s.app == 8, "about: hold MENU back");
    ua_press(&s, UK_ENC, 0, 0, NULL);
    o = ua_press(&s, UK_ENC, 1, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS, "about: hold the knob back");
}

static void test_ft8(void)
{
    ua_state_t s;
    ua_init(&s);
    ua_open_apps(&s);
    unsigned i = 0;
    while (i < UA_APPS && strcmp(ua_apps[i].name, "FT8")) i++;
    CHECK(i < UA_APPS && ua_apps[i].kind == UA_K_FT8, "ft8: the tile is built");
    s.app = (uint8_t)i;
    ua_out_t o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(o.act == UA_A_FT8 && s.view == UA_V_NONE && o.tx == 0, "ft8: MENU sets FT8, the apps close");
    s.view = UA_V_APPS;
    o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_FT8 && s.view == UA_V_NONE, "ft8: the knob press too");
    s.view = UA_V_APPS;
    s.app = (uint8_t)((i / UA_PER_PAGE) * UA_PER_PAGE);
    o = ua_press(&s, UK_NUM, 0, (int)(i % UA_PER_PAGE + 1u), &io);
    CHECK(i % UA_PER_PAGE + 1u > 9u ? o.act == UA_A_MSG && s.view == UA_V_APPS : o.act == UA_A_FT8, "ft8: its digit");
    ua_ft8_t t = { 0 };
    unsigned m = 0;
    uint32_t hz = 1;
    CHECK(!ua_ft8_end(&t, UK_MD_USB, 7074000, &m, &hz) && m == UK_MODES && hz == 0, "ft8: not opened, nothing to undo");
    ua_ft8_begin(&t, UK_MD_LSB, 7150000, 7074000);
    CHECK(ua_ft8_end(&t, UK_MD_FT8, 7074000, &m, &hz) && m == UK_MD_LSB && hz == 7150000 && !t.on, "ft8: MENU puts the mode and dial back");
    CHECK(!ua_ft8_end(&t, UK_MD_FT8, 7074000, &m, &hz), "ft8: only once");
    ua_ft8_begin(&t, UK_MD_LSB, 7150000, 7074000);
    CHECK(!ua_ft8_end(&t, UK_MD_CW, 7074000, &m, &hz) && m == UK_MODES && hz == 0 && !t.on, "ft8: a mode picked keeps the frequency too (the owner)");
    CHECK(!ua_ft8_end(&t, UK_MD_FT8, 7074000, &m, &hz) && hz == 0, "ft8: and the old dial is forgotten");
    for (unsigned k = 0; k < UK_MODES; k++) {
        ua_ft8_begin(&t, UK_MD_LSB, 7150000, 7074000);
        const int back = ua_ft8_end(&t, k, 7074000, &m, &hz);
        CHECK(k == UK_MD_FT8 ? back && m == UK_MD_LSB && hz == 7150000 : !back && m == UK_MODES && hz == 0, "ft8: mode %u picked", k);
    }
    ua_ft8_begin(&t, UK_MD_LSB, 7150000, 7074000);
    CHECK(!ua_ft8_end(&t, UK_MD_FT8, 7076000, &m, &hz) && m == UK_MODES && hz == 0, "ft8: tuned in FT8, nothing put back");
    /* fix-359-2: a mode picked on the dial the tile moved to: the screen says the dial stays, once */
    CHECK(!ua_ft8_stays(&t, UK_MD_USB, 7074000), "stays: not in FT8, nothing to say");
    ua_ft8_begin(&t, UK_MD_LSB, 7150000, 7074000);
    CHECK(ua_ft8_stays(&t, UK_MD_USB, 7074000) && ua_ft8_stays(&t, UK_MD_FM, 7074000) && ua_ft8_stays(&t, UK_MD_CW, 7074000), "stays: a voice mode and CW say so");
    CHECK(!ua_ft8_stays(&t, UK_MD_FT8, 7074000), "stays: MENU held, the dial goes back");
    CHECK(!ua_ft8_stays(&t, UK_MD_RTTY, 7080000), "stays: a mode with a dial of its own, or tuned since");
    CHECK(!ua_ft8_end(&t, UK_MD_USB, 7074000, &m, &hz) && hz == 0 && !ua_ft8_stays(&t, UK_MD_USB, 7074000), "stays: said once");
    ua_ft8_begin(&t, UK_MD_LSB, 7074000, 7074000);
    CHECK(!ua_ft8_stays(&t, UK_MD_USB, 7074000), "stays: the tile did not move the dial");
    ua_ft8_begin(&t, UK_MD_USB, 9000000, 9000000);
    CHECK(ua_ft8_end(&t, UK_MD_FT8, 9000000, &m, &hz) && m == UK_MD_USB && hz == 0, "ft8: no band dial, only the mode back");
    ua_ft8_begin(&t, UK_MD_FT8, 14074000, 14074000);
    CHECK(!ua_ft8_end(&t, UK_MD_FT8, 14074000, &m, &hz), "ft8: FT8 already, nothing to undo");
    ua_ft8_begin(&t, UK_MODES + 3u, 7150000, 7074000);
    CHECK(ua_ft8_end(&t, UK_MD_FT8, 7074000, &m, &hz) && m == UK_MODES && hz == 7150000, "ft8: a mode not in the list stays, the dial back");
}

static void test_text(void)
{
    ua_state_t s;
    ua_init(&s);
    ua_open_apps(&s);
    unsigned i = 0;
    while (i < UA_APPS && strcmp(ua_apps[i].name, "TEXT")) i++;
    CHECK(i < UA_APPS && ua_apps[i].kind == UA_K_TEXT, "text: the tile is built");
    s.app = (uint8_t)i;
    ua_out_t o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(o.act == UA_A_TEXT && s.view == UA_V_NONE && o.tx == 0, "text: MENU sets the text mode, the apps close");
    s.view = UA_V_APPS;
    o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_TEXT && s.view == UA_V_NONE, "text: the knob press too");
    CHECK(ua_text_mode(UK_MD_CW) == UK_MD_CW && ua_text_mode(UK_MD_RTTY) == UK_MD_RTTY && ua_text_mode(UK_MD_PSK) == UK_MD_PSK, "text: the last text mode");
    CHECK(ua_text_mode(UK_MD_USB) == UK_MD_CW && ua_text_mode(UK_MD_FT8) == UK_MD_CW && ua_text_mode(UK_MODES) == UK_MD_CW, "text: CW when none");
    ua_ft8_t t = { 0 };
    unsigned m = 0;
    uint32_t hz = 1;
    ua_text_begin(&t, UK_MD_RTTY, UK_MD_LSB, 7080000);
    CHECK(t.on && t.to == UK_MD_RTTY && t.set == 7080000, "text: begun");
    CHECK(ua_ft8_end(&t, UK_MD_RTTY, 7080000, &m, &hz) && m == UK_MD_LSB && hz == 0 && !t.on, "text: MENU puts the mode back, the dial stays");
    ua_text_begin(&t, UK_MD_CW, UK_MD_USB, 14200000);
    CHECK(!ua_ft8_end(&t, UK_MD_CW, 14025000, &m, &hz) && m == UK_MODES && hz == 0, "text: tuned, nothing put back");
    ua_text_begin(&t, UK_MD_PSK, UK_MD_USB, 14070000);
    CHECK(!ua_ft8_end(&t, UK_MD_FM, 14070000, &m, &hz) && m == UK_MODES, "text: a mode picked stays");
    ua_text_begin(&t, UK_MD_CW, UK_MD_CW, 7030000);
    CHECK(!ua_ft8_end(&t, UK_MD_CW, 7030000, &m, &hz), "text: the mode already, nothing to undo");
    ua_text_begin(&t, UK_MD_USB, UK_MD_LSB, 7080000);
    CHECK(t.to == UK_MD_CW && ua_ft8_end(&t, UK_MD_CW, 7080000, &m, &hz) && m == UK_MD_LSB, "text: not a text mode, CW");
    ua_ft8_begin(&t, UK_MD_LSB, 7150000, 7074000);
    CHECK(t.to == UK_MD_FT8, "text: FT8's begin still FT8");
}

/* HFSS: the tile, its keys and its rows (off, on and synced, parked with no sync, refused) */
/* A-CALL: the tile opens its screen; 1-8 send, the knob changes the field, its press moves it, any other key comes out */
static void test_acall_keys(void)
{
    ua_state_t s;
    ua_init(&s);
    ua_open_apps(&s);
    CHECK(!strcmp(ua_apps[1].name, "A-CALL") && ua_apps[1].kind == UA_K_ACALL, "acall: tile 2");
    s.app = 1;
    ua_out_t o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(s.view == UA_V_ACALL && o.act == UA_A_DRAW && s.acl_row == UA_ACL_R_MODE, "acall: opens");
    for (int k = 1; k <= 8; k++) {
        o = ua_press(&s, UK_NUM, 0, k, &io);
        CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_SEND + k - 1 && s.view == UA_V_ACALL, "acall: key %d sends", k);
    }
    o = ua_press(&s, UK_NUM, 0, 9, &io);
    CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_KEY, "acall: 9 is another key");
    o = ua_press(&s, UK_TURN, 0, 1, &io);
    CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_UP, "acall: knob up");
    {   /* acall-2: the right arrow on a slot opens its text entry; t9's keys out, the press sets, a hold leaves */
        ua_state_t e = s;
        e.acl_row = UA_ACL_R_MODE;
        o = ua_press(&e, UK_LR, 0, 1, &io);
        CHECK(!e.acl_edit && !(o.act == UA_A_ACALL && o.arg == UA_ACL_EDIT), "acall: right arrow off a slot opens nothing");
        e.acl_row = UA_ACL_R_ON1 + 4;
        o = ua_press(&e, UK_LR, 0, 1, &io);
        CHECK(e.acl_edit && o.act == UA_A_ACALL && o.arg == UA_ACL_EDIT, "acall: right arrow on slot 5 opens its text");
        for (int k = 0; k <= 9; k++) {
            o = ua_press(&e, UK_NUM, 0, k, &io);
            CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + k, "acall: %d types in the entry, not a send", k);
        }
        o = ua_press(&e, UK_TURN, 0, -1, &io); CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + UA_T9_NEXT, "acall: knob, next pick");
        o = ua_press(&e, UK_UD, 0, 1, &io);    CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + UA_T9_NEXT, "acall: up, next pick");
        o = ua_press(&e, UK_LR, 0, 1, &io);    CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + UA_T9_ACCEPT, "acall: right, moves on");
        o = ua_press(&e, UK_LR, 0, -1, &io);   CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + UA_T9_DEL, "acall: left, deletes");
        o = ua_press(&e, UK_MODE, 0, 0, &io);  CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + UA_T9_MODE, "acall: MODE, t9's mode");
        o = ua_press(&e, UK_DOT, 0, 0, &io);   CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_T9 + UA_T9_PHRASE, "acall: dot, a phrase");
        o = ua_press(&e, UK_ENC, 0, 0, &io);   CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_SAVE && e.view == UA_V_ACALL, "acall: press sets");
        o = ua_press(&e, UK_MENU, 0, 0, &io);  CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_SAVE, "acall: MENU sets");
        o = ua_press(&e, UK_MENU, 1, 0, &io);  CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_CANCEL && e.view == UA_V_ACALL, "acall: a hold leaves it, stays on A-CALL");
    }
    o = ua_press(&s, UK_TURN, 0, -1, &io);
    CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_DOWN, "acall: knob down");
    for (unsigned i = 1; i <= UA_ACL_ROWS; i++) {
        o = ua_press(&s, UK_ENC, 0, 0, &io);
        CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_ROW && s.acl_row == i % UA_ACL_ROWS, "acall: row %u", i);
    }
    o = ua_press(&s, UK_BAND, 0, 0, &io);
    CHECK(o.act == UA_A_ACALL && o.arg == UA_ACL_KEY, "acall: BAND ends a run");
    const ua_pair_t *b;
    CHECK(ua_bar(&s, &b) == 4 && !strcmp(b[0].key, "1-8"), "acall: the bar");
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(s.view == UA_V_APPS && o.act == UA_A_DRAW, "acall: hold MENU goes back");
}

/* apps-join: rows past 255 (8-bit indices wrapped them): found in their group, shown on the page, stepped, saved by their key */
static void test_rows_past_256(void)
{
    CHECK(ST_ROWS > 256u && ST_R_FM_VOL > 255u, "rows past 255: %u, FM volume %u", (unsigned)ST_ROWS, (unsigned)ST_R_FM_VOL);
    ua_state_t s;
    ua_init(&s);
    s.view = UA_V_SETPAGE;
    s.group = st_table[ST_R_FM_VOL].group;
    uint16_t idx[ST_ROWS];
    const unsigned n = ua_set_rows(&s, idx);
    unsigned at = n;
    for (unsigned i = 0; i < n; i++)
        if (idx[i] == ST_R_FM_VOL) at = i;
    CHECK(at < n, "FM volume on its page");
    s.row = (uint16_t)at;
    CHECK(ua_set_entry(&s) == (int)ST_R_FM_VOL, "the page shows FM volume: %d", ua_set_entry(&s));
    store[514] = 5;
    ua_press(&s, UK_ENC, 0, 0, &io);
    ua_press(&s, UK_TURN, 0, 1, &io);
    CHECK(store[514] == 6 && store[sk(ST_R_FM_VOL & 0xFFu)] != 6, "stepped and saved by its key 514: %ld", (long)store[514]);
    ua_press(&s, UK_ENC, 0, 0, &io);
    s.group = st_table[ST_R_ACL_TEXT8].group;
    unsigned seen = 0;
    const unsigned m = ua_set_rows(&s, idx);
    for (unsigned i = 0; i < m; i++)
        seen += idx[i] == ST_R_ACL_TEXT8 || idx[i] == ST_R_ACL_ON8;
    CHECK(seen == 2, "A-CALL's slot 8 rows on its page");
}

static void test_hop(void)
{
    ua_state_t s;
    ua_init(&s);
    s.view = UA_V_APPS;
    s.app = 3;
    CHECK(!strcmp(ua_apps[3].name, "HFSS") && ua_apps[3].kind == UA_K_HOP, "hop: tile 4");
    ua_out_t o = ua_press(&s, UK_ENC, 0, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_HOP, "hop: opens");
    o = ua_press(&s, UK_ENC, 0, 0, NULL);
    CHECK(o.act == UA_A_HOP && o.arg == UA_HOP_ON && o.tx == 0 && s.view == UA_V_HOP, "hop: the press turns it on or off");
    o = ua_press(&s, UK_NUM, 0, 1, NULL);
    CHECK(o.act == UA_A_HOP && o.arg == UA_HOP_ON, "hop: 1 turns it on or off");
    o = ua_press(&s, UK_NUM, 0, 2, NULL);
    CHECK(o.act == UA_A_HOP && o.arg == UA_HOP_SET && o.tx == 0, "hop: 2 picks the hop set");
    o = ua_press(&s, UK_NUM, 0, 5, NULL);
    CHECK(o.act != UA_A_HOP && o.act != UA_A_DRAW && s.view == UA_V_HOP, "hop: 5 does nothing");
    o = ua_press(&s, UK_TURN, 0, 1, NULL);
    CHECK(o.act != UA_A_HOP && o.act != UA_A_DRAW && s.view == UA_V_HOP, "hop: the knob does nothing");
    o = ua_press(&s, UK_MENU, 0, 0, NULL);
    CHECK(o.act != UA_A_HOP && s.view == UA_V_HOP, "hop: MENU short stays");
    const ua_pair_t *p;
    CHECK(ua_bar(&s, &p) == 3 && !strcmp(p[0].what, "on/off") && !strcmp(p[1].key, "2") && !strcmp(p[2].what, "hold: back"), "hop: bar");
    o = ua_press(&s, UK_MENU, 1, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS && s.app == 3, "hop: hold MENU back");
    ua_press(&s, UK_ENC, 0, 0, NULL);
    o = ua_press(&s, UK_ENC, 1, 0, NULL);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS, "hop: the press held goes back");

    /* off, the default rows: the dial 145.000 MHz, 20 channels 25 kHz apart, 10 a second, slot 1 with no key */
    ua_hop_t h;
    memset(&h, 0, sizeof h);
    h.start_hz = 145000000u; h.end_hz = 145475000u; h.step_khz = 25; h.mem_first = 1; h.mem_last = 10;
    h.rate = 10; h.key_slot = 1;
    ua_about_row_t r[UA_HOP_ROWS];
    CHECK(ua_hop_rows(&h, r) == UA_HOP_ROWS, "hop: row count");
    CHECK(!strcmp(r[0].label, "Hopping") && !strcmp(r[0].value, "Off"), "hop: off %s", r[0].value);
    CHECK(!strcmp(r[1].value, "145.000-145.475 MHz") && !strcmp(r[2].value, "20, 25 kHz apart"), "hop: set %s, %s", r[1].value, r[2].value);
    CHECK(!strcmp(r[3].value, "10 hops/s, 100 ms each") && !strcmp(r[4].value, "Keyed"), "hop: rate %s pattern %s", r[3].value, r[4].value);
    CHECK(!strcmp(r[5].label, "Key") && !strcmp(r[5].value, "Slot 1: no key"), "hop: key %s", r[5].value);
    CHECK(!strcmp(r[6].value, "No sync yet") && !strcmp(r[7].value, "None (auto)") && !strcmp(r[8].value, "-"), "hop: sync %s, %s, %s", r[6].value, r[7].value, r[8].value);
    h.note = "Crosses a filter edge";
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[0].value, "Off: Crosses a filter edge"), "hop: refused %s", r[0].value);
    h.note = NULL;
    h.on = 1;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[0].value, "On, starts in receive") && !strcmp(r[8].value, "-"), "hop: on, waiting %s", r[0].value);

    /* on and synced from the GPS pulse: the running set's count, the key's id (never the key), the current hop */
    h.running = 1; h.n = 20; h.key_ok = 1; h.key_id = 0x1A2Bu; h.sync = UA_HS_SYNCED; h.src = UA_HSRC_GPS; h.time = 1;
    h.ch = 6; h.hz = 145150000u; h.pattern = 1; h.rate = 8;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[0].value, "On") && !strcmp(r[5].value, "Slot 1, id 1A2B"), "hop: on %s, key %s", r[0].value, r[5].value);
    CHECK(!strcmp(r[3].value, "8 hops/s, 125 ms each") && !strcmp(r[4].value, "In order"), "hop: rate %s pattern %s", r[3].value, r[4].value);
    CHECK(!strcmp(r[6].value, "Synced") && !strcmp(r[7].value, "GPS pulse (GPS only)") && !strcmp(r[8].value, "Ch 7: 145.150 MHz"), "hop: synced %s, %s, %s", r[6].value, r[7].value, r[8].value);
    h.src = UA_HSRC_APP; h.time = 0; h.sync = UA_HS_HOLD;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[6].value, "Holding") && !strcmp(r[7].value, "Phone or laptop (auto)"), "hop: hold %s, %s", r[6].value, r[7].value);
    h.src = UA_HSRC_BURST; h.time = 2;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[7].value, "Sync burst (bursts only)"), "hop: burst %s", r[7].value);
    /* on with no sync: parked on the rendezvous channel */
    h.sync = UA_HS_PARKED; h.src = UA_HSRC_NONE; h.parked = 1; h.ch = 12; h.hz = 145300000u; h.time = 0;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[6].value, "No sync") && !strcmp(r[7].value, "None (auto)") && !strcmp(r[8].value, "Meet ch 13: 145.300 MHz"), "hop: parked %s, %s, %s", r[6].value, r[7].value, r[8].value);
    h.sync = UA_HS_HOLD; h.src = UA_HSRC_OWN; h.parked = 0;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[7].value, "Own clock (auto)"), "hop: own clock %s", r[7].value);
    h.sync = 9; h.src = 9; h.time = 9;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[6].value, "?") && !strcmp(r[7].value, "? (?)"), "hop: out of range %s, %s", r[6].value, r[7].value);

    /* the channel count: the running set's, else the rows' */
    CHECK(ua_hop_channels(&h) == 20, "hop: running count");
    h.running = 0;
    h.start_hz = 7000000u; h.end_hz = 7010000u; h.step_khz = 1;
    CHECK(ua_hop_channels(&h) == 11, "hop: range count %u", ua_hop_channels(&h));
    h.end_hz = 7000999u;
    CHECK(ua_hop_channels(&h) == 1, "hop: a part step %u", ua_hop_channels(&h));
    h.end_hz = 6999000u;
    CHECK(ua_hop_channels(&h) == 0, "hop: end below start");
    h.end_hz = 7010000u; h.step_khz = 0;
    CHECK(ua_hop_channels(&h) == 0, "hop: no step");
    h.start_hz = 7000000u; h.end_hz = 7999000u; h.step_khz = 1;
    ua_hop_rows(&h, r);
    CHECK(ua_hop_channels(&h) == 1000 && !strcmp(r[1].value, "7.000-7.999 MHz") && !strcmp(r[2].value, "1000, 1 kHz apart"), "hop: HF %s, %s", r[1].value, r[2].value);
    h.set = 1; h.mem_first = 5; h.mem_last = 12;
    ua_hop_rows(&h, r);
    CHECK(ua_hop_channels(&h) == 8 && !strcmp(r[1].value, "Stored channels 5-12") && !strcmp(r[2].value, "8"), "hop: memories %s, %s", r[1].value, r[2].value);
    h.mem_last = 4;
    CHECK(ua_hop_channels(&h) == 0, "hop: last below first");
    h.rate = 0;
    ua_hop_rows(&h, r);
    CHECK(!strcmp(r[3].value, "-"), "hop: no rate %s", r[3].value);
}

static void test_aprs(void)
{
    ua_state_t s;
    ua_io_t io;
    memset(&s, 0, sizeof s);
    memset(&io, 0, sizeof io);
    unsigned i = 0;
    while (strcmp(ua_apps[i].name, "APRS")) i++;
    s.view = UA_V_APPS; s.app = (uint8_t)i;
    ua_out_t o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APRS && s.aprs_view == UA_APRS_LIST && s.aprs_sel == 0, "aprs opens");
    o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_NONE && s.aprs_view == UA_APRS_LIST, "aprs: no station, no detail");
    o = ua_press(&s, UK_TURN, 0, 3, &io);
    CHECK(o.act == UA_A_NONE && s.aprs_sel == 0, "aprs: nothing to pick");
    s.aprs_n = 8; s.aprs_m = 3;
    o = ua_press(&s, UK_TURN, 0, 3, &io);
    CHECK(o.act == UA_A_DRAW && s.aprs_sel == 3, "aprs: knob %u", s.aprs_sel);
    ua_press(&s, UK_TURN, 0, 20, &io);
    CHECK(s.aprs_sel == 7, "aprs: held to the last %u", s.aprs_sel);
    ua_press(&s, UK_UD, 0, 1, &io);
    CHECK(s.aprs_sel == 6, "aprs: up arrow %u", s.aprs_sel);
    o = ua_press(&s, UK_ENC, 0, 0, &io);
    CHECK(o.act == UA_A_DRAW && s.aprs_view == UA_APRS_DETAIL, "aprs: detail");
    ua_press(&s, UK_TURN, 0, 1, &io);
    CHECK(s.aprs_sel == 7 && s.aprs_view == UA_APRS_DETAIL, "aprs: next station");
    o = ua_press(&s, UK_MENU, 0, 0, &io);
    CHECK(o.act == UA_A_DRAW && s.aprs_view == UA_APRS_LIST && s.view == UA_V_APRS, "aprs: MENU back to the list");
    o = ua_press(&s, UK_NUM, 0, 1, &io);
    CHECK(o.act == UA_A_DRAW && s.aprs_view == UA_APRS_MSGS && s.aprs_top == 0, "aprs: messages");
    ua_press(&s, UK_TURN, 0, 5, &io);
    CHECK(s.aprs_top == 2, "aprs: messages scroll %u", s.aprs_top);
    const ua_pair_t *b;
    CHECK(ua_bar(&s, &b) == 3 && !strcmp(b[1].key, "1"), "aprs: messages bar");
    s.aprs_n = 2;   /* stations aged out while away */
    o = ua_press(&s, UK_NUM, 0, 1, &io);
    CHECK(s.aprs_view == UA_APRS_LIST && s.aprs_sel == 1, "aprs: back to the list, the pick held in range %u", s.aprs_sel);
    o = ua_press(&s, UK_MENU, 1, 0, &io);
    CHECK(o.act == UA_A_DRAW && s.view == UA_V_APPS && o.tx == 0, "aprs: hold MENU back");
    CHECK(ua_aprs_first(0, 20) == 0 && ua_aprs_first(2, 20) == 0 && ua_aprs_first(3, 20) == 1 && ua_aprs_first(19, 20) == 15
          && ua_aprs_first(4, 4) == 0, "aprs: first row");
}

/* dead-settings-3: Apps shown's "used ones first" by a use count; each check fails with its line taken out. */
static void test_apps_used_first(void)
{
    ua_state_t s; ua_out_t o;
    memset(ua_app_use, 0, sizeof ua_app_use);
    ua_apps_order = 1;
    CHECK(UA_PER_PAGE > 5u, "app 5 on the first page");
    for (unsigned k = 0; k < UA_APPS; k++)
        CHECK(ua_app_at(k) == k && ua_slot_of(k) == k, "no use yet: slot %u shows app %u", k, ua_app_at(k));
    ua_init(&s); ua_open_apps(&s);
    o = ua_press(&s, UK_NUM, 0, 6, &io);                 /* slot 5: app 5 */
    CHECK(s.app == 5 && ua_use_count(5) == 1, "opened app %u, count %u", s.app, ua_use_count(5));
    CHECK(ua_app_at(0) == 5 && ua_slot_of(5) == 0 && ua_slot_of(0) == 1 && ua_app_at(5) == 4, "app 5 first, the rest after in order");
    ua_open_apps(&s);
    o = ua_press(&s, UK_NUM, 0, 1, &io);                 /* slot 0 now shows app 5 */
    CHECK(s.app == 5 && ua_use_count(5) == 2, "key 1 opened app %u", s.app);
    ua_app_use[1] = 0xff00u;                              /* app 3 at 255 */
    ua_use_note(3);
    CHECK(ua_use_count(3) == 128 && ua_use_count(5) == 1, "a full count halves them all: %u %u", ua_use_count(3), ua_use_count(5));
    ua_open_apps(&s); s.app = 3;                          /* slot 0 */
    o = ua_press(&s, UK_TURN, 0, 1, &io);
    CHECK(s.app == 5 && o.act == UA_A_SEL && o.arg == 0, "a turn goes to slot 1 (app 5), got app %u", s.app);
    for (unsigned k = 0; k < 3; k++) ua_use_note(UA_APPS - 1u);   /* keyer-ui-2: KEYER, the last app, counts too */
    CHECK(ua_use_count(UA_APPS - 1u) == 3 && ua_app_at(0) == 3 && ua_app_at(1) == UA_APPS - 1u && ua_app_at(2) == 5 && !strcmp(ua_apps[UA_APPS - 1u].name, "KEYER"),
          "KEYER counted %u, after app 3 (128), before app 5 (1)", ua_use_count(UA_APPS - 1u));
    ua_apps_order = 0;
    CHECK(ua_app_at(0) == 0 && ua_slot_of(5) == 5, "all: the apps' own order");
    (void)o;
    memset(ua_app_use, 0, sizeof ua_app_use);
}

/* dead-keys: long 1-4 opens A-CALL as its tile does */
static void test_open_kind(void)
{
    ua_state_t s;
    ua_init(&s);
    CHECK(ua_open_kind(&s, UA_K_ACALL) == 0 && s.view == UA_V_ACALL && s.acl_row == 0, "dead-keys");
    ua_init(&s);
    CHECK(ua_open_kind(&s, UA_K_NOT_BUILT + 200u) == -1 && s.view != UA_V_ACALL, "dead-keys");
}

/* store-v2-fix-5 1: Reset store's question says settings go back to before the move; review of #414: and that every key goes */
static void test_rs_text(void)
{
    char all[160] = "";
    for (unsigned i = 0; i < UA_RS_LINES; i++) { strcat(all, ua_rs_lines[i]); strcat(all, " "); }
    CHECK(strstr(all, "Erases all keys, changes since the move, channels not in the app's backup.") && strstr(all, "off and on first"),
          "Reset store's text: %s", all);
}
/* store-asks 3: for another build's store the question says it erases the store that build wrote */
static void test_rs_other(void)
{
    char all[160] = "";
    for (unsigned i = 0; i < UA_RS_LINES; i++) { strcat(all, ua_rs_other[i]); strcat(all, " "); }
    CHECK(strstr(all, "Erases the store the other build wrote") && strstr(all, "To keep it, install that build"),   /* fix-123-2: the other build keeps its store */
          "Reset store's other text: %s", all);
}
/* fix-123-1 1: not moved: the question says it erases the earlier build's channels */
static void test_rs_moved(void)
{
    char all[160] = "";
    for (unsigned i = 0; i < UA_RS_LINES; i++) { strcat(all, ua_rs_moved[i]); strcat(all, " "); }
    CHECK(strstr(all, "Erases channels the earlier build") && strstr(all, "app's backup"), "Reset store's moved text: %s", all);
}
/* store-next-4: damaged with a good copy beside: the question says the good one is kept and only what was saved in the
 * damaged one goes, nothing of before the move; each offer has its own text, no line over the 34
 * characters the page has room for (store-next-5; panelsim draws each, rsask to rsask4) */
static void test_rs_kept(void)
{
    char all[160] = "";
    for (unsigned i = 0; i < UA_RS_LINES; i++) { strcat(all, ua_rs_text(4, 0)[i]); strcat(all, " "); }
    CHECK(strstr(all, "Keeps the good copy") && strstr(all, "Only changes saved in the damaged one are lost") && !strstr(all, "before the move")
          && !strstr(all, "later changes"), "Reset store's text, a good copy kept: %s", all);
    CHECK(ua_rs_text(1, 0) == ua_rs_lines && ua_rs_text(2, 0) == ua_rs_other && ua_rs_text(3, 0) == ua_rs_moved, "the other offers' texts");
    /* layout-11: the image over the old settings: nothing from before the move to go back to; the good copy and the other build's stay as said */
    for (unsigned k = 1; k <= 5u; k++) {
        all[0] = 0;
        for (unsigned i = 0; i < UA_RS_LINES; i++) { CHECK(strlen(ua_rs_text(k, 1)[i]) <= 34, "over: offer %u line %u", k, i); strcat(all, ua_rs_text(k, 1)[i]); }
        CHECK((strstr(all, "defaults") != NULL) == (k != 2u && k != 4u) && (k == 2u || k == 4u || !strstr(all, "before the move")), "over: offer %u", k);
    }
    all[0] = 0;                              /* store-next-7: damaged, none of ours beside it */
    for (unsigned i = 0; i < UA_RS_LINES; i++) { strcat(all, ua_rs_text(5, 0)[i]); strcat(all, " "); }
    CHECK(!strstr(all, "Switch off") && strstr(all, "Erases the damaged copy, all keys, changes since the move, channels not in the app's backup."), "Reset store's damaged text: %s", all);
    for (unsigned k = 1; k <= 5; k++)
        for (unsigned i = 0; i < UA_RS_LINES; i++) CHECK(strlen(ua_rs_text(k, 0)[i]) <= 34, "offer %u line %u: %s", k, i, ua_rs_text(k, 0)[i]);
}
int main(void)
{
    test_rs_kept();
    test_rs_moved();
    test_open_kind();
    test_rs_other();
    test_aprs();
    test_acall_keys();
    test_ft8();
    test_text();
    test_rs_text();
    test_about();
    test_gps();
    test_rows_past_256();
    test_hop();
    test_apps();
    test_apps_used_first();
    test_set();
    test_menu_rows();
    test_links_swr_linked();
    test_linked_off();
    test_text_entry();
    printf("test_uiapps: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
