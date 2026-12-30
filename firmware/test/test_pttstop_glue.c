/* SPDX-License-Identifier: GPL-3.0-or-later
 * The operator's PTT stops what the radio sends by itself: pmr171_pttstop_glue.c and pmr171_pttpin_glue.c whole,
 * the PTT handler's gate cut out of radio_management.c (the Makefile), eight senders of one flag each. What each
 * real sender does with the stop is in its own glue's test. */
#include <stdio.h>
void Pmr171WsprTx_Stop(void);
int wspr_stops;
static _Bool wspr;
_Bool Pmr171WsprTx_Sending(void);
_Bool Pmr171WsprTx_Sending(void) { return wspr; }
void Pmr171WsprTx_Stop(void) { wspr_stops++; }   /* wspr-send-2: a program's stop ends a beacon */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "pmr171_pttpin_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_rfpath_glue.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
struct stub_ts ts;
GPIO_TypeDef stub_gpio[9];
static uint32_t now_ms = 1000;
static int asks, presses, dahs, keyups, stops[9], cat, link_ptt;
static bool send[9];
static const char *const name[9] = { "FT8", "JS8", "APRS", "Olivia", "CW text", "voice keyer", "A-CALL", "SSTV", "Hell" };
uint8_t pmr171_rfpath_model;
uint32_t HAL_GetTick(void) { return now_ms; }
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin) { Pmr171PttPin_Exti(pin); }
bool is_demod_rtty(void) { return false; }
bool is_demod_psk(void) { return false; }
bool RadioManagement_IsTxDisabledBy(uint8_t by) { (void)by; return false; }
void RadioManagement_Request_TxOnLine(void) { asks++; ts.ptt_req = true; }
void RadioManagement_Request_TxOnPaddle(void) { asks++; ts.ptt_req = true; }
void RadioManagement_Request_TxOff(void) { ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; }
bool CatDriver_CatPttActive(void) { return cat != 0; }
int Pmr171Oproto_PttActive(void) { return link_ptt; }
static int bt_ptt;
int Pmr171Bt_PttActive(void) { return bt_ptt; }
void CwGen_DahIRQ(void) { dahs++; }
void CwGen_PaddleTap(bool dah_line) { (void)dah_line; }
void CwGen_DitIRQ(void) { }
/* the mic's edge landing inside a press: at once if its interrupt may run, else when the mask goes */
uint32_t stub_irq_prio;
static uint32_t basepri;
static bool mic_in_press, mic_waits;
static int depth, nested;
static void mic_edge(void)
{
    if (basepri && (basepri >> (8 - __NVIC_PRIO_BITS)) <= stub_irq_prio) { mic_waits = true; return; }
    stub_gpio[6].IDR &= ~GPIO_PIN_10;
    Pmr171PttPin_Exti(GPIO_PIN_10);
}
uint32_t __get_BASEPRI(void) { return basepri; }
void __set_BASEPRI(uint32_t x)
{
    basepri = x;
    if (!x && mic_waits) { mic_waits = false; mic_edge(); }
}
static void inside(void)                /* somewhere inside a press's work */
{
    if (depth++) nested++;
    if (mic_in_press) { mic_in_press = false; mic_edge(); }
    depth--;
}
void Pmr171Ptt_Press(void) { presses++; inside(); }
void CwGen_KeyAsked(void) { }
int Pmr171Tuner_Busy(void);
int Pmr171Tuner_Busy(void) { return 0; }
int Pmr171Tuner_Asked(void);
int Pmr171Tuner_Asked(void) { return 0; }
int Pmr171SwrSweep_Running(void);
int Pmr171SwrSweep_Running(void) { return 0; }
bool RadioManagement_Tune(bool on) { return on; }
void RadioManagement_Request_TxOnCat(void) { asks++; ts.ptt_req = true; }
void CatDriver_DropPtt(void);
void CatDriver_DropPtt(void) { cat = 0; }
void Pmr171TxRefuse_Note(int why);
void Pmr171TxRefuse_Note(int why) { (void)why; }
static bool kbd;
bool RadioManagement_KeyboardHolds(void) { return kbd; }
bool Pmr171Tuner_CwHeld(void);
bool Pmr171Tuner_CwHeld(void) { return false; }
bool Pmr171SwrSweep_CwHeld(void);
bool Pmr171SwrSweep_CwHeld(void) { return false; }
_Bool Pmr171Ft8_Sending(void) { return send[0]; }
_Bool Pmr171Js8_Sending(void) { return send[1]; }
_Bool Pmr171Aprs_Sending(void) { return send[2]; }
_Bool Pmr171Olivia_Sending(void) { return send[3]; }
_Bool Pmr171Hell_Sending(void) { return send[8]; }
_Bool Pmr171CwText_Sending(void) { return send[4]; }
_Bool Pmr171Keyer_Sending(void) { return send[5]; }
_Bool Pmr171Acall_Sending(void) { return send[6]; }
_Bool Pmr171Sstv_Sending(void) { return send[7]; }
static _Bool sstv_armed;                /* window-guard: not on the air yet: no send for the PTT, but the next key-up's */
_Bool Pmr171Sstv_Armed(void) { return sstv_armed || send[7]; }
void Pmr171Ft8_TxHz(uint16_t *a, uint16_t *b) { *a = 1500; *b = 1600; }
void Pmr171Js8_TxHz(uint16_t *a, uint16_t *b) { *a = 1000; *b = 1250; }
void Pmr171Olivia_TxHz(uint16_t *a, uint16_t *b) { *a = 1100; *b = 1900; }
void Pmr171Hell_TxHz(uint16_t *a, uint16_t *b) { *a = *b = 1000; }
/* which sends are steady tones, and where: an armed picture counts before its key-up works the drive out */
static int steady_tones(void)
{
    static const uint8_t want[9] = { 1, 1, 0, 2, 0, 0, 0, 2, 2 };
    static const uint16_t from[9] = { 1500, 1000, 0, 1100, 0, 0, 0, 1200, 1000 }, to[9] = { 1600, 1250, 0, 1900, 0, 0, 0, 2300, 1000 };
    uint16_t a = 0, b = 0;
    int bad = Pmr171PttStop_SteadyTones(&a, &b) != 0;
    for (unsigned i = 0; i < 9u; i++) {
        const uint8_t was = send[i];
        a = b = 0;
        send[i] = 1;
        bad += Pmr171PttStop_SteadyTones(&a, &b) != want[i] || a != from[i] || b != to[i];
        send[i] = was;
    }
    sstv_armed = 1;
    bad += Pmr171PttStop_SteadyTones(&a, &b) != 2 || a != 1200u || b != 2300u || Pmr171PttStop_Sending();
    sstv_armed = 0;
    return bad;
}
void Pmr171Olivia_PttStop(void) { stops[3]++; }
void Pmr171Hell_PttStop(void) { stops[8]++; }
void Pmr171CwText_PttStop(void) { stops[4]++; inside(); }
static int cat_stops;                       /* cat-cwtext: CAT's CW text */
void Pmr171CwText_CatStop(void) { cat_stops++; }
void Pmr171Keyer_PttPress(void) { stops[5]++; }
void Pmr171Acall_PttStop(void) { stops[6]++; }
void Pmr171Sstv_PttStop(void) { stops[7]++; }

static void line(bool down)             /* the mic PTT, PG10, and its falling edge's interrupt */
{
    if (down) { stub_gpio[6].IDR &= ~GPIO_PIN_10; Pmr171PttPin_Exti(GPIO_PIN_10); }
    else stub_gpio[6].IDR |= GPIO_PIN_10;
}
static bool panel;                      /* the front panel's PTT key (#213), read by the key scan every 10 ms */
static bool held(void) { return Pmr171PttPin_Held(PTTPIN_LINE_PTT); }
static void gate(void)
{
#include GATE
}
static int sender = -1;                 /* the sender under test: its tick ends it once the press is taken */
static void pass(int ms)
{
    for (int k = 0; k < ms; k += 10) {
        Pmr171PttPin_Panel(panel, 10);
        gate();
        if (ts.ptt_req) { ts.ptt_req = false; if (ts.txrx_mode == TRX_MODE_RX) keyups++; ts.txrx_mode = TRX_MODE_TX; }
        else if (!held() && !cat && !link_ptt && !(sender >= 0 && send[sender])) ts.txrx_mode = TRX_MODE_RX;
        if (sender >= 0 && send[sender] && Pmr171PttStop_Taken()) { send[sender] = false; RadioManagement_Request_TxOff(); }
        Pmr171PttStop_Tick(now_ms);
        now_ms += 10;
    }
}
static void fresh(int s, bool on, bool tx)
{
    line(false);
    panel = false;
    sender = s;
    if (s >= 0) send[s] = false;
    cat = link_ptt = 0;
    pass(400);
    asks = presses = dahs = keyups = 0;
    ts.txrx_mode = tx ? TRX_MODE_TX : TRX_MODE_RX;
    ts.ptt_req = false;
    if (s >= 0) send[s] = on;
    pass(20);
    asks = keyups = 0;
}

/* a send that any panel key ends (FT8, JS8, Olivia, APRS, a KEYER clip: Pmr171Keys_Physical, seen a debounce before the PTT
 * key's press), with a switch to receive of sw ms, no key scan in it: the PTT key's press is still that send's stop */
#include "keys.h"
static uint32_t km_phys;
uint32_t Pmr171Keys_Physical(void);
#include PHYS
static void key_ends_send(int s, uint32_t sw)
{
    fresh(s, true, true);
    uint32_t last = now_ms - 10;
    for (int k = 0; k < 80; k++, now_ms += 10) {
        const bool down = k < 60;
        km_phys = down ? 1ul << KEY_PTT : 0u;
        Pmr171PttPin_Panel(down, (uint16_t)(now_ms - last));
        last = now_ms;
        if (send[s] && (Pmr171PttStop_Taken() || Pmr171Keys_Physical() != 0u)) { send[s] = false; RadioManagement_Request_TxOff(); now_ms += sw; }
        gate();
        if (ts.ptt_req) { ts.ptt_req = false; keyups++; ts.txrx_mode = TRX_MODE_TX; }
        Pmr171PttStop_Tick(now_ms);
    }
    CHECK(!send[s] && asks == 0 && keyups == 0 && ts.txrx_mode == TRX_MODE_RX, "panel, %s, %u ms to receive: the press that ended it keys nothing (asks %d, key-ups %d)", name[s], (unsigned)sw, asks, keyups);
    km_phys = 1ul << KEY_BAND;
    CHECK(Pmr171Keys_Physical() != 0u, "another panel key still ends it");
    km_phys = 0;
}

/* review-menus-368, M1 and M2: a PTT pressed as a send ends, whatever ends it, and one that goes down over a long
 * main-loop pass. In the main loop's order: the senders, PttStop_Tick, the PTT handler with its switch to receive (sw ms, no
 * key scan in it), a trip, the key scan. The finger moves by the millisecond, the mic's edge comes at once */
enum { BY_ITSELF, BY_TRIP, BY_KEY, BY_TAIL, ENDS };
static const char *const by[ENDS] = { "by itself", "by a trip or the TX timer", "by another panel key", "by itself, TX up 300 ms more" };
static uint32_t finger_ms, lift_ms, scan_ms, rx_ms;
static bool by_mic, mic_down;
static int stopped, wrong_held;
static bool finger(void) { return (int32_t)(now_ms - finger_ms) >= 0 && (int32_t)(now_ms - lift_ms) < 0; }
static void go(uint32_t ms)
{
    for (; ms; ms--) {
        now_ms++;
        if (by_mic && finger() != mic_down) { mic_down = !mic_down; line(mic_down); }
    }
}
static void run(int s, int how, uint32_t te, uint32_t sw, uint32_t gap, uint32_t end)
{
    bool off = false, tripped = false;
    uint32_t off_ms = 0;
    while ((int32_t)(now_ms - end) < 0) {
        const bool due = (int32_t)(now_ms - te) >= 0;
        if (send[s] && (Pmr171PttStop_Taken() || tripped || (due && how != BY_TRIP && how != BY_KEY) || Pmr171Keys_Physical() != 0u)) {
            if (!tripped && !due) stopped++;
            send[s] = false; ts.ptt_req = false;
            if (ts.txrx_mode == TRX_MODE_TX) { off = true; off_ms = now_ms + (how == BY_TAIL ? 300u : 0u); }
        }
        Pmr171PttStop_Tick(now_ms);
        gate();
        if (off && (int32_t)(now_ms - off_ms) >= 0) { off = false; go(sw); ts.txrx_mode = TRX_MODE_RX; rx_ms = now_ms; }
        else if (ts.ptt_req) { ts.ptt_req = false; if (ts.txrx_mode == TRX_MODE_RX) keyups++; ts.txrx_mode = TRX_MODE_TX; }
        else if (!off && !send[s] && !held()) ts.txrx_mode = TRX_MODE_RX;
        if (how == BY_TRIP && due && send[s] && !tripped) { tripped = true; go(sw); ts.txrx_mode = TRX_MODE_RX; rx_ms = now_ms; }
        if (gap && (int32_t)(now_ms - (finger_ms - gap / 2u)) >= 0) { go(gap); gap = 0; }
        km_phys = (!by_mic && finger() ? 1ul << KEY_PTT : 0u) | (how == BY_KEY && due ? 1ul << KEY_BAND : 0u);
        Pmr171PttPin_Panel(!by_mic && finger(), (uint16_t)(now_ms - scan_ms));
        scan_ms = now_ms;
        if (held() && keyups == 0 && asks == 0) wrong_held++;
        go(10);
    }
    km_phys = 0;
}
static void begin(int s, bool on, bool mic)
{
    by_mic = mic; mic_down = false;
    finger_ms = lift_ms = now_ms;
    panel = 0;
    fresh(s < 0 ? 0 : s, on, on);
    sender = -1;
    scan_ms = now_ms - 10u;
    stopped = wrong_held = 0;
    for (int i = 0; i < 9; i++) stops[i] = 0;
}
/* let go for 200 ms and pressed again: that one keys, once */
static bool again(int s)
{
    asks = keyups = 0;
    finger_ms = now_ms + 200u; lift_ms = finger_ms + 100u;
    run(s, BY_ITSELF, now_ms, 0, 0, now_ms + 500u);
    return asks == 1 && keyups == 1 && ts.txrx_mode == TRX_MODE_RX;
}
static void ends(void)
{
    static const uint32_t sws[] = { 0, 50, 110, 120, 130, 160, 200, 250, 290, 300, 400 };
    for (int s = 0; s < 9; s++) for (int how = 0; how < ENDS; how++) for (unsigned w = 0; w < sizeof sws / sizeof *sws; w++) {
        if (how == BY_KEY && (s == 4 || s > 5)) continue;   /* no panel key ends those */
        int keyed = 0, first = 999, lost = 0, stuck = 0, wh = 0;
        for (int off = -40; off <= 200 + (int)sws[w] + (how == BY_TAIL ? 300 : 0); off += off < 20 ? 1 : 3) {
            begin(s, true, false);
            const uint32_t te = now_ms + 200u + (uint32_t)(off + 40) % 10u;
            finger_ms = te + (uint32_t)off; lift_ms = finger_ms + 700u;
            run(s, how, te, sws[w], 0, lift_ms);
            const bool blind = (int32_t)(finger_ms - rx_ms) <= 0;
            if (blind && (asks || keyups)) { keyed++; if (off < first) first = off; }
            if (blind) wh += wrong_held;
            if (!blind && off >= 175 && (int32_t)(finger_ms - rx_ms) > 20 && how != BY_TAIL && asks != 1) lost++;
            run(s, BY_ITSELF, now_ms, 0, 0, now_ms + 100u);
            if (!again(s)) stuck++;
        }
        CHECK(keyed == 0, "panel, %s ended %s, %u ms to receive: pressed before it was over, %d presses key the radio, from %d ms", name[s], by[how], (unsigned)sws[w], keyed, first);
        CHECK(wh == 0, "panel, %s ended %s, %u ms: such a press reads as held in %d scans", name[s], by[how], (unsigned)sws[w], wh);
        CHECK(lost == 0, "panel, %s ended %s, %u ms: pressed 175 ms after the end or later, %d don't key", name[s], by[how], (unsigned)sws[w], lost);
        CHECK(stuck == 0, "panel, %s ended %s, %u ms: let go and pressed again, %d don't key", name[s], by[how], (unsigned)sws[w], stuck);
    }
    /* the mic's PTT has its interrupt, so its press is dated. side-lows (known issue 28): while the send's own TX is still up,
     * its closing tone, a CW break or the switch to receive, the press is that send's stop, however long after its last
     * letter; and for 140 ms after the end, as before. From the pass after receive on it talks */
    int early_all = 0;
    for (int s = 0; s < 9; s++) for (int how = 0; how < ENDS; how++) for (unsigned w = 0; w < sizeof sws / sizeof *sws; w++) {
        if (how == BY_KEY && (s == 4 || s > 5)) continue;
        int early = 0, last = 0, lost = 0, stuck = 0, wh = 0;
        for (int off = -40; off <= 240 + (int)sws[w] + (how == BY_TAIL ? 300 : 0); off++) {
            begin(s, true, true);
            const uint32_t te = now_ms + 200u + (uint32_t)(off + 40) % 10u;
            finger_ms = te + (uint32_t)off; lift_ms = finger_ms + 300u;
            run(s, how, te, sws[w], 0, lift_ms + 100u);
            const int after = (int32_t)(finger_ms - rx_ms);
            if ((after <= 0 || off < 140) && (asks || keyups)) { early++; last = off; }
            if (after <= 0) wh += wrong_held;
            if (after > 20 && off >= 170 && (asks != 1 || keyups != 1)) lost++;
            if (!again(s)) stuck++;
        }
        early_all += early;
        CHECK(early == 0 && wh == 0, "mic, %s ended %s, %u ms to receive: %d presses before receive key the radio (up to %d ms after the end), held in %d scans", name[s], by[how], (unsigned)sws[w], early, last, wh);
        CHECK(lost == 0, "mic, %s ended %s, %u ms: pressed in receive, 170 ms after the end or later, %d don't key", name[s], by[how], (unsigned)sws[w], lost);
        CHECK(stuck == 0, "mic, %s ended %s, %u ms: let go and pressed again, %d don't key", name[s], by[how], (unsigned)sws[w], stuck);
    }
    printf("mic, pressed as a send ends: %d presses before receive key the radio\n", early_all);
}
static void long_passes(void)
{
    for (int s = 0; s < 9; s++) for (int m = 0; m < 2; m++) for (uint32_t gap = 0; gap <= 1500; gap += 50) {
        begin(s, true, m != 0);
        const uint32_t te = now_ms + 60000u;
        finger_ms = now_ms + 1000u; lift_ms = finger_ms + 2000u;
        run(s, BY_ITSELF, te, 40, gap, lift_ms);
        CHECK(stopped == 1 && !send[s] && asks == 0 && keyups == 0 && wrong_held == 0, "%s, %s, a %u ms pass as it goes down: stopped %d, asks %d, key-ups %d, held in %d scans", m ? "mic" : "panel", name[s], (unsigned)gap, stopped, asks, keyups, wrong_held);
        CHECK(s < 3 || stops[s] == 1, "%s, %s, a %u ms pass: told to stop once, not %d times", m ? "mic" : "panel", name[s], (unsigned)gap, stops[s]);
        run(s, BY_ITSELF, now_ms, 0, 0, now_ms + 100u);
        CHECK(again(s), "%s, %s, a %u ms pass: let go and pressed again, it keys", m ? "mic" : "panel", name[s], (unsigned)gap);
    }
    /* every pass long, the finger down over many of them: stopped, and never read as held or keyed */
    for (int s = 0; s < 9; s++) for (uint32_t each = 100; each <= 700; each += 100) {
        begin(s, true, false);
        finger_ms = now_ms + 990u; lift_ms = finger_ms + 6000u;
        while ((int32_t)(now_ms - lift_ms) < 0) run(s, BY_ITSELF, now_ms + 60000u, each, 0, now_ms + 1u), go(each);
        CHECK(!send[s] && asks == 0 && keyups == 0 && wrong_held == 0, "panel, %s, every pass %u ms: stopped, keys nothing (asks %d, held in %d scans)", name[s], (unsigned)each, asks, wrong_held);
        run(s, BY_ITSELF, now_ms, 0, 0, now_ms + 100u);
        CHECK(again(s), "panel, %s, every pass %u ms: let go and pressed again, it keys", name[s], (unsigned)each);
    }
    /* pressed at the usual pace, then long passes while it's still down: no scan for so long isn't letting go */
    for (int s = 0; s < 9; s++) for (uint32_t each = 100; each <= 700; each += 100) {
        begin(s, true, false);
        finger_ms = now_ms + 500u; lift_ms = finger_ms + 6000u;
        run(s, BY_ITSELF, now_ms + 60000u, 40, 0, finger_ms + 100u);
        while ((int32_t)(now_ms - lift_ms) < 0) run(s, BY_ITSELF, now_ms + 60000u, 40, 0, now_ms + 1u), go(each);
        CHECK(stopped == 1 && asks == 0 && keyups == 0 && wrong_held == 0, "panel, %s, down through passes of %u ms after its stop: asks %d, held in %d scans", name[s], (unsigned)each, asks, wrong_held);
        run(s, BY_ITSELF, now_ms, 0, 0, now_ms + 100u);
        CHECK(again(s), "panel, %s, passes of %u ms after its stop: let go and pressed again, it keys", name[s], (unsigned)each);
    }
    /* down from before a flash erase's end, not yet a press: still the stop */
    for (int s = 0; s < 9; s++) {
        begin(s, true, false);
        finger_ms = now_ms + 15u; lift_ms = finger_ms + 2000u;
        run(s, BY_ITSELF, now_ms + 60000u, 40, 0, now_ms + 30u);
        go(900); Pmr171PttPin_Drop();
        run(s, BY_ITSELF, now_ms + 60000u, 40, 0, lift_ms);
        CHECK(!send[s] && asks == 0 && wrong_held == 0, "panel, %s, pressed as an erase began: stopped, keys nothing (asks %d)", name[s], asks);
        run(s, BY_ITSELF, now_ms, 0, 0, now_ms + 100u);
        CHECK(again(s), "panel, %s, after the erase: pressed again, it keys", name[s]);
    }
}
/* stock-gaps: CAT 0x0C's sleep: the PTT wakes and keys nothing, the next press keys; VOX's request keys nothing, a
 * program's does, and so does a send a computer, the app or a beacon asks for: they leave it asleep; a paddle wakes and keys
 * nothing until it is let go */
static void paddle(unsigned pin, bool down)
{
    if (down) { stub_gpio[2].IDR &= ~pin; Pmr171PttPin_Exti((uint16_t)pin); }
    else stub_gpio[2].IDR |= pin;
}
static void asleep_sends(void)
{
    for (int s = 0; s <= 9; s++) {                       /* 9: a WSPR run */
        begin(-1, false, false);
        fresh(-1, false, false);
        pmr171_cat_asleep = 1;
        pass(100);
        if (s < 9) send[s] = true; else wspr = true;
        ts.ptt_req = true;
        gate();
        CHECK(ts.ptt_req, "asleep: send %d's request dropped", s);
        ts.ptt_req = false;
        ts.txrx_mode = TRX_MODE_TX;
        for (int k = 0; k < 20; k++) {
            ts.tx_stop_req = false;
            Pmr171PttStop_Tick(now_ms); now_ms += 10; gate();
            CHECK(!ts.tx_stop_req && pmr171_cat_asleep, "asleep: send %d stopped or the radio woken", s);
        }
        if (s < 9) {                                     /* its closing tone, TX not off yet */
            send[s] = false;
            for (int k = 0; k < 5; k++) { Pmr171PttStop_Tick(now_ms); now_ms += 10; gate(); }
            CHECK(!ts.tx_stop_req, "asleep: send %d's end cut", s);
        }
        send[s % 9] = false; wspr = false;
        ts.txrx_mode = TRX_MODE_RX;
        Pmr171PttStop_Tick(now_ms); now_ms += 10;
        ts.ptt_req = true; gate();
        CHECK(!ts.ptt_req && pmr171_cat_asleep, "asleep: after send %d, a request of VOX's", s);
        pmr171_cat_asleep = 0;
    }
}
static void asleep_paddle(void)
{
    static const unsigned pins[2] = { GPIO_PIN_2, 0u };
    const uint8_t mode = ts.dmod_mode;
    ts.dmod_mode = DEMOD_CW;
    fresh(-1, false, false);
    pmr171_cat_asleep = 1;
    pass(100);
    gate();                                              /* the pass's PTT check; the edge between it and the tick */
    paddle(pins[0], true);
    ts.ptt_req = asks != 0;
    Pmr171PttStop_Tick(now_ms);
    CHECK(!pmr171_cat_asleep && asks == 0 && dahs == 0, "asleep: a paddle wakes, asks for no TX, leaves no element (asks %d, elements %d)", asks, dahs);
    ts.ptt_req = true;                                   /* and a request that got through all the same */
    pass(500);
    CHECK(keyups == 0 && ts.txrx_mode == TRX_MODE_RX, "asleep: a paddle held on keys nothing");
    paddle(pins[0], false); pass(20); paddle(pins[0], true); pass(200);
    CHECK(asks == 0 && keyups == 0 && dahs == 0, "asleep: its bounce neither");
    paddle(pins[0], false); pass(100);
    paddle(pins[0], true);
    CHECK(asks == 1 && dahs == 1, "awake: the next press keys (asks %d, elements %d)", asks, dahs);
    paddle(pins[0], false);
    ts.dmod_mode = mode;
    pass(400);
}
static void asleep(void)
{
    begin(-1, false, false);
    fresh(-1, false, false);
    pmr171_cat_asleep = 1;
    pass(100);
    CHECK(pmr171_cat_asleep, "asleep until a key");
    ts.ptt_req = true;
    pass(50);
    CHECK(keyups == 0 && ts.txrx_mode == TRX_MODE_RX && pmr171_cat_asleep, "asleep: VOX keys nothing");
    cat = 1;
    ts.ptt_req = true;
    pass(50);
    CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_TX && pmr171_cat_asleep, "asleep: a program's PTT keys");
    cat = 0;
    pass(400);
    keyups = asks = 0;
    line(true);
    pass(500);
    CHECK(asks == 0 && keyups == 0 && !pmr171_cat_asleep, "asleep: the PTT wakes and keys nothing (asks %d, key-ups %d)", asks, keyups);
    line(false);
    pass(400);
    line(true);
    CHECK(asks == 1, "awake: the next press keys (asks %d)", asks);
    line(false);
    pass(400);
}

static void talk(void)                  /* nothing sent: the key-up keeps its delay, and a press of unknown age keys nothing */
{
    for (uint32_t at = 0; at < 10; at++) {
        begin(-1, false, false);
        finger_ms = now_ms + 500u + at; lift_ms = finger_ms + 400u;
        run(0, BY_ITSELF, now_ms, 0, 0, finger_ms + 20u);
        CHECK(asks == 0, "in receive, %u: not before 20 ms", (unsigned)at);
        run(0, BY_ITSELF, now_ms, 0, 0, finger_ms + 41u);
        CHECK(asks == 1 && keyups == 1 && ts.txrx_mode == TRX_MODE_TX, "in receive, %u: keyed 30 ms after the scan that saw it (asks %d)", (unsigned)at, asks);
        run(0, BY_ITSELF, now_ms, 0, 0, lift_ms);
        CHECK(held() && ts.txrx_mode == TRX_MODE_TX, "and held while it's down");
        run(0, BY_ITSELF, now_ms, 0, 0, now_ms + 60u);
        CHECK(!held() && ts.txrx_mode == TRX_MODE_RX, "let go: receive");
    }
    for (uint32_t gap = 0; gap <= 700; gap += 50) {
        begin(-1, false, false);
        finger_ms = now_ms + 500u; lift_ms = finger_ms + 1000u;
        run(0, BY_ITSELF, now_ms, 0, gap, lift_ms);
        CHECK(asks == (gap < 300u) && !Pmr171PttStop_Taken(), "in receive, a %u ms pass as it goes down: asks %d", (unsigned)gap, asks);
        run(0, BY_ITSELF, now_ms, 0, 0, now_ms + 100u);
        CHECK(again(0), "in receive, a %u ms pass: pressed again, it keys", (unsigned)gap);
    }
    /* TX left up by someone else's PTT once the send is over isn't that send's: the panel's PTT talks */
    static const char *const whose[] = { "the send itself", "the Bluetooth mic", "CAT", "a link", "a paddle" };
    for (int w = 0; w < 5; w++) {
        begin(7, true, false);
        run(7, BY_ITSELF, now_ms + 60000u, 0, 0, now_ms + 100u);
        send[7] = false;
        bt_ptt = w == 1; cat = w == 2; link_ptt = w == 3;
        if (w == 4) stub_gpio[2].IDR &= ~GPIO_PIN_2;
        for (int k = 0; k < 60; k++, now_ms += 10) {
            ts.txrx_mode = TRX_MODE_TX;
            Pmr171PttStop_Tick(now_ms);
            Pmr171PttPin_Panel(k >= 50, 10);
        }
        CHECK((asks == 0) == (w == 0) && Pmr171PttStop_Taken() == (w == 0), "a picture over, TX up by %s: asks %d", whose[w], asks);
        bt_ptt = cat = link_ptt = 0;
        stub_gpio[2].IDR |= GPIO_PIN_2;
        scan_ms = now_ms - 10u;
    }
    /* a screen that scans the keys itself, no tick between: in hand at the last tick, over since */
    begin(7, true, false);
    run(7, BY_ITSELF, now_ms + 60000u, 0, 0, now_ms + 100u);
    send[7] = false; ts.txrx_mode = TRX_MODE_RX;
    now_ms += 180; Pmr171PttPin_Panel(false, 180);
    for (int k = 0; k < 4; k++) { now_ms += 10; Pmr171PttPin_Panel(true, 10); }
    CHECK(asks == 0 && Pmr171PttStop_Taken(), "over since the last tick: the press is its stop (asks %d)", asks);
    begin(-1, false, false);
}

int main(void)
{
    for (int i = 0; i < 9; i++) stub_gpio[i].IDR = 0xFFFFu;
    pmr171_rfpath_model = PTTPIN_PMR171;
    Pmr171PttPin_Init();
    Pmr171PttStop_ProgramOff();
    CHECK(cat_stops == 1, "a program's PTT off ends CAT's CW text (%d)", cat_stops);
    CHECK(wspr_stops == 1, "a program's PTT off, with nothing on the air, stops a waiting beacon (%d)", wspr_stops);
    CHECK(steady_tones() == 0, "steady tones: a send named wrongly, or an armed picture missed (%d)", steady_tones());
    asleep();
    asleep_sends();
    asleep_paddle();
    fresh(-1, false, false);
    line(true);
    CHECK(held() && asks == 1 && presses == 1, "nothing sent: the PTT keys (asks %d, presses %d); model row found", asks, presses);
    for (int s = 0; s < 9; s++) {
        for (int st = 0; st < 3; st++) {            /* on the air, between frames or waiting, its key-up asked */
            fresh(s, true, st == 0);
            if (st == 2) ts.ptt_req = true;
            line(true);
            CHECK(!ts.ptt_req && asks == 0 && presses == 0 && !held(), "%s %d: the press is taken, no request left", name[s], st);
            pass(10);
            CHECK(!send[s] && ts.txrx_mode == TRX_MODE_RX && keyups == 0, "%s %d: stopped at once, in RX", name[s], st);
            line(true); line(true);                 /* the contact bounces */
            pass(3000);
            CHECK(asks == 0 && keyups == 0 && !held() && Pmr171PttStop_Taken(), "%s %d: held 3 s, keys nothing", name[s], st);
            line(false); pass(20); line(true); line(false);    /* and at the release */
            pass(30);
            CHECK(asks == 0 && Pmr171PttStop_Taken(), "%s %d: the release's bounce keys nothing", name[s], st);
            pass(60);
            CHECK(!Pmr171PttStop_Taken(), "%s %d: let go", name[s], st);
            pass(200);
            line(true); pass(10);
            CHECK(asks == 1 && keyups == 1 && held() && ts.txrx_mode == TRX_MODE_TX, "%s %d: pressed again, it keys", name[s], st);
        }
    }
    /* a send started while the PTT is still held after a stop, or asked for by VOX: dropped by the handler's gate */
    fresh(0, true, true);
    line(true); pass(50);
    ts.ptt_req = true; pass(10);
    CHECK(keyups == 0 && ts.txrx_mode == TRX_MODE_RX, "a TX request while the stopping press is held keys nothing");
    /* CAT's and a link's own PTT still key then */
    cat = 1; ts.ptt_req = true; pass(10);
    CHECK(keyups == 1 && ts.txrx_mode == TRX_MODE_TX, "CAT's PTT keys");
    fresh(0, true, true);
    line(true); pass(50);
    link_ptt = 1; ts.ptt_req = true; pass(10);
    CHECK(keyups == 1, "a link's PTT keys");
    /* a press just after a send's last frame was its stop; one later keys */
    fresh(1, true, true); send[1] = false; ts.txrx_mode = TRX_MODE_RX; pass(100); line(true); pass(10);
    CHECK(asks == 0 && keyups == 0, "100 ms after the end: taken");
    fresh(1, true, true); send[1] = false; ts.txrx_mode = TRX_MODE_RX; pass(200); line(true); pass(10);
    CHECK(asks == 1 && keyups == 1, "200 ms after: keys");
    /* a sender that a press can't end (none is known) never costs the operator the stop itself */
    fresh(3, true, true); sender = -1; line(true); pass(500); line(false); pass(500);
    const int s0 = stops[3];
    line(true);
    CHECK(stops[3] == s0 + 1, "each press asks for the stop again");
    send[3] = false;
    /* a long press-and-release inside one main-loop pass (a flash write): stopped, and it keys nothing after */
    fresh(1, true, true); line(true); now_ms += 300; line(false); now_ms += 300; pass(10);
    CHECK(!send[1] && keyups == 0 && ts.txrx_mode == TRX_MODE_RX, "a press the loop never saw held still stops the send");
    /* usb-kbd: a USB keyboard's CW over, between two letters: the mic's press ends it and keys nothing. In RTTY and PSK the
     * PTT handler's own rule ends it (test_pttover) */
    fresh(-1, false, true); kbd = true; ts.dmod_mode = DEMOD_CW; line(true);
    CHECK(asks == 0 && !held() && Pmr171PttStop_Taken(), "CW: the press ends a keyboard's over");
    pass(10); kbd = false; CHECK(ts.txrx_mode == TRX_MODE_RX, "CW: and TX is off");
    fresh(-1, false, true); kbd = true; ts.dmod_mode = DEMOD_USB; line(true);
    CHECK(!Pmr171PttStop_Taken(), "not in another mode"); kbd = false;
    /* CW: the PTT line is the straight key too; the press that stops the text keys no element. A paddle takes over */
    fresh(4, true, true); ts.dmod_mode = DEMOD_CW; line(true);
    CHECK(dahs == 0 && !held(), "CW: no element from the press");
    fresh(4, true, true);
    stub_gpio[2].IDR &= ~GPIO_PIN_2; Pmr171PttPin_Exti(GPIO_PIN_2);
    CHECK(asks == 1 && presses == 1 && dahs == 1, "a paddle in CW takes over as before");
    stub_gpio[2].IDR |= GPIO_PIN_2;
    stub_gpio[2].IDR |= GPIO_PIN_2;
    /* the front panel's PTT key: the same stop */
    ts.dmod_mode = DEMOD_USB; send[4] = false;
    for (int s = 0; s < 9; s++) {
        for (int st = 0; st < 3; st++) {
            fresh(s, true, st == 0);
            if (st == 2) ts.ptt_req = true;
            panel = true;
            if (st == 2) { Pmr171PttPin_Panel(true, 10); now_ms += 10; Pmr171PttPin_Panel(true, 10); now_ms += 10; Pmr171PttPin_Panel(true, 10); }
            else pass(40);
            CHECK(!ts.ptt_req && asks == 0 && presses == 0 && !held() && Pmr171PttStop_Taken(), "panel, %s %d: the press is taken", name[s], st);
            pass(20);
            CHECK(!send[s] && ts.txrx_mode == TRX_MODE_RX, "panel, %s %d: stopped", name[s], st);
            pass(3000);
            CHECK(asks == 0 && keyups == 0 && !held() && Pmr171PttStop_Taken(), "panel, %s %d: held 3 s, keys nothing", name[s], st);
            panel = false; pass(200);
            CHECK(!Pmr171PttStop_Taken(), "panel, %s %d: let go", name[s], st);
            panel = true; pass(40);
            CHECK(asks == 1 && keyups == 1 && held() && ts.txrx_mode == TRX_MODE_TX, "panel, %s %d: pressed again, it keys", name[s], st);
        }
    }
    /* #366: a PTT held since before a flash erase's end keys nothing, its bounce neither, yet its next press still
     * stops a send; the panel's PTT key the same, and the panel key works while the mic's line is an old one */
    for (int s = 0; s < 9; s++) {
        fresh(s, false, false);
        line(true); ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; asks = presses = 0;
        Pmr171PttPin_Drop();
        line(true);
        CHECK(!held() && asks == 0 && presses == 0, "%s: a PTT held through an erase keys nothing", name[s]);
        line(false); pass(400);
        send[s] = true; pass(20); line(true); pass(10);
        CHECK(!send[s] && asks == 0 && !held(), "%s: the next press on it stops the send", name[s]);
    }
    fresh(0, false, false);
    line(true); ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; asks = 0;
    Pmr171PttPin_Drop();
    panel = false; pass(100); panel = true; pass(100);
    CHECK(asks == 1 && held() && ts.txrx_mode == TRX_MODE_TX, "the panel's PTT key keys with the mic's line an old one (asks %d)", asks);
    /* review-next-image L1: the mic's line held since an erase, a send running: the panel's key is its stop, no bounce of the mic's */
    for (int s = 0; s < 9; s++) {
        fresh(s, false, false);
        line(true); ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; asks = 0;
        Pmr171PttPin_Drop();
        panel = false; pass(100);
        send[s] = true; pass(200); panel = true; pass(100);
        CHECK(!send[s] && asks == 0 && !held() && ts.txrx_mode == TRX_MODE_RX, "%s: the panel's PTT key stops it with the mic's line an old one (asks %d)", name[s], asks);
        panel = false; line(false); pass(400);
    }
    fresh(0, false, false);
    panel = false; pass(100); panel = true; pass(100);
    Pmr171PttPin_Drop(); ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX; asks = 0;
    pass(500);
    CHECK(asks == 0 && !held(), "the panel's PTT key held through an erase keys nothing");
    panel = false; pass(300); panel = true; pass(100);
    CHECK(asks == 1 && held(), "let go and pressed again, it keys");
    panel = false; pass(400);
    static const int by_key[] = { 0, 1, 2, 3, 5 };          /* the others no panel key ends: only the PTT's own stop does */
    for (int k = 0; k < 5; k++) for (uint32_t sw = 0; sw < 290; sw += 35) key_ends_send(by_key[k], sw);
    /* both held after a stop: letting one go isn't letting go */
    fresh(1, true, true); panel = true; pass(40); line(true); pass(20); panel = false; pass(500);
    CHECK(asks == 0 && Pmr171PttStop_Taken(), "panel up, mic still down: still the stopping press");
    line(false); pass(200);
    CHECK(!Pmr171PttStop_Taken(), "both up");
    /* the mic's edge in the middle of the panel key's press, for a talk press and for a stop: it waits, then runs
     * whole, and TX stays while either is held */
    fresh(-1, false, false); nested = 0; mic_in_press = true; panel = true; pass(40);
    CHECK(!mic_in_press && nested == 0 && presses == 2 && asks == 2 && keyups == 1, "panel and mic at once: one after the other (nested %d, presses %d, asks %d, key-ups %d)", nested, presses, asks, keyups);
    panel = false; pass(500);
    CHECK(held() && ts.txrx_mode == TRX_MODE_TX, "the panel key let go: the mic still holds TX");
    line(false); pass(20);
    CHECK(!held() && ts.txrx_mode == TRX_MODE_RX, "the mic let go too: RX, no release lost");
    fresh(4, true, true); nested = 0; mic_in_press = true; panel = true; pass(60);
    CHECK(!mic_in_press && nested == 0 && asks == 0 && keyups == 0 && !send[4] && Pmr171PttStop_Taken(), "a stop from both at once: stopped, nothing keyed (nested %d, asks %d)", nested, asks);
    CHECK(basepri == 0, "the interrupts are let in again");
    ends();
    long_passes();
    talk();
    printf("test_pttstop_glue: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
