/* bias-offset: the bench image's developer row in the settings table, built with -DPMR171_DEV_BIAS as that image is. */
#include <stdio.h>
#include <string.h>
#include "settings.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    const st_entry_t *e = &st_table[ST_R_DEV_BIAS];
    char t[32];
    CHECK(!strcmp(e->label, "10 and 17 m bias") && !strcmp(st_table[ST_R_DEV_BIAS - 1].label, "10 m and 6 m TX"), "its row, after \"10 m and 6 m TX\"");
    CHECK(strlen(e->label) < ST_LABEL_W && strlen(e->help) < ST_HELP_W, "its words fit");
    CHECK(e->key >= ST_KEY_NONE && st_find(e->key) == ST_R_DEV_BIAS, "no store id, a key of its own");
    CHECK((e->flags & ST_F_TX) != 0u && e->group == st_table[ST_R_SPUR_TX].group, "a TX row: never changed while keyed");
    CHECK(e->lo == 0 && e->hi == 2 && st_choices(ST_R_DEV_BIAS) == 3, "three choices");
    static const char *const want[] = { "off", "half", "full" };
    for (int32_t v = 0; v < 3; v++) {
        st_text(ST_R_DEV_BIAS, v, t, sizeof t);
        CHECK(!strcmp(t, want[v]), "%ld shown as %s", (long)v, t);
    }
    CHECK(st_clamp(ST_R_DEV_BIAS, 3) == 2 && st_clamp(ST_R_DEV_BIAS, -1) == 0, "held to its range");
    printf("biasrow: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
