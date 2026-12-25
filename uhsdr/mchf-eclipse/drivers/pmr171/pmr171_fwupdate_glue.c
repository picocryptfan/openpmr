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
#include "rfp_board.h"
#include "pmr171_expander_glue.h"   /* pmr171_board_in: start-up's board inputs */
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
#include "pmr171_chan_glue.h"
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
#include "pmr171_chan_glue.h"   /* layout-11: Pmr171Chan_IsChs2 */
#include "uhsdr_flash.h"
#include "oproto.h"
#include "opctl.h"
#include "keys.h"
#include "pmr171_keys_glue.h"
#include "pmr171_rfpath_glue.h"
#include "pmr171_meters_glue.h"
#include "meters.h"
#if defined(PMR171_CAT)
#include "pmr171_oproto_glue.h"
#endif

static fu_t fu;
static uint8_t su_up;        /* the confirm up is the serial update's */
static int su_port;
static fw_begin_t su_img;
static uint32_t su_shown_ms; /* the stock question drawn */

/* the link that asked is still there and in control: else its question or notice goes away, unanswered */
static int su_asker(void)
{
#if defined(PMR171_CAT)
    return Pmr171Oproto_Holds(su_port);
#else
    return 1;
#endif
}

static uint32_t battery_mv(void) { return Pmr171Meters_Supply10mv() * 10u; }

/* stock mode's erase: only sectors 12 and 13, through the store's own code and the running firmware's guard */
static int store_erase(void *ctx, uint32_t sectors)
{
    (void)ctx;
    return sectors == (3u << 12) ? Pmr171Chan_EraseForStock() : -1;
}

/* UPDATE_STATE pushed to the link that asked: the confirm closed, or refused on Yes */
static void su_tell(uint8_t state, uint8_t why)
{
#if defined(PMR171_CAT)
    Pmr171Oproto_UpdateState(su_port, state, why);
#else
    (void)state; (void)why;
#endif
}

/* The model a BEGIN is checked against: the setting for an OpenPMR image; in stock mode the board's own, only
 * from a saved model read (by the import's blank-type rule, pmr171_stock_saved_model) and matching
 * (rfp_board_saved_match), never from the start-up question's answer */
static uint8_t su_model_for(const fw_begin_t *b)
{
    rfp_board_t m;
    rfp_board_inputs_t in = pmr171_board_in;
    in.saved_model = pmr171_stock_saved_model;
    const int read = rfp_board_saved_match(&in, &m);
    return su_model(b, pmr171_rfpath_model, read, m.model);
}

static int go_ready(void *x) { (void)x; return Pmr171Update_HasWriter(); }
/* the power-off save, its text on a clear screen, not over the notice */
static int go_save(void *x)
{
    (void)x;
    Pmr171UiApps_UpdateSaving();
    if (!UiDriver_SaveForRestart()) return 1;
    /* to the stock with the store kept: both its sectors hold all of it, so if that firmware writes over one, the other
     * is as new and OpenPMR can tell (chs2_alone). A copy that fails leaves the saved one in use */
    if (su_img.stock) (void)Pmr171Store_Turn();
    return 0;
}
/* the save's result on screen; a failed one told to the link too (it goes out during the second) */
static void go_saved(void *x, int ok)
{
    (void)x;
    Pmr171UiApps_UpdateSaved(ok);
    if (!ok) su_tell(OPROTO_UPD_CONFIRM, FW_R_NOT_SAVED);
    HAL_Delay(1000);   /* then the writer's screen */
}
/* layout-11: the writer sees no more of the store than its header, so it is told here, after the save, whatever the
 * image: a second BEGIN on the writer may bring one past sector 9 that SerialBegin never saw */
static void go_handoff(void *x)
{
    fw_handoff_t *h = x;
    h->store_in_use = Pmr171Chan_IsChs2() ? 1 : 0;
    Pmr171Update_Handoff(h);
}

/* The confirm's Yes: su_go's checks (a writer in this image, the floor on one battery reading), then in stock mode
 * OpenPMR's store (12-13) erased when BEGIN asked; then su_yes: the power-off save (none after an erase: it would
 * write the store back), then the writer (pmr171_fwprog.c). Port 0 is USB, 1 Bluetooth. Returns only when a check
 * refused: the reason, or 0 (no writer in this image: nothing changed, refused with no reason). */
uint8_t Pmr171Update_SerialGo(const void *b, uint8_t port)
{
    static fw_handoff_t h;   /* 2 KB and more: not on the stack */
    const fw_begin_t *img = b;
    const su_yes_hooks_t k = { go_ready, go_save, go_saved, go_handoff, &h };
    if (img->stock && img->erase) Pmr171UiApps_UpdateStockGo();   /* the erase holds the main loop for seconds: said first */
    const uint8_t r = su_serial_go(&h, img, port == 1 ? FW_LINK_BT : FW_LINK_USB, su_model_for(img), 0, battery_mv(),
                                   Pmr171Update_HasWriter(), store_erase, NULL, &k);
    return r == SU_R_NO_WRITER ? FW_R_NONE : r;   /* FW_R_NONE not reached: su_go found the writer */
}

static void env(fu_env_t *e)
{
    e->tx = ts.txrx_mode == TRX_MODE_TX;
    e->tx_pending = ts.ptt_req      /* a key-up asked for and not yet made */
#if defined(PMR171_CAT)
        || Pmr171Oproto_PttActive() /* a link's PTT */
#endif
        ;
    /* Pmr171Meters_Supply10mv is the battery in 10 mV, 0 before the first reading; the warning level is
     * the low-battery setting (meters_low_battery: off unless its bit 7 is set) */
    e->battery_low = Pmr171Meters_Supply10mv() > 0 && meters_low_battery(Pmr171Meters_Supply10mv(), ts.low_power_config);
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

/* layout-11: fw_room_why's reads, a flash word at a time through the store's guarded read (a torn word reads as unreadable) */
static int room_read(void *x, uint32_t a, uint8_t *d, uint32_t n)
{
    uint32_t w[8];
    (void)x;
    if (n != sizeof w || !Pmr171Flash_HashRead(a, w)) return -1;
    memcpy(d, w, sizeof w);
    return 0;
}

uint8_t Pmr171Update_SerialBegin(const void *img, int port, uint8_t *why)
{
    const fw_begin_t *b = img;
    fu_env_t e;
    env(&e);
    uint8_t w = su_begin_why(&e, b, su_model_for(b), 0, battery_mv());
    const fw_ops_t room = { .read = room_read };
    /* an image of ours past sector 9; a stock file's question says instead what goes (the writer looks at the header again) */
    if (w == FW_R_NONE && !b->stock) w = fw_room_why(&room, b->size, Pmr171Chan_IsChs2());
    /* back to the stock: the radio asks, and only ▶ on it says yes; an OpenPMR image keeps the notice, which goes
     * ahead by itself */
    if (w == FW_R_NONE && (b->stock ? fu_request(&fu, &e, HAL_GetTick(), &w) : fu_notice(&fu, &e, HAL_GetTick(), &w)) == FU_OK)
    {
        su_up = 1; su_port = port; su_img = *b;
        UiDriver_LcdBlankingStartTimer();
        if (b->stock)
        {   /* a file that reaches 10-11 takes the settings and keys on a radio whose store never moved to 12-13 (its
             * channels are in 12-13, which stay): said so */
            Pmr171UiApps_UpdateAskStock(b->erase ? FU_GOES_ALL : b->size > FW_OLD_LO - FW_APP_BASE && !Pmr171Chan_NewStore() ? FU_GOES_SETTINGS : FU_GOES_NOTHING);
            su_shown_ms = HAL_GetTick();
        }
        else Pmr171UiApps_UpdateNoticeSerial();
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
        if (k == FU_K_GO)   /* the floor again (su_go), then the writer: no return when it goes */
            why = Pmr171Update_SerialGo(&su_img, (uint8_t)su_port);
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

/* the serial update's question or notice taken down, unanswered */
static void su_cancel(void)
{
    su_up = 0;
    fu.up = 0;
    Pmr171UiApps_Restore();
}

/* port closed (cable out, the app gone, BYE's or Bluetooth's end): what it asked for goes with it */
void Pmr171Update_LinkGone(int port)
{
    if (su_up && fu.up && port == su_port) su_cancel();
}

/* the stock question's ▶ counts as the control prompt's does: the radio's own, begun OPCTL_KEY_GUARD_MS or later after
 * it was drawn. One begun before that was meant for something else: ignored, the question stays */
static int stock_stray(unsigned key, int arg)
{
    uint32_t began;
    if (!su_up || !su_img.stock || key != UK_LR || arg <= 0) return 0;
    return !Pmr171Keys_FromPanel(KEY_RIGHT) || !Pmr171Keys_Began(KEY_RIGHT, &began) || !opctl_press_counts(began, su_shown_ms);
}

/* A key on the radio while the question or the notice is up (a link's keys never get here while
 * it is: fu_local_only). The notice: any key cancels. */
int Pmr171Update_Key(unsigned key, int is_long, int arg)
{
    if (!fu.up)
        return false;
    if (su_up && !su_asker())
    {
        su_cancel();
        su_tell(OPROTO_UPD_IDLE, FW_R_NONE);
        return true;
    }
    if (stock_stray(key, arg))
        return true;
    fu_env_t e;
    env(&e);
    uint8_t why = FW_R_NONE;
    const uint8_t k = fu_key(&fu, key == UK_LR && !is_long && arg > 0, &e, &why);   /* before why is read */
    fu_finish(k, why);
    return true;
}

int Pmr171Update_SerialUp(void) { return su_up; }
int Pmr171Update_NoticeUp(void) { return fu.up && fu.notice; }

int Pmr171Update_Up(void)
{
    return fu_local_only(&fu);
}

void Pmr171Update_Poll(void)
{
    if (fu.up && su_up && !su_asker())
    {
        su_cancel();
        su_tell(OPROTO_UPD_IDLE, FW_R_NONE);   /* a link that only lost control hears it */
        return;
    }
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
