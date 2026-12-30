/* stock-small M21: the first transmission's day (pmr171_uiapps_glue.c Pmr171About_TxPoll, cut out by the Makefile): taken
 * once, at the first key-up, and never on receive. Its reading and text: test_uiapps. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { TRX_MODE_RX, TRX_MODE_TX };
enum { RTC_FORMAT_BIN };
typedef struct { uint8_t Hours; } RTC_TimeTypeDef;
typedef struct { uint8_t Year, Month, Date; } RTC_DateTypeDef;
static struct { int txrx_mode; bool rtc_present; int menu_var_changed; } ts;
static int hrtc, reads, timed;
static RTC_DateTypeDef now = { 26, 12, 30 };
static uint16_t pmr171_first_tx;
static void Rtc_GetTime(int *h, RTC_TimeTypeDef *t, int f) { (void)h; (void)t; (void)f; timed = 1; }
static void HAL_RTC_GetDate(int *h, RTC_DateTypeDef *d, int f) { (void)h; (void)f; *d = now; reads += timed; timed = 0; }
static uint16_t ua_first_tx_stamp(unsigned y, unsigned m, unsigned d) { return y < 2026u ? 1u : (uint16_t)(((y - 2000u) << 9) | (m << 5) | d); }
void Pmr171About_TxPoll(void);
#include FTX_FN

static int fails;
#define CHECK(c, w) do { if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, w); } } while (0)

int main(void)
{
    const uint16_t day = (26u << 9) | (12u << 5) | 30u;
    ts.rtc_present = true;
    Pmr171About_TxPoll();
    CHECK(!pmr171_first_tx && !ts.menu_var_changed && !reads, "receive: nothing");
    ts.txrx_mode = TRX_MODE_TX;
    Pmr171About_TxPoll();
    CHECK(pmr171_first_tx == day && ts.menu_var_changed && reads == 1, "the first key-up: today, to be saved");
    now.Date = 31; ts.menu_var_changed = 0;
    Pmr171About_TxPoll();
    CHECK(pmr171_first_tx == day && !ts.menu_var_changed && reads == 1, "a later one: the first stays");
    pmr171_first_tx = 0; now.Year = 0;
    Pmr171About_TxPoll(); now.Year = 26; Pmr171About_TxPoll();
    CHECK(pmr171_first_tx == 1u && ts.menu_var_changed, "the clock not set: said so, and no later day in its place");
    pmr171_first_tx = 0; ts.rtc_present = false;
    Pmr171About_TxPoll();
    CHECK(pmr171_first_tx == 1u && reads == 2, "no clock: the same, and it isn't read");
    printf("first transmission: %d failures\n", fails);
    return fails != 0;
}
