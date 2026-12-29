/* freedv-out left number 1 of the digital modes to no mode: the two steps that must pass over it, the menu's
 * (MENU_DIGITAL_MODE_SELECT, ui_menu.c) and the DIGI key's (UiAction_ChangeDigitalMode, ui_driver.c), cut out of
 * the fork by the Makefile with the step helpers they call and the modes' numbers (radio_management.h). */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PMR171_BOARD
#define MENU_PROBE(v, lo, hi) ((void)0)

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

enum {
#include DIGSTEP_ENUM
};
typedef int MenuProcessingMode_t;
enum { MENU_PROCESS_VALUE_CHANGE = 0, MENU_PROCESS_VALUE_SETDEFAULT };
enum { TRX_MODE_RX = 0, TRX_MODE_TX = 1 };
enum { DEMOD_DIGI = 5 };
enum { White = 1, Red = 2 };
enum { MENU_DIGITAL_MODE_SELECT = 7 };
static struct { uint8_t digital_mode, txrx_mode, menu_var_changed; bool ptt_req; } ts;
static const struct { const char *label; uint8_t enabled; } digimodes[DigitalMode_Num_Modes] = {
    [DigitalMode_None] = { "DIGITAL", 1 }, [DigitalMode_Gone1] = { "gone", 0 }, [DigitalMode_RTTY] = { "RTTY", 1 }, [DigitalMode_BPSK] = { "BPSK", 1 },
};
static int demod_sets, toggles;
static uint8_t set_with;                 /* the digital mode when the demodulator was set */
static bool RadioManagement_IsApplicableDemodMode(int m) { return m == DEMOD_DIGI; }
static void UiDriver_SetDemodMode(int m) { CHECK(m == DEMOD_DIGI); demod_sets++; set_with = ts.digital_mode; }
static void UiDriver_ToggleDigitalMode(void) { toggles++; set_with = ts.digital_mode; }

void incr_wrap_uint8(volatile uint8_t *ptr, uint8_t min, uint8_t max);
void UiAction_ChangeDigitalMode();
bool UiDriverMenuItemChangeUInt8(int var, MenuProcessingMode_t mode, volatile uint8_t *val_ptr, uint8_t val_min, uint8_t val_max, uint8_t val_default, uint8_t increment);
#include DIGSTEP_FN

/* the menu's row, one detent; its text and colour */
static char options[33];
static int clr;
static void menu(int var)
{
    const MenuProcessingMode_t mode = MENU_PROCESS_VALUE_CHANGE;
    bool var_change = false;
    switch (MENU_DIGITAL_MODE_SELECT) {
#include DIGSTEP_CASE
    default: break;
    }
}

int main(void)
{
    static const uint8_t up[] = { DigitalMode_RTTY, DigitalMode_BPSK, DigitalMode_BPSK };
    static const uint8_t down[] = { DigitalMode_RTTY, DigitalMode_None, DigitalMode_None };
    static const uint8_t key[] = { DigitalMode_RTTY, DigitalMode_BPSK, DigitalMode_None, DigitalMode_RTTY };
    CHECK(DigitalMode_None == 0 && DigitalMode_Gone1 == 1 && DigitalMode_RTTY == 2);   /* the numbers radios have stored */

    ts.digital_mode = DigitalMode_None;
    for (size_t i = 0; i < sizeof up; i++) { menu(1); CHECK(ts.digital_mode == up[i]); CHECK(i > 1 || set_with == up[i]); }
    CHECK(strstr(options, "BPSK") && clr == White);
    for (size_t i = 0; i < sizeof down; i++) { menu(-1); CHECK(ts.digital_mode == down[i]); CHECK(i > 1 || set_with == down[i]); }
    CHECK(demod_sets == 4);                 /* a step at either end sets nothing */
    menu(0);
    CHECK(ts.digital_mode == DigitalMode_None && demod_sets == 4 && strstr(options, "DIGITAL"));
    ts.digital_mode = DigitalMode_Gone1;    /* a radio that had stored the old mode: shown as a mode that is there */
    menu(0);
    CHECK(ts.digital_mode == DigitalMode_None && clr == White);

    for (size_t i = 0; i < sizeof key; i++) { UiAction_ChangeDigitalMode(); CHECK(ts.digital_mode == key[i] && set_with == key[i]); }
    CHECK(toggles == 4);
    ts.txrx_mode = TRX_MODE_TX;
    UiAction_ChangeDigitalMode();
    ts.txrx_mode = TRX_MODE_RX; ts.ptt_req = true;
    UiAction_ChangeDigitalMode();
    CHECK(ts.digital_mode == DigitalMode_RTTY && toggles == 4);   /* never while keyed or about to be */

    printf(fails ? "test_digstep: %d FAILED\n" : "test_digstep: ok (%d failures)\n", fails);
    return fails ? 1 : 0;
}
