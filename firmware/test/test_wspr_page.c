/* SPDX-License-Identifier: GPL-3.0-or-later
 * The WSPR page's beacon panel: the real take_pick and Pmr171WsprUi_Key, cut from pmr171_wspr_ui.c. The Send row's figure is
 * taken only when the row is left or MENU is pressed, never on the way past it; off is at once (review-wspr-send-2 L6). */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "uikeys.h"
#include "pmr171_wsprtx_glue.h"

static int fails, checks, starts, nexts, kbd, moved;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static uint8_t every;            /* the schedule in force */
const char *Pmr171WsprTx_Every(uint8_t e) { starts++; every = e; return NULL; }
const char *Pmr171WsprTx_Next(void) { nexts++; return NULL; }
void Pmr171WsprTx_ToneStep(int d) { moved += d; }
void Pmr171WsprTx_PowerStep(int d) { moved += d; }
void Pmr171WsprTx_HoursStep(int d) { moved += d; }
void Pmr171WsprTx_View(struct pmr171_wsprtx_view *v) { *v = (struct pmr171_wsprtx_view){ .every = every }; }
int Pmr171UiKeys_KbdNoTx(void) { return kbd; }
#define PMR171_KBD_NO_TX "kbd"
#define W 0
#define NO_PICK 0xFFu            /* pmr171_wspr_ui.c's */
#define col(c) (c)
struct colours { int bg; };
static const struct colours *C(void) { static const struct colours c; return &c; }
static void rect(int x, int y, int w, int h, int c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static void panel(bool f) { (void)f; }
static void status(bool f) { (void)f; }
static void Pmr171WsprUi_Head(void) { }
static void Pmr171WsprUi_List(int a) { (void)a; }
bool Pmr171WsprUi_Key(unsigned key, bool is_long, int arg, const char **msg);
#include CUT

static const char *msg;
static void key(unsigned k, int arg) { msg = NULL; (void)Pmr171WsprUi_Key(k, false, arg, &msg); }
static void open_panel(uint8_t e) { pan = 0; pick = NO_PICK; every = e; starts = nexts = moved = kbd = 0; key(UK_MENU, 0); CHECK(pan && pan_row == P_SEND && !starts); }

/* L3's wiring: each place a session ends or loses control tells the beacon, inside that case or block */
static void links(void)
{
    static char t[256u * 1024u];
    static const char *const at[][2] = {
        { "\n    case OP_HELLO: {", "\n    case OP_" }, { "\n    case OP_BYE:\n", "\n    case OP_" }, { "\n    case OP_CONTROL:\n", "\n    case OP_" },
        { "\nstatic void port_closed(", "\n}" }, { "if (was == OPA_CONTROL && P->ctl.access == OPA_LISTEN) {", "}" },
    };
    FILE *f = fopen(OPG, "rb");
    CHECK(f != NULL);
    if (!f) return;
    const size_t n = fread(t, 1, sizeof t - 1u, f);
    fclose(f);
    CHECK(n > 1000u && n < sizeof t - 1u);
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) {
        const char *s = strstr(t, at[i][0]), *e = s ? strstr(s + strlen(at[i][0]), at[i][1]) : NULL, *g = s ? strstr(s, "Pmr171WsprTx_LinkGone(") : NULL, *r = s ? strstr(s, "runs_gone(") : NULL;
        CHECK(e != NULL && g != NULL && g < e);
        CHECK(e != NULL && r != NULL && r < e);      /* link-stops: and its FT8, JS8 and KEYER runs */
        if (i == 2u && e) {                          /* control given back: its tune and its sweep, as at streams_off for the others */
            const char *u = strstr(s, "Pmr171Tuner_Stop("), *w = strstr(s, "sweep_gone(");
            CHECK(u != NULL && u < e && w != NULL && w < e);
        }
        if (!e || !g || g >= e) printf("  not at %s\n", at[i][0]);
    }
}

int main(void)
{
    links();
    static const unsigned turn[] = { UK_TURN, UK_LR };
    for (unsigned t = 0; t < 2u; t++) for (int n = 1; n <= 4; n++) {
        for (int how = 0; how < 4; how++) {      /* MENU, the knob's press, the row left down and up */
            open_panel(0);
            for (int i = 0; i < n; i++) { key(turn[t], 1); CHECK(starts == 0 && every == 0); }   /* on the way: nothing starts */
            key(how == 0 ? UK_MENU : how == 1 ? UK_ENC : UK_UD, how == 3 ? 1 : -1);
            CHECK(starts == 1 && every == ev[n] && nexts == 0 && pan);
            CHECK(pan_row == (how < 2 ? P_SEND : how == 2 ? P_HOURS : P_NEXT));
            key(UK_UD, -1); key(UK_UD, -1);
            CHECK(starts == 1);                  /* taken once */
        }
        open_panel(0);                           /* a long press leaves it untaken */
        for (int i = 0; i < n; i++) key(turn[t], 1);
        (void)Pmr171WsprUi_Key(UK_MENU, true, 0, &msg);
        key(UK_UD, -1);
        CHECK(starts == 0 && every == 0);
        open_panel(ev[n]);                       /* down to off: at once; back to what is on: nothing to take */
        if (n > 1) { key(turn[t], -1); key(turn[t], 1); key(UK_UD, -1); CHECK(starts == 0 && every == ev[n]); key(UK_UD, 1); }
        for (int i = 0; i < n; i++) { CHECK(every == ev[n]); key(turn[t], -1); }
        CHECK(starts == 1 && every == 0);
    }
    open_panel(0); key(UK_TURN, 1); kbd = 1; key(UK_MENU, 0);   /* a USB keyboard starts none, and may turn it off */
    CHECK(starts == 0 && msg != NULL);
    open_panel(2); kbd = 1; key(UK_TURN, -1); CHECK(starts == 1 && every == 0);
    open_panel(0); key(UK_UD, -1); key(UK_TURN, 1); key(UK_UD, -1); key(UK_TURN, 1); key(UK_UD, -1); key(UK_TURN, 1);
    CHECK(moved == 3 && starts == 0);            /* the other rows are no start */
    key(UK_UD, -1); CHECK(pan_row == P_NEXT); key(UK_MENU, 0); CHECK(nexts == 1 && starts == 0 && !pan);
    printf("test_wspr_page: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
