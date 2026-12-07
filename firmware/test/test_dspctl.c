/* dspctl: the DSP panel's NR row reaches the NR state, and an NB turned on blanks (dsp-fix). */
#include <stdio.h>
#include "dspctl.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    /* NR on from off and back, keeping the auto notch; NR replaces the manual notch and TONE */
    CHECK(dspctl_mode_for(DSPCTL_I_NR, DSPCTL_OFF, 1) == DSPCTL_NR);
    CHECK(dspctl_mode_for(DSPCTL_I_NR, DSPCTL_NR, 0) == DSPCTL_OFF);
    CHECK(dspctl_mode_for(DSPCTL_I_NR, DSPCTL_NOTCH, 1) == DSPCTL_NR_NOTCH);
    CHECK(dspctl_mode_for(DSPCTL_I_NR, DSPCTL_NR_NOTCH, 0) == DSPCTL_NOTCH);
    CHECK(dspctl_mode_for(DSPCTL_I_NR, DSPCTL_MNOTCH, 1) == DSPCTL_NR);
    CHECK(dspctl_mode_for(DSPCTL_I_NR, DSPCTL_PEAK, 1) == DSPCTL_NR);
    /* the auto notch keeps NR, as before */
    CHECK(dspctl_mode_for(DSPCTL_I_ANOTCH, DSPCTL_NR, 1) == DSPCTL_NR_NOTCH);
    CHECK(dspctl_mode_for(DSPCTL_I_ANOTCH, DSPCTL_NR_NOTCH, 0) == DSPCTL_NR);
    CHECK(dspctl_mode_for(DSPCTL_I_MNOTCH, DSPCTL_NR, 1) == DSPCTL_MNOTCH);
    CHECK(dspctl_mode_for(DSPCTL_I_PEAK, DSPCTL_PEAK, 0) == DSPCTL_OFF);
    /* every row reads back as what was asked, from every state */
    for (unsigned i = 0; i < DSPCTL_ITEMS; i++)
        for (unsigned m = DSPCTL_OFF; m <= DSPCTL_PEAK; m++)
            for (int on = 0; on < 2; on++)
                CHECK(dspctl_is_on(i, dspctl_mode_for(i, m, on)) == on);
    /* an NB turned on at level 0 gets a level that blanks; a set level stays */
    CHECK(DSPCTL_NB_DEFAULT > 0 && dspctl_nb_on_level(0) == DSPCTL_NB_DEFAULT);
    CHECK(dspctl_nb_on_level(9) == 9);
    printf("dspctl: %s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
