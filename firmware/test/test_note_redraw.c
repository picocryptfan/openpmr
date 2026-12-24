/* review-next-image L1: a note (a trip, a failed save) drawn over a page wipes part of it, and Pmr171UiApps_Redraw
 * (pmr171_uiapps_glue.c, cut out by the Makefile) draws again what was under it: the firmware update's question and the
 * radio model's question too, not only the apps' pages. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static bool up, fu_up;
static uint8_t ma_q;
static const char *drawn = "";
static int full, colours = 1;
__attribute__((unused)) static const int *C(void) { return colours ? &colours : NULL; }
static void Pmr171UiApps_Restore(void) { drawn = "app"; full++; }   /* the page and its key line */
__attribute__((unused)) static void fu_page_draw(void) { drawn = "update"; }
__attribute__((unused)) static void ma_page_draw(void) { drawn = "model"; }
__attribute__((unused)) static void banded(int y, int h, void (*f)(void)) { f(); full += y == 0 && h == 240; }
#include REDRAW
static int fails;
static void t(bool u, bool f, uint8_t m, const char *want)
{
    up = u; fu_up = f; ma_q = m; drawn = ""; full = 0;
    Pmr171UiApps_Redraw();
    const bool any = want[0] != 0;
    if (strcmp(drawn, want) != 0 || full != any) { fails++; printf("FAIL app %d, update %d, model %d: drew '%s'\n", u, f, m, drawn); }
}
int main(void)
{
    t(false, false, 0, "");
    t(true, false, 0, "app");
    t(false, true, 0, "update");
    t(true, true, 0, "update");      /* the question lies over the app */
    t(false, false, 1, "model");
    t(true, false, 2, "model");
    colours = 0;                     /* no main view yet: nothing to draw with */
    t(false, true, 0, "");
    t(false, false, 1, "");
    printf("note redraw: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
