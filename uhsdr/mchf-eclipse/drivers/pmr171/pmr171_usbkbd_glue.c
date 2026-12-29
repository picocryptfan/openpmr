/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the USB keyboard on the USB-A port, with the stock's keys (firmware/keys/usbkbd.c), in place of
 * UHSDR's (F1 keyed TX there, F2 ended it). The front keys, ENTER, the arrows and A-CALL go into the key scan
 * (pmr171_keys_glue.c) and from there the panel's own way. TX: TAB only, in RTTY, PSK and CW with a keyer.
 */
#include "uhsdr_board.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "cw_gen.h"
#include "uhsdr_digi_buffer.h"
#include "usb_host.h"
#include "usbh_core.h"
#include "usbh_hid_keybd.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_pttpin_glue.h"
#include "uikeys.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_uiapps_glue.h"
#include "pmr171_fwupdate_glue.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_acall_glue.h"
#include "pmr171_usbkbd_glue.h"

#ifdef PMR171_BOARD
extern USBH_HandleTypeDef hUsbHostHS;

static ukb_t ukb;
uint32_t Pmr171UsbKbd_Held(void) { return ukb.held; }
int Pmr171UsbKbd_Take(ukb_act_t *a) { return ukb_take(&ukb, a); }
static uint32_t cut;
uint32_t Pmr171UsbKbd_Cut(void)
{
    const uint32_t c = cut;
    cut = 0;
    return c;
}

#ifdef USE_USBKEYBOARD
static bool text_open(void)      /* an input screen that takes text is up: the letters are its */
{
#ifdef PMR171_CAT
    return Pmr171UiKeys_TextOpen();
#else
    return false;
#endif
}

static bool question(void)       /* one covers the screen: only a PTT or a paddle keys TX, and nothing typed is kept */
{
#ifdef PMR171_CAT
    return Pmr171UiApps_Question();
#else
    return false;
#endif
}

/* Whose sender reads the queue: a band's or a channel's recall sets the mode and leaves the last mode's (the mode keys and A/B
 * set it). Then TAB would send nothing, and letters put in for CW's in RTTY would key TX by themselves once CW is back. In
 * receive it is set here, the queue emptied first */
static bool sender_reads(void)
{
    const digi_buff_consumer_t want = is_demod_rtty() ? RTTY : is_demod_psk() ? BPSK : CW;
    if (DigiModes_TxBufferGetCurrentConsumer() != (uint32_t)want && ts.txrx_mode != TRX_MODE_TX && !ts.ptt_req)
    {
        DigiModes_TxBufferReset();
        (void)DigiModes_Set_BufferConsumer(want);
    }
    return DigiModes_TxBufferGetCurrentConsumer() == (uint32_t)want;
}
#define NOT_READ "Pick the mode again to send text"

static uint8_t typed_in;         /* the mode of RTTY or PSK letters typed here that wait in the send queue; 0: none do */
static uint8_t typed_mode(void) { return is_demod_rtty() ? 1u : is_demod_psk() ? 2u : 0u; }

/* those letters outlive neither the keyboard nor the mode */
static void typed_keep(bool in)
{
    if (typed_in == 0)
    {
        return;
    }
    if (DigiModes_TxBufferHasData() == 0)
    {
        typed_in = 0;
        return;
    }
    if ((in && typed_mode() == typed_in) || ts.txrx_mode == TRX_MODE_TX || ts.ptt_req)
    {
        return;                  /* on the air the over's end drops them */
    }
#if defined(PMR171_CAT) && !defined(PMR171_RX_ONLY)
    if (Pmr171CwText_InQueue())  /* a button's or a program's text is in the queue too */
    {
        return;
    }
#endif
    DigiModes_TxBufferReset();
    typed_in = 0;
}

static void text_put(char c)
{
#ifdef PMR171_CAT
    Pmr171UiKeys_Char(c);
#else
    (void)c;
#endif
}

#ifndef PMR171_RX_ONLY
static bool held_tx;             /* TAB held TX at the last pass */
static bool with_mic;            /* TAB came with the PTT held in CW: the over ends as that is let go, as RTTY's and PSK's do */
static int64_t mic_up = PTTPIN_IDLE;

/* TAB starts an over and ends it. One that ends by itself (a program's text sent or stalled, a program's TX off, a trip, the TX
 * timer, the mic's PTT let go) can do so just before the TAB meant to end it, and that TAB must not start another. So for
 * OVER_JUST_MS after TX has gone off TAB starts nothing, and the screen says why. The figure: until a pause is longer than the
 * keyer's own between two words, 7 dits of 1200 ms / wpm, the hand can't tell the end from a pause; 1 s is that pause at 8.4 wpm,
 * and longer than it at any faster speed. After the keyboard's own stop the next TAB starts an over at once, as before.
 * Counted in the loop's own clock: a TAB pressed while the loop stands still is read late */
#define OVER_JUST_MS 1000u
#define OVER_JUST    "TAB: sending had just ended"
static bool ran;                 /* something TAB would have stopped was on the air, or waits for TX, up to ran_ms */
static uint32_t ran_ms;
static bool kbd_ended;             /* the keyboard stopped it: what is still on the air of it isn't one that ended by itself */

static void over_watch(uint32_t now)
{
    if (kbd_ended && (ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || Pmr171PttStop_Taken()))
    {
        return;
    }
    kbd_ended = false;
    if ((RadioManagement_KeyboardHolds() || Pmr171PttStop_Sending()) && (ran || ts.txrx_mode == TRX_MODE_TX || ts.ptt_req))
    {
        ran = true;
        ran_ms = now;
    }
    else if (ran && (CwGen_OverEnds() || Pmr171PttStop_Tail()))   /* its closing tone, or CW's break */
    {
        ran_ms = now;
    }
    else if (now - ran_ms >= OVER_JUST_MS)
    {
        ran = false;
    }
}

static void ended_by_kbd(void)
{
    kbd_ended = true;
    ran = false;
}

static void over_end(void)       /* the keyboard lets go: what isn't sent goes; RTTY and PSK end with their closing tone */
{
    (void)RadioManagement_KeyboardLetGo();
    ukb.n = 0;
    if (ts.dmod_mode == DEMOD_CW)
    {
        CwGen_AbortSending();    /* the CW keyer would ask for TX again for a letter left in its queue */
    }
    RadioManagement_Request_TxOff();
    held_tx = false;
}

static bool stop_send(void)      /* the operator's stop, as the mic's PTT gives it from its interrupt */
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const bool was = Pmr171PttStop_Press();
    __set_PRIMASK(primask);
    return was;
}

static bool tab_is_stop(void)      /* TAB now is a stop, not a start */
{
    return RadioManagement_KeyboardHolds()
        || (!text_open() && (ts.dmod_mode == DEMOD_CW || is_demod_rtty() || is_demod_psk()) && !CwGen_OverEnds() && Pmr171PttStop_Sending());
}

static const char *tab(void)
{
    const bool cw = ts.dmod_mode == DEMOD_CW;
    if (RadioManagement_KeyboardHolds())
    {
        over_end();
        ended_by_kbd();
        return NULL;
    }
    if (text_open() || !(cw || is_demod_rtty() || is_demod_psk()))
    {
        return ts.txrx_mode == TRX_MODE_TX ? NULL : text_open() ? "TAB: close this entry first" : "TAB sends text in CW, RTTY and PSK";
    }
    const bool just = ran && (CwGen_OverEnds() || !Pmr171PttStop_Sending());
    if (CwGen_OverEnds() == false && stop_send())   /* in the closing tone of an over the keyboard ended TAB asks for the next */
    {
        if (!just)
        {
            ended_by_kbd();
        }
        return just ? OVER_JUST : NULL;
    }
    if (just)
    {
        return OVER_JUST;
    }
    if (cw && ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT)
    {
        return "TAB: no CW text with a straight key";   /* the text sender runs with a keyer only */
    }
    if (question())
    {
        return NULL;
    }
    if (!sender_reads())
    {
        return NOT_READ;
    }
    RadioManagement_Request_TxOnKeyboard();
    kbd_ended = false;
    with_mic = cw && Pmr171PttPin_Raw(PTTPIN_LINE_PTT);
    mic_up = PTTPIN_IDLE;
    return NULL;
}

/* CW's text sender asks for TX itself for any letter in its queue. So the letters wait here for TAB, and go
 * to it two at a time, only while TAB holds TX; however that ends, the rest goes */
static void cw_text(void)
{
    if (with_mic && RadioManagement_KeyboardHolds() && pttpin_release(&mic_up, Pmr171PttPin_Raw(PTTPIN_LINE_PTT), HAL_GetTick() / 10u))
    {
        over_end();
    }
    const bool holds = RadioManagement_KeyboardHolds();
    const bool cw = ts.dmod_mode == DEMOD_CW;
    if (held_tx && !holds && cw)
    {
        CwGen_AbortSending();
        ukb.n = 0;
    }
    held_tx = holds;
    if (!cw)
    {
        ukb.n = 0;
        return;
    }
    for (bool more = true; more && ukb.n; )
    {
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();         /* a stop from an interrupt comes before the look or after the letter, and then takes it too */
        more = RadioManagement_KeyboardHolds() && ts.txrx_mode == TRX_MODE_TX && !ts.tx_stop_req && !Pmr171PttStop_Taken() && DigiModes_TxBufferHasData() < 2;
        if (more)
        {
            (void)DigiModes_TxBufferPutChar((uint8_t)ukb_next(&ukb), KeyBoard);
        }
        __set_PRIMASK(primask);
    }
}
#endif

static void stop_any(void)       /* TAB's over, or any send; nothing when nothing sends */
{
#ifndef PMR171_RX_ONLY
    const bool live = Pmr171PttStop_Sending();
    if (RadioManagement_KeyboardHolds())
    {
        over_end();
        ended_by_kbd();
    }
    else if (stop_send() && live)
    {
        ended_by_kbd();
    }
    RadioManagement_TailStop();  /* no send, but TX is still up for an over's last words */
#endif
}

static void escape(void)
{
    stop_any();
    ukb.n = 0;
    typed_in = 0;
    DigiModes_TxBufferReset();
}

static void back(void)           /* BACKSPACE: the last letter typed goes, unless it is sent */
{
    if (question())
    {
        return;
    }
    if (text_open())
    {
        text_put('\b');
    }
    else if (ts.dmod_mode == DEMOD_CW)
    {
        ukb.n -= ukb.n != 0;     /* the letters that wait for TAB, or for the keyer */
    }
    else if (is_demod_rtty() || is_demod_psk())
    {
#if defined(PMR171_CAT) && !defined(PMR171_RX_ONLY)
        if (Pmr171CwText_InQueue() == 0)   /* a text a button or a program sends: its letters, not the keyboard's */
#endif
        {
            (void)DigiModes_TxBufferBack();
        }
    }
    else
    {
        UiDriver_TextMsgClear();
    }
}

static const char *letter(char c)
{
    int room = 1;
    if (c == '\0' || question())
    {
        return NULL;
    }
    if (text_open())
    {
        text_put(c);
    }
    else if (ts.dmod_mode == DEMOD_CW)
    {
        room = ukb_wait(&ukb, c);
    }
    else if (is_demod_rtty() || is_demod_psk())
    {
        if (!sender_reads())
        {
            return NOT_READ;
        }
        room = DigiModes_TxBufferPutChar((uint8_t)c, KeyBoard);
        typed_in = typed_mode();
    }
    else
    {
        UiDriver_TextMsgPutChar(c);
    }
    return room ? NULL : "No room for more text";
}

/* The clock a report's age is counted by (UKB_SETTLE_MS): the main loop's passes, 10 ms each at most. While the loop stands
 * still no report is read, so that time says nothing of when a key went down */
static uint32_t loop_clock(void)
{
    static uint32_t last, clock;
    const uint32_t now = HAL_GetTick(), gone = now - last;
    last = now;
    clock += gone < 10u ? gone : 10u;
    return clock;
}
#endif

const char *Pmr171UsbKbd_Poll(void)
{
    const char *note = NULL;
#ifdef USE_USBKEYBOARD
    const uint32_t now = loop_clock();
#ifndef PMR171_RX_ONLY
    over_watch(now);
#endif
    if (USBH_HID_GetDeviceType(&hUsbHostHS) != HID_KEYBOARD)
    {
        cut |= ukb.held;
        ukb_reset(&ukb);
        typed_keep(false);
#ifndef PMR171_RX_ONLY
        if (RadioManagement_KeyboardHolds())   /* pulled out, or its port is off: nobody is left to press TAB */
        {
            over_end();
            ended_by_kbd();
        }
        cw_text();
#endif
        return NULL;
    }
    typed_keep(true);
    HID_KEYBD_Info_TypeDef *k = USBH_HID_GetKeybdInfo(&hUsbHostHS);
    if (k != NULL)                             /* NULL: no new report */
    {
        uint8_t fresh[UKB_KEYS];
        unsigned n = ukb_report(&ukb, k->keys, fresh, now);
        if (ukb.esc)   /* b11-fix: ESC in the first report since the keyboard went in stops a send, and does nothing else */
        {
            stop_any();
        }
        /* Several keys can go down in one report, whose order says nothing of which came first. So a stop counts first, and
         * then nothing else in that report is done: a letter or a TAB beside it would wait for the next over, or start it */
        uint32_t kinds = 0;
        for (unsigned i = 0; i < n; i++)
        {
            kinds |= 1ul << ukb_key(k->keys[fresh[i]], k->lalt || k->ralt).kind;
        }
#define HAS(kind) ((kinds & (1ul << (kind))) != 0)
#ifdef PMR171_CAT
        /* the update's 5 s notice: any key cancels it, as any of the radio's does. A send that began inside
         * them is stopped by the same press of a key that stops one without it; nothing else is done. The arrows get
         * there through the key scan */
        if (Pmr171Update_NoticeUp() && (kinds & ~(ukb.held ? 1ul << UKB_NONE : 0ul)) != 0)
        {
            (void)Pmr171Update_Key(UK_MENU, 0, 0);
            if (HAS(UKB_ESC))
            {
                escape();
            }
            else if (HAS(UKB_TX) || HAS(UKB_KEY) || HAS(UKB_ACALL))
            {
                stop_any();
            }
            n = 0;
        }
#endif
        if (n != 0 && HAS(UKB_ESC))
        {
            escape();
            n = 0;
        }
#ifndef PMR171_RX_ONLY
        else if (n != 0 && HAS(UKB_TX) && tab_is_stop())
        {
            note = tab();
            n = 0;
        }
#endif
#undef HAS
        for (unsigned i = 0; i < n; i++)
        {
            const ukb_act_t a = ukb_key(k->keys[fresh[i]], k->lalt || k->ralt);
            switch (a.kind)
            {
            case UKB_ACALL:
                /* a new A-CALL would put its text into an over, TUNE or a tune; a running one is ended by any key */
                if ((ts.txrx_mode == TRX_MODE_TX || ts.ptt_req) && !Pmr171Acall_Sending())
                {
                    note = "A-CALL: not while sending";
                    break;
                }
                (void)ukb_put(&ukb, a);
                break;
            case UKB_KEY: (void)ukb_put(&ukb, a); break;
#ifndef PMR171_RX_ONLY
            case UKB_TX: note = tab(); break;
#endif
            case UKB_BACK: back(); break;
            case UKB_TEXT:
            {
                const char *full = letter(ukb_letter(USBH_HID_GetASCIICode(k, fresh[i])));
                note = full != NULL ? full : note;
                break;
            }
            default: break;
            }
        }
    }
#ifndef PMR171_RX_ONLY
    cw_text();
#endif
#endif
    return note;
}
#endif
