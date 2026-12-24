/* The serial update's glue (pmr171_fwupdate_glue.c, its includes cut off by the Makefile) with the power-off save
 * (UiDriver_SaveForRestart, cut from ui_driver.c), on a radio made of stubs: BEGIN's notice, its 5 s, the save, what
 * the screen and the link are told, the hand-off. Review of #341: a save that works on its second try is a saved one,
 * and a key-up during the notice stops the update before anything is saved or handed off. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fwupdate.h"
#include "serupd.h"
#include "oproto.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s (log %s, told %d/%d)\n", what, lg, told_state, told_why); fails++; } } while (0)

/* what happened, in order: b the save's clear screen, s a full save, c the channel flush, k and f the save's result on
 * screen, H the hand-off, r the screen put back */
static char lg[32];
static unsigned ln;
static void put(char c) { if (ln < sizeof lg - 1) { lg[ln++] = c; lg[ln] = 0; } }

#define TRX_MODE_RX 0
#define TRX_MODE_TX 1
#define UK_LR 1u
#define PMR171_BOARD
#define PMR171_CAT
#define __IO volatile
static struct { uint8_t txrx_mode, cat_band_index; bool ptt_req; uint32_t low_power_config; } ts;
static struct { uint32_t voltage; } pwmt;
static uint8_t pmr171_rfpath_model = 6;
static uint32_t now, sram2;
#define SRAM2_BASE (&sram2)
static uint32_t HAL_GetTick(void) { return now; }
static int key_in_save, key_in_delay;   /* the mic's PTT pressed then: its interrupt only asks (ptt_req) */
static void HAL_Delay(uint32_t ms) { now += ms; if (key_in_delay) ts.ptt_req = true; }
static bool meters_low_battery(uint32_t v, uint32_t cfg) { (void)v; (void)cfg; return false; }
static int link_ptt, writer = 1, told_state, told_why, told_port, tells;
static int Pmr171Oproto_PttActive(void) { return link_ptt; }
static void Pmr171Oproto_UpdateState(int port, uint8_t s, uint8_t w) { told_port = port; told_state = s; told_why = w; tells++; }
int Pmr171Update_HasWriter(void) { return writer; }
static int handed_tx = -1;
void Pmr171Update_Handoff(const fw_handoff_t *h) { handed_tx = ts.txrx_mode; if (h->image_size == 4096u) put('H'); }
static void UiDriver_LcdBlankingStartTimer(void) { }
static void Pmr171UiApps_UpdateAsk(void) { }
static void Pmr171UiApps_UpdateNotice(void) { }
static void Pmr171UiApps_UpdateNoticeSerial(void) { }
static void Pmr171UiApps_UpdateGo(void) { }
static void Pmr171UiApps_UpdateSaving(void) { put('b'); }
static void Pmr171UiApps_UpdateSaved(int ok) { put(ok ? 'k' : 'f'); }
static void Pmr171UiApps_Restore(void) { put('r'); }
static void UiDriver_TellNotSaved(void) { }      /* page-roll: says on the screen that nothing was saved */
static void __DSB(void) { }
static void SCB_CleanDCache(void) { }
static void NVIC_SystemReset(void) { put('R'); }
static void Pmr171Fault_StartsClear(void) { }     /* boot-rescue: a restart asked for is no failed start */

/* the store: UiConfiguration_SaveEepromValues refuses in TX, as the real one; bad saves fail first */
static int bad;
static uint16_t UiConfiguration_SaveEepromValues(void)
{
    put('s');
    if (key_in_save) ts.ptt_req = true;
    if (ts.txrx_mode != TRX_MODE_RX) return 0xFF00;
    if (bad) { bad--; return 1; }
    return 0;
}
static bool UiDriver_SaveConfiguration(void) { return UiConfiguration_SaveEepromValues() == 0; }
static int Pmr171Chan_PowerOff(void) { put('c'); return 1; }
/* the save ends a tune and a recalled channel first once #358 is in */
__attribute__((unused)) static void Pmr171Tuner_PowerOff(void) { }
__attribute__((unused)) static void Pmr171ChanUi_PowerOff(void) { }
#include UISAVE
#include GLUE

static fw_begin_t img;
/* a good BEGIN on `port`: the notice is up, nothing saved yet */
static void begin(int port)
{
    uint8_t why = 99;
    memset(&ts, 0, sizeof ts); lg[0] = 0; ln = 0; link_ptt = 0; writer = 1; bad = 0; key_in_save = key_in_delay = 0;
    tells = told_state = told_why = 0; told_port = -1; handed_tx = -1; pwmt.voltage = 1500; now += 100000u;
    CHECK(Pmr171Update_SerialBegin(&img, port, &why) == OPROTO_UPD_CONFIRM && why == FW_R_NONE && Pmr171Update_SerialUp(), "BEGIN: the notice goes up");
    now += FU_NOTICE_MS - 1u;
    Pmr171Update_Poll();
    CHECK(!lg[0] && Pmr171Update_Up(), "the notice: nothing before its 5 s");
}
static void end(void) { now += 1u; Pmr171Update_Poll(); }

int main(void)
{
    const uint32_t sp = FW_SP_LOW + 0x1000u, pc = FW_APP_BASE + 0x201u;
    for (unsigned i = 0; i < 32; i++) img.first[i] = (uint8_t)(i * 7u + 3u);
    memcpy(img.first, &sp, 4); memcpy(img.first + 4, &pc, 4);
    img.size = 4096; img.model = FW_NOT_STATED; img.variant = FW_NOT_STATED; img.chunk = 992;

    begin(0); end();
    CHECK(!strcmp(lg, "bssckHr") && handed_tx == TRX_MODE_RX, "the notice's end: saved, said, then the hand-off");
    begin(1); bad = 1; end();
    CHECK(!strcmp(lg, "bssckHr") && !(tells && told_why == FW_R_NOT_SAVED), "the first save fails, the second works: saved, no reason 9");
    begin(1); bad = 2;
    /* the hand-off returns here, so REFUSED follows on the link: look at what was told at the save's result */
    now += 1u;
    CHECK(go_save(NULL) == 1, "both saves fail: not saved");
    go_saved(NULL, 0);
    CHECK(told_port == 1 && told_state == OPROTO_UPD_CONFIRM && told_why == FW_R_NOT_SAVED && !strcmp(lg, "bsscf"), "both saves fail: said on screen, and to the link that asked, reason 9");
    bad = 2; lg[0] = 0; ln = 0; end();
    CHECK(!strcmp(lg, "bsscfHr"), "both saves fail: the update still goes");

    /* the radio keyed, or asked to, at any time in the notice: looked at again at its end */
    begin(0); ts.txrx_mode = TRX_MODE_TX; end();
    CHECK(!strcmp(lg, "r") && told_state == OPROTO_UPD_REFUSED && told_why == FW_R_TX, "keyed in the notice: refused, reason 1, no save, no hand-off");
    begin(0); ts.ptt_req = true; end();
    CHECK(!strcmp(lg, "r") && told_state == OPROTO_UPD_REFUSED && told_why == FW_R_TX_PENDING, "a key-up asked for in the notice: refused, reason 2");
    begin(0); link_ptt = 1; end();
    CHECK(!strcmp(lg, "r") && told_state == OPROTO_UPD_REFUSED && told_why == FW_R_TX_PENDING, "a link's PTT in the notice: refused, reason 2");
    /* past that look there is no main-loop pass, and only the main loop switches to TX: a press is only a request */
    begin(0); key_in_save = key_in_delay = 1; end();
    CHECK(!strcmp(lg, "bssckHr") && handed_tx == TRX_MODE_RX, "the PTT pressed in the save or the second after it: the radio is in RX at the hand-off");

    begin(0); writer = 0; end();
    CHECK(!strcmp(lg, "r") && told_state == OPROTO_UPD_REFUSED, "no writer: nothing saved");
    begin(0); pwmt.voltage = SU_FLOOR_MV / 10u - 1u; end();
    CHECK(!strcmp(lg, "r") && told_why == FW_R_FLOOR, "under the supply floor at the notice's end: refused, nothing saved");
    begin(0);
    CHECK(Pmr171Update_Key(99, 0, 0) && !strcmp(lg, "r") && told_state == OPROTO_UPD_IDLE, "a key in the notice: cancelled, nothing saved");
    printf("test_fwupdate_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
