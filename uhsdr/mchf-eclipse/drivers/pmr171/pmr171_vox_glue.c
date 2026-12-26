/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: VOX on USB audio and the OUT-BAND-EN recall rule.
 * The USB interrupt counts the packets and keeps each one's peak
 * (usbd_audio_if.c); they are read here, from the main loop.  A VOX key-up is asked for through the same entry
 * as CAT TX (RadioManagement_Request_TxOn), so it meets the same TX check in
 * RadioManagement_SwitchTxRx: the hardware bound, the TX protection, TX lock
 * and region lock.  Under -DPMR171_RX_ONLY that entry refuses it.
 */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "cat_driver.h"
#include "usbd_audio_if.h"
#include "uhsdr_flash.h"
#include "vox.h"
#include "bandpull.h"
#include "pmr171_vox_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_fault.h"

uint8_t pmr171_band_pull = BANDPULL_DEFAULT;
uint8_t pmr171_vox_en = VOX_ENABLE_DEFAULT;
uint8_t pmr171_vox_threshold = VOX_THRESHOLD_DEFAULT;

static struct vox vox;
static uint32_t last_pkts, last_inits;
static uint32_t last_erases;
static bool started;
static bool lock_marked;    /* the reset-proof mark holds the lock that only VOX off opens */
static uint8_t told;        /* the lock the screen has been told of */
static const char *note;    /* for the message line, once */
static bool tx_was_off;     /* VOX's last key-up met TX disabled, as TX lock does */
static bool ran_out;        /* the text for VOX_LOCK_RUN has been said */
static bool deaf_told;      /* and the one for a mode that doesn't send the PC's sound */
static volatile bool off_cmd;   /* CAT or the app sent a TX-off, or stopped a send, since the last tick, with TX on or asked for */
static volatile bool off_rx;    /* the same, in receive: a stop only if VOX has just sent (vox.c) */

void Pmr171Vox_TxOffCmd(void)
{
    if (ts.txrx_mode == TRX_MODE_TX || ts.tune || ts.ptt_req)
        off_cmd = true;
    else
        off_rx = true;
}

/* The lock only VOX off opens is kept across a reset: a second one can't open it. */
static void lock_mark(void)
{
    const bool held = vox_locked(&vox) == VOX_LOCK_ENDED;
    if (held != lock_marked) {
        lock_marked = held;
        Pmr171Fault_VoxLockMark(held);
    }
}

/* The first tick. A PC still playing after a crash must not key: after a reset that cut any TX
 * short, or with the lock below still on at the reset, VOX is locked until it is turned off;
 * otherwise until 3 s of quiet. */
static void vox_begin(void)
{
    vox_init(&vox);
    lock_marked = Pmr171Fault_VoxLockAtReset() != 0;
    if (lock_marked || Pmr171Fault_KeyedAtReset())
        vox_off_lock(&vox);
    else
        vox_start_lock(&vox);
    lock_mark();
    Pmr171Fault_KeyedAtResetDone();     /* VOX's own mark stands for it now */
    last_pkts = UsbdAudio_OutPackets();
    last_inits = UsbdAudio_OutInits();
    last_erases = Pmr171Flash_Erases();
    started = true;
}

/* The PC's sound is what goes out (tx_processor.c): not in CW, RTTY or PSK, where a key-up would send
 * the radio's own signal or none. own-source: the user's choice, also while a send of the radio's own is on the air. */
static bool pc_sound_sent(void)
{
    if (ts.tx_audio_source == TX_AUDIO_DIGIQ)
        return ts.dmod_mode != DEMOD_CW && !is_demod_psk();
    if (TX_SOURCE_SET != TX_AUDIO_DIG || ts.cw_text_entry)   /* the latter: a keyer macro being recorded sends CW */
        return false;
#ifdef USE_FREEDV
    if (ts.dvmode && ts.digital_mode == DigitalMode_FreeDV)
        return true;
#endif
    return !ts.dvmode && ts.dmod_mode != DEMOD_CW;   /* plain DIGI has no codec: dvmode is off */
}

/* A lock is told once: the one VOX off opens as it comes, VOX's own 3 min as they end, the wait for quiet when
 * it holds sound back. In CW, RTTY and PSK, sound that would key is told of once, each time the mode is picked. */
static void lock_note(const struct vox_in *in, bool pc_source)
{
    const uint8_t lk = vox_locked(&vox);
    const bool would_key = in->enable && in->threshold && in->usb_up && !in->tx_on && vox_heard(&vox);
    if (in->usb_source || !in->enable || !pc_source)
        deaf_told = false;
    else if (would_key && !deaf_told) {
        deaf_told = true;
        note = "No VOX in CW, RTTY or PSK\nThe PC's sound isn't sent";
    }
    if (lk != VOX_LOCK_RUN)
        ran_out = false;
    if (lk == VOX_OPEN) {
        if (told != VOX_OPEN)
            note = NULL;
        told = VOX_OPEN;
    } else if (lk == VOX_LOCK_RUN) {
        told = lk;
        if (!ran_out)
            note = "VOX stopped after 3 min\nWaits for 3 s of quiet";
        ran_out = true;
    } else if (lk != told && in->enable && in->threshold && in->usb_source && (lk == VOX_LOCK_ENDED || would_key)) {
        told = lk;
        note = lk == VOX_LOCK_ENDED ? (tx_was_off ? "TX is off: VOX locked\nSet VOX off, then on"
                                                  : "VOX locked\nSet VOX off, then on")
                                    : "VOX waits for 3 s of quiet\nOr set VOX off, then on";
    }
}

/* digi-usb: plain DIGI sends the computer's sound, never the microphone. An over there with no packet from the computer
 * (none attached, or no program playing) sent silence: told after it, as the message line waits for receive. Never when
 * VOX keyed it, since it heard a sound, nor over VOX's own note. */
static void digi_note(uint32_t ms, uint32_t packets)
{
    static bool over, by_vox;
    static uint32_t from_ms, from_packets;
    const bool on = ts.txrx_mode == TRX_MODE_TX && !ts.tune && ts.dmod_mode == DEMOD_DIGI && !ts.dvmode
                    && TX_SOURCE_SET == TX_AUDIO_DIG;
    if (on && !over) {
        from_ms = ms;
        from_packets = packets;
        by_vox = vox.keyed != 0;
    } else if (over && !by_vox && note == NULL && ts.txrx_mode != TRX_MODE_TX && packets == from_packets && ms - from_ms >= 300u) {
        note = "DIGI sends the PC's sound\nNo sound came over USB";
    }
    over = on;
}

const char *Pmr171Vox_Note(void)
{
    const char *const n = note;
    note = NULL;
    return n;
}

void Pmr171Vox_Tick(void)
{
    if (!started)
        vox_begin();
    const bool wait = RadioManagement_TxStale();   /* first: it drops the requests from before an erase's end */
    const uint32_t erases = Pmr171Flash_Erases();
    const bool stopped = erases != last_erases;
    last_erases = erases;
    const uint32_t n = UsbdAudio_OutPackets();
    const uint32_t pk = n - last_pkts;
    last_pkts = n;
    const uint32_t heard = pk < VOX_HEAR ? pk : VOX_HEAR;
    int16_t peak[VOX_HEAR];
    uint8_t level[VOX_HEAR];
    UsbdAudio_OutPeaks(n, peak, heard);
    for (uint32_t i = 0; i < heard; i++)
        level[i] = vox_peak_level(&peak[i], 1);
    /* read and cleared in one step: one that comes from an interrupt after it stays for the next tick */
    const bool cmd = __atomic_exchange_n(&off_cmd, false, __ATOMIC_ACQ_REL);
    const bool cmd_rx = __atomic_exchange_n(&off_rx, false, __ATOMIC_ACQ_REL);
    if (cmd || cmd_rx)
        tx_was_off = false;
    const uint32_t inits = UsbdAudio_OutInits();
    const bool usb_kept = inits == last_inits;   /* set up again since the last tick: USB went away in between */
    last_inits = inits;
    const struct vox_in in = {
        .enable = pmr171_vox_en != 0,
        .threshold = pmr171_vox_threshold,
        .usb_source = pc_sound_sent(),
        .usb_up = UsbdAudio_OutUp() && usb_kept,
        .tx_on = ts.txrx_mode == TRX_MODE_TX || ts.tune,
        .ending = RadioManagement_TailOn(),
        .pending = ts.ptt_req,
        .off_cmd = cmd,
        .off_rx = cmd_rx,
        .taken = CatDriver_CatPttActive() || Pmr171Oproto_PttActive(),
        .ms = HAL_GetTick(),
        .stopped = stopped,
        .wait = wait,
    };
    switch (vox_tick(&vox, &in, pk, level)) {
    case VOX_KEY:
        tx_was_off = RadioManagement_IsTxDisabled() != false;
        if (!tx_was_off)                         /* as CAT TX; otherwise vox sees no TX and drops it */
            RadioManagement_Request_TxOnVox();   /* the stock's PTT source 2 (0x0806bf82, keyup-exp-3) */
        break;
    case VOX_UNKEY:
        RadioManagement_Request_TxOff();
        if (in.enable && in.threshold && vox_locked(&vox) == VOX_OPEN)
            RadioManagement_Released(1u);        /* freedv-tail: the PC went quiet: a release, over USB. Its other ends lock VOX or turn it off */
        break;
    default:
        break;
    }
    lock_mark();
    lock_note(&in, TX_SOURCE_SET == TX_AUDIO_DIG || TX_SOURCE_SET == TX_AUDIO_DIGIQ);
    digi_note(in.ms, n);
}

int Pmr171Vox_Holding(void)
{
    return vox.keyed != 0;
}

int Pmr171Vox_Locked(void)
{
    return vox_locked(&vox);
}

uint32_t Pmr171BandPull_Band(uint32_t hz, const BandInfo *b)
{
    if (b == NULL || RadioManagement_IsGenericBand(b))
        return hz;
    return bandpull_apply(hz, b->tune, b->size, pmr171_band_pull != 0);
}

uint32_t Pmr171BandPull_Recall(uint32_t hz)
{
    const BandInfo *in = RadioManagement_GetBand(hz);
    if (pmr171_band_pull == 0 || (in != NULL && !RadioManagement_IsGenericBand(in)))
        return hz;
    return Pmr171BandPull_Band(hz, ts.band);
}
