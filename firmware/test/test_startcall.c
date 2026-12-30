/* stock-small M18: the call sign on the start-up screen. Pmr171_StartupCall (ui_driver.c) and Pmr171Ft8_StationText
 * (pmr171_ft8_glue.c), cut out by the Makefile, on stored stations. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define P171_FONT_14 1
#define SU_AMB 2u
#define SU_BG 3u
static uint16_t pmr171_ft8_station[8];
static char drawn[32];
static int at_x, at_y, prints;
static uint16_t Pmr171Font_PrintRight(uint16_t x, uint16_t y, const char *t, uint32_t fg, uint32_t bg, uint8_t f)
{
    (void)fg; (void)bg; (void)f;
    at_x = x; at_y = y; prints++;
    snprintf(drawn, sizeof drawn, "%s", t);
    return x;
}

#include CALL_FN

static int fails;
#define CHECK(c, w) do { if (!(c)) { fails++; printf("FAIL %d: %s (\"%s\")\n", __LINE__, w, drawn); } } while (0)

static void station(const char *call, const char *grid)
{
    uint8_t st[16] = { 0 };
    memcpy(st, call, strlen(call));
    memcpy(st + 12, grid, strlen(grid));
    for (int j = 0; j < 8; j++) pmr171_ft8_station[j] = (uint16_t)(st[2 * j] | (st[2 * j + 1] << 8));   /* as Pmr171Ft8_SetStation */
    drawn[0] = 0; prints = 0;
    Pmr171_StartupCall();
}

int main(void)
{
    station("", "");           CHECK(prints == 0, "none set: nothing drawn");
    station("K1ABC", "FN42");  CHECK(prints == 1 && !strcmp(drawn, "K1ABC"), "the call alone, never the grid");
    station("K1ABC", "");      CHECK(!strcmp(drawn, "K1ABC"), "no grid set");
    station("VP2E/K1ABC", "FK88"); CHECK(!strcmp(drawn, "VP2E/K1ABC"), "a long one whole");
    CHECK(at_x <= 304 && at_y >= 16 && at_y + 16 <= 58, "beside the name: under the strip, over the version line");
    memset(pmr171_ft8_station, 0xFF, sizeof pmr171_ft8_station);   /* a store never written */
    drawn[0] = 0; prints = 0; Pmr171_StartupCall(); CHECK(prints == 0, "an unwritten store: nothing drawn");
    printf("start-up call: %d failures\n", fails);
    return fails != 0;
}
