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
#include "pmr171_uikeys_glue.h"
#include "pmr171_usbkbd_glue.h"

#ifdef PMR171_BOARD
extern USBH_HandleTypeDef hUsbHostHS;

static ukb_t ukb;
uint32_t Pmr171UsbKbd_Held(void) { return ukb.held; }
int Pmr171UsbKbd_Take(ukb_act_t *a) { return ukb_take(&ukb, a); }

#ifdef USE_USBKEYBOARD
static bool text_open(void)      /* an input screen that takes text is up: the letters are its */
{
#ifdef PMR171_CAT
    return Pmr171UiKeys_TextOpen();
#else
    return false;
#endif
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

static const char *tab(void)
{
    const bool cw = ts.dmod_mode == DEMOD_CW;
    if (RadioManagement_KeyboardHolds())
    {
        over_end();
        return NULL;
    }
    if (!(cw || is_demod_rtty() || is_demod_psk()) || text_open())
    {
        return NULL;
    }
    if (CwGen_OverEnds() == false && stop_send())   /* in an over's closing tone TAB asks for the next over */
    {
        return NULL;
    }
    if (cw && ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT)
    {
        return "TAB: no CW text with a straight key";   /* the text sender runs with a keyer only */
    }
    RadioManagement_Request_TxOnKeyboard();
    return NULL;
}

/* CW's text sender asks for TX itself for any letter in its queue. So the letters wait here for TAB, and go
 * to it two at a time, only while TAB holds TX; however that ends, the rest goes */
static void cw_text(void)
{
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
    while (holds && ukb.n && ts.txrx_mode == TRX_MODE_TX && !ts.tx_stop_req && !Pmr171PttStop_Taken() && DigiModes_TxBufferHasData() < 2)
    {
        (void)DigiModes_TxBufferPutChar((uint8_t)ukb_next(&ukb), KeyBoard);
    }
}
#endif

static void escape(void)
{
#ifndef PMR171_RX_ONLY
    if (RadioManagement_KeyboardHolds())
    {
        over_end();
    }
    else
    {
        (void)stop_send();
    }
#endif
    ukb.n = 0;
    DigiModes_TxBufferReset();
}

static void letter(char c)
{
    if (c == '\0')
    {
        return;
    }
    if (text_open())
    {
        text_put(c);
    }
    else if (ts.dmod_mode == DEMOD_CW)
    {
        (void)ukb_wait(&ukb, c);
    }
    else if (is_demod_rtty() || is_demod_psk())
    {
        DigiModes_TxBufferPutChar((uint8_t)c, KeyBoard);
    }
    else
    {
        UiDriver_TextMsgPutChar(c);
    }
}
#endif

const char *Pmr171UsbKbd_Poll(void)
{
    const char *note = NULL;
#ifdef USE_USBKEYBOARD
    if (USBH_HID_GetDeviceType(&hUsbHostHS) != HID_KEYBOARD)
    {
        ukb_reset(&ukb);
#ifndef PMR171_RX_ONLY
        if (RadioManagement_KeyboardHolds())   /* pulled out, or its port is off: nobody is left to press TAB */
        {
            over_end();
        }
        cw_text();
#endif
        return NULL;
    }
    HID_KEYBD_Info_TypeDef *k = USBH_HID_GetKeybdInfo(&hUsbHostHS);
    if (k != NULL)                             /* NULL: no new report */
    {
        uint8_t fresh[UKB_KEYS];
        const unsigned n = ukb_report(&ukb, k->keys, fresh);
        for (unsigned i = 0; i < n; i++)
        {
            const ukb_act_t a = ukb_key(k->keys[fresh[i]], k->lalt || k->ralt);
            switch (a.kind)
            {
            case UKB_KEY: case UKB_ACALL: (void)ukb_put(&ukb, a); break;
#ifndef PMR171_RX_ONLY
            case UKB_TX: note = tab(); break;
#endif
            case UKB_ESC: escape(); break;
            case UKB_BACK: if (text_open()) text_put('\b'); else UiDriver_TextMsgClear(); break;
            case UKB_TEXT: letter(ukb_letter(USBH_HID_GetASCIICode(k, fresh[i]))); break;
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
