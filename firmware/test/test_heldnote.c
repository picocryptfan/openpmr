/* SPDX-License-Identifier: GPL-3.0-or-later
 * L4 of the review of next-image: a note held under an open panel, or under a trip, shows once the main screen is back, but
 * not when it is NOTE_KEPT_MS old. Pmr171UiKeys_PageNote and Pmr171UiKeys_HeldNote are pmr171_uikeys_glue.c's own text,
 * cut out by the Makefile. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "uikeys.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL heldnote:%d %s\n", __LINE__, #c); } } while (0)
static uint32_t now_ms;
static bool covered;
static struct { bool on; } al;
static struct { int part; } uc;
static uk_state_t st;
static uint32_t HAL_GetTick(void) { return now_ms; }
static bool main_seen(void) { return !covered; }
static bool Pmr171MainView_Covered(void) { return covered; }
#define UK_UC_NONE 0
#define Pmr171UiApps_Up() false
#define Pmr171UiApps_Note(t) ((void)(t), false)
#define Pmr171ChanUi_ListUp() false
#define Pmr171ChanUi_Note(t) ((void)(t))
#define Pmr171UiModes_Up() false
#define Pmr171UiModes_Note(t) ((void)(t))
bool Pmr171UiKeys_PageNote(const char *txt);
const char *Pmr171UiKeys_HeldNote(void);
#include HELD_FN

/* the main loop asks every 10 ms */
static const char *wait_ms(uint32_t ms)
{
    const char *got = NULL;
    for (uint32_t t = 0; t < ms; t += 10u) {
        now_ms += 10u;
        const char *h = Pmr171UiKeys_HeldNote();
        if (h != NULL)
            got = h;
    }
    return got;
}

int main(void)
{
    static const uint32_t at[] = { 1000u, 0u, 0xFFFFFF00u, 0xFFFFC000u };   /* the clock's wrap in the wait too */
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) for (int trip = 0; trip < 2; trip++) {
        now_ms = at[i];
        covered = !trip; al.on = trip;
        CHECK(Pmr171UiKeys_PageNote("Settings not saved"));
        CHECK(wait_ms(20000u) == NULL);
        covered = al.on = false;
        const char *h = wait_ms(10u);
        CHECK(h != NULL && strcmp(h, "Settings not saved") == 0);   /* 20 s later: shown, once */
        CHECK(wait_ms(60000u) == NULL);

        now_ms = at[i];
        covered = !trip; al.on = trip;
        CHECK(Pmr171UiKeys_PageNote("Settings not saved"));
        CHECK(wait_ms(180000u) == NULL);
        covered = al.on = false;
        CHECK(wait_ms(1000u) == NULL);                              /* 3 minutes later: gone */
        covered = true;
        CHECK(Pmr171UiKeys_PageNote("Settings not saved"));         /* and a new one is held as ever */
        CHECK(wait_ms(100u) == NULL);
        covered = false;
        CHECK(wait_ms(10u) != NULL);
    }
    printf("heldnote: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
