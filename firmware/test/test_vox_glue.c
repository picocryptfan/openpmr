/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host tests for the fork's VOX glue (pmr171_vox_glue.c, included whole) on
 * the real USB packet code (usbd_audio_if.c, included whole too: a stub of it
 * hid that VOX never saw the PC's audio in receive), built as is and with
 * -DPMR171_RX_ONLY.  The PC is packets() and usb_plug().  The TX request entry
 * is a stub that does what RadioManagement_Request_TxOn does in each build:
 * under -DPMR171_RX_ONLY it refuses and takes no request (radio_management.c,
 * Pmr171TxPolicy_RxOnlyRefuse); otherwise it sets ts.ptt_req, which the main
 * loop's PTT handler (here loop()) turns into TX.  The reset-proof marks are
 * variables that boot() leaves alone; their words are test_fault's.  The app's messages go through the
 * head of on_msg and the function it calls there, cut from pmr171_oproto_glue.c, and the VOX row's
 * text through its line of pmr171_uiapps_glue.c (the Makefile).
 */
#include <stdio.h>
#include <string.h>
#ifndef PMR171_RX_ONLY
static void Pmr171Keyer_LinkStop(void) { }   /* its own tests: test_keyer_glue.c, test_pttend.c */
static void Pmr171WsprTx_Stop(void) { }   /* its own tests: test_pttstop_glue.c, test_pttend.c */
#endif
volatile unsigned char pmr171_own_src;   /* own-source: uhsdr_board.h, RadioManagement_SwitchTxRx sets it */
#include TX_SOURCE_H                /* uhsdr_board.h: TX_SOURCE_NOW */
#include GLUE_SRC
#define Pmr171PttStop_ProgramOff() ((void)0)   /* a carrier's end by the app's PTT off: test_tuneoff */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include USB_SRC
#pragma GCC diagnostic pop
#ifndef PMR171_RX_ONLY
#include "oproto.h"

struct op_port { struct oproto_link link; uint8_t work; };
static struct op_port port, *P = &port, *set_port;
#define MW_PASS_FRAMES 4
static void work_note(uint8_t type) { (void)type; }
static int put_off;
static void link_busy(struct oproto_link *l, uint8_t seq, const struct oproto_msg *m) { (void)l; (void)seq; (void)m; put_off++; }
static void link_key_stop(const struct oproto_msg *m) { (void)m; }   /* link-stops: test_linkkeys_glue.c */
#include OPON_SRC
#include "settings.h"
#endif
static bool cat_on, app_on;
bool CatDriver_CatPttActive(void) { return cat_on; }
int Pmr171Oproto_PttActive(void) { return app_on; }

struct stub_ts ts;
USBD_HandleTypeDef hUsbDeviceFS;
static int fails, requests, refused, offs, notes;
static const char *last_note = "";
static int16_t amp;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int m_keyed, m_vox, m_boot;   /* the marks; what the first was at the last start */
void Pmr171Fault_KeyedMark(int on) { m_keyed = on; }
int Pmr171Fault_KeyedAtReset(void) { return m_boot; }
void Pmr171Fault_KeyedAtResetDone(void) { if (ts.txrx_mode != TRX_MODE_TX) m_keyed = 0; }
void Pmr171Fault_VoxLockMark(int on) { m_vox = on; }
int Pmr171Fault_VoxLockAtReset(void) { return m_vox; }

static uint32_t now;
#define T(ms) ((int)((ms) / 10u))   /* a wait in loop()'s 10 ms ticks */
uint32_t HAL_GetTick(void) { return now; }
/* page-roll: a flash erase held the main loop, and for `settle` ticks more no request is taken */
static uint32_t erases, settle;
uint32_t Pmr171Flash_Erases(void) { return erases; }
bool RadioManagement_TxStale(void) { return settle != 0; }
bool RadioManagement_IsTxDisabled(void) { return RadioManagement_TxStale() || ts.tx_disable != 0; }
static int in_vox, plain;   /* keyup-exp-3: VOX keys through its own entry (the stock's PTT source 2) */
void RadioManagement_Request_TxOn(void)
{
    if (!in_vox) plain++;
    requests++;
#ifdef PMR171_RX_ONLY
    refused++;
#else
    ts.ptt_req = true;
#endif
}
void RadioManagement_Request_TxOnVox(void) { in_vox = 1; RadioManagement_Request_TxOn(); in_vox = 0; }
static void tx(void) { ts.txrx_mode = TRX_MODE_TX; Pmr171Fault_KeyedMark(1); }
static void rx(void) { ts.txrx_mode = TRX_MODE_RX; Pmr171Fault_KeyedMark(0); }
void RadioManagement_Request_TxOff(void) { offs++; ts.ptt_req = false; rx(); }
/* only the PC's quiet is a release; what ends VOX's TX otherwise locks VOX or turned it off */
static int released;
void RadioManagement_Released(uint8_t by)
{
    released++;
    CHECK(by == 1 && pmr171_vox_en && pmr171_vox_threshold && vox_locked(&vox) == VOX_OPEN, "a stop is called a release");
}
bool RadioManagement_TailOn(void) { return false; }
void RadioManagement_TailStop(void) {}   /* test_pttend */
const BandInfo *RadioManagement_GetBand(uint32_t hz) { (void)hz; return NULL; }
bool RadioManagement_IsGenericBand(const BandInfo *b) { (void)b; return true; }

/* n packets of 1 ms from the PC at amp, through the USB class's callback; in TX the audio driver takes them */
static void packets(uint32_t n)
{
    int16_t s[AUDIO_OUT_PACKET / 2];
    for (unsigned i = 0; i < AUDIO_OUT_PACKET / 2; i++) s[i] = (int16_t)(i & 1 ? -amp : amp);
    while (n--) {
        (void)USBD_AUDIO_fops_FS.AudioCmd((uint8_t *)s, sizeof s, AUDIO_CMD_PLAY);
        if (ts.txrx_mode == TRX_MODE_TX) {
            AudioSample_t a[AUDIO_OUT_PACKET / 4];
            UsbdAudio_FillTxBuffer(a, AUDIO_OUT_PACKET / 4);
        }
    }
}
static void usb_plug(void) { hUsbDeviceFS.dev_state = USBD_STATE_CONFIGURED; (void)USBD_AUDIO_fops_FS.Init(48000, 0, 0); }

/* n ticks of 10 ms with pk USB packets each, then the PTT handler and the message line */
static void loop(int n, uint32_t pk)
{
    while (n--) {
        packets(pk);
        now += 10;
        Pmr171Vox_Tick();
        if (ts.ptt_req) { ts.ptt_req = false; tx(); }
        const char *s = Pmr171Vox_Note();
        if (s) { notes++; last_note = s; }
        if (settle) settle--;
    }
}
#ifndef PMR171_RX_ONLY
/* the packets of an erase's second and a half come first: packets(1500) */
static void stop(uint32_t ticks) { now += 1500; erases++; settle = ticks; ts.ptt_req = false; }
/* review-366-2 M1: audio that starts in a stop, or has just asked, is no refusal: VOX keys at its end, never locks */
static void stops(void)
{
    for (uint32_t s = 0; s <= 200; s += s ? 195 : 5) {   /* seen late (over already), 50 ms, the 2 s cap */
        const int r0 = requests;
        amp = 0; loop(100, 10);
        amp = 32000; packets(1500); stop(s);
        loop((int)s, 10);
        CHECK(requests == r0 && !Pmr171Vox_Locked() && !Pmr171Vox_Holding(), "a stop, %u ticks: waits", (unsigned)s);
        loop(8, 10);
        CHECK(requests == r0 + 1 && ts.txrx_mode == TRX_MODE_TX && Pmr171Vox_Holding(), "a stop, %u ticks: then keys", (unsigned)s);
        amp = 0; loop(100, 10);
        CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Locked(), "and releases");
        amp = 32000; packets(1500); stop(s);         /* it ended in the stop too: its old packets key nothing */
        loop((int)s + 100, 0);
        CHECK(requests == r0 + 1 && !Pmr171Vox_Locked(), "audio over before the stop's end: no key (%u)", (unsigned)s);
        for (int k = 0; k < 8 && !ts.ptt_req; k++) { packets(10); now += 10; Pmr171Vox_Tick(); }   /* asked, and dropped by the stop */
        CHECK(requests == r0 + 2 && ts.ptt_req, "asked");
        packets(1500); stop(s);
        loop((int)s + 8, 10);
        CHECK(requests == r0 + 3 && ts.txrx_mode == TRX_MODE_TX && !Pmr171Vox_Locked(), "asked again after it (%u)", (unsigned)s);
        packets(1500); stop(0);                      /* an erase while keyed: held */
        loop(5, 10);
        CHECK(ts.txrx_mode == TRX_MODE_TX && Pmr171Vox_Holding(), "a stop while keyed: held");
        rx(); packets(1500); stop(s);                /* a trip or the TX timer, and an erase before the next tick: no drop (review-next-image L5) */
        loop((int)s + 300, 10);
        CHECK(requests == r0 + 3 && ts.txrx_mode == TRX_MODE_RX && Pmr171Vox_Locked(), "a trip in an erase's tick locks (%u)", (unsigned)s);
        pmr171_vox_en = 0; loop(1, 10); pmr171_vox_en = 1;
        amp = 0; loop(100, 10);
    }
    for (int over = 0; over < 4; over++) {           /* overs that each start in a stop: all four go out */
        const int r0 = requests;
        amp = 32000; packets(1500); stop(5); loop(60, 10);
        CHECK(requests == r0 + 1 && ts.txrx_mode == TRX_MODE_TX, "over %d", over);
        amp = 0; loop(100, 10);
    }
}
#endif

static void off_on(void)
{
    pmr171_vox_en = 0; loop(1, 10); pmr171_vox_en = 1;
}

/* a restart: RAM cleared but for the marks, the saved VOX settings loaded, USB up, the PC as it was */
static void boot(void)
{
    memset(&vox, 0, sizeof vox); last_pkts = last_inits = 0; started = lock_marked = false; told = 0; note = NULL;
    tx_was_off = ran_out = deaf_told = off_cmd = false;
    memset((void *)out_buffer, 0, sizeof out_buffer); out_buffer_head = out_buffer_tail = 0;
    out_pkt_count = out_inits = 0; out_pkt_peak = 0; memset((void *)out_peaks, 0, sizeof out_peaks);
    m_boot = m_keyed;
    ts.ptt_req = false; ts.txrx_mode = TRX_MODE_RX;
    usb_plug();
}

#ifndef PMR171_RX_ONLY
static void usb_unplug(void) { hUsbDeviceFS.dev_state = USBD_STATE_DEFAULT; (void)USBD_AUDIO_fops_FS.DeInit(0); }
static int asked(void) { const int n = requests; requests = 0; return n; }
static bool on_air(void) { return ts.txrx_mode == TRX_MODE_TX && Pmr171Vox_Holding(); }
/* past the start's wait: silence from the PC, then nothing pending */
static void quiet(void) { amp = 0; loop(T(VOX_START_QUIET + VOX_HANG) + 5, 10); (void)asked(); }
static void loud(int n) { amp = 32000; loop(n, 10); }

/* review-353 H1: VOX hears the PC in receive, on the packets themselves */
static void t_usb_level(void)
{
    m_keyed = m_vox = 0; pmr171_vox_en = 1; boot(); quiet();
    loud(20);
    CHECK(asked() == 1 && on_air(), "the PC's audio in receive keys");
    quiet();
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Locked(), "released");

    pmr171_vox_en = 0; boot(); loud(300);
    uint32_t used = 0;
    for (unsigned i = 0; i < USB_AUDIO_OUT_BUF_SIZE; i++) used += out_buffer[i] != 0;
    CHECK(out_pkt_peak == 32000 && UsbdAudio_OutPackets() == 3000, "receive: the peak and the count read");
    CHECK(audio_out_buffer_fill() == 0 && used == 0, "receive: the TX buffer takes nothing (%u, %u)", audio_out_buffer_fill(), (unsigned)used);
    int16_t one[AUDIO_OUT_PACKET / 2] = { 0 };
    static const struct { int16_t s, peak; } pk[] = { { 0, 0 }, { 1, 1 }, { -1, 1 }, { 32767, 32767 }, { -32767, 32767 }, { -32768, 32767 } };
    for (unsigned i = 0; i < sizeof pk / sizeof pk[0]; i++)
        for (unsigned at = 0; at < AUDIO_OUT_PACKET / 2; at += AUDIO_OUT_PACKET / 2 - 1) {
            one[at] = pk[i].s;
            (void)USBD_AUDIO_fops_FS.AudioCmd((uint8_t *)one, sizeof one, AUDIO_CMD_PLAY);
            CHECK(out_pkt_peak == pk[i].peak, "peak of %d at %u: %d", pk[i].s, at, (int)out_pkt_peak);
            one[at] = 0;
        }

    /* a mic over that ends with the PC's audio, at every offset of the end: silence after it never keys */
    pmr171_vox_en = 1;
    for (int over = 1; over < 60; over += 7) {
        boot(); quiet();
        tx(); loud(over); CHECK(!Pmr171Vox_Holding(), "a mic over isn't VOX's");
        rx(); amp = 0; loop(T(VOX_START_QUIET) + 2, 10);
        CHECK(asked() == 0 && !Pmr171Vox_Locked(), "after a mic over of %d ticks, silence: never keys", over);
        tx(); loud(over);
        rx(); loop(T(VOX_START_QUIET) + 2, 0);
        CHECK(asked() == 0, "after a mic over of %d ticks, no stream: never keys", over);
    }
    loud(20);
    CHECK(asked() == 1 && on_air(), "sound after the over keys");
    quiet();
}

/* a reset during any transmission: locked until VOX off, over more resets; a normal start waits for quiet */
static void t_reset(void)
{
    m_keyed = m_vox = 0; boot(); quiet(); loud(20);
    CHECK(asked() == 1 && on_air() && m_keyed == 1, "VOX's own over");
    notes = 0; boot(); loop(1000, 10);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "reset in TX, audio playing: never keys");
    CHECK(notes == 1 && !strcmp(last_note, "VOX locked\nSet VOX off, then on"), "told once: %d (%s)", notes, last_note);
    quiet(); loud(300);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "reset in TX: quiet doesn't open it (the next FT8 over)");
    CHECK(m_keyed == 0 && m_vox == 1, "the lock's own mark stands for it (%d %d)", m_keyed, m_vox);
    boot(); quiet(); loud(300);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "a second reset, in receive, doesn't open it");
    off_on(); loop(10, 10);
    CHECK(asked() == 1 && on_air() && m_vox == 0, "off and on keys");
    quiet();
    boot(); quiet(); loud(20);
    CHECK(asked() == 1 && on_air(), "the start after that: a normal one");
    quiet();

    tx(); amp = 0; loop(50, 10);                 /* the mic, CAT, TUNE: whatever keyed */
    boot(); quiet(); loud(300);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "reset in another source's TX: locked too");
    pmr171_vox_en = 0; loop(1, 10);
    boot(); loop(300, 10); pmr171_vox_en = 1; loop(10, 10);
    CHECK(asked() == 1 && on_air(), "VOX off before the next start: turned on, it keys");
    rx(); loop(5, 10);                           /* a trip */
    CHECK(Pmr171Vox_Locked() && m_vox == 1 && m_keyed == 0, "a trip's lock marked");
    boot(); quiet(); loud(300);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "a trip's lock is kept over a restart");
    pmr171_vox_en = 0; tx(); boot(); loop(10, 10);
    CHECK(!Pmr171Vox_Locked() && m_vox == 0 && m_keyed == 0, "reset in TX with VOX off: no lock");
    pmr171_vox_en = 1; quiet();

    /* a key-up before VOX's first tick is this run's, not the reset's: the mark stays, the lock doesn't come */
    m_keyed = m_vox = 0; boot(); tx(); loop(5, 0);
    CHECK(m_keyed == 1 && vox_locked(&vox) == VOX_LOCK_START, "keyed before the first tick: its mark kept (%d)", m_keyed);
    rx(); quiet();

    notes = 0; m_keyed = m_vox = 0; boot(); loop(1000, 0);
    CHECK(notes == 0 && !Pmr171Vox_Locked(), "a quiet start says nothing");
    notes = 0; boot(); loud(200); amp = 0; loop(100, 10); loud(200);
    CHECK(asked() == 0 && notes == 1 && !strcmp(last_note, "VOX waits for 3 s of quiet\nOr set VOX off, then on"),
          "sound held back at the start: told once, %d (%s)", notes, last_note);
    ts.tx_audio_source = TX_AUDIO_MIC; notes = 0; boot(); loud(200);
    CHECK(notes == 0, "TX audio from the mic: nothing said");
    pmr171_own_src = 1; notes = 0; quiet(); loud(200);   /* own-source: a send of the radio's own on the air */
    CHECK(notes == 0 && asked() == 0 && !pc_sound_sent(), "an own send with TX audio from the mic: VOX heard the computer");
    pmr171_own_src = 0;
    ts.tx_audio_source = TX_AUDIO_DIG; quiet();
}

/* review-353 M1: USB goes away and comes back with the PC playing */
static void t_usb_gone(void)
{
    m_keyed = m_vox = 0; boot(); quiet(); loud(20);
    CHECK(asked() == 1 && on_air(), "keyed");
    const int o = offs;
    notes = 0; usb_unplug(); loop(1, 0);
    CHECK(offs == o + 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Holding(), "USB gone in VOX's TX: released");
    loop(1000, 0); usb_plug(); loud(500);
    CHECK(asked() == 0 && Pmr171Vox_Locked() && notes == 1, "USB back with audio playing: never keys, told once (%d)", notes);
    quiet(); loud(20);
    CHECK(asked() == 1 && on_air(), "3 s of quiet, then audio: keys");
    quiet();
    usb_unplug(); loop(500, 0); usb_plug(); loud(500);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "USB gone in receive: the same");
    quiet();
    usb_unplug(); usb_plug(); loud(500);         /* gone and back while the main loop was held up */
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "USB gone and back between two ticks: the same");
    quiet(); loud(20);
    CHECK(asked() == 1, "keyed again");
    usb_unplug(); rx(); loop(1, 0); usb_plug(); quiet(); loud(300);
    CHECK(asked() == 0 && Pmr171Vox_Locked(), "a trip that takes USB down with it: the trip's lock");
    off_on(); quiet();
}

/* review-353-2, on the whole glue and the packets */
static void t_review2(void)
{
    /* H1: the mic (TX) and TUNE end with the PC still playing */
    for (int tune = 0; tune < 2; tune++) {
        m_keyed = m_vox = 0; boot(); quiet(); notes = 0;
        if (tune) ts.tune = true; else tx();
        loud(300);
        if (tune) ts.tune = false; else rx();
        loud(6000);
        CHECK(asked() == 0 && ts.txrx_mode == TRX_MODE_RX && notes == 1 && !strcmp(last_note, "VOX waits for 3 s of quiet\nOr set VOX off, then on"),
              "%s ended, sound goes on: never keys, told once (%d)", tune ? "TUNE" : "the mic", notes);
        amp = 0; loop(T(VOX_START_QUIET) + 2, 10); loud(20);
        CHECK(asked() == 1 && on_air(), "%s ended, 3 s of quiet, then sound: keys", tune ? "TUNE" : "the mic");
        quiet();
    }
    CHECK(m_vox == 0, "that wait isn't the lock a restart keeps");

    /* M3: one packet opens the stream, or comes in a silent one */
    amp = 32000; packets(1); loop(100, 0);
    CHECK(asked() == 0, "a 1 ms click that opens the stream: never keys");
    amp = 0; loop(100, 10); amp = 32000; packets(1); loop(1, 0); amp = 0; loop(100, 10);
    CHECK(asked() == 0, "a 1 ms click in a silent stream: never keys");

    /* M4: no TX timer in this harness */
    notes = 0; loud(18100);
    CHECK(asked() == 1 && ts.txrx_mode == TRX_MODE_RX && notes == 1 && !strcmp(last_note, "VOX stopped after 3 min\nWaits for 3 s of quiet"),
          "181 s of sound: ended once, told once (%d, %s)", notes, last_note);
    loud(3000);
    CHECK(asked() == 0 && notes == 1, "it goes on: never keys again, said once");
    quiet(); loud(20);
    CHECK(asked() == 1 && on_air(), "quiet, then sound: keys");
    quiet();

    /* L1: the text says TX is off */
    ts.tx_disable = 1; notes = 0; loud(300);
    CHECK(asked() == 0 && notes == 1 && !strcmp(last_note, "TX is off: VOX locked\nSet VOX off, then on"), "TX lock: %d, %s", notes, last_note);
    ts.tx_disable = 0; off_on(); loud(20);
    CHECK(asked() == 1 && on_air(), "TX lock off, VOX off and on: keys");
    notes = 0; rx(); loop(5, 10);
    CHECK(notes == 1 && !strcmp(last_note, "VOX locked\nSet VOX off, then on"), "a trip after it: its own text (%s)", last_note);
    off_on(); quiet();

    /* L2: only where the PC's sound goes out (tx_processor.c) */
    static const struct { uint8_t src, dmod, dig; bool dv; int keys; } md[] = {
        { TX_AUDIO_DIG, DEMOD_USB, 0, false, 1 }, { TX_AUDIO_DIG, DEMOD_LSB, 0, false, 1 }, { TX_AUDIO_DIG, DEMOD_AM, 0, false, 1 },
        { TX_AUDIO_DIG, DEMOD_FM, 0, false, 1 }, { TX_AUDIO_DIG, DEMOD_CW, 0, false, 0 },
        { TX_AUDIO_DIG, DEMOD_DIGI, 0, false, 1 },   /* plain DIGI: FT8 and the like from the PC */
        { TX_AUDIO_DIG, DEMOD_DIGI, DigitalMode_Gone1, true, 0 }, { TX_AUDIO_DIG, DEMOD_DIGI, DigitalMode_RTTY, true, 0 },
        { TX_AUDIO_DIG, DEMOD_DIGI, DigitalMode_BPSK, true, 0 }, { TX_AUDIO_DIG, DEMOD_USB, DigitalMode_BPSK, false, 1 },   /* PSK picked, then USB */
        { TX_AUDIO_DIGIQ, DEMOD_USB, 0, false, 1 }, { TX_AUDIO_DIGIQ, DEMOD_CW, 0, false, 0 },
        { TX_AUDIO_DIGIQ, DEMOD_DIGI, DigitalMode_BPSK, true, 0 }, { TX_AUDIO_DIGIQ, DEMOD_DIGI, DigitalMode_RTTY, true, 1 },
        { TX_AUDIO_MIC, DEMOD_USB, 0, false, 0 }, { TX_AUDIO_LINEIN_L, DEMOD_USB, 0, false, 0 },
        { TX_AUDIO_MIC, DEMOD_DIGI, 0, false, 1 },   /* digi-usb: the computer's sound stands in for the mic, in plain DIGI only */
        { TX_AUDIO_MIC, DEMOD_DIGI, DigitalMode_Gone1, true, 0 }, { TX_AUDIO_MIC, DEMOD_DIGI, DigitalMode_RTTY, true, 0 },
        { TX_AUDIO_LINEIN_L, DEMOD_DIGI, 0, false, 0 }, { TX_AUDIO_LINEIN_R, DEMOD_DIGI, 0, false, 0 } };
    for (unsigned i = 0; i < sizeof md / sizeof md[0]; i++) {
        ts.tx_audio_source = md[i].src; ts.dmod_mode = md[i].dmod; ts.digital_mode = md[i].dig; ts.dvmode = md[i].dv;
        loud(50);
        CHECK(asked() == md[i].keys, "mode case %u: keyed %d", i, !md[i].keys);
        quiet();
    }
    ts.tx_audio_source = TX_AUDIO_DIG; ts.dmod_mode = DEMOD_USB; ts.digital_mode = 0; ts.dvmode = false;
    quiet();
}

/* digi-usb: plain DIGI with the mic picked is on the computer's sound: the USB buffer, VOX's wait for quiet, the note after silence */
static void t_digi(void)
{
    static const struct { uint8_t src, dmod, dig; bool dv, taken; } md[] = {
        { TX_AUDIO_MIC, DEMOD_DIGI, 0, false, true }, { TX_AUDIO_DIG, DEMOD_DIGI, 0, false, true }, { TX_AUDIO_DIGIQ, DEMOD_DIGI, 0, false, true },
        { TX_AUDIO_LINEIN_L, DEMOD_DIGI, 0, false, false }, { TX_AUDIO_LINEIN_R, DEMOD_DIGI, 0, false, false },
        { TX_AUDIO_MIC, DEMOD_DIGI, DigitalMode_Gone1, true, false }, { TX_AUDIO_MIC, DEMOD_DIGI, DigitalMode_RTTY, true, false },
        { TX_AUDIO_MIC, DEMOD_DIGI, DigitalMode_BPSK, true, false }, { TX_AUDIO_MIC, DEMOD_USB, 0, false, false },
        { TX_AUDIO_MIC, DEMOD_FM, 0, false, false }, { TX_AUDIO_MIC, DEMOD_CW, 0, false, false } };
    pmr171_vox_en = 0;
    for (unsigned i = 0; i < sizeof md / sizeof md[0]; i++) {
        ts.tx_audio_source = md[i].src; ts.dmod_mode = md[i].dmod; ts.digital_mode = md[i].dig; ts.dvmode = md[i].dv;
        amp = 32000; rx(); loop(5, 10);
        const uint16_t head = out_buffer_head;
        loop(5, 10);
        CHECK(out_buffer_head == head, "case %u: sound taken in receive", i);
        notes = 0; tx(); loop(3, 10);
        CHECK((out_buffer_head != head) == md[i].taken, "case %u: the computer's sound %staken", i, md[i].taken ? "not " : "");
        loop(50, 10); rx(); loop(5, 0);
        CHECK(notes == 0, "case %u: a note after an over with sound (%s)", i, last_note);
        for (int up = 0; up < 2; up++) {   /* no program playing, then no computer at all */
            if (up) usb_unplug();
            notes = 0; tx(); loop(100, 0);
            CHECK(notes == 0, "case %u: told while keyed", i);
            rx(); loop(5, 0);
            const bool say = md[i].taken && md[i].src != TX_AUDIO_DIGIQ;
            CHECK(notes == say && (!say || !strcmp(last_note, "DIGI sends the PC's sound\nNo sound came over USB")), "case %u: a silent over, %d notes (%s)", i, notes, last_note);
            loop(100, 0);
            CHECK(notes == say, "case %u: told again", i);
            notes = 0; ts.tune = true; tx(); loop(100, 0); ts.tune = false; rx(); loop(5, 0);
            CHECK(notes == 0, "case %u: a note after TUNE", i);
            tx(); loop(5, 0); rx(); loop(5, 0);
            CHECK(notes == 0, "case %u: a note after a tap of PTT", i);
        }
        usb_plug();
        CHECK(ts.tx_audio_source == md[i].src, "the user's source was changed");
    }
    /* VOX on, the mic picked, the computer already playing: DIGI picked keys nothing before 3 s of quiet */
    ts.tx_audio_source = TX_AUDIO_MIC; ts.dmod_mode = DEMOD_USB; ts.digital_mode = 0; ts.dvmode = false;
    pmr171_vox_en = 1; m_keyed = m_vox = 0; boot(); quiet(); notes = 0; loud(200);
    CHECK(asked() == 0 && notes == 0, "the mic in USB: VOX quiet");
    ts.dmod_mode = DEMOD_DIGI; loud(500);
    CHECK(asked() == 0 && Pmr171Vox_Locked() && notes == 1, "into DIGI with the computer playing: never keys, told once (%d)", notes);
    quiet(); loud(20);
    CHECK(asked() == 1 && on_air(), "3 s of quiet, then sound: keys");
    /* a short sound keys it and the stream ends with it: a sound did come */
    m_keyed = m_vox = 0; boot(); quiet(); notes = 0; amp = 32000;
    for (int k = 0; k < 20 && ts.txrx_mode == TRX_MODE_RX; k++) loop(1, 10);
    CHECK(asked() == 1 && on_air(), "a short sound: keys");
    loop(300, 0);
    CHECK(ts.txrx_mode == TRX_MODE_RX && notes == 0, "VOX heard a sound: no word that none came (%d, %s)", notes, last_note);
    /* a program keys by CAT with VOX on, sends no sound and unkeys: that locks VOX, and VOX's own note stays */
    m_keyed = m_vox = 0; boot(); quiet(); notes = 0; tx(); loop(100, 0);
    Pmr171Vox_TxOffCmd(); rx(); now += 10; Pmr171Vox_Tick();
    const char *const say = Pmr171Vox_Note();
    CHECK(Pmr171Vox_Locked() && say && !strcmp(say, "VOX locked\nSet VOX off, then on"), "a silent over by CAT, VOX on: %s", say ? say : "nothing");
    off_on();
    quiet(); ts.dmod_mode = DEMOD_USB; loud(200);
    CHECK(asked() == 0, "out of DIGI: the mic again, no VOX");
    quiet(); ts.tx_audio_source = TX_AUDIO_DIG; quiet();
}

/* review-353-3, on the whole glue and the packets */
static void t_review3(void)
{
    /* H1: CAT's or the app's TX-off, in its own over, before TX came on, and in VOX's over: off, then on */
    for (int c = 0; c < 4; c++) {
        m_keyed = m_vox = 0; boot(); quiet(); notes = 0;
        if (c == 0) { tx(); loud(100); }
        if (c == 1) { ts.ptt_req = true; }
        if (c == 2) { loud(100); CHECK(asked() == 1 && on_air(), "VOX's own over"); }
        if (c == 3) { ts.tune = true; loud(100); ts.tune = false; tx(); }
        Pmr171Vox_TxOffCmd(); RadioManagement_Request_TxOff();
        for (int i = 0; i < 30; i++) { loud(100); amp = 0; loop(50 + 20 * i, 10); }
        CHECK(asked() == 0 && Pmr171Vox_Locked() && m_vox == 1, "TX-off %d, sound with gaps up to 6 s: never keys", c);
        CHECK(notes == 1 && !strcmp(last_note, "VOX locked\nSet VOX off, then on"), "TX-off %d: told once (%d, %s)", c, notes, last_note);
        off_on(); loud(20);
        CHECK(asked() == 1 && on_air(), "TX-off %d: off and on keys", c);
        quiet();
    }
    pmr171_vox_en = 0; loop(1, 10); Pmr171Vox_TxOffCmd(); loop(1, 10); pmr171_vox_en = 1; loud(20);
    CHECK(asked() == 1 && on_air(), "a TX-off with VOX off locks nothing");
    quiet();

    /* M2: the main loop's pass takes 95 ms */
    amp = 32000;
    for (int i = 0; i < 2; i++) { now += 85; loop(1, 95); }
    CHECK(asked() == 1 && on_air(), "two passes of 95 ms of sound: keys");
    amp = 0;
    for (int i = 0; i < 7; i++) { now += 85; loop(1, 95); }
    CHECK(ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Locked(), "665 ms of quiet: released");
    for (int i = 0; i < 20; i++) {               /* one 1 ms click in a long pass */
        amp = 0; packets(40); amp = 32000; packets(1); amp = 0; now += 85; loop(1, 54);
        for (int k = 0; k < 3; k++) { now += 85; loop(1, 95); }
    }
    CHECK(asked() == 0, "clicks in passes of 95 ms: never key");

    /* M3, item 5: CW, RTTY and PSK say why VOX is quiet, once; the change back waits for 3 s of quiet */
    static const struct { uint8_t dmod, dig; bool dv; } md[] = { { DEMOD_CW, 0, false }, { DEMOD_DIGI, DigitalMode_RTTY, true }, { DEMOD_DIGI, DigitalMode_BPSK, true } };
    for (unsigned i = 0; i < sizeof md / sizeof md[0]; i++) {
        quiet(); notes = 0;
        ts.dmod_mode = md[i].dmod; ts.digital_mode = md[i].dig; ts.dvmode = md[i].dv;
        loop(100, 10);
        CHECK(notes == 0, "mode %u with no sound: nothing said", i);
        loud(1000);
        CHECK(asked() == 0 && notes == 1 && !strcmp(last_note, "No VOX in CW, RTTY or PSK\nThe PC's sound isn't sent"), "mode %u: told why, once (%d, %s)", i, notes, last_note);
        notes = 0; ts.dmod_mode = DEMOD_USB; ts.digital_mode = 0; ts.dvmode = false;
        loud(1000);
        CHECK(asked() == 0 && ts.txrx_mode == TRX_MODE_RX && notes == 1 && !strcmp(last_note, "VOX waits for 3 s of quiet\nOr set VOX off, then on"),
              "mode %u, then USB with the sound going on: never keys, told once (%d)", i, notes);
        quiet(); loud(20);
        CHECK(asked() == 1 && on_air(), "mode %u, USB, quiet, then sound: keys", i);
    }
    quiet(); ts.cw_text_entry = true; loud(100);   /* L4: the TX path sends CW then, whatever the mode */
    CHECK(asked() == 0, "a keyer macro being recorded: never keys");
    ts.cw_text_entry = false; quiet();
    pmr171_vox_en = 0; ts.dmod_mode = DEMOD_CW; notes = 0; loud(100);
    CHECK(notes == 0, "VOX off in CW: nothing said");
    ts.dmod_mode = DEMOD_USB; loop(1, 10); pmr171_vox_en = 1; quiet();
}
/* The TX-off as it reaches the glue: CAT's (RadioManagement_Request_TxOffCmd), the app's PTT off, its stop of an FT8 send */
static void tx_off(int from)
{
    struct oproto_msg m;
    memset(&m, 0, sizeof m);
    m.type = from == 1 ? OP_PTT : OP_FT8_SEND;
    if (from == 2) m.u.ft8_send.action = OPROTO_FT8_STOP;
    port.work = 0;
    if (from) on_msg(&port, &port.link, 1, &m);
    else Pmr171Vox_TxOffCmd();
}

/* #328 with #353: a CAT key-up, alone or taken over VOX's own over, ended by the idle rule (its flags dropped, then the
 * TX-off: cat_tx_idle) or by a trip (Pmr171TxProtect_Unkey); the PC plays on, with gaps */
static void t_cat_idle(void)
{
    for (int over = 0; over < 2; over++) for (int trip = 0; trip < 2; trip++) {
        m_keyed = m_vox = 0; boot(); quiet(); notes = 0;
        if (over) { loud(100); CHECK(asked() == 1 && on_air(), "VOX's own over"); }
        cat_on = true; tx(); loud(100);
        CHECK(ts.txrx_mode == TRX_MODE_TX && asked() == 0, "CAT holds it");
        cat_on = false;
        if (trip) { ts.ptt_req = false; rx(); }
        else { Pmr171Vox_TxOffCmd(); RadioManagement_Request_TxOff(); }
        loud(1000);
        CHECK(asked() == 0 && Pmr171Vox_Locked(), "over %d, trip %d: the sound going on never keys", over, trip);
        if (!trip || over) {
            for (int i = 0; i < 30; i++) { loud(100); amp = 0; loop(50 + 20 * i, 10); }
            CHECK(asked() == 0 && Pmr171Vox_Locked() == VOX_LOCK_ENDED, "over %d, trip %d: nor after gaps up to 6 s", over, trip);
        }
        off_on(); quiet(); loud(20);
        CHECK(asked() == 1 && on_air(), "VOX off, then on: keys");
        quiet();
    }
}

/* ms of the clock in passes of the main loop of 10 or 95 ms */
static void run_ms(uint32_t ms, int slow)
{
    for (const uint32_t t0 = now; now - t0 < ms; ) { if (slow) now += 85; loop(1, slow ? 95 : 10); }
}

/* fix-353-5: a TX-off in receive locks only if VOX itself was transmitting in the last 10 s */
static void t_off_in_receive(void)
{
    static const uint32_t after[] = { 0, 200, 1000, 5000, 9000, 11000, 60000 };   /* ms after VOX let go */
    for (int from = 0; from < 3; from++)
        for (int slow = 0; slow < 2; slow++)
            for (int wrap = 0; wrap < 3; wrap++)         /* the ms clock wraps in the over, or in the wait after it */
                for (unsigned i = 0; i < sizeof after / sizeof after[0]; i++) {
                    if (wrap) now = 0u - (wrap == 1 ? 4000u : 4650u + after[i] / 2u);
                    m_keyed = m_vox = 0; boot(); quiet(); notes = 0;
                    loud(100); amp = 0;
                    for (int k = 0; k < 100 && ts.txrx_mode == TRX_MODE_TX; k++) run_ms(10, slow);
                    CHECK(asked() == 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Locked(), "VOX let go in a pause");
                    run_ms(after[i], slow);
                    tx_off(from); loud(100);
                    const bool locks = after[i] <= 9000;
                    CHECK(asked() == !locks && on_air() == !locks && Pmr171Vox_Locked() == (locks ? VOX_LOCK_ENDED : VOX_OPEN) && m_vox == locks,
                          "TX-off %d, %u ms after VOX's over, slow %d, wrap %d: lock %d", from, (unsigned)after[i], slow, wrap, Pmr171Vox_Locked());
                    CHECK(notes == locks && (!locks || !strcmp(last_note, "VOX locked\nSet VOX off, then on")), "told %d (%s)", notes, last_note);
                    if (locks) {
                        amp = 0; loop(1200, 10); loud(300);
                        CHECK(asked() == 0, "it stays locked past the 10 s");
                        off_on(); loud(20);
                        CHECK(asked() == 1 && on_air(), "off and on keys");
                    }
                    quiet();
                }
    for (int from = 0; from < 3; from++) {
        /* a program connects, its sound playing, and sends a TX-off: VOX hasn't keyed since the start */
        m_keyed = m_vox = 0; boot(); notes = 0; loud(100);
        for (int k = 0; k < 5; k++) { tx_off(from); loud(20); }
        CHECK(asked() == 0 && Pmr171Vox_Locked() == VOX_LOCK_START && m_vox == 0, "TX-off %d in the start's wait: it goes on, no other lock (%d)", from, Pmr171Vox_Locked());
        CHECK(notes == 1 && !strcmp(last_note, "VOX waits for 3 s of quiet\nOr set VOX off, then on"), "told of the wait (%d, %s)", notes, last_note);
        amp = 0; loop(T(VOX_START_QUIET) - 30, 10); tx_off(from); loop(40, 10);
        CHECK(!Pmr171Vox_Locked(), "TX-off %d: the 3 s aren't started again", from);
        tx_off(from); loop(1, 10); loud(20);
        CHECK(asked() == 1 && on_air(), "TX-off %d, VOX never keyed: the next sound keys", from);
        quiet();
        /* another source's over isn't VOX's: its program's TX-off after the TX timer ended it */
        m_keyed = m_vox = 0; boot(); quiet(); tx(); loop(100, 10); rx(); loop(20, 10); tx_off(from); loop(5, 10);
        CHECK(Pmr171Vox_Locked() != VOX_LOCK_ENDED && m_vox == 0, "TX-off %d after another source's over: no lock", from);
        quiet();
    }
}

/* review-353-4 L3: the VOX row in Settings, as its line of the settings page writes over the table's text */
static const char *row(unsigned e, bool ed, const char *table)
{
    static char v[48];
    snprintf(v, sizeof v, "%s", table);
#include ROW_SRC
    return v;
}
static void t_row(void)
{
    m_keyed = m_vox = 0; boot(); loop(1, 10);
    CHECK(Pmr171Vox_Locked() == VOX_LOCK_START && !strcmp(row(ST_R_VOX, false, "on"), "on"), "the 3 s wait: on");
    quiet();
    CHECK(!strcmp(row(ST_R_VOX, false, "on"), "on"), "open: on");
    loud(20); Pmr171Vox_TxOffCmd(); RadioManagement_Request_TxOff(); loop(2, 10); (void)asked();
    CHECK(!strcmp(row(ST_R_VOX, false, "on"), "on, locked"), "locked: %s", row(ST_R_VOX, false, "on"));
    CHECK(!strcmp(row(ST_R_VOX, true, "off"), "off"), "in an edit: the value picked");
    CHECK(!strcmp(row(ST_R_VOX_LEVEL, false, "10"), "10"), "another row");
    pmr171_vox_en = 0;
    CHECK(!strcmp(row(ST_R_VOX, false, "off"), "off"), "set off, before VOX's next tick: off");
    loop(1, 10); pmr171_vox_en = 1; amp = 0; loop(1, 10);
    CHECK(!strcmp(row(ST_R_VOX, false, "on"), "on"), "off and on: on");
    quiet();
}

/* review-353-4 M2: the app's PTT off and its stop of a send lock, on the air or in a pause of VOX's own over; what starts one doesn't */
static void t_app_stop(void)
{
    static const uint8_t txt[] = "CQ";
    struct oproto_msg m[16];
    int n = 0, stops;
    memset(m, 0, sizeof m);
    m[n++].type = OP_PTT;
    m[n].type = OP_FT8_SEND; m[n++].u.ft8_send.action = OPROTO_FT8_STOP;
    m[n].type = OP_JS8_SEND; m[n++].u.js8_send.action = OPROTO_JS8_STOP;
    m[n++].type = OP_SSTV_SEND;                  /* action 0 */
    for (uint8_t t = 1; t <= 4; t++) { m[n].type = OP_TEXT_SEND; m[n].u.text.source = t; m[n++].u.text.flags = OPROTO_TS_CLEAR; }   /* CW, RTTY, PSK, Olivia */
    stops = n;
    m[n].type = OP_PTT; m[n++].u.ptt.on = 1;
    m[n].type = OP_FT8_SEND; m[n++].u.ft8_send.action = OPROTO_FT8_CQ;
    m[n].type = OP_JS8_SEND; m[n++].u.js8_send.action = OPROTO_JS8_AUTO;
    m[n].type = OP_SSTV_SEND; m[n++].u.sstv_send.action = 1;
    m[n].type = OP_TEXT_SEND; m[n].u.text.source = 1; m[n].u.text.flags = OPROTO_TS_CLEAR | OPROTO_TS_NOW; m[n].u.text.text = txt; m[n++].u.text.len = 2;
    m[n++].type = OP_STATE_GET;
    m[n++].type = OP_HELLO;
    for (int i = 0; i < n; i++)
        for (int air = 0; air < 3; air++) {      /* nothing sent; the radio's own send; 3.5 s after VOX's over */
            m_keyed = m_vox = 0; boot(); quiet(); port.work = 0;
            if (air == 1) { tx(); amp = 0; loop(50, 10); }
            if (air == 2) { loud(20); quiet(); }
            on_msg(&port, &port.link, 1, &m[i]);
            if (air == 1) { loop(1, 10); rx(); }         /* its unkey, by the send's own code */
            loud(100);                           /* the PC, quiet through the send, plays right after it */
            if (i < stops && air) CHECK(asked() == 0 && Pmr171Vox_Locked() == VOX_LOCK_ENDED, "stop %d, on the air %d: locked", i, air);
            else CHECK(asked() == 1 && on_air(), "message %d, on the air %d: no lock", i, air);
            pmr171_vox_en = 0; rx(); quiet(); pmr171_vox_en = 1;
        }
    boot(); quiet(); loud(20); quiet(); port.work = MW_PASS_FRAMES; put_off = 0;   /* over the pass's cap (sec-fixes-1): anything but a stop is refused and locks nothing; a stop counts at once */
    on_msg(&port, &port.link, 1, &m[n - 2]); loop(1, 10);
    CHECK(put_off == 1 && !Pmr171Vox_Locked(), "a message past the cap: refused, no lock");
    on_msg(&port, &port.link, 1, &m[0]); loop(1, 10);
    CHECK(put_off == 1 && Pmr171Vox_Locked() == VOX_LOCK_ENDED, "a stop past the cap: locked at once");
    off_on(); quiet();
}

/* review-353-4 L1: RTTY with USB IQ; the TX-off comes in the switch to TX, which drops the request itself */
static void t_lost_off(void)
{
    ts.tx_audio_source = TX_AUDIO_DIGIQ; ts.dmod_mode = DEMOD_DIGI; ts.digital_mode = DigitalMode_RTTY; ts.dvmode = true;
    for (int c = 0; c < 3; c++) {                /* nothing after it; CAT keys after it; the app does */
        m_keyed = m_vox = 0; boot(); quiet(); loud(20);
        CHECK(asked() == 1 && on_air(), "RTTY with USB IQ: VOX's over");
        const int o = offs;
        Pmr171Vox_TxOffCmd();
        cat_on = c == 1; app_on = c == 2;
        loud(20);
        CHECK(offs == o + !c && (ts.txrx_mode == TRX_MODE_RX) == !c && Pmr171Vox_Locked() == VOX_LOCK_ENDED, "the TX-off lost, case %d: %d more asked", c, offs - o);
        cat_on = app_on = false; rx(); loud(300);
        CHECK(asked() == 0, "case %d: never keys again", c);
        off_on(); quiet();
    }
    ts.tx_audio_source = TX_AUDIO_DIG; ts.dmod_mode = DEMOD_USB; ts.digital_mode = 0; ts.dvmode = false;
    quiet();
}
#endif

int main(void)
{
    (void)refused;
    boot();
    CHECK(pmr171_vox_threshold == 10, "default threshold %u", pmr171_vox_threshold);
    ts.tx_audio_source = TX_AUDIO_DIG;
    pmr171_vox_en = 1;
    amp = 32000;                                 /* about -0.2 dBFS peak */
    loop(1000, 10);
    CHECK(requests == 0 && ts.txrx_mode != TRX_MODE_TX && Pmr171Vox_Locked(), "start with audio playing: never asks (%d)", requests);
    amp = 0; loop(T(VOX_START_QUIET) + 2, 10);
    CHECK(!Pmr171Vox_Locked(), "start: open after the quiet");
    amp = 32000; loop(300, 10);
#ifdef PMR171_RX_ONLY
    CHECK(requests == 1 && refused == 1, "rx-only: asked once, refused (%d)", requests);
    CHECK(ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req && !Pmr171Vox_Holding(), "rx-only: never keys");
    CHECK(Pmr171Vox_Locked(), "rx-only: locked after the refusal");
    amp = 0; loop(100, 10); amp = 32000; loop(300, 10);
    CHECK(requests == 1 && ts.txrx_mode != TRX_MODE_TX, "rx-only: a gap does not ask again");
    off_on(); loop(300, 10);
    CHECK(requests == 2 && refused == 2 && ts.txrx_mode != TRX_MODE_TX, "rx-only: off and on asks once more, refused");
#else
    CHECK(requests == 1 && ts.txrx_mode == TRX_MODE_TX && Pmr171Vox_Holding(), "keyed (%d)", requests);
    amp = 0; loop(100, 10);
    CHECK(offs == 1 && ts.txrx_mode == TRX_MODE_RX && !Pmr171Vox_Locked(), "released after the hang");
    amp = 2000; loop(100, 10);                   /* -24 dBFS peak reads 6: under 10 */
    CHECK(requests == 1, "under the default threshold: no key");
    amp = 4000; loop(100, 10);                   /* -18 dBFS peak reads 12 */
    CHECK(requests == 2 && ts.txrx_mode == TRX_MODE_TX, "over the default threshold: keyed");
    rx();                                        /* the TX timer ends TX */
    loop(10, 10); amp = 0; loop(1000, 0); amp = 32000; loop(300, 10);
    CHECK(requests == 2 && ts.txrx_mode == TRX_MODE_RX && Pmr171Vox_Locked(), "TOT: locked through a 10 s gap");
    off_on(); loop(10, 10);
    CHECK(requests == 3 && ts.txrx_mode == TRX_MODE_TX, "TOT: off and on keys");
    rx(); amp = 0; loop(100, 10); off_on(); amp = 32000;
    boot(); loop(1000, 10);                      /* a crash in receive, the PC playing */
    CHECK(requests == 3 && ts.txrx_mode == TRX_MODE_RX, "restart with audio playing: never keys (%d)", requests);
    boot(); loop(T(VOX_START_QUIET) + 1, 0); loop(10, 10);
    CHECK(requests == 4 && ts.txrx_mode == TRX_MODE_TX, "restart, quiet, then audio: keys (%d)", requests);
    pmr171_vox_en = 0; boot(); loop(300, 10);
    CHECK(requests == 4 && !Pmr171Vox_Locked(), "restart with VOX off: nothing (%d)", requests);
    pmr171_vox_en = 1; loop(10, 10);
    CHECK(requests == 5 && ts.txrx_mode == TRX_MODE_TX, "VOX turned on while audio plays: keys, as before (%d)", requests);
    amp = 0; loop(100, 10);
    t_usb_level();
    t_digi();
    t_reset();
    t_usb_gone();
    t_review2();
    t_review3();
    t_off_in_receive();
    t_row();
    t_app_stop();
    t_lost_off();
    t_cat_idle();
    stops();
#endif
    ts.tx_disable = 1;                           /* TX lock: the glue asks nothing */
    off_on(); amp = 32000; loop(300, 10);
    CHECK(ts.txrx_mode != TRX_MODE_TX && Pmr171Vox_Locked(), "TX lock: never keys, locked");
    CHECK(plain == 0, "VOX keyed through Request_TxOn %d times, not Request_TxOnVox", plain);
#ifndef PMR171_RX_ONLY
    CHECK(released > 0, "VOX's release is never called one");
#endif
    printf("test_vox_glue%s: %s\n",
#ifdef PMR171_RX_ONLY
           "_rx",
#else
           "",
#endif
           fails ? "FAILED" : "ok");
    return fails != 0;
}
