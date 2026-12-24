/* The firmware update's restart into the chip's USB updater (the ROM's DFU), after a confirm on
 * the radio: the state, the hardware steps and the screen for firmware/fwupdate. The bootloader
 * reads 0x99 at SRAM2_BASE first thing after the reset and jumps to the ROM (bootloader_main.c).
 * Nothing here writes flash. */
#include "uhsdr_board.h"
#include "pmr171_fault.h"
#include "pmr171_fwupdate_glue.h"   /* before the portable headers: their <stdbool.h> would change its bool */
#include "adc.h"
#include "ui_driver.h"
#include "pmr171_uiapps_glue.h"   /* before the portable headers: their <stdbool.h> would change its bool */
#include "radio_management.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_tuner_glue.h"
#include "pmr171_eepromcal_glue.h"
#include "pmr171_uimodes_glue.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_keyer_glue.h"
#include "pmr171_aprs_glue.h"
#include "pmr171_hop_glue.h"
#if defined(PMR171_CAT)
#include "pmr171_chanui_glue.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_dec_glue.h"
#include "pmr171_cat_glue.h"
#endif
#include "cw_gen.h"
#include "cat_driver.h"
#include "uitime.h"
#include "meters.h"
#include "ui_driver.h"
#include "uikeys.h"
#include "fwupdate.h"
#include "serupd.h"
#include "oproto.h"
#include "pmr171_rfpath_glue.h"
#include "meters.h"
#if defined(PMR171_CAT)
#include "pmr171_oproto_glue.h"
#endif

static fu_t fu;
static uint8_t su_up;        /* the confirm up is the serial update's */
static int su_port;
static fw_begin_t su_img;

static uint32_t battery_mv(void) { return (uint32_t)pwmt.voltage * 10u; }

/* UPDATE_STATE pushed to the link that asked: the confirm closed, or refused on Yes */
static void su_tell(uint8_t state, uint8_t why)
{
#if defined(PMR171_CAT)
    Pmr171Oproto_UpdateState(su_port, state, why);
#else
    (void)state; (void)why;
#endif
}

static int go_ready(void *x) { (void)x; return Pmr171Update_HasWriter(); }
/* the power-off save, its text on a clear screen, not over the notice */
static int go_save(void *x) { (void)x; Pmr171UiApps_UpdateSaving(); return UiDriver_SaveForRestart() ? 0 : 1; }
/* the save's result on screen; a failed one told to the link too (it goes out during the second) */
static void go_saved(void *x, int ok)
{
    (void)x;
    Pmr171UiApps_UpdateSaved(ok);
    if (!ok) su_tell(OPROTO_UPD_CONFIRM, FW_R_NOT_SAVED);
    HAL_Delay(1000);   /* then the writer's screen */
}
static void go_handoff(void *x) { Pmr171Update_Handoff(x); }

/* The confirm's Yes: the writer's block from the BEGIN, then su_yes: the power-off save, then the writer
 * (pmr171_fwprog.c). Port 0 is USB, 1 Bluetooth. Returns only when this image carries no writer: refused, no
 * reason to give. This image's BEGIN has no stock mode (#331 adds it: its stock flag goes in su_yes's first). */
uint8_t Pmr171Update_SerialGo(const void *b, uint8_t port)
{
    static fw_handoff_t h;   /* 2 KB and more: not on the stack */
    su_handoff_fill(&h, b, port == 1 ? FW_LINK_BT : FW_LINK_USB, pmr171_rfpath_model, 0, battery_mv());
    const su_yes_hooks_t k = { go_ready, go_save, go_saved, go_handoff, &h };
    su_yes(0, &k);
    return FW_R_NONE;
}

static void env(fu_env_t *e)
{
    e->tx = ts.txrx_mode == TRX_MODE_TX;
    e->tx_pending = ts.ptt_req      /* a key-up asked for and not yet made */
#if defined(PMR171_CAT)
        || Pmr171Oproto_PttActive() /* a link's PTT */
#endif
        ;
    /* pwmt.voltage is the battery in 10 mV, 0 before the first reading; the warning level is
     * the low-battery setting (meters_low_battery: off unless its bit 7 is set) */
    e->battery_low = pwmt.voltage > 0 && meters_low_battery(pwmt.voltage, ts.low_power_config);
}

/* page-roll: the autosave turning the settings page over holds the main loop for over a second (an erase). Never while
 * keyed, with a key-up asked by anything, in a tune, a sweep or an update; only safe with a screen or menu open, a mode
 * receiving, a scan, a send between its parts, or an app at work in the last 30 s. review-366 M3, M4: never while a mode
 * holds the shared RAM (FT8, JS8 and WSPR keep slots of their own); NavTex, DSC, Hell and APRS receive, and a program on
 * either CAT, are at work too. */
int Pmr171Update_Moment(void)
{
    fu_env_t e;
    env(&e);
    if (e.tx || e.tx_pending || ts.tune || su_up || Pmr171Update_Up() || CatDriver_CatPttActive() || Pmr171Ft8_ArenaUsed()
        || CwGen_SenderBusy())
        return UITIME_MOMENT_NEVER;
#if defined(PMR171_CAT) && !defined(PMR171_RX_ONLY)
    if (Pmr171Tuner_Busy() || Pmr171SwrSweep_Scan() || Pmr171SwrSweep_CwHeld() || Pmr171Vox_Holding()
        || Pmr171Keyer_Holding() || Pmr171Ft8_Holding() || Pmr171Aprs_Holding())
        return UITIME_MOMENT_NEVER;
    if (Pmr171CwText_Busy() || Pmr171CwBeacon_Running() || Pmr171Keyer_Recording())
        return UITIME_MOMENT_SAFE;
#endif
#if defined(PMR171_CAT)
    if (pmr171_decoder != 0)
        return UITIME_MOMENT_SAFE;
    if (Pmr171Oproto_Asking() || Pmr171ChanUi_Scanning() || Pmr171Oproto_WorkedMs() < UITIME_ROLL_QUIET_MS)
        return UITIME_MOMENT_SAFE;
#endif
    if (ts.menu_mode || Pmr171UiApps_Up() || Pmr171UiModes_Up() || Pmr171Hop_Running())
        return UITIME_MOMENT_SAFE;
#if defined(PMR171_CAT)
    if (Pmr171Cat_QuietMs() < UITIME_ROLL_QUIET_MS)   /* a program polls CAT: an hour, a day in the data mode */
        return ts.dmod_mode == DEMOD_DIGI ? UITIME_MOMENT_SAFE : UITIME_MOMENT_POLLED;
#endif
    return UITIME_MOMENT_QUIET;
}

static void h_save(void *x) { (void)x; UiDriver_SaveForRestart(); }
static void h_word(void *x, uint32_t v) { (void)x; *(__IO uint32_t *)(SRAM2_BASE) = v; }
static void h_dsb(void *x) { (void)x; __DSB(); }
static void h_clean(void *x) { (void)x; SCB_CleanDCache(); }
static void h_reset(void *x) { (void)x; Pmr171Fault_StartsClear(); NVIC_SystemReset(); }
static const fu_hooks_t hooks = { h_save, h_word, h_dsb, h_clean, h_reset, NULL };

uint8_t Pmr171Update_EnterRom(void)
{
    fu_env_t e;
    env(&e);
    return fu_enter(&e, &hooks);
}

uint8_t Pmr171Update_Request(uint8_t *why)
{
    fu_env_t e;
    env(&e);
    const uint8_t a = fu_request(&fu, &e, HAL_GetTick(), why);
    if (a == FU_OK)
    {
        UiDriver_LcdBlankingStartTimer();   /* a dark screen lights, so the question is seen before any key answers it */
        Pmr171UiApps_UpdateAsk();
    }
    return a;
}

/* A link's FW_UPDATE: the notice, then the restart by itself after FU_NOTICE_MS (Pmr171Update_Poll);
 * any key on the radio cancels. SET's row keeps the question (Pmr171Update_Request). */
uint8_t Pmr171Update_Notice(uint8_t *why)
{
    fu_env_t e;
    env(&e);
    const uint8_t a = fu_notice(&fu, &e, HAL_GetTick(), why);
    if (a == FU_OK)
    {
        UiDriver_LcdBlankingStartTimer();   /* a dark screen lights, so the notice is seen */
        Pmr171UiApps_UpdateNotice();
    }
    return a;
}

uint8_t Pmr171Update_SerialBegin(const void *img, int port, uint8_t *why)
{
    const fw_begin_t *b = img;
    fu_env_t e;
    env(&e);
    uint8_t w = su_begin_why(&e, b, pmr171_rfpath_model, 0, battery_mv());
    if (w == FW_R_NONE && fu_notice(&fu, &e, HAL_GetTick(), &w) == FU_OK)
    {
        su_up = 1; su_port = port; su_img = *b;
        UiDriver_LcdBlankingStartTimer();
        Pmr171UiApps_UpdateNoticeSerial();
        *why = FW_R_NONE;
        return OPROTO_UPD_CONFIRM;
    }
    *why = w;   /* FU_BUSY: another question is up, refused with no reason */
    return OPROTO_UPD_REFUSED;
}

/* The question's answer or the notice's end: the writer (serial) or the restart (ROM) on FU_K_GO;
 * else the screen back and, on the serial path, UPDATE_STATE to the link. */
static void fu_finish(uint8_t k, uint8_t why)
{
    const uint8_t serial = su_up;
    su_up = 0;
    if (serial)
    {
        if (k == FU_K_GO)   /* the floor again, then the writer: no return when it goes */
            why = battery_mv() < SU_FLOOR_MV ? FW_R_FLOOR : Pmr171Update_SerialGo(&su_img, (uint8_t)su_port);
        Pmr171UiApps_Restore();
        su_tell(k == FU_K_CANCEL ? OPROTO_UPD_IDLE : OPROTO_UPD_REFUSED, k == FU_K_CANCEL ? FW_R_NONE : why);
        return;
    }
    if (k == FU_K_GO)
    {
        Pmr171UiApps_UpdateGo();   /* the last screen: what happens now, a second to read it */
        HAL_Delay(1000);
        Pmr171Update_EnterRom();   /* no return, unless the state moved since fu_key */
    }
    Pmr171UiApps_Restore();
}

/* A key on the radio while the question or the notice is up (a link's keys never get here while
 * it is: fu_local_only). The notice: any key cancels. */
int Pmr171Update_Key(unsigned key, int is_long, int arg)
{
    if (!fu.up)
        return false;
    fu_env_t e;
    env(&e);
    uint8_t why;
    why = FW_R_NONE;
    fu_finish(fu_key(&fu, key == UK_LR && !is_long && arg > 0, &e, &why), why);
    return true;
}

int Pmr171Update_SerialUp(void) { return su_up; }

int Pmr171Update_Up(void)
{
    return fu_local_only(&fu);
}

void Pmr171Update_Poll(void)
{
    if (fu.up)
        UiDriver_LcdBlankingStartTimer();   /* the screen stays lit while the question is up */
    if (fu.up && fu.notice)   /* the notice's 5 s: then it goes ahead as on Yes */
    {
        fu_env_t e;
        env(&e);
        uint8_t why = FW_R_NONE;
        const uint8_t k = fu_notice_poll(&fu, &e, HAL_GetTick(), &why);
        if (k != FU_K_NONE)
            fu_finish(k, why);
        return;
    }
    if (fu_poll(&fu, HAL_GetTick()))
    {
        Pmr171UiApps_Restore();
        if (su_up) { su_up = 0; su_tell(OPROTO_UPD_IDLE, FW_R_NONE); }
    }
}
