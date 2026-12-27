/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's APRS glue (pmr171_aprs_glue.c, included whole, with -DAPRS_GLUE_HOST:
 * the radio around it is stubbed here), built as is and with -DPMR171_RX_ONLY. The TX request
 * entry does what RadioManagement_Request_TxOn does in each build: under -DPMR171_RX_ONLY it
 * refuses and takes no request (Pmr171TxPolicy_RxOnlyRefuse); otherwise it sets ts.ptt_req, which
 * the PTT handler (here pass()) turns into TX. The TX audio is demodulated back to the frame.
 */
#include <stdio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include GLUE_SRC

#ifndef PMR171_RX_ONLY
static int ky_on;                             /* the key-up test at the end: the radio's own Request_TxOff */
static void test_key_ups(void);
_Bool ky_taken(void);
#else
#define ky_on 0
#define ky_taken() 0
#endif
struct stub_ts ts;
static uint32_t now_ms = 1000;
static int fails, checks, requests, refused, offs, pushes, other, busy, fix = 1, in_ctl = 1, fm_path = 1, no_audio;
static uint32_t freq = 145390000u;
static uint8_t pushed[OPROTO_PACKET_MAX];
static uint16_t pushed_n;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

volatile uint32_t pmr171_txpr_trip_count, pmr171_txr_count;   /* trip-beacons: the protection's trips and the refusals noted */
volatile uint8_t pmr171_txpr_trip_last, pmr171_txr_last;
static int refuse_next __attribute__((unused));   /* the next key-up refused by the TX check, noted as SwitchTxRx does */
uint32_t HAL_GetTick(void) { return now_ms; }
/* fix-366-3: a flash erase held the main loop for ms: the requests asked before its end are dropped, and for `settle` ms
 * more none is taken (radio_management.c's TxStale and TxWait; test_stopkeys has their own text) */
static uint32_t erases, settle_t0, settle;
bool RadioManagement_TxStale(void) { return now_ms - settle_t0 < settle; }
bool RadioManagement_TxWait(uint32_t *seen) { const int s = erases != *seen; *seen = erases; return RadioManagement_TxStale() || s; }
__attribute__((unused)) static void stop_for(uint32_t ms, uint32_t more)
{
    now_ms += ms; erases++; settle_t0 = now_ms; settle = more;
    if (ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = 0;
}
bool RadioManagement_IsTxDisabled(void) { return RadioManagement_TxStale() || ts.tx_disable != 0; }
void RadioManagement_Request_TxOn(void)
{
    requests++;
#ifdef PMR171_RX_ONLY
    refused++;
#else
    if (refuse_next) { refuse_next = 0; pmr171_txr_last = TXR_TX_LOCK; pmr171_txr_count++; return; }
    ts.ptt_req = true;
#endif
}
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; if (ky_on) ts.tx_stop_req = true; else ts.txrx_mode = TRX_MODE_RX; }
bool env_other(void) { return other != 0; }
static int mic;                                 /* the operator's PTT held after it stopped a send */
_Bool Pmr171PttStop_Taken(void) { return mic != 0 || (ky_on && ky_taken()); }
bool env_busy(void) { return busy != 0; }
bool env_fix(int32_t *lat, int32_t *lon) { *lat = 455000000; *lon = -732500000; return fix != 0; }
void env_call(char *call, size_t cap) { snprintf(call, cap, "N0CALL"); }
static int ctl_port = -1;                       /* a KISS port (0, 1) whose link is in control */
int  env_in_control(int port) { return (port == 2 && in_ctl) || port == ctl_port; }
static uint32_t tot_ms = KISS_HOLD_NO_TOT_MS;
uint32_t env_tot_ms(void) { return tot_ms; }
/* review-tx-timer M2: the radio's own env_tot_ms, cut out of the glue: KISS's cap by the TX timer as stored */
uint8_t pmr171_tot_timer;
#define env_tot_ms radio_tot_ms
#include TOT_SRC
#undef env_tot_ms
static uint32_t tot_at(uint8_t v) { pmr171_tot_timer = v; return radio_tot_ms(); }
void env_push(const uint8_t *f, uint16_t n) { pushes++; memcpy(pushed, f, n); pushed_n = n; }
bool env_fm_path(void) { return fm_path != 0; }
uint32_t env_freq(void) { return freq; }
static int bt_ok = 1, bt_asks, kiss_bt;         /* bt-cat-ask: the owner's allow; a KISS byte from Bluetooth runs */
int Pmr171Bt_Allowed(void) { bt_asks += !bt_ok; return bt_ok; }
int Pmr171Bt_KissHeld(void) { return kiss_bt && !Pmr171Bt_Allowed(); }
static int refusals, refused_port = -1, refused_seq = -1;
void env_refused(int port, uint8_t seq) { refusals++; refused_port = port; refused_seq = seq; }
/* what a reset leaves: the TX mark in RAM and the setting as saved. The save runs as UiDriver_AutoSave's does:
 * asked for, in RX with no request, when the store has room (save_ok) */
static struct kept { uint32_t mark; uint8_t stored; int save_ok, asks, saves, requests, checks; } *K;
static bool save_wait;
uint32_t env_mark(void) { return K->mark; }
void env_mark_set(uint32_t what) { K->mark = what; }
void env_save_ask(void) { K->asks++; save_wait = true; }
bool env_save_waits(void) { return save_wait; }
static void autosave(void)
{
    if (!save_wait || !K->save_ok || ts.txrx_mode != TRX_MODE_RX || ts.ptt_req) return;
    K->stored = pmr171_aprs_int;
    K->saves++;
    save_wait = false;
}
static int seal_refuse;                         /* Crypt on and the seal refused (no key, RNG fault) */
uint16_t Pmr171Crypt_Seal(const uint8_t *f, uint16_t n, uint8_t *out, uint16_t max, uint8_t *err)
{
    if (seal_refuse) { *err = OPE_TX_REFUSED; return 0; }
    if (n > max) { *err = OPE_BAD_VALUE; return 0; }
    memmove(out, f, n);                         /* Crypt off: the frame as it is */
    *err = 0;
    return n;
}

/* the main loop's PTT handler, then the glue's tick; then 10 ms of TX audio, demodulated */
static struct afsk_demod D;
static struct hdlc_rx H;
static uint8_t heard[OPROTO_PACKET_MAX];
static size_t heard_n;
static void got(void *ctx, const uint8_t *f, size_t n) { (void)ctx; memcpy(heard, f, n); heard_n = n; }
#ifndef PMR171_RX_ONLY
static int mic_left;           /* the mic's samples left in a block of the packet's */
#endif
#ifndef PMR171_RX_ONLY
static int ups_sound, ups_none, left_on;   /* the glue's key-ups with the packet told to the path rule (txc_fill), without; TX off and still told */
#endif
static void pass(int ms)
{
    for (int k = 0; k < ms; k += 10) {
        if (ts.ptt_req && !ts.tx_disable) {
#ifndef PMR171_RX_ONLY
            if (Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX) { if (Pmr171Aprs_Sound() == 1) ups_sound++; else ups_none++; }
#endif
            ts.txrx_mode = TRX_MODE_TX; ts.ptt_req = false;
        }
        Pmr171Aprs_Tick();
#ifndef PMR171_RX_ONLY
        static int off_was;                                    /* the tick that ends a send leaves it to the next one */
        const int off = ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req && !Pmr171Aprs_Holding();
        left_on += off && off_was && Pmr171Aprs_Sound() != 0;
        off_was = off;
#endif
        float a[480];
        for (int i = 0; i < 480; i++) a[i] = 7;                /* the mic */
#ifndef PMR171_RX_ONLY
        if (!no_audio && Pmr171Aprs_TxAudio(a, 480))   /* no_audio: a path that skips the FM branch */
            for (int i = 0; i < 480; i++) mic_left += a[i] == 7;   /* the last block's end too */
#endif
        if (ts.txrx_mode == TRX_MODE_TX)
            for (int i = 0; i < 480; i++) {
                const int b = afsk_demod_feed(&D, a[i] / 32768.0f);
                if (b >= 0) hdlc_rx_bit(&H, b, got, NULL);
            }
        autosave();
        now_ms += 10;
    }
}
#ifndef PMR171_RX_ONLY
/* passes until a send is keyed and TX is on, at most max_ms */
static bool until_keyed(int max_ms)
{
    for (int t = 0; t < max_ms; t += 10) {
        if (Pmr171Aprs_Holding() && ts.txrx_mode == TRX_MODE_TX) return true;
        pass(10);
    }
    return false;
}
#endif
#ifndef PMR171_RX_ONLY
/* a KISS program sending back to back for ms: a frame queued whenever there is room; stops at the cap */
static void kiss_run(const uint8_t *f, uint16_t n, int ms)
{
    for (int t = 0; t < ms && last_stop != APRS_S_HOLD; t += 10) {
        if (!kq_n) (void)Pmr171Aprs_SendKiss(0, f, n);
        pass(10);
    }
}
/* passes until no KISS send is keyed or queued, at most 5 s */
static void kiss_idle(void)
{
    for (int t = 0; t < 5000 && (Pmr171Aprs_Holding() || kq_n); t += 10) pass(10);
}
#endif
static void fresh(void)
{
    struct afsk_cfg c;
    afsk_cfg_bell202(&c, 48000.0f);
    afsk_demod_init(&D, &c);
    hdlc_rx_init(&H);
    heard_n = 0;
}

#ifndef PMR171_RX_ONLY
/* A boot: run() in a child process with everything but K fresh, as a reset leaves it; its return is the next reset. */
static void boot(void (*run)(void))
{
    fflush(stdout);
    const pid_t p = fork();
    if (p == 0) {
        fails = checks = 0;
        ts.dmod_mode = DEMOD_FM;
        pmr171_aprs_int = K->stored;
        fresh();
        run();
        K->checks = checks;
        fflush(stdout);
        _exit(fails > 100 ? 100 : fails);
    }
    int s = 0;
    K->requests = 0;
    waitpid(p, &s, 0);
    fails += WIFEXITED(s) ? WEXITSTATUS(s) : 1;
    checks += K->checks;
}
static const char *note(void) { const char *t = Pmr171Aprs_BeaconStop(); return t ? t : "-"; }
/* the boots' runs: each ends where the reset comes */
static void b_on_air(void) { CHECK(until_keyed(31000) && why == W_BEACON, "boot: a beacon on the air"); pass(200); }
static void b_keying(void)
{
    for (int t = 0; t < 31000 && st != A_KEY; t += 10) pass(10);
    CHECK(st == A_KEY && ts.txrx_mode != TRX_MODE_TX, "boot: a beacon asked for TX, TX not on yet");
}
static void b_between(void)
{
    CHECK(until_keyed(31000), "boot: a beacon on the air");
    pass(1500);
    CHECK(last_stop == APRS_S_DONE && ts.txrx_mode == TRX_MODE_RX, "boot: sent and over (stop %d)", last_stop);
}
static void b_link(void)
{
    CHECK(Pmr171Aprs_SendFrame(2, 5, (const uint8_t *)pushed, pushed_n) == 0 && until_keyed(100) && why == W_LINK, "boot: a link's frame on the air");
}
static void b_taken(void)
{
    CHECK(until_keyed(31000), "boot: a beacon on the air");
    other = 1;
    pass(100);
    CHECK(last_stop == APRS_S_OTHER && ts.txrx_mode == TRX_MODE_TX, "boot: the mic took TX over");
}
static void b_tripped(void)
{
    b_on_air();
    pmr171_txpr_trip_last = TXPR_VSWR_HIGH;
    pmr171_txpr_trip_count++;
    ts.txrx_mode = TRX_MODE_RX;
    pass(1000);
    CHECK(pmr171_aprs_int == 0 && K->stored == 1, "boot: tripped, off, its save held up");
}
static void b_off(void)
{
    pass(10);
    CHECK(pmr171_aprs_int == 0 && strcmp(note(), "Restarted in TX") == 0, "cut short by a reset: off, told (%s)", note());
    pass(130000);
    CHECK(requests == 0, "cut short by a reset: no key-up in 130 s (%d)", requests);
}
static void b_off_trip(void)
{
    pass(130000);
    CHECK(pmr171_aprs_int == 0 && requests == 0 && strcmp(note(), txr_text(TXR_VSWR_HIGH)) == 0, "a stop not saved before the reset: off, its own reason (%s)", note());
}
static void b_off_plain(void)
{
    pass(130000);
    CHECK(pmr171_aprs_int == 0 && requests == 0 && Pmr171Aprs_BeaconStop() == NULL, "off as saved, no note (%s)", note());
}
static void b_stays(void)
{
    pass(10);
    CHECK(pmr171_aprs_int == 1 && Pmr171Aprs_BeaconStop() == NULL && K->asks == 0, "nothing of the beacon's cut short: on as saved (%s)", note());
    CHECK(until_keyed(31000) && why == W_BEACON, "and it beacons");
    pass(1500);
}
static void b_on_again(void)
{
    pass(10);
    CHECK(pmr171_aprs_int == 0, "off after the reset");
    pmr171_aprs_int = 1;                          /* the operator, in the menu, before the save could run */
    pass(20);
    CHECK(Pmr171Aprs_BeaconStop() == NULL && K->mark == 0 && pmr171_aprs_int == 1, "on again: the note and the mark go");
    K->save_ok = 1;
    pass(20);
    CHECK(K->stored == 1, "on again: saved on");
}
static void kept(uint8_t stored, uint32_t mark, int save_ok)
{
    K->stored = stored; K->mark = mark; K->save_ok = save_ok; K->asks = K->saves = 0;
}
/* fix-349-3: a reset while a beacon's own transmission runs leaves the beacon off, saved, with the reason */
static void test_boots(void)
{
    kept(1, 0, 1);
    boot(b_on_air);                               /* the stall guard or the watchdog, TX on */
    CHECK(K->stored == 1 && K->mark != 0 && K->saves == 0, "on the air: the mark set, nothing saved");
    const uint32_t cut = K->mark;
    boot(b_off);
    CHECK(K->stored == 0 && K->mark == 0 && K->saves == 1, "saved off once, the mark gone (%d)", K->saves);
    boot(b_off_plain);
    kept(1, 0, 1); boot(b_keying); boot(b_off);   /* during the key-up */
    kept(1, 0, 1); boot(b_between);               /* a normal end, then a reset between beacons */
    CHECK(K->mark == 0, "a normal end: no mark");
    boot(b_stays);
    kept(1, 0, 1); boot(b_link); boot(b_stays);   /* another key-up's reset: the beacon's own only */
    kept(1, 0, 1); boot(b_taken); boot(b_stays);
    static const uint32_t rnd[] = { 0xFFFFFFFFu, 0xDEADBEEFu, 5u, 0x00010004u, 0x0000FF01u, 0x80000001u, 0x100u };
    for (unsigned i = 0; i < sizeof rnd / sizeof rnd[0]; i++) { kept(1, rnd[i], 1); boot(b_stays); }
    /* two resets in a row, the first before the setting could be saved */
    kept(1, 0, 0); boot(b_on_air); boot(b_off);
    CHECK(K->stored == 1 && K->mark == cut, "not saved yet: the mark stands");
    K->save_ok = 1; boot(b_off);
    CHECK(K->stored == 0 && K->mark == 0, "saved at the second start");
    boot(b_off_plain);
    /* the first start's beacon turned on again, and cut short once more */
    kept(1, 0, 0); boot(b_on_air); boot(b_on_again); boot(b_on_air); boot(b_off);
    /* a stop whose save a reset came before */
    kept(1, 0, 0); boot(b_tripped); K->save_ok = 1; boot(b_off_trip);
    CHECK(K->stored == 0 && K->mark == 0, "a stop's save made up for");
    kept(0, cut, 1); boot(b_off_plain);           /* off already */
    CHECK(K->asks == 0 && K->mark == 0, "off already: nothing to save, the mark goes");
}
#endif

int main(void)
{
    CHECK(tot_at(40) == 40000u && tot_at(TXPR_TOT_MAX) == 60000u, "KISS: 40 and 60 s as set");
    CHECK(tot_at(TXPR_TOT_2MIN) == 60000u && tot_at(TXPR_TOT_10MIN) == 60000u, "KISS: a longer TX timer: 60 s (%u ms)", (unsigned)tot_at(TXPR_TOT_10MIN));
    CHECK(tot_at(TXPR_TOT_OFF) == KISS_HOLD_NO_TOT_MS, "KISS: the timer off: its own cap");
    (void)refused;
    K = mmap(NULL, sizeof *K, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (K == MAP_FAILED) return 2;
    K->save_ok = 1;
#ifndef PMR171_RX_ONLY
    pushed_n = (uint16_t)bcn_frame("N0CALL", 9, 1, 0, 455000000, -732500000, pushed, sizeof pushed);
    test_boots();
    pushed_n = 0;
#endif
    ts.dmod_mode = DEMOD_FM;
    uint8_t want[OPROTO_PACKET_MAX];
    const size_t wn = bcn_frame("N0CALL", 9, 1, 0, 455000000, -732500000, want, sizeof want);
    fresh();
    pmr171_aprs_int = 1;
    pass(4000);
    CHECK(requests == 0, "nothing in the first 3 s");
    pass(28000);
#ifdef PMR171_RX_ONLY
    (void)want; (void)wn; (void)no_audio; (void)refusals; (void)refused_port; (void)refused_seq;
    pass(120000);
    CHECK(requests == 0 && pushes == 0 && !Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX,
          "rx-only: no send code, never asks for TX (%d)", requests);
    pmr171_kiss_tnc = 1;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == OPE_TX_REFUSED && Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == OPE_TX_REFUSED,
          "rx-only: every KISS send refused");
    pass(2000);
    CHECK(requests == 0 && !Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX, "rx-only: no TX after KISS frames");
#else
    CHECK(requests == 1, "the first beacon within 30 s (%d)", requests);
    pass(1500);
    CHECK(pushes == 1 && pushed_n == wn && memcmp(pushed, want, wn) == 0 && last_stop == APRS_S_DONE, "sent, pushed");
    CHECK(heard_n == wn && memcmp(heard, want, wn) == 0, "the TX audio decodes to the frame (%zu)", heard_n);
    CHECK(offs == 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Aprs_Holding(), "unkeyed at the end");
    CHECK(ups_sound == 1 && ups_none == 0 && Pmr171Aprs_Sound() == 0, "the path rule knows of the packet at its key-up, not after TX");
    CHECK(mic_left == 0, "%d of the mic's samples go out in the packet's blocks", mic_left);
    pass(20);
    float a[4] = { 7, 7, 7, 7 };
    CHECK(!Pmr171Aprs_TxAudio(a, 4) && a[0] == 7, "the mic back after");

    /* ptt-stops-send: the operator's PTT on the air ends the packet at once; the next beacon comes at its interval */
    {
        const int q0 = requests;
        while (requests == q0) pass(10);
        pass(200);
        CHECK(ts.txrx_mode == TRX_MODE_TX && Pmr171Aprs_Sending(), "a beacon on the air");
        const int o0 = offs, p0 = pushes;
        mic = 1;
        pass(10);
        CHECK(offs == o0 + 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Aprs_Sending() && last_stop == APRS_S_STOP && pushes == p0, "PTT: ended at once, stop %u", last_stop);
        pass(90000);
        CHECK(requests == q0 + 1 && pmr171_aprs_int == 1u, "no beacon while it's held, and the beacon stays on");
        mic = 0;
        pass(61000);
        CHECK(requests > q0 + 1, "the next beacon follows once it's let go");
        pass(3000);
        while (requests == q0 + 2 || Pmr171Aprs_Sending()) pass(10);
    }
    /* refused: TX disabled, so no request; ends, not retried this turn */
    ts.tx_disable = 1;
    const int r0 = requests;
    pass(60000);
    CHECK(requests == r0 && last_stop == APRS_S_REFUSED && !Pmr171Aprs_Holding(), "refused (stop %u)", last_stop);
    pass(30000);
    CHECK(requests == r0 && ts.txrx_mode == TRX_MODE_RX, "refused: not retried");
    ts.tx_disable = 0;
    /* trip-beacons: the refusal turned APRS BEACON off and says why; nothing more until it's turned on again */
    CHECK(pmr171_aprs_int == 0 && Pmr171Aprs_BeaconStop() && strcmp(Pmr171Aprs_BeaconStop(), "TX refused") == 0,
          "refused: the beacon off, told (%s)", Pmr171Aprs_BeaconStop() ? Pmr171Aprs_BeaconStop() : "-");
    pass(61000);
    CHECK(requests == r0, "refused: nothing at the next interval with TX back");
    pmr171_aprs_int = 1;
    pass(10);
    CHECK(Pmr171Aprs_BeaconStop() == NULL, "on again: the note goes");

    /* a trip mid-send */
    CHECK(until_keyed(61000), "keyed again on the next turn");
    ts.txrx_mode = TRX_MODE_RX;
    const int o0 = offs;
    pass(20);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_ENDED && offs == o0, "a trip ends it (stop %u)", last_stop);
    CHECK(pmr171_aprs_int == 0 && Pmr171Aprs_BeaconStop() && strcmp(Pmr171Aprs_BeaconStop(), "TX dropped") == 0,
          "TX dropped under it: the beacon off, told");
    pmr171_aprs_int = 1;                        /* the operator turns it on again */

    /* the mode changed, the beacon turned off, another's key: each ends it at once */
    CHECK(until_keyed(61000), "keyed again");
    ts.dmod_mode = DEMOD_AM; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_MODE && ts.txrx_mode == TRX_MODE_RX, "away from FM ends it");
    ts.dmod_mode = DEMOD_FM;
    CHECK(until_keyed(61000), "keyed again in FM");
    pmr171_aprs_int = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_OFF && ts.txrx_mode == TRX_MODE_RX, "beacon off ends it");
    pmr171_aprs_int = 1;
    const int r2 = requests;
    pass(40000);
    CHECK(requests == r2, "back on: not within the interval of the last key-up");
    pmr171_aprs_int = 2; pass(10); pmr171_aprs_int = 1;
    pass(10000);
    CHECK(requests == r2, "changed again: still not within the interval");
    CHECK(until_keyed(21000), "back on: keyed one interval after the last key-up");
    const int o1 = offs;
    other = 1; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_OTHER, "another's TX ends it");
    CHECK(ts.txrx_mode == TRX_MODE_TX && offs == o1, "another's TX: not unkeyed by us");
    other = 0;
    ts.txrx_mode = TRX_MODE_RX;                   /* the other source lets go */
    pass(1000);

    /* no fix, busy: no key-up */
    const int r1 = requests;
    fix = 0; pass(60000);
    CHECK(requests == r1, "no fix: none");
    fix = 1; busy = 1; pass(60000);
    CHECK(requests == r1, "busy all turn: none");
    busy = 0;

    /* the link: FM only, needs its control; the record at the end; a stop ends it */
    pmr171_aprs_int = 0; pass(10);
    ts.dmod_mode = DEMOD_AM;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_TX_REFUSED, "link: not FM refused");
    ts.dmod_mode = DEMOD_FM;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, 10) == OPE_BAD_VALUE, "link: short refused");
    /* the longest frames (docs/protocol.md, PACKET): 256 bytes of information whatever the path, so 272 with no
     * digipeater and 328 with eight. 316 with no digipeater is 300 of information: refused (#421) */
    for (int k = 0; k < 5; k++) {
        static const struct { uint16_t n; uint8_t digis; bool ok; } big[] = { { 272, 0, true }, { 273, 0, false }, { 316, 0, false }, { 328, 8, true }, { 316, 6, false } };
        static uint8_t f[OPROTO_PACKET_MAX];
        const size_t h = 7u * (2u + big[k].digis);
        memset(f, 0, sizeof f);
        for (size_t i = 0; i < h; i++) f[i] = i % 7u == 6u ? (uint8_t)(0x60u | (i + 1u == h)) : (uint8_t)('A' << 1);
        f[h] = 0x03;
        f[h + 1u] = 0xF0;
        memset(f + h + 2u, 0xFF, big[k].n - h - 2u);     /* the most stuffing */
        heard_n = 0;
        const int e = Pmr171Aprs_SendFrame(2, 5, f, big[k].n);
        CHECK(e == (big[k].ok ? 0 : OPE_BAD_VALUE), "link: %u bytes, %u digipeaters: %d", big[k].n, big[k].digis, e);
        if (e == 0) {
            pass(5000);
            CHECK(last_stop == APRS_S_DONE && heard_n == big[k].n && !memcmp(heard, f, heard_n), "link: %u bytes heard as %zu, stop %u", big[k].n, heard_n, last_stop);
        }
    }
    const int p0 = pushes;
    fresh();
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "link: accepted");
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_BUSY, "link: a second while sending busy");
    pass(1500);
    CHECK(pushes == p0 + 1 && heard_n == wn && last_stop == APRS_S_DONE, "link: sent and pushed");
    pass(20);
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "link: again");
    pass(100);
    in_ctl = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_LINK, "link: control lost ends it");
    in_ctl = 1; pass(20);
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "link: again");
    pass(100);
    Pmr171Aprs_Stop(); pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_STOP && ts.txrx_mode == TRX_MODE_RX, "link: the stop ends it");

    /* the time bound: the bits at 1200 baud, rounded up, and 500 ms */
    CHECK(aprs_send_ms(1200) == 1500u && aprs_send_ms(1) == 501u && aprs_send_ms(0) == 500u, "send time");
    CHECK(aprs_send_ms(sizeof lv * 8u) < 4000u, "the longest frame within 4 s (%u)", aprs_send_ms(sizeof lv * 8u));
    /* the audio never reaches the FM branch (a mute, a path that skips it): ends on the bound, unkeyed */
    pass(20);
    no_audio = 1;
    const int o2 = offs, p1 = pushes;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0 && until_keyed(100), "no audio: keyed");
    const uint32_t k0 = now_ms;
    pass((int)send_ms - 100);
    CHECK(Pmr171Aprs_Holding(), "no audio: held until the bound");
    pass(150);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_TIME && offs == o2 + 1 && ts.txrx_mode == TRX_MODE_RX
          && pushes == p1 && now_ms - k0 <= send_ms + 50u, "no audio: ended by the bound (stop %u)", last_stop);
    /* a beacon of the radio's own that ends that way turns itself off, else it would key again each interval */
    const uint8_t int0 = pmr171_aprs_int;
    pmr171_aprs_int = 1;
    CHECK(until_keyed(130000) && why == W_BEACON, "no audio: a beacon keyed");
    pass(8000);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_TIME && pmr171_aprs_int == 0 && !strcmp(note(), "TX dropped"),
          "no audio: the beacon off, told (stop %u, %s)", last_stop, note());
    {
        const int r9 = requests;
        pass(130000);
        CHECK(requests == r9, "no audio: no more beacons");
    }
    pmr171_aprs_int = 1;                          /* on again: the note and the mark go */
    pass(10);
    CHECK(Pmr171Aprs_BeaconStop() == NULL, "on again: the note goes (%s)", note());
    pmr171_aprs_int = int0;
    pass(10);
    no_audio = 0;
    pass(20);

    /* the TX audio not through the FM branch (USB IQ): refused, and ends a send */
    fm_path = 0;
    const int r3 = requests;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_TX_REFUSED && requests == r3, "DIGIQ: link refused");
    pmr171_aprs_int = 1; pass(130000);
    CHECK(requests == r3, "DIGIQ: no beacon");
    pmr171_aprs_int = 0; pass(10);
    fm_path = 1;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0 && until_keyed(100), "path: keyed");
    fm_path = 0; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_PATH && ts.txrx_mode == TRX_MODE_RX, "DIGIQ mid-send ends it");
    fm_path = 1; pass(20);

    /* no control on the port (a held frame replayed after control went): refused, no request */
    in_ctl = 0;
    const int r4 = requests;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_LISTEN_ONLY && requests == r4 && !Pmr171Aprs_Holding(),
          "link: no control, refused");
    in_ctl = 1;

    /* Crypt on and the seal refused: the send is refused and nothing keys */
    seal_refuse = 1;
    const int rs = requests;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == OPE_TX_REFUSED && requests == rs && !Pmr171Aprs_Holding(),
          "link: seal refused, no request");
    seal_refuse = 0;

    /* a frequency change while keyed ends it */
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0 && until_keyed(100), "freq: keyed");
    pass(100);
    freq += 25000u; pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_FREQ && ts.txrx_mode == TRX_MODE_RX, "a frequency change ends it");
    CHECK(refusals == 0, "no ERROR for a send that keyed");

    /* a link's key-up refused after the accepted reply: ERROR about its seq on its port */
    pass(20);
    ts.tx_disable = 1;
    CHECK(Pmr171Aprs_SendFrame(2, 5, want, (uint16_t)wn) == 0, "refused later: accepted");
    pass(1100);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_REFUSED && refusals == 1 && refused_port == 2 && refused_seq == 5,
          "refused later: ERROR on port 2 about seq 5 (%d)", refusals);
    ts.tx_disable = 0;

    /* KISS: off by default and refused; on, it waits for a clear channel, then the same TX request */
    pmr171_aprs_int = 0;
    pass(20);
    CHECK(pmr171_kiss_tnc == 0 && Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == OPE_TX_REFUSED, "kiss: off by default, refused");
    pmr171_kiss_tnc = 1;
    busy = 1;
    const int r5 = requests;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "kiss: queued");
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == OPE_BUSY, "kiss: one at a time");
    CHECK(Pmr171Aprs_SendKiss(0, want, 10) == OPE_BAD_VALUE, "kiss: not AX.25 refused");
    pass(3000);
    CHECK(requests == r5 && !Pmr171Aprs_Holding(), "kiss: a busy channel holds it");
    busy = 0;
    fresh();
    CHECK(until_keyed(3000) && requests == r5 + 1, "kiss: keyed once the channel is clear");
    pass(1500);
    CHECK(heard_n == wn && memcmp(heard, want, wn) == 0 && last_stop == APRS_S_DONE && !Pmr171Aprs_Holding(),
          "kiss: the frame on the air (stop %u)", last_stop);
    /* KISS's TX delay and tail: held to bounds; a frame with the longest still fits and decodes */
    struct kiss_settings ks = { .txdelay = 255, .persist = 255, .slottime = 0, .txtail = 255, .duplex = 1 };
    Pmr171Aprs_KissAccess(&ks);
    CHECK(acc_pre == APRS_PRE_MAX && acc_tail == APRS_TAIL_MAX && acc.duplex == 0 && acc.slottime == 1,
          "kiss: access bounds (%u %u)", acc_pre, acc_tail);
    /* split-fixes, send-review-2 note 5: KISS's access is its own, and set only with KISS TNC on */
    CHECK(pre_of(W_BEACON) == APRS_PRE && tail_of(W_BEACON) == APRS_TAIL && pre_of(W_LINK) == APRS_PRE
          && tail_of(W_LINK) == APRS_TAIL && pre_of(W_KISS) == APRS_PRE_MAX && tail_of(W_KISS) == APRS_TAIL_MAX,
          "kiss: beacons and link sends keep the default TX delay and tail");
    pmr171_kiss_tnc = 0;
    struct kiss_settings ks0 = { .txdelay = 10, .persist = 63, .slottime = 10, .txtail = 0, .duplex = 0 };
    Pmr171Aprs_KissAccess(&ks0);
    CHECK(acc_pre == APRS_PRE_MAX && acc_tail == APRS_TAIL_MAX && acc.slottime == 1, "kiss: TNC off, commands change nothing");
    pmr171_kiss_tnc = 1;
    pass(20);
    fresh();
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "kiss: p = 1 keys at the first slot");
    pass(2500);
    CHECK(heard_n == wn && memcmp(heard, want, wn) == 0 && last_stop == APRS_S_DONE, "kiss: the longest TX delay decodes");
    /* held past 10 s by a busy channel: dropped; KISS TNC turned off ends a send */
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "kiss: queued while busy");
    pass(10100);
    busy = 0;
    const int r6 = requests;
    pass(1000);
    CHECK(requests == r6 && kiss_drops == 1, "kiss: dropped after 10 s (%u)", (unsigned)kiss_drops);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "kiss: keyed");
    pmr171_kiss_tnc = 0;
    pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_OFF, "kiss: turned off ends it (stop %u)", last_stop);

    /* send-review-2 finding 1: a link on the other port taking control ends a KISS send and drops the
     * queued frame; checked again at the key-up of a queued frame */
    pmr171_kiss_tnc = 1;
    pass(20);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "control: keyed");
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "control: a second frame queued");
    ctl_port = 1;
    const int r7 = requests;
    pass(1000);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_LINK && kq_n == 0 && kiss_ctl_drops == 2 && requests == r7
          && ts.txrx_mode != TRX_MODE_TX, "control: the send ended, the queued frame dropped (%u)", (unsigned)kiss_ctl_drops);
    ctl_port = -1;
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == 0, "control: queued on port 1");
    pass(200);
    ctl_port = 0;
    busy = 0;
    pass(1000);
    CHECK(requests == r7 && kq_n == 0 && kiss_ctl_drops == 3, "control: taken before the key-up, dropped there");
    ctl_port = -1;

    /* bt-cat-ask: a frame or a setting from Bluetooth waits for the owner's allow; USB's never does */
    bt_ok = 0;
    bt_asks = 0;
    const uint16_t pre_was = acc_pre;
    struct kiss_settings kb = { .txdelay = (uint8_t)(acc.txdelay == 20 ? 30 : 20), .persist = 63, .slottime = 10, .txtail = 0, .duplex = 0 };
    const struct kiss_settings acc_was = acc;
    kiss_bt = 1;
    CHECK(Pmr171Aprs_KissAccess(&kb) == 1, "bluetooth: a KISS setting is held");
    CHECK(bt_asks == 1 && acc_pre == pre_was && !memcmp(&acc, &acc_was, sizeof acc), "bluetooth: a KISS setting asks and sets nothing");
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == OPE_LISTEN_ONLY && kq_n == 0 && bt_asks == 2, "bluetooth: a KISS frame asks and queues nothing");
    pmr171_kiss_tnc = 0;
    CHECK(Pmr171Aprs_KissAccess(&kb) == 0, "bluetooth: KISS TNC off, a setting is dropped, not held");
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == OPE_TX_REFUSED && bt_asks == 2, "bluetooth: KISS TNC off, nothing to ask");
    pmr171_kiss_tnc = 1;
    kiss_bt = 0;
    pass(1000);
    CHECK(requests == r7, "bluetooth: nothing keyed");
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && bt_asks == 2, "bluetooth: USB's frame is taken with no question");
    Pmr171Aprs_KissClosed(0);
    const uint32_t cd = kiss_close_drops;
    kiss_close_drops = 0;
    CHECK(cd == 1 && kq_n == 0, "bluetooth: USB's frame gone again");
    bt_ok = 1;
    kiss_bt = 1;
    CHECK(Pmr171Aprs_KissAccess(&kb) == 0 && acc.txdelay == kb.txdelay, "bluetooth: allowed, the setting is taken");
    CHECK(Pmr171Aprs_KissAccess(&acc_was) == 0 && !memcmp(&acc, &acc_was, sizeof acc) && acc_pre == pre_was, "bluetooth: and put back");
    kiss_bt = 0;

    /* finding 2: a port closing (the glue's port_closed: DTR, USB gone, the idle drop, Bluetooth's
     * DISCONNECT) drops its queued frame and ends its send; another port's are left alone */
    busy = 1;
    CHECK(Pmr171Aprs_SendKiss(1, want, (uint16_t)wn) == 0, "close: queued on port 1");
    Pmr171Aprs_KissClosed(0);
    CHECK(kq_n != 0 && kiss_close_drops == 0, "close: port 0 closing leaves port 1's frame");
    Pmr171Aprs_KissClosed(1);
    CHECK(kq_n == 0 && kiss_close_drops == 1, "close: port 1 closing drops it");
    busy = 0;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "close: keyed from port 0");
    Pmr171Aprs_KissClosed(1);
    CHECK(Pmr171Aprs_Holding(), "close: port 1 closing leaves port 0's send");
    Pmr171Aprs_KissClosed(0);
    pass(10);
    CHECK(!Pmr171Aprs_Holding() && last_stop == APRS_S_CLOSED && kiss_close_drops == 2 && ts.txrx_mode != TRX_MODE_TX,
          "close: port 0 closing ends its send at once (stop %u)", last_stop);

    /* finding 3: keyed time adds up while the gaps are under 2 s; at the TOT (30 s with it off) KISS
     * stops for 10 s, its frames dropped; beacons and links are not held by it, nor counted in it */
    pass(KISS_HOLD_GAP_MS);
    kiss_run(want, (uint16_t)wn, 12000);
    kiss_idle();
    const uint32_t h1 = kiss_held;
    CHECK(h1 >= 8000 && last_stop == APRS_S_DONE, "hold: back to back adds up (%u ms)", (unsigned)h1);
    pass(KISS_HOLD_GAP_MS - 300);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "hold: keyed after a short gap");
    kiss_idle();
    CHECK(kiss_held > h1, "hold: a gap under 2 s keeps adding (%u)", (unsigned)kiss_held);
    pass(KISS_HOLD_GAP_MS);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "hold: keyed after a 2 s gap");
    kiss_idle();
    CHECK(kiss_held < 3000, "hold: a 2 s gap starts afresh (%u)", (unsigned)kiss_held);
    pass(KISS_HOLD_GAP_MS);
    const uint32_t c0 = now_ms;
    kiss_run(want, (uint16_t)wn, 45000);
    CHECK(last_stop == APRS_S_HOLD && kiss_rest && !Pmr171Aprs_Holding() && ts.txrx_mode != TRX_MODE_TX
          && now_ms - c0 >= KISS_HOLD_NO_TOT_MS && now_ms - c0 < KISS_HOLD_NO_TOT_MS + 6000u,
          "hold: back to back hits the cap (stop %u, %u ms)", last_stop, (unsigned)(now_ms - c0));
    pass(20);
    CHECK(kq_n == 0, "rest: the frame queued at the cap dropped");
    const int r8 = requests;
    const uint32_t d0 = kiss_rest_drops;
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "rest: a frame taken");
    pass(500);
    CHECK(kq_n == 0 && kiss_rest_drops == d0 + 1 && requests == r8, "rest: dropped and counted, not keyed");
    pmr171_aprs_int = 1;
    pass(10);
    B.next_ms = now_ms;
    CHECK(until_keyed(500) && why == W_BEACON, "rest: a beacon still goes");
    kiss_idle();
    CHECK(last_stop == APRS_S_DONE && kiss_held == 0, "rest: the beacon is not counted (%u)", (unsigned)kiss_held);
    pmr171_aprs_int = 0;
    pass(10);
    CHECK(Pmr171Aprs_SendFrame(2, 6, want, (uint16_t)wn) == 0 && until_keyed(500) && why == W_LINK, "rest: a link's frame still goes");
    kiss_idle();
    CHECK(last_stop == APRS_S_DONE && kiss_held == 0, "rest: the link's frame is not counted");
    while (now_ms - kiss_rest_t0 < KISS_REST_MS) pass(10);
    CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0 && until_keyed(500), "rest: over after 10 s, keyed again");
    kiss_idle();
    tot_ms = 4000;
    pass(KISS_HOLD_GAP_MS);
    kiss_run(want, (uint16_t)wn, 10000);
    CHECK(last_stop == APRS_S_HOLD, "hold: the cap follows the TOT");
    tot_ms = KISS_HOLD_NO_TOT_MS;

    /* trip-beacons: a trip at a beacon (1 min) turns it off: no key-up for two intervals; a refused key-up the
     * same; turned on again, the next goes through the whole chain: asked, keyed, the frame on the air, pushed */
    pmr171_kiss_tnc = 0;
    pmr171_aprs_int = 0;
    pass(20);
    pmr171_aprs_int = 1;
    CHECK(until_keyed(61000) && why == W_BEACON, "trip: a beacon keyed");
    pmr171_txpr_trip_last = TXPR_VSWR_HIGH;
    pmr171_txpr_trip_count++;
    ts.txrx_mode = TRX_MODE_RX;                   /* the protection takes TX down */
    pass(20);
    const char *ws = txr_text(txr_from_txpr(TXPR_VSWR_HIGH));
    CHECK(!Pmr171Aprs_Holding() && pmr171_aprs_int == 0 && ws[0] && Pmr171Aprs_BeaconStop()
          && strcmp(Pmr171Aprs_BeaconStop(), ws) == 0, "trip: the beacon off, told why (%s)", Pmr171Aprs_BeaconStop() ? Pmr171Aprs_BeaconStop() : "-");
    const int rtb = requests;
    pass(130000);
    CHECK(requests == rtb && ts.txrx_mode == TRX_MODE_RX, "trip: no key-up asked in 130 s (%d)", requests - rtb);
    pmr171_aprs_int = 1;
    refuse_next = 1;
    for (int t = 0; t < 31000 && requests == rtb; t += 10) pass(10);
    pass(20);
    CHECK(requests == rtb + 1 && last_stop == APRS_S_REFUSED && pmr171_aprs_int == 0 && Pmr171Aprs_BeaconStop()
          && strcmp(Pmr171Aprs_BeaconStop(), txr_text(TXR_TX_LOCK)) == 0, "refused key-up: the beacon off, told why");
    pass(130000);
    CHECK(requests == rtb + 1 && ts.txrx_mode == TRX_MODE_RX, "refused: no key-up asked in 130 s (%d)", requests - rtb - 1);
    pmr171_aprs_int = 1;
    fresh();
    const int rtb2 = requests, ptb = pushes;
    CHECK(until_keyed(31000) && why == W_BEACON && requests == rtb2 + 1 && Pmr171Aprs_BeaconStop() == NULL, "on again: keyed");
    pass(1500);
    CHECK(pushes == ptb + 1 && heard_n == wn && memcmp(heard, want, wn) == 0 && last_stop == APRS_S_DONE
          && ts.txrx_mode == TRX_MODE_RX, "on again: the frame on the air and pushed");
    CHECK(until_keyed(61000) && requests == rtb2 + 2, "on again: the next at its interval");
    pass(1500);

    /* q118-own-trip: only the beacon's own key-up stops it. A trip or a refusal of another source's key-up
     * between beacons (the mic, TUNE, CAT, the link, another app) and CAT's idle unkey (noted as a refusal)
     * leave it on, and the next beacon keys at its interval; a refusal noted on another key-up while a
     * beacon is on the air leaves it on too. */
    const int rtb3 = requests;
    pmr171_txpr_trip_last = TXPR_VSWR_HIGH;
    pmr171_txpr_trip_count++;                     /* the mic keyed into a fault and tripped, between beacons */
    pass(20);
    CHECK(pmr171_aprs_int == 1 && Pmr171Aprs_BeaconStop() == NULL, "a trip on another key-up: the beacon stays on (%s)",
          Pmr171Aprs_BeaconStop() ? Pmr171Aprs_BeaconStop() : "-");
    pmr171_txpr_trip_count++;                     /* TUNE tripped */
    pass(20);
    pmr171_txr_last = TXR_TX_LOCK;
    pmr171_txr_count++;                           /* a CAT key-up refused */
    pass(20);
    pmr171_txr_count++;                           /* a link's key-up refused */
    pass(20);
    pmr171_txr_count++;                           /* CAT's idle unkey, noted as a refusal */
    pass(20);
    CHECK(pmr171_aprs_int == 1 && Pmr171Aprs_BeaconStop() == NULL, "refusals and CAT's idle unkey on other key-ups: the beacon stays on");
    fresh();
    CHECK(until_keyed(61000) && why == W_BEACON && requests == rtb3 + 1, "the next beacon keys at its interval (%d)", requests - rtb3);
    pmr171_txr_count++;                           /* another source's key-up refused while the beacon is on the air */
    pass(1500);
    CHECK(last_stop == APRS_S_DONE && pmr171_aprs_int == 1 && Pmr171Aprs_BeaconStop() == NULL,
          "a refusal on another key-up during a beacon: sent, the beacon stays on (stop %d)", last_stop);
    CHECK(until_keyed(61000) && requests == rtb3 + 2, "and the next keys too");
    pass(1500);

    /* fix-349-3, the review's A1: tripped and unkeyed before the glue saw TX on */
    const char *const swr = txr_text(TXR_VSWR_HIGH);
    for (int t = 0; t < 61000 && st != A_KEY; t += 10) pass(10);
    CHECK(st == A_KEY && why == W_BEACON, "A1: a beacon asked for TX");
    ts.ptt_req = false;
    pmr171_txpr_trip_count++;
    pass(20);
    CHECK(pmr171_aprs_int == 0 && strcmp(note(), swr) == 0 && K->stored == 0, "A1: a trip before TX was seen: off, told, saved (%s)", note());
    /* A2: tripped, then another source takes TX in the same pass */
    pmr171_aprs_int = 1;
    CHECK(until_keyed(61000) && why == W_BEACON, "A2: a beacon keyed");
    pmr171_txpr_trip_count++;
    ts.txrx_mode = TRX_MODE_RX;
    other = 1;
    pass(20);
    CHECK(last_stop == APRS_S_OTHER && pmr171_aprs_int == 0 && strcmp(note(), swr) == 0, "A2: a trip before the takeover is the beacon's (%s)", note());
    other = 0;
    /* A4: another source takes TX, then trips */
    pmr171_aprs_int = 1;
    CHECK(until_keyed(61000) && why == W_BEACON, "A4: a beacon keyed");
    other = 1;
    pass(20);
    pmr171_txpr_trip_count++;
    ts.txrx_mode = TRX_MODE_RX;
    other = 0;
    const int ra4 = requests;
    pass(20);
    CHECK(pmr171_aprs_int == 1 && Pmr171Aprs_BeaconStop() == NULL, "A4: a trip after the takeover isn't (%s)", note());
    CHECK(until_keyed(61000) && requests == ra4 + 1, "A4: and the next keys");
    /* A9: another key-up refused while it is on the air, then TX drops: not that refusal's reason */
    pass(100);
    pmr171_txr_last = TXR_TX_LOCK;
    pmr171_txr_count++;
    pass(100);
    ts.txrx_mode = TRX_MODE_RX;
    pass(20);
    CHECK(pmr171_aprs_int == 0 && strcmp(note(), "TX dropped") == 0, "A9: the drop's own reason (%s)", note());
    pmr171_aprs_int = 1;
    CHECK(until_keyed(61000), "a beacon keyed");
    pass(100);
    pmr171_txr_last = TXR_PATH_MISMATCH;          /* its own TX taken down, noted with it */
    pmr171_txr_count++;
    ts.txrx_mode = TRX_MODE_RX;
    pass(20);
    CHECK(pmr171_aprs_int == 0 && strcmp(note(), txr_text(TXR_PATH_MISMATCH)) == 0, "a drop noted as it happens: its reason (%s)", note());
    /* TX disabled: the beacon never asks, so a refusal noted in that pass is another's */
    pmr171_aprs_int = 1;
    ts.tx_disable = 1;
    for (int t = 0; t < 61000 && st != A_KEY; t += 10) pass(10);
    CHECK(st == A_KEY && K->mark == 0, "TX disabled: no request, no mark");
    pmr171_txr_count++;
    pass(20);
    ts.tx_disable = 0;
    CHECK(pmr171_aprs_int == 0 && strcmp(note(), "TX refused") == 0, "TX disabled: refused, not another's reason (%s)", note());
    /* A6: Crypt on and the beacon not sealed: refused as any, off and told */
    pmr171_aprs_int = 1;
    seal_refuse = 1;
    const int ra6 = requests;
    pass(65000);
    CHECK(requests == ra6 && pmr171_aprs_int == 0 && strcmp(note(), "Crypt couldn't seal it") == 0 && K->stored == 0,
          "A6: not sealed: off, told, saved (%s)", note());
    seal_refuse = 0;
    pmr171_aprs_int = 1;
    CHECK(until_keyed(61000) && Pmr171Aprs_BeaconStop() == NULL, "on again: keyed");
    pass(1500);
    CHECK(last_stop == APRS_S_DONE && K->mark == 0, "sent, no mark left");
#endif
#ifndef PMR171_RX_ONLY
    test_key_ups();
    /* fix-366-3: a beacon or a KISS frame due as a flash erase holds the main loop waits for its end and goes out;
     * a link's frame taken before it too, one asked in it is refused to the app at once, never sent later */
    kiss_idle();
    pass(KISS_REST_MS + 1000);
    for (int w = 0; w < 3; w++) for (int asked = w == 2; asked < 2; asked++) for (int more = 0; more <= 2000; more = more == 0 ? 5 : more == 5 ? 50 : more == 50 ? 2000 : 9999) {
        const int q0 = requests, e0 = refusals;
        pmr171_aprs_int = w == 0;
        pass(10);
        if (w == 0) B.next_ms = now_ms;
        if (w == 1) CHECK(Pmr171Aprs_SendKiss(0, want, (uint16_t)wn) == 0, "a stop: a KISS frame taken");
        if (w == 2) CHECK(Pmr171Aprs_SendFrame(2, 7, want, (uint16_t)wn) == 0, "a stop: a link's frame taken");
        for (int k = 0; asked && requests == q0 && k < 3000; k++) pass(10);
        CHECK(requests == q0 + asked && ts.txrx_mode == TRX_MODE_RX, "a stop %d %d %d: asked %d", w, asked, more, requests - q0);
        stop_for(1200, (uint32_t)more);
        pass(more);
        CHECK(requests == q0 + asked && (!asked || Pmr171Aprs_Holding()), "a stop %d %d %d: waits, stop %d", w, asked, more, last_stop);
        last_stop = 99;
        CHECK(until_keyed(8000), "a stop %d %d %d: goes out, stop %d", w, asked, more, last_stop);
        kiss_idle();
        CHECK(requests == q0 + asked + 1 && last_stop == APRS_S_DONE && refusals == e0, "a stop %d %d %d: whole, stop %d", w, asked, more, last_stop);
    }
    pmr171_aprs_int = 0;
    pass(10);
    stop_for(1200, 50);
    CHECK(Pmr171Aprs_SendFrame(2, 8, want, (uint16_t)wn) == OPE_TX_REFUSED && !Pmr171Aprs_Holding(), "a link's frame queued in the stop: refused");
    pass(100);
    stop_for(1200, 50);
    ts.tx_disable = 1;
    pass(100);
    CHECK(Pmr171Aprs_SendFrame(2, 9, want, (uint16_t)wn) == 0, "TX disabled: taken");
    pass(50);
    CHECK(last_stop == APRS_S_REFUSED && !Pmr171Aprs_Holding(), "a refusal after a stop is still one");
    ts.tx_disable = 0;
#endif
#ifndef PMR171_RX_ONLY
    CHECK(ups_sound > 1 && ups_none == 0 && left_on == 0, "every key-up of a packet known to the path rule: %d, not known %d, left on after TX %d", ups_sound, ups_none, left_on);
#endif
    printf("test_aprs_glue: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}

#ifndef PMR171_RX_ONLY
/* fix-363-2: the PTT pressed at every moment of the send's own key-up (pttkey.h) */
#define KY_APRS
#include "pttkey.h"
static void aprs_pass(void)
{
    static uint32_t t;
    float a[480];
    Pmr171Aprs_Tick();
    if (now_ms - t >= 10u) { t = now_ms; Pmr171Aprs_TxAudio(a, 480); }
}
static bool st_kiss(void)
{
    static uint8_t f[OPROTO_PACKET_MAX];
    const size_t n = bcn_frame("N0CALL", 9, 1, 0, 455000000, -732500000, f, sizeof f);
    pmr171_aprs_int = 0;
    pmr171_kiss_tnc = 1;
    kiss_rest = false;                       /* the cap the last test ran into */
    kiss_held = 0;
    ts.dmod_mode = DEMOD_FM;
    ts.tx_disable = 0;
    return Pmr171Aprs_SendKiss(0, f, (uint16_t)n) == 0;
}
static void test_key_ups(void) { ky_steps("APRS, a KISS packet", st_kiss, aprs_pass); }
#endif
