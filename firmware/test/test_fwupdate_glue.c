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
#include "opctl.h"
#include "rfpath.h"
#include "rfp_board.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s (log %s, told %d/%d)\n", what, lg, told_state, told_why); fails++; } } while (0)

/* what happened, in order: b the save's clear screen, s a full save, c the channel flush, k and f the save's result on
 * screen, H the hand-off, r the screen put back; the way to the stock: q its question (Q: the store goes too), g the page while the store is
 * erased, E the store's erase */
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
static uint32_t supply;   /* the supply by the saved calibration, 10 mV; pwmt.voltage, the one shown, may differ (CAT 0x63) */
static uint32_t Pmr171Meters_Supply10mv(void) { return supply; }
static uint8_t pmr171_rfpath_model = 6;
static uint32_t now, sram2;
#define SRAM2_BASE (&sram2)
static uint32_t HAL_GetTick(void) { return now; }
static int key_in_save, key_in_delay;   /* the mic's PTT pressed then: its interrupt only asks (ptt_req) */
static void HAL_Delay(uint32_t ms) { now += ms; if (key_in_delay) ts.ptt_req = true; }
static uint32_t low_at;   /* the low-battery warning level, 10 mV; 0 off */
static bool meters_low_battery(uint32_t v, uint32_t cfg) { (void)cfg; return v < low_at; }
static int link_ptt, writer = 1, told_state, told_why, told_port, tells;
static int Pmr171Oproto_PttActive(void) { return link_ptt; }
static void Pmr171Oproto_UpdateState(int port, uint8_t s, uint8_t w) { told_port = port; told_state = s; told_why = w; tells++; }
int Pmr171Update_HasWriter(void) { return writer; }
static int handed_tx = -1, handed_stock, handed_erase;
static uint32_t handed_mv;
static int handed_use = -1;
void Pmr171Update_Handoff(const fw_handoff_t *h) { handed_tx = ts.txrx_mode; handed_mv = h->battery_mv; handed_use = h->store_in_use; handed_stock = h->stock; handed_erase = h->erase; if (h->image_size == 4096u || h->stock) put('H'); }
static void UiDriver_LcdBlankingStartTimer(void) { }
static void Pmr171UiApps_UpdateAsk(void) { }
static void Pmr171UiApps_UpdateNotice(void) { }
static void Pmr171UiApps_UpdateNoticeSerial(void) { }
static void Pmr171UiApps_UpdateAskStock(int goes) { put(goes == FU_GOES_ALL ? 'Q' : goes == FU_GOES_SETTINGS ? 'S' : 'q'); }
static int new_store = 1, holds = 1, panel = 1;
static uint32_t began;
#define KEY_RIGHT 9
static int Pmr171Chan_NewStore(void) { return new_store; }
static int Pmr171Oproto_Holds(int port) { (void)port; return holds; }
__attribute__((unused)) static int Pmr171Oproto_InControl(int port) { (void)port; return holds; }
__attribute__((unused)) static int Pmr171Keys_FromPanel(uint8_t code) { return code == KEY_RIGHT && panel; }
static int Pmr171Keys_Began(uint8_t code, uint32_t *ms) { *ms = began; return code == KEY_RIGHT; }
static int Pmr171UiApps_ResetStoreUp(void) { return 0; }
static void Pmr171UiApps_UpdateStockGo(void) { put('g'); }
static int erase_bad;
static int turn_bad;
static int Pmr171Store_Turn(void) { put('t'); return turn_bad ? -1 : 0; }   /* the store copied into its other sector */
static int Pmr171Chan_EraseForStock(void) { put('E'); return erase_bad ? -1 : 0; }
static rfp_board_inputs_t pmr171_board_in;
static uint8_t pmr171_stock_saved_model = 6;
static void Pmr171UiApps_UpdateGo(void) { }
static bool Pmr171UiApps_ModelAskUp(void) { return false; }   /* the board question: test_kbdask */
static void Pmr171UiApps_UpdateSaving(void) { put('b'); }
static void Pmr171UiApps_UpdateSaved(int ok) { put(ok ? 'k' : 'f'); }
static int up_at_restore;   /* the screen under it may draw only once the question is down */
int Pmr171Update_Up(void);
static void Pmr171UiApps_Restore(void) { up_at_restore |= Pmr171Update_Up(); put('r'); }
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
/* layout-11: sectors 10-13's first words, for an image that goes over 10-11 */
static int old_page, store, in_use, room_reads;
int Pmr171Chan_IsChs2(void) { return in_use; }
int Pmr171Flash_HashRead(uint32_t a, uint32_t w[8])
{
    static const uint32_t recv[8] = { 0x31373150u, 0x726F7473u, 0x76636572u, 1u, 0xCEC8CEAFu, 0x8D908B8Cu, 0x899C9A8Du, 0xFFFFFFFEu };
    room_reads++;
    memset(w, 0xFF, 32);
    if (a == 0x08160000u && old_page) memcpy(w, recv, 32);
    if (a == 0x08180000u && store) { uint8_t h[32] = "CHS1"; h[14] = 0x83; const uint32_t c = fw_crc32(0, h, 28); memcpy(h + 28, &c, 4); memcpy(w, h, 32); }
    return a % 32u == 0 && a >= 0x08140000u && a < 0x081C0000u;
}
#include UISAVE
#include GLUE

static fw_begin_t img;
/* a good BEGIN on `port`: the notice is up, nothing saved yet */
static void begin(int port)
{
    uint8_t why = 99;
    memset(&ts, 0, sizeof ts); lg[0] = 0; ln = 0; link_ptt = 0; writer = 1; bad = 0; key_in_save = key_in_delay = 0;
    tells = told_state = told_why = 0; told_port = -1; handed_tx = -1; pwmt.voltage = supply = 1500; low_at = 0; now += 100000u;
    CHECK(Pmr171Update_SerialBegin(&img, port, &why) == OPROTO_UPD_CONFIRM && why == FW_R_NONE && Pmr171Update_SerialUp(), "BEGIN: the notice goes up");
    now += FU_NOTICE_MS - 1u;
    Pmr171Update_Poll();
    CHECK(!lg[0] && Pmr171Update_Up(), "the notice: nothing before its 5 s");
}
static void end(void) { now += 1u; Pmr171Update_Poll(); }
/* the lines the glue is reached through: the key queue's (pmr171_uikeys_glue.c) and UPDATE_BEGIN's case (pmr171_oproto_glue.c) */
static bool kbd_now;
static uint8_t slot;
static void queue_key(unsigned k, int l, int a, bool from_link)
{
    do {
#include KEYCASE
    } while (0);
}
static struct op_port { int x; } ports[2], *P;
static int sent_error, sent_state;
__attribute__((unused)) static void send_error(uint8_t code, uint8_t type, uint8_t seq) { (void)type; (void)seq; sent_error = code; }
static void upd_state_to(int port, uint8_t seq, uint8_t st, uint8_t w, uint32_t size, const uint8_t *sha) { (void)port; (void)seq; (void)w; (void)size; (void)sha; sent_state = st; }
static void begin_msg(int port)
{
    static struct oproto_msg msg;
    const struct oproto_msg *m = &msg;
    const uint8_t seq = 1;
    msg.type = OP_UPDATE_BEGIN; msg.u.upd_begin.size = 1134400u; msg.u.upd_begin.model = 6; msg.u.upd_begin.variant = 0xFF; msg.u.upd_begin.chunk = 992;
    msg.u.upd_begin.flags = OPROTO_UPD_FLAG_STOCK | OPROTO_UPD_FLAG_ERASE;
    memcpy(msg.u.upd_begin.sha256, img.sha256, 32); memcpy(msg.u.upd_begin.first, img.first, 32);
    P = &ports[port]; sent_error = 0; sent_state = -1;
    switch (m->type) {
#include BEGINCASE
    default: break;
    }
}
/* the radio's own ▶, begun once the question could be read */
static int yes(void) { began = now + 300u; return Pmr171Update_Key(UK_LR, 0, 1); }
static void stock_begin(int port)
{
    uint8_t why = 99;
    memset(&ts, 0, sizeof ts); lg[0] = 0; ln = 0; link_ptt = 0; writer = 1; bad = 0; key_in_save = key_in_delay = 0; erase_bad = 0;
    tells = told_state = told_why = 0; told_port = -1; handed_tx = -1; handed_stock = 0; handed_erase = -1; supply = 1500; low_at = 0; pwmt.voltage = 1500; now += 100000u;
    CHECK(Pmr171Update_SerialBegin(&img, port, &why) == OPROTO_UPD_CONFIRM && why == FW_R_NONE && !strcmp(lg, img.erase ? "Q" : "q"), "stock BEGIN: the question");
}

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
    begin(0); supply = SU_FLOOR_MV / 10u - 1u; end();
    CHECK(!strcmp(lg, "r") && told_why == FW_R_FLOOR, "under the supply floor at the notice's end: refused, nothing saved");
    /* the voltage shown takes a calibration a program set over CAT (0x63): no check of the update's reads it */
    begin(0); pwmt.voltage = SU_FLOOR_MV / 10u - 1u; end();
    CHECK(!strcmp(lg, "bssckHr") && handed_mv == 15000u, "only the voltage shown is under the floor: goes, with the checked supply handed over");
    begin(0); (void)Pmr171Update_Key(99, 0, 0);
    uint8_t why = 99;
    supply = 1250; low_at = 1300;
    CHECK(Pmr171Update_SerialBegin(&img, 0, &why) == OPROTO_UPD_REFUSED && why == FU_W_BATTERY, "the supply under the warning level, the voltage shown over it: refused at BEGIN");
    supply = SU_FLOOR_MV / 10u - 1u; low_at = 0; why = 99;
    CHECK(Pmr171Update_SerialBegin(&img, 0, &why) == OPROTO_UPD_REFUSED && why == FW_R_FLOOR, "the supply under the floor, the voltage shown over it: refused at BEGIN");
    begin(0);
    CHECK(Pmr171Update_Key(99, 0, 0) && !strcmp(lg, "r") && told_state == OPROTO_UPD_IDLE, "a key in the notice: cancelled, nothing saved");
    /* layout-11 (review 2, 4): the writer is told whether the store is in use, whatever the image: this one ends in sector 9 */
    for (int k = 0; k < 4; k++) {
        in_use = k & 1; begin(k >> 1); end();
        CHECK(handed_use == in_use, "the hand-over says whether the store is in use");
    }
    in_use = 1; begin(0); in_use = 0; end();
    CHECK(handed_use == 0, "a store that shut in the notice: as it is at the hand-over");
    /* layout-11: settings in 10-11 that never moved to the new store: an image over them is refused before any notice */
    CHECK(room_reads == 0, "an image that ends in sector 9 asks nothing");
    for (int k = 0; k < 6; k++) {       /* 4 and 5: a good header over a store the firmware can't use (review 3) */
        uint8_t why = 99;
        old_page = k & 1; store = k >> 1 != 0; in_use = k >> 1 == 1; img.size = 9u * FW_SECTOR_SIZE + 32u; lg[0] = 0; ln = 0;
        const uint8_t st = Pmr171Update_SerialBegin(&img, 0, &why);
        if (k == 1 || k == 5) CHECK(st == OPROTO_UPD_REFUSED && why == FW_R_IMAGE && !Pmr171Update_Up() && !lg[0], "old settings, no new store: refused, reason 6");
        else { CHECK(st == OPROTO_UPD_CONFIRM && why == FW_R_NONE, "no old page, or a new store too: the notice"); Pmr171Update_Key(99, 0, 0); }
    }

    /* back to the stock firmware: V3.7.6 by its padded size and SHA-256, its other fields made up */
    {
        static const uint8_t v376[32] = { 0x6e, 0xc1, 0x0f, 0x71, 0xd1, 0x3e, 0x7a, 0xca, 0x1e, 0x2c, 0xf4, 0xc2, 0x43, 0x73, 0x63, 0x71, 0xbb, 0x24, 0x47, 0xae, 0xe7, 0x10, 0x13, 0x44, 0x5a, 0xc9, 0xa5, 0x15, 0x6e, 0xaf, 0x92, 0x09 };
        const fw_begin_t ours = img;
        uint8_t why = 99;
        static const uint8_t v377[32] = { 0xe6, 0xe4, 0x85, 0x4f, 0x59, 0x39, 0x47, 0x39, 0x63, 0x22, 0x0f, 0xf7, 0x81, 0xbc, 0x40, 0x8e,
            0x25, 0x0f, 0x4a, 0xcd, 0x41, 0x8c, 0xa4, 0xf1, 0xf8, 0xda, 0x00, 0x9e, 0xb4, 0x43, 0x9b, 0x8a };
        img.size = 1134400u; img.model = 6; img.stock = 1; img.erase = 1; memcpy(img.sha256, v376, 32);
        pmr171_board_in = (rfp_board_inputs_t){ RFP_OK, 2u, 0u, 6u };
        stock_begin(1);
        CHECK(Pmr171Update_Key(99, 0, 0) && !strcmp(lg, "Qr") && told_state == OPROTO_UPD_IDLE, "stock: another key is no, nothing erased");
        stock_begin(1); kbd_now = 1; queue_key(UK_LR, 0, 1, false); kbd_now = 0;
        CHECK(Pmr171Update_Up() && !strcmp(lg, "Q"), "stock: a USB keyboard's RIGHT is no yes");
        (void)Pmr171Update_Key(99, 0, 0);
        stock_begin(1);
        began = now + 300u;
        CHECK(Pmr171Update_Key(UK_LR, 1, 1) && !strcmp(lg, "Qr") && told_state == OPROTO_UPD_IDLE, "stock: a long press is no");
        stock_begin(1);
        CHECK(Pmr171Update_Key(UK_LR, 0, -1) && !strcmp(lg, "Qr") && told_state == OPROTO_UPD_IDLE, "stock: the other arrow is no");
        stock_begin(0); now += FU_NOTICE_MS * 2u; Pmr171Update_Poll();
        CHECK(!strcmp(lg, "Q") && Pmr171Update_Up(), "stock: it never goes ahead by itself");
        now += FU_TIMEOUT_MS; Pmr171Update_Poll();
        CHECK(!strcmp(lg, "Qr") && told_state == OPROTO_UPD_IDLE && !Pmr171Update_Up(), "stock: no answer is no");
        stock_begin(1);
        CHECK(yes() && !strcmp(lg, "QgEHr") && handed_stock == 1 && handed_erase == 1, "stock: yes on the radio: said, the store erased, no save, the hand-off with the erase");
        stock_begin(1); erase_bad = 1;
        CHECK(yes() && !strcmp(lg, "QgEr") && told_state == OPROTO_UPD_REFUSED && told_why == FW_R_FLASH, "stock: a failed erase: no hand-off, told (7)");
        stock_begin(1); supply = SU_FLOOR_MV / 10u - 1u;
        CHECK(yes() && !strcmp(lg, "Qgr") && told_why == FW_R_FLOOR, "stock: under the floor at the yes: nothing erased");
        stock_begin(1); ts.txrx_mode = TRX_MODE_TX;
        CHECK(yes() && !strcmp(lg, "Qr") && told_why == FW_R_TX, "stock: keyed at the yes: nothing erased");
        stock_begin(1); writer = 0;
        CHECK(yes() && !strcmp(lg, "Qgr") && told_state == OPROTO_UPD_REFUSED, "stock: no writer: nothing erased");
        writer = 1; lg[0] = 0; ln = 0;
        img.sha256[0] ^= 1u;
        CHECK(Pmr171Update_SerialBegin(&img, 0, &why) == OPROTO_UPD_REFUSED && why == FW_R_IMAGE && !lg[0], "stock: a file not on the list: no question");
        img.sha256[0] ^= 1u;
        pmr171_stock_saved_model = 7;
        CHECK(Pmr171Update_SerialBegin(&img, 0, &why) == OPROTO_UPD_REFUSED && why == FW_R_MODEL && !lg[0], "stock: a radio that reads as another model: no question");
        pmr171_stock_saved_model = 6;
        memcpy(img.sha256, v376, 32); img.size = 1134400u; writer = 1; ts.txrx_mode = TRX_MODE_RX; supply = 1500; erase_bad = 0;
        /* the store kept, the default: its own words, the save first, nothing erased */
        img.erase = 0; bad = 0;
        stock_begin(1);
        CHECK(yes() && !strcmp(lg, "qbssctkHr") && handed_stock == 1 && handed_erase == 0, "stock, store kept: saved, then in both sectors, nothing erased, the hand-off");
        turn_bad = 1; stock_begin(0);
        CHECK(yes() && !strcmp(lg, "qbssctkHr") && handed_stock == 1, "stock, store kept: no second copy: the saved one is there, it goes on");
        turn_bad = 0; stock_begin(0); bad = 2;
        CHECK(yes() && !strcmp(lg, "qbsscfHr"), "stock, store kept: nothing saved: no copy of it either");
        /* a file into 10-11 on a radio whose store never moved from there: the question says it goes */
        img.erase = 0; new_store = 0; old_page = 1; in_use = 0;   /* an image of ours is refused here (layout-11); a stock file asks */
        img.size = 1369200u; memcpy(img.sha256, v377, 32); ln = 0; lg[0] = 0;
        CHECK(Pmr171Update_SerialBegin(&img, 1, &why) == OPROTO_UPD_CONFIRM && !strcmp(lg, "S"), "stock: V3.7.7 over settings still in 10-11: they go, and it says those alone");
        (void)Pmr171Update_Key(99, 0, 0);
        new_store = 1; ln = 0; lg[0] = 0;
        CHECK(Pmr171Update_SerialBegin(&img, 1, &why) == OPROTO_UPD_CONFIRM && !strcmp(lg, "q"), "stock: V3.7.7 with the store in 12-13: kept");
        (void)Pmr171Update_Key(99, 0, 0);
        img.size = 1134400u; memcpy(img.sha256, v376, 32);
        new_store = 0; ln = 0; lg[0] = 0;   /* V3.7.6 ends in sector 9: the settings in 10-11 stay, so nothing says they go (L3) */
        CHECK(Pmr171Update_SerialBegin(&img, 1, &why) == OPROTO_UPD_CONFIRM && !strcmp(lg, "q"), "stock: V3.7.6 with the settings still in 10-11: kept");
        (void)Pmr171Update_Key(99, 0, 0);
        new_store = 1;
        /* a press meant for something else is no yes: begun before the question, 299 ms after, 300 ms after */
        stock_begin(1); began = now - 1u;
        CHECK(Pmr171Update_Key(UK_LR, 0, 1) && !strcmp(lg, "q") && Pmr171Update_Up(), "stock: a press begun before the question: ignored, it stays");
        CHECK(Pmr171Update_Key(UK_LR, 1, 1) && !strcmp(lg, "q") && Pmr171Update_Up(), "stock: held since before the question: ignored too");
        began = now + 299u;
        CHECK(Pmr171Update_Key(UK_LR, 0, 1) && !strcmp(lg, "q") && Pmr171Update_Up(), "stock: begun 299 ms after: ignored");
        began = now + 300u; panel = 0;
        CHECK(Pmr171Update_Key(UK_LR, 0, 1) && !strcmp(lg, "q") && Pmr171Update_Up(), "stock: not the radio's own key: ignored");
        panel = 1;
        CHECK(Pmr171Update_Key(UK_LR, 0, 1) && !strcmp(lg, "qbssctkHr"), "stock: begun 300 ms after: yes");
        /* a link's key queued before the question, through the key queue's own lines */
        stock_begin(1); began = now + 300u;
        queue_key(UK_LR, 0, 1, true); queue_key(99, 0, 0, true);
        CHECK(!strcmp(lg, "q") && Pmr171Update_Up() && !tells, "stock: a queued link key neither answers nor cancels");
        queue_key(99, 0, 0, false);
        CHECK(!strcmp(lg, "qr") && !Pmr171Update_Up(), "stock: the radio's own key does");
        /* the link that asked: closed, or out of control, takes the question with it */
        stock_begin(1); Pmr171Update_LinkGone(0);
        CHECK(!strcmp(lg, "q") && Pmr171Update_Up(), "stock: the other link closing changes nothing");
        Pmr171Update_LinkGone(1);
        CHECK(!strcmp(lg, "qr") && !Pmr171Update_Up() && !tells, "stock: its own link closed: gone, unanswered");
        CHECK(!Pmr171Update_Key(UK_LR, 0, 1) && !strcmp(lg, "qr"), "stock: a yes after that is a plain key");
        stock_begin(1); holds = 0; Pmr171Update_Poll();
        CHECK(!strcmp(lg, "qr") && !Pmr171Update_Up() && told_state == OPROTO_UPD_IDLE, "stock: control lost: gone at the next pass");
        holds = 1; stock_begin(1); holds = 0;
        CHECK(yes() && !strcmp(lg, "qr") && handed_tx == -1, "stock: control lost as the yes came: nothing saved, erased or handed off");
        holds = 1;
        /* the ordinary update's notice goes with its link too */
        img.stock = 0; img.size = 4096u; ln = 0; lg[0] = 0;
        CHECK(Pmr171Update_SerialBegin(&img, 1, &why) == OPROTO_UPD_CONFIRM, "notice up");
        Pmr171Update_LinkGone(1); now += FU_NOTICE_MS * 2u; Pmr171Update_Poll();
        CHECK(!strcmp(lg, "r") && !Pmr171Update_Up(), "notice: its link closed: no update by itself");
        /* BEGIN's own case: only from a link in control */
        holds = 0; begin_msg(1);
        CHECK(sent_error == OPE_LISTEN_ONLY && sent_state < 0 && !Pmr171Update_Up(), "BEGIN without control: ERROR 4, no question");
        holds = 1; begin_msg(1);
        CHECK(sent_error == 0 && sent_state == OPROTO_UPD_CONFIRM && su_img.stock == 1 && su_img.erase == 1, "BEGIN in control: the question, its flags carried");
        (void)Pmr171Update_Key(99, 0, 0);
        img = ours;
    }
    CHECK(!up_at_restore, "the question is down before the screen under it draws again");
    printf("test_fwupdate_glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
