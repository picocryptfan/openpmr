/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for firmware/chanui: channel mode's keys, the name entry, the channel
 * menu's edits, the memory scan source and the screen text. Made-up channels only.
 */
#include <stdio.h>
#include <string.h>
#include "chanui.h"
#include "memmap.h"
#include "oproto.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static chan_record_t ROM[CHAN_COUNT];
static uint8_t EXT[CHAN_COUNT][CHAN_EXT_SIZE];
static bool has_ext[CHAN_COUNT];
static int refuse, stores;
static void ld(uint16_t i, chan_record_t *r) { *r = ROM[i]; }
static int st(uint16_t i, const chan_record_t *r) { if (refuse) return -1; ROM[i] = *r; stores++; return 0; }
static bool ldx(uint16_t i, uint8_t e[CHAN_EXT_SIZE]) { if (!has_ext[i]) return false; memcpy(e, EXT[i], CHAN_EXT_SIZE); return true; }
static int stx(uint16_t i, const uint8_t e[CHAN_EXT_SIZE]) { if (refuse) return -1; memcpy(EXT[i], e, CHAN_EXT_SIZE); has_ext[i] = true; return 0; }
static uint8_t band(uint32_t hz) { return hz >= 100000000u ? 2 : 1; }
static const struct chan_backend BE = { ld, st, band, ldx, stx };

static void put(uint16_t i, uint32_t rx, uint32_t tx, const char *name, uint32_t flags)
{
    memset(&ROM[i], 0, sizeof ROM[i]);
    ROM[i].rx_hz = rx; ROM[i].tx_hz = tx; ROM[i].rx_mode = ROM[i].tx_mode = 5; ROM[i].flags = flags;
    strncpy(ROM[i].name, name, CHAN_NAME_LEN);
}

static void reset(void)
{
    memset(ROM, 0, sizeof ROM); memset(has_ext, 0, sizeof has_ext); refuse = 0; stores = 0;
    chan_init(&BE);
}

static void three(void)
{
    reset();
    put(5, 146520000, 146520000, "SIMPLEX", 0);
    put(9, 147000000, 147600000, "RPT A", 0);
    put(900, 446000000, 446000000, "UHF", CHAN_FLAG_SKIP);
    chan_init(&BE);
}

static void t_next(void)
{
    reset();
    CHECK(chanui_next(0, 1, CHAN_COUNT) == -1);
    three();
    CHECK(chanui_next(5, 1, CHAN_COUNT) == 9);
    CHECK(chanui_next(9, 1, CHAN_COUNT) == 900);
    CHECK(chanui_next(900, 1, CHAN_COUNT) == 5);     /* wraps past 999 */
    CHECK(chanui_next(5, -1, CHAN_COUNT) == 900);    /* and below 0 */
    CHECK(chanui_next(0, 1, CHAN_COUNT) == 5);
    struct scan_target t;
    CHECK(chanui_scan_mem(NULL, 9, &t) && t.hz == 147000000 && t.mode == 5);
    CHECK(!chanui_scan_mem(NULL, 900, &t));          /* skipped */
    CHECK(!chanui_scan_mem(NULL, 6, &t));            /* empty */
    CHECK(chanui_carrier(true, false, 0, 5) && !chanui_carrier(true, true, 9, 5));
    CHECK(chanui_carrier(false, true, 5, 5) && !chanui_carrier(false, false, 4, 5));
}

static void t_name(void)
{
    struct chanui_name n;
    char out[CHAN_NAME_LEN];
    chanui_name_start(&n, "AB  ", true);
    CHECK(n.len == 2 && n.cur == 2);
    chanui_name_turn(&n, 1);                         /* a new character: space, then A */
    CHECK(n.len == 3 && n.c[2] == 'A');
    chanui_name_turn(&n, -2);                        /* wraps: A, space, . */
    CHECK(n.c[2] == '.');
    chanui_name_move(&n, -1); chanui_name_turn(&n, 1);
    CHECK(n.c[1] == 'C');
    chanui_name_move(&n, 1); chanui_name_move(&n, 1); chanui_name_move(&n, 1);
    CHECK(n.cur == 3);                               /* one past the end, no further */
    chanui_name_done(&n, out);
    CHECK(memcmp(out, "AC.\0\0\0\0\0\0\0\0\0", CHAN_NAME_LEN) == 0);
    chanui_name_start(&n, "OLD", false);             /* clear */
    CHECK(n.len == 0 && n.cur == 0);
    chanui_name_turn(&n, 27);                        /* space + 27 = 0 */
    CHECK(n.c[0] == '0');
    chanui_name_start(&n, "ABCDEFGHIJKL", true);
    CHECK(n.len == 12 && n.cur == 11);
    chanui_name_move(&n, 1);
    CHECK(n.cur == 11);
    chanui_name_start(&n, "A\x01Z", true);           /* stops at the first unprintable byte */
    CHECK(n.len == 1);
}

static void t_mode(void)
{
    struct chanui u;
    reset();
    chanui_init(&u, CHAN_COUNT);
    CHECK(!chanui_owns_keys(&u));
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_EMPTY && u.state == CUI_VFO);
    three();
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_NONE);   /* VFO mode: UP is not ours */
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_ENTER && u.state == CUI_CHAN && u.cur == 5);
    CHECK(chanui_owns_keys(&u));
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && u.cur == 9);
    CHECK(chanui_turn(&u, 2) == CUI_A_RECALL && u.cur == 5);   /* 900, then wrap to 5 */
    CHECK(chanui_key(&u, CUI_K_DOWN) == CUI_A_RECALL && u.cur == 900);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_ENTER && u.cur == 900);   /* back where it was */
    CHECK(chanui_key(&u, CUI_K_UP_LONG) == CUI_A_RECALL && u.cur == 5);   /* held: steps on (900, then 5) */
    CHECK(chanui_key(&u, CUI_K_DOWN_LONG) == CUI_A_RECALL && u.cur == 900);
    CHECK(chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SCAN_MEM && u.scan_dir == 1);
    chanui_scan_state(&u, true, SCAN_STOP_NONE, 9);
    CHECK(u.cur == 9);
    CHECK(chanui_key(&u, CUI_K_LEFT) == CUI_A_SCAN_DOWN && u.scan_dir == -1);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_SCAN_UP && u.scan_dir == 1);
    CHECK(chanui_turn(&u, 1) == CUI_A_SCAN_STOP && chanui_key(&u, CUI_K_UP) == CUI_A_SCAN_STOP);
    CHECK(chanui_key(&u, CUI_K_OTHER) == CUI_A_SCAN_STOP && chanui_key(&u, CUI_K_RIGHT_LONG) == CUI_A_SCAN_STOP);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_SCAN_STOP);
    chanui_scan_state(&u, false, SCAN_STOP_SIGNAL, SCAN_NO_MEM);
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(lab, "CH010") == 0 && strstr(line, "RPT A") && strstr(line, " SPL") && strstr(line, "stop: signal"));
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_LEAVE);
    CHECK(chanui_key(&u, CUI_K_DOWN_LONG) == CUI_A_NONE && chanui_key(&u, CUI_K_LEFT) == CUI_A_NONE);   /* VFO mode: not ours */
    CHECK(chanui_key(&u, CUI_K_LEFT_LONG) == CUI_A_SCAN_BAND && u.scan_dir == -1);
    chanui_scan_state(&u, true, SCAN_STOP_NONE, SCAN_NO_MEM);
    CHECK(chanui_owns_keys(&u));
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_SCAN && strcmp(line, "SCAN band down") == 0 && !lab[0]);
}

static void t_store(void)
{
    struct chanui u;
    three();
    chanui_init(&u, CHAN_COUNT);
    const struct chanui_vfo v = { 145500000, 145500000 - 600000, 5, 12, 0 };
    chanui_set_vfo(&u, &v);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_ENTER);
    CHECK(chanui_key(&u, CUI_K_RIGHT) == CUI_A_DRAW && u.state == CUI_PICK && u.pick == 5);
    CHECK(chanui_turn(&u, 5) == CUI_A_DRAW && u.pick == 10);      /* empty ones too */
    char lab[9], line[CHANUI_LINE + 1];
    int cur;
    CHECK(chanui_text(&u, lab, line, &cur) == CUI_C_PICK && strcmp(lab, "CH011") == 0 && strstr(line, "(empty)"));
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && u.name.len == 0);
    chanui_turn(&u, 8);                                           /* H */
    chanui_key(&u, CUI_K_RIGHT);
    chanui_key(&u, CUI_K_UP); chanui_turn(&u, 8);                 /* I */
    chanui_text(&u, lab, line, &cur);
    CHECK(strncmp(line, "Name: HI__________", 18) == 0 && cur == 7);
    const int before = stores;
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_RECALL && u.state == CUI_CHAN && u.cur == 10);
    CHECK(stores == before + 1);
    const chan_record_t *r = chan_get(10);
    CHECK(r->rx_hz == 145500000 && r->tx_hz == 144900000 && r->tx_ctcss == 12 && r->rx_mode == 5);
    CHECK(memcmp(r->name, "HI\0", 3) == 0 && (r->flags & CHAN_FLAG_SPLIT));
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, " SPL TON") != NULL);
    /* storing over a channel keeps its name when kept; a refused store leaves it as it was */
    chanui_key(&u, CUI_K_LEFT);                                   /* the pick: ◀ ▶ press since keys-1 */
    u.pick = 9;
    chanui_key(&u, CUI_K_MENU);
    CHECK(u.name.len == 5 && strcmp(u.name.c, "RPT A") == 0);
    chanui_key(&u, CUI_K_LEFT_LONG);                              /* clear */
    CHECK(u.name.len == 0);
    chanui_key(&u, CUI_K_RIGHT_LONG);                             /* keep: the stored name again */
    CHECK(strcmp(u.name.c, "RPT A") == 0);
    refuse = 1;
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_REFUSED && chan_get(9)->rx_hz == 147000000);
    refuse = 0;
    /* cancel from the pick */
    chanui_key(&u, CUI_K_RIGHT_LONG);
    CHECK(chanui_key(&u, CUI_K_AF_LONG) == CUI_A_DRAW && u.state == CUI_CHAN);
}

static void t_menu(void)
{
    struct chanui u;
    char lab[9], line[CHANUI_LINE + 1], nm[CHAN_NAME_LEN + 1];
    int cur;
    three();
    chanui_init(&u, CHAN_COUNT);
    chanui_key(&u, CUI_K_AF_LONG);                                /* channel 5 */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_MENU && u.item == CUI_I_TXTONE);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "Menu TX tone  off") == 0);
    chanui_key(&u, CUI_K_MENU);
    CHECK(u.state == CUI_EDIT && chanui_key(&u, CUI_K_UP) == CUI_A_RECALL && chan_get(5)->tx_ctcss == 1);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "Edit TX tone  67.0 Hz") == 0);
    CHECK(chanui_turn(&u, -2) == CUI_A_RECALL && chan_get(5)->tx_ctcss == MEMMAP_TONES);   /* wraps */
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, CUI_I_OFFSET - CUI_I_TXTONE);
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, 3) == CUI_A_RECALL && chan_get(5)->tx_hz == 146520000 + 600000);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "+600 kHz") != NULL);
    CHECK(chanui_turn(&u, -4) == CUI_A_RECALL && chan_get(5)->tx_hz == 146520000 - 100000);
    chanui_key(&u, CUI_K_LEFT);
    chanui_turn(&u, -1);                                          /* DCS */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, 1) == CUI_A_RECALL && EXT[5][0] == CHANUI_EXT_VERSION && EXT[5][CHANUI_EXT_DCS] == 1);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "D023N") != NULL);
    chanui_turn(&u, (int)OPROTO_DCS_CODES);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "D023I") != NULL);
    chanui_turn(&u, -1 - (int)OPROTO_DCS_CODES);
    CHECK(EXT[5][CHANUI_EXT_DCS] == 0);
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, 2);                                           /* power */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_ext_power(5) == 0 && chanui_turn(&u, 5) == CUI_A_RECALL && chanui_ext_power(5) == 5);
    chanui_text(&u, lab, line, &cur);
    CHECK(strstr(line, "full") != NULL);
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, 1);                                           /* skip */
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_turn(&u, 1) == CUI_A_RECALL && (chan_get(5)->flags & CHAN_FLAG_SKIP));
    struct scan_target t;
    CHECK(!chanui_scan_mem(NULL, 5, &t));
    refuse = 1;
    CHECK(chanui_turn(&u, 1) == CUI_A_REFUSED && (chan_get(5)->flags & CHAN_FLAG_SKIP));
    refuse = 0;
    chanui_key(&u, CUI_K_AF_LONG);
    chanui_text(&u, lab, line, &cur);
    CHECK(u.state == CUI_CHAN && strstr(line, " SPL TON SKP") != NULL);
    /* rename */
    chanui_key(&u, CUI_K_MENU);
    chanui_turn(&u, CUI_I_NAME);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_NAME && u.renaming && u.name.len == 7);
    chanui_turn(&u, 1);                                           /* appends A */
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_MENU);
    memcpy(nm, chan_get(5)->name, CHAN_NAME_LEN); nm[CHAN_NAME_LEN] = 0;
    CHECK(strcmp(nm, "SIMPLEXA") == 0);
    /* clear, after a confirm */
    chanui_turn(&u, 1);
    CHECK(u.item == CUI_I_CLEAR && chanui_key(&u, CUI_K_MENU) == CUI_A_DRAW && u.state == CUI_CONFIRM);
    chanui_text(&u, lab, line, &cur);
    CHECK(strcmp(line, "Clear CH006? MENU yes, other key no") == 0);
    CHECK(chanui_key(&u, CUI_K_UP) == CUI_A_DRAW && u.state == CUI_MENU && chanui_in_use(5));
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_RECALL && !chanui_in_use(5) && u.cur == 9 && u.state == CUI_CHAN);
    CHECK(chan_get(5)->name[0] == 0 && !(chan_get(5)->flags & CHAN_FLAG_SKIP));
    /* the last channel cleared: back to VFO mode */
    put(9, 0, 0, "", 0); put(900, 0, 0, "", 0);
    put(7, 50000000, 50000000, "", 0);
    chan_init(&BE);
    u.cur = 7; u.state = CUI_MENU; u.item = CUI_I_CLEAR;
    chanui_key(&u, CUI_K_MENU);
    CHECK(chanui_key(&u, CUI_K_MENU) == CUI_A_LEAVE && u.state == CUI_VFO);
    CHECK(chanui_edit(7, CUI_I_SKIP, 1) == -1);                   /* not in use */
}

int main(void)
{
    t_next();
    t_name();
    t_mode();
    t_store();
    t_menu();
    printf("test_chanui: %d failed\n", fails);
    return fails != 0;
}
