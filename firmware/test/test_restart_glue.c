/* fix-358: RESTART's real glue (restart_get, restart_poll and the hash's session, pmr171_oproto_glue.c, and the save,
 * ui_driver.c, cut out by the Makefile) with fwupdate/diaglink.c. A restart that doesn't happen, because the save
 * failed or PTT was pressed, leaves the radio as it was: the channel applied, its TX-off, a tune's mode, a CAT band. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oproto.h"
#include "diaglink.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, what); fails++; } } while (0)
#define BANK2_CODE
#define __IO volatile

/* ---- the radio ---- */
static struct { bool ptt_req; uint8_t cat_band_index, configstore_in_use; } ts;
#define CONFIGSTORE_IN_USE_I2C 0x00
#define CONFIGSTORE_IN_USE_FLASH 0xFF
enum { Blue, Black };
struct lay { struct { int x, y, w, h; } full; };
static const struct lay lay;
static struct { const struct lay *Slayout; } sd = { &lay };
static void UiLcdHy28_PrintTextCentered(int x, int y, int w, const char *t, int fg, int bg, int font)
{ (void)x; (void)y; (void)w; (void)t; (void)fg; (void)bg; (void)font; }
struct op_port { struct { bool hello; uint8_t kind; } link; uint8_t sub[8]; bool gps_once; };
static struct op_port ports[2], *P = ports;
static bool keyed, asking, control, on_channel, tuning, sweeping, mode_held;
static bool save_ok, chan_ok, ptt_in_save, port_in_save, waiting;
static int saves, chan_flushes, left_channel, ended_tune, restores, resets, saved_band;
static uint32_t tick, sram;
#define SRAM2_BASE ((uintptr_t)&sram)
static uint32_t HAL_GetTick(void) { return tick; }
static void __DSB(void) {}
static void SCB_CleanDCache(void) {}
static int cleared, cleared_first;   /* boot-rescue: the unfinished-start count, set to 0 before the reset */
static void Pmr171Fault_StartsClear(void) { cleared++; }
static void NVIC_SystemReset(void) { cleared_first = cleared; resets++; }
static bool tx_busy(void) { return keyed; }
static int Pmr171TxSwitch_Keyed(void) { return keyed; }
static int Pmr171Update_Up(void) { return asking; }
static int Pmr171Oproto_InControl(int port) { return port >= 0 && port < 2 && control; }   /* as the real one */
static void Pmr171UiApps_Restore(void) { restores++; }
static int Pmr171ChanUi_Waiting(void) { return waiting; }   /* a frequency change on a channel, until its tick */
typedef struct { bool on; } sws_t;
static sws_t sweep;
static const sws_t *Pmr171SwrSweep_State(void) { sweep.on = sweeping; return &sweep; }
static bool sws_running(const sws_t *s) { return s->on; }
static int Pmr171SwrSweep_CwHeld(void) { return 0; }
static int Pmr171Tuner_Busy(void) { return tuning; }
static int Pmr171Tuner_CwHeld(void) { return mode_held; }

/* ---- what the save calls ---- */
static void Pmr171Tuner_PowerOff(void) { ended_tune++; tuning = false; }
static void Pmr171ChanUi_PowerOff(void) { left_channel++; on_channel = false; }
static int Pmr171Chan_PowerOff(void) { chan_flushes++; return chan_ok; }
static int UiConfiguration_SaveEepromValues(void)
{
    saves++;
    saved_band = ts.cat_band_index;
    ts.cat_band_index = 255;             /* as the real one leaves a CAT band */
    if (ptt_in_save) ts.ptt_req = true;
    if (port_in_save) { P = &ports[P == ports]; port_in_save = false; }
    return save_ok ? 0 : 1;
}
static bool UiDriver_SaveConfiguration(void) { return UiConfiguration_SaveEepromValues() == 0; }

/* ---- what went out ---- */
static struct { int n; uint8_t type, how, code, about, detail, seq; int port; } out;
static void reply_send(const struct oproto_msg *m, uint8_t seq)
{
    out.n++; out.type = m->type; out.how = m->u.restart.how; out.seq = seq; out.port = (int)(P - ports);
}
static void send_error_why(uint8_t code, uint8_t type, uint8_t seq, uint8_t detail)
{
    out.n++; out.type = OP_ERROR; out.code = code; out.about = type; out.seq = seq; out.detail = detail; out.port = (int)(P - ports);
}
static inline void send_error(uint8_t code, uint8_t type, uint8_t seq) { send_error_why(code, type, seq, 0); }
static void Pmr171Oproto_SendError(int port, uint8_t code, uint8_t type, uint8_t seq) { P = &ports[port]; send_error(code, type, seq); }

static uint32_t writes;
static uint32_t Pmr171Flash_Writes(uint32_t sector) { (void)sector; return writes; }
static int Pmr171Flash_HashRead(uint32_t a, uint32_t w[8]) { memset(w, (int)(a >> 5), 32); return 1; }

static void UiDriver_TellNotSaved(void) { }      /* 3 s to read it (#366); test_save_result has the real one */
#include "oprxaudio.h"
#include "opiq.h"
static struct opiq iq;                            /* and the I/Q's */
static struct oprxa rxa;                          /* streams_off stops the receive audio's tap */
static int tune_port = -1, tune_stops;            /* streams_off stops the tune its port started */
/* sweep-app: whatever ends a port's tune ends its SWR sweep too, right after it */
static int tune_ends;
static void sweep_gone(int port) { CHECK(port >= 0 && port < 2, "a port's sweep"); tune_ends--; }
static int Pmr171Tuner_Stop(int src) { tune_port = src; tune_stops++; tune_ends++; return 0; }
#include UISAVE
#include GLUE

static void fresh(void)
{
    memset(&out, 0, sizeof out);
    memset(&dl_restart, 0, sizeof dl_restart);
    memset(&ts, 0, sizeof ts);
    ts.cat_band_index = 255; ts.configstore_in_use = CONFIGSTORE_IN_USE_FLASH;
    keyed = asking = tuning = sweeping = mode_held = ptt_in_save = port_in_save = waiting = false;
    control = on_channel = save_ok = chan_ok = true;
    saves = chan_flushes = left_channel = ended_tune = restores = resets = 0;
    cleared = cleared_first = 0;
    tick = 1000;
    ports[0].link.kind = OPL_USB; ports[1].link.kind = OPL_BT;
    P = ports;
}
static void ask(uint8_t how)
{
    const struct oproto_msg m = { .type = OP_RESTART, .u.restart.how = how };
    restart_get(&m, 9);
}
static void wait_out(void)
{
    for (int i = 0; i < 50 && dl_restart.armed; i++) { tick += 10; restart_poll(tick); }
}

static void t_restart(void)
{
    fresh(); ask(0);
    CHECK(out.type == OP_RESTART && out.how == OPROTO_RESTART_SAVE && out.seq == 9 && saves > 0 && chan_flushes == 1, "saved, a waiting channel save too, and said so");
    CHECK(resets == 0, "the answer goes first");
    wait_out();
    CHECK(resets == 1 && sram == 0, "then the reset, back to the app");
    CHECK(cleared_first == 1, "a restart asked for is no failed start");

    fresh(); ask(1); wait_out();
    CHECK(saves == 0 && chan_flushes == 0 && out.how == OPROTO_RESTART_UNSAVED && resets == 1, "without the save");

    fresh(); save_ok = false; ask(0); wait_out();
    CHECK(out.type == OP_RESTART && out.how == OPROTO_RESTART_NOT_SAVED && resets == 0 && cleared == 0, "a failed save: no restart");
    CHECK(on_channel && left_channel == 0, "a failed save: the channel and its TX-off stay");
    CHECK(restores == 1, "a failed save: its text off the screen");

    fresh(); chan_ok = false; ask(0); wait_out();
    CHECK(out.how == OPROTO_RESTART_NOT_SAVED && resets == 0 && on_channel, "a waiting channel save that fails: not saved, no restart");

    fresh(); ptt_in_save = true; ask(0); wait_out();
    CHECK(out.type == OP_ERROR && out.code == OPE_BUSY && out.about == OP_RESTART && out.seq == 9 && resets == 0, "PTT during the save: dropped, and said");
    CHECK(on_channel && left_channel == 0, "PTT during the save: keys on the channel, with its TX-off");
    CHECK(restores == 1, "PTT during the save: the save's text off the screen");

    fresh(); ask(0); tick += 50; restart_poll(tick); keyed = true; wait_out();
    CHECK(out.code == OPE_BUSY && resets == 0 && on_channel && restores == 1, "keyed in the 200 ms: the same");

    fresh(); ts.cat_band_index = 3; save_ok = false; ask(0);
    CHECK(ts.cat_band_index == 3 && saved_band == 3 && saves == 2, "a CAT band stays one through both tries, and its frequency is not saved as the VFO's");
}

/* A hash's answer belongs to the session that asked: a new HELLO, BYE or a closed port (streams_off) ends it (L8) */
static void t_hash(void)
{
    fresh(); ports[0].link.hello = ports[1].link.hello = true;
    CHECK(dl_hash_start(&dl_hash, 12, 0, writes) == 0, "hash: starts"); dl_hash_port = 1; dl_hash_seq = 7;
    oprxa_set(&rxa, true); opiq_set(&iq, true);
    P = &ports[1]; dl_hash_port = 0; streams_off(); dl_hash_port = 1; tune_stops = 0;
    CHECK(rxa.on && iq.on, "sound: Bluetooth's session ending leaves the cable's");
    P = &ports[0]; streams_off(); CHECK(dl_hash.busy, "hash: the other port's session leaves it");
    CHECK(!rxa.on && !rxa.want && !iq.on, "sound: the cable's session ending stops the tap");
    CHECK(tune_stops == 1 && tune_port == 0, "tune: a session's end (a new HELLO too, CONTROL behind it or not) stops its own port's");
    P = &ports[1]; dl_hash_port = 0; streams_off(); dl_hash_port = 1; P = &ports[0];
    CHECK(tune_stops == 2 && tune_port == 1, "tune: the other port's, by its own number");
    for (int i = 0; i < 40 && dl_hash.busy; i++) diag_hash_poll();
    CHECK(out.n == 1 && out.type == OP_DIAG && out.port == 1 && out.seq == 7, "hash: answered to its port");
    fresh(); (void)dl_hash_start(&dl_hash, 12, 0, writes); diag_hash_poll();
    P = &ports[1]; streams_off();
    for (int i = 0; i < 40 && dl_hash.busy; i++) diag_hash_poll();   /* as Pmr171Oproto_Poll asks */
    CHECK(!dl_hash.busy && out.n == 0, "hash: a new session never gets the old one's");
    fresh(); (void)dl_hash_start(&dl_hash, 12, 0, writes); diag_hash_poll(); writes++; diag_hash_poll();
    CHECK(out.type == OP_ERROR && out.code == OPE_BUSY && out.about == OP_DIAG_GET && out.detail == OPROTO_WHY_SECTOR_WRITTEN && out.seq == 7,
          "hash: a save between two slices, ERROR 7 detail 1");
    fresh(); (void)dl_hash_start(&dl_hash, 12, 0, writes); keyed = true; diag_hash_poll();
    CHECK(out.code == OPE_BUSY && out.detail == 0, "hash: a key-up, ERROR 7 detail 0");
}

/* fix-358-2: Bluetooth as the cable: the save, the keyed and pending rules, and every answer to the port that asked,
 * whatever port was served meanwhile */
static void t_bluetooth(void)
{
    for (int port = 0; port < 2; port++) {
        fresh(); P = &ports[port]; port_in_save = true; ask(0);
        CHECK(out.type == OP_RESTART && out.how == OPROTO_RESTART_SAVE && out.port == port && saves > 0 && resets == 0, "saved, and said to the port that asked");
        wait_out();
        CHECK(resets == 1, "then the reset");
        fresh(); P = &ports[port]; save_ok = false; port_in_save = true; ask(0); wait_out();
        CHECK(out.how == OPROTO_RESTART_NOT_SAVED && out.port == port && resets == 0, "a failed save: said to the port that asked, no restart");
        fresh(); P = &ports[port]; keyed = true; ask(1);
        CHECK(out.code == OPE_BUSY && out.port == port, "keyed: refused");
        fresh(); P = &ports[port]; ts.ptt_req = true; ask(1);
        CHECK(out.code == OPE_BUSY && out.port == port, "a key-up waits: refused");
        fresh(); P = &ports[port]; control = false; ask(1);
        CHECK(out.code == OPE_LISTEN_ONLY && out.port == port, "no control: refused");
        fresh(); P = &ports[port]; ask(1); P = &ports[!port]; keyed = true; wait_out();
        CHECK(out.type == OP_ERROR && out.code == OPE_BUSY && out.about == OP_RESTART && out.port == port && resets == 0, "a key-up in the 200 ms: said to the port that asked");
    }
}

/* review-358-2 L9: SET then RESTART back to back, the channel's tick not yet come */
static void t_waiting(void)
{
    fresh(); waiting = true; ask(0); wait_out();
    CHECK(out.type == OP_ERROR && out.code == OPE_BUSY && saves == 0 && resets == 0, "a frequency change still waits: ERROR 7, nothing saved");
    waiting = false; ask(0); wait_out();
    CHECK(out.how == OPROTO_RESTART_SAVE && saves == 1 && resets == 1, "asked again after it: saved, restarted");
    fresh(); waiting = true; ask(1); wait_out();
    CHECK(resets == 1 && saves == 0, "without the save it goes");
}

static void t_refused(void)
{
    fresh(); ports[1].link.kind = OPL_LAN; P = &ports[1]; ask(0);
    CHECK(out.code == OPE_LINK_REFUSED && out.detail == OPROTO_WHY_NOT_NEAR && out.port == 1 && saves == 0, "a network link: ERROR 15 detail 1");
    fresh(); ports[1].link.kind = OPL_LAN; P = &ports[1]; ask(1); wait_out();
    CHECK(out.code == OPE_LINK_REFUSED && resets == 0, "a network link: without the save too");
    fresh(); control = false; ask(0);
    CHECK(out.code == OPE_LISTEN_ONLY && saves == 0, "no control");
    fresh(); keyed = true; ask(0);
    CHECK(out.code == OPE_BUSY && saves == 0, "keyed");
    fresh(); tuning = true; ask(0);
    CHECK(out.code == OPE_BUSY && saves == 0 && tuning && ended_tune == 0, "a tune under way is refused, not ended");
    fresh(); mode_held = true; ask(1);
    CHECK(out.code == OPE_BUSY && ended_tune == 0, "a tune's CW not yet given back");
    fresh(); sweeping = true; ask(0);
    CHECK(out.code == OPE_BUSY && saves == 0 && ended_tune == 0, "an SWR sweep under way is refused, not ended");
}

/* The firmware update's restart never comes back from its save: it leaves the tune and the channel first, as before */
static void t_update(void)
{
    fresh();
    CHECK(UiDriver_SaveForRestart() && left_channel == 1 && ended_tune == 1 && chan_flushes == 1, "the update's save");
    fresh(); save_ok = false;
    CHECK(!UiDriver_SaveForRestart() && chan_flushes == 1, "the update's save: a failure is said");
}

int main(void)
{
    t_restart();
    t_refused();
    t_bluetooth();
    t_waiting();
    t_hash();
    t_update();
    CHECK(tune_ends == 0, "every end of a port's tune ended its sweep too");
    printf("restart glue: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
