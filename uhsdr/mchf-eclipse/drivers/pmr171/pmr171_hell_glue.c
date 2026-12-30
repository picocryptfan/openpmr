/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: Feld Hell's send. Olivia's rules (pmr171_olivia_glue.c), without its arena: the text waits in hv_q, held
 * without "send now"; a Send from receive, with nothing else keying, asking TX or waiting to, takes it whole, and TX is
 * asked as the FT8 send asks it, the TX check again in RadioManagement_SwitchTxRx. The audio interrupt
 * (Pmr171Ft8_TxAudio) runs hell_tx_render at the TX path's 48 kHz; the main loop runs the rules. As fldigi does, three
 * dots go before the text and three and a space after it. The tone is where our decoder listens: 1000 Hz in USB, and
 * 2000 Hz in LSB, whose audio the decoder hears turned over (sbflip.h).
 * Every stop ends TX and drops the rest with the drop push (queued 0, room HV_ROOM). */
#include "uhsdr_board.h"
#include "pmr171_hell_glue.h"
#ifndef PMR171_RX_ONLY
#include <string.h>
#include "radio_management.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_txpolicy_glue.h"
void Pmr171TxRefuse_Note(uint8_t reason);   /* pmr171_txrefuse_glue.h */
uint8_t Pmr171TxCarrier_OwnNo(uint32_t hz);   /* pmr171_txcarrier_glue.c: 80 where the band sends the microphone's sound alone */
#include "pmr171_keys_glue.h"
#include "pmr171_acall_glue.h"
#include "pmr171_crypt_clear.h"
#include "pmr171_dec_glue.h"
#include "pmr171_pttstop_glue.h"
#include "hell.h"
#include "sbflip.h"
#include "oproto.h"
uint32_t Pmr171UiKeys_KeyUpHz(void);   /* pmr171_uikeys_glue.c: split's TX VFO, XIT */

#define HV_TARGET  5u
#define HV_DECODER 4u       /* pmr171_decoder's Feld Hell */
#define HV_HZ      1000.0f  /* hell_cfg_default's centre */
#define HV_ROOM    255u     /* characters a send takes: 1 min 45 s with the dots, past the TX timer's shortest settings */
#define HV_WAIT_MS 1500u    /* no TX this long after asking: the TX check refused it */
#define HV_PUSH_MS 500u
#define HV_LEAD    3u       /* the dots before the text */
static const char hv_dots[] = "...", hv_tail[] = "... ";
enum { HV_IDLE, HV_WAIT, HV_RUN };
static volatile uint8_t hv_audio;         /* the interrupt reads it: 0 off, 1 keyed (silence), 2 the samples */
static volatile uint8_t hv_done;          /* the interrupt: the send is all out */
static volatile uint8_t hv_on, hv_state, hv_asked, hv_drop, hv_dropped;   /* the EXTI's press clears the first three */
static uint8_t hv_held, hv_eot, hv_eotpush, hv_had, hv_lsb;
static char hv_q[HV_ROOM + 1u];
static char hv_text[HV_LEAD + HV_ROOM + sizeof hv_tail];   /* on the air: the sender reads it */
static uint16_t hv_qn, hv_len;            /* waiting; on the air, without the dots */
static int hv_owner = -1;
static uint32_t hv_wait_ms, hv_push_ms;
static struct hell_tx H;                  /* the interrupt's while hv_audio is 2, else the main loop's */
volatile uint32_t pmr171_hell_fill_cyc __attribute__((used));   /* SWD: the worst cycles of one TxFill call in the last send */

_Bool Pmr171Hell_ModeOk(void)
{
    return pmr171_decoder == HV_DECODER && (ts.dmod_mode == DEMOD_USB || ts.dmod_mode == DEMOD_LSB);   /* sideband-free: either sideband */
}

/* a send of the radio's own on the air or waiting for its slot: unlike Olivia, Hell can be picked beside them */
/* the key-up's own answers, asked before a send starts: the TX policy's, and vu-open's 80 (sideband on 2 m and 70 cm is the microphone's
 * alone), which is said at once */
static bool hv_tx_no(void)
{
    const uint32_t hz = Pmr171UiKeys_KeyUpHz();
    if (Pmr171TxPolicy_Check(hz, ts.dmod_mode) != TXP_OK) return true;
    const uint8_t no = Pmr171TxCarrier_OwnNo(hz);
    if (no) Pmr171TxRefuse_Note(no);
    return no != 0u;
}

static bool hv_others(void)
{
    return Pmr171Ft8_Sending() || Pmr171Js8_Sending() || Pmr171Olivia_Sending() || Pmr171Sstv_Armed();
}

/* the send ended; TX let go if it asked, unless the operator's own PTT or key stopped it. Also the EXTI's. */
static void hv_cancel(bool drop)
{
    const uint32_t pm = __get_PRIMASK();
    __disable_irq();
    if (hv_on) {
        if (hv_asked && drop) RadioManagement_Request_TxOff();
        hv_drop = 1;
        hv_dropped = 1;
    }
    if (hv_audio == 2u) hv_audio = hv_asked && drop ? 1u : 0u;   /* silence until TX is down; the operator's TX: theirs */
    else if (hv_audio == 1u && !drop) hv_audio = 0u;
    hv_on = 0;
    hv_state = HV_IDLE;
    hv_asked = 0;
    hv_held = 0;
    hv_eot = 0;
    hv_qn = 0;
    __set_PRIMASK(pm);
}

/* a Send from receive: the sender set up, TX asked */
static void hv_move(uint32_t now)
{
    const bool lsb = ts.dmod_mode == DEMOD_LSB;
    memcpy(hv_text, hv_dots, HV_LEAD);
    memcpy(hv_text + HV_LEAD, hv_q, hv_qn);
    memcpy(hv_text + HV_LEAD + hv_qn, hv_tail, sizeof hv_tail);
    if (!hell_tx_init(&H, (float)AUDIO_SAMPLE_RATE, sbflip_hz(lsb, HV_HZ), 1.0f, 1.0f)) { hv_cancel(false); return; }
    hell_tx_start(&H, hv_text);
    const uint32_t pm = __get_PRIMASK();
    __disable_irq();
    if (hv_on) {                              /* the EXTI's press may have ended the send since the check */
        hv_len = hv_qn;
        hv_lsb = lsb;
        hv_done = 0;
        pmr171_hell_fill_cyc = 0;
        hv_audio = 2;
        hv_qn = 0;
        hv_state = HV_WAIT;
        hv_wait_ms = now;
        RadioManagement_Request_TxOn();       /* the TX check again in RadioManagement_SwitchTxRx */
        hv_asked = 1;
    }
    __set_PRIMASK(pm);
}

int Pmr171Hell_Send(int port, uint8_t flags, const uint8_t *text, uint16_t len)
{
    const bool stop = flags == OPROTO_TS_CLEAR && len == 0;   /* any link's, no control needed */
    const size_t n = hell_text(NULL, text, len);              /* characters, not bytes: an accented letter is one */
    if (hv_on && port != hv_owner && !stop) return OPE_BUSY;   /* another link's send, or A-CALL's */
    if (flags & OPROTO_TS_CLEAR)
        hv_cancel(true);
    const bool busy = ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || hv_others();   /* TX up or asked for another reason */
    if (n == 0) {
        if ((flags & OPROTO_TS_NOW) && hv_on) {
            if (hv_state == HV_IDLE && busy) return OPE_BUSY;
            hv_held = 0;
        }
        return 0;
    }
    if (!Pmr171Hell_ModeOk() || hv_tx_no())
        return OPE_TX_REFUSED;       /* another mode, not USB or LSB, TX lock, TX range */
    if (Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_FT8)) return OPE_TX_REFUSED;   /* Crypt on: Hell isn't sealed */
    if (hv_state != HV_IDLE || ((flags & OPROTO_TS_NOW) && busy) || hv_qn + n > HV_ROOM)
        return OPE_BUSY;             /* a send on air, TX up or asked, no room: the text not added */
    const uint32_t pm = __get_PRIMASK();
    __disable_irq();
    const bool was = hv_on;
    hv_qn = (uint16_t)(hv_qn + hell_text(hv_q + hv_qn, text, len));   /* a line end is a blank: Hell has none */
    hv_on = 1;                       /* a cut send's drop push stays pending (Poll) */
    __set_PRIMASK(pm);
    hv_owner = port;
    if (flags & OPROTO_TS_NOW) hv_held = 0;
    else if (!was) hv_held = 1;      /* type-ahead: it waits for a send now */
    return 0;
}

/* characters of the text not begun yet: hell_tx's pos counts the dots before it */
static uint16_t hv_left(void)
{
    const uint32_t pos = (uint32_t)H.pos;
    const uint32_t gone = pos > HV_LEAD ? pos - HV_LEAD : 0u;
    return !hv_eot && hv_len > gone ? (uint16_t)(hv_len - gone) : 0u;
}

void Pmr171Hell_TextState(struct oproto_msg *a)
{
    const uint16_t n = !hv_on ? 0u : hv_state == HV_IDLE ? hv_qn : hv_left();
    memset(a, 0, sizeof *a);
    a->type = OP_TEXT_STATE;
    a->u.text_state.target = HV_TARGET;
    a->u.text_state.queued = n;
    a->u.text_state.room = Pmr171Hell_ModeOk() && hv_state == HV_IDLE ? (uint16_t)(HV_ROOM - hv_qn) : 0u;
}

/* the panel keys that end a send: for A-CALL's own, not the key that started it (a long press acts with the key down) */
static uint32_t keys_down(void)
{
    return Pmr171Keys_Physical() & ~(hv_owner < 0 ? Pmr171Acall_KeysHeld() : 0u);
}

int Pmr171Hell_Poll(uint32_t now, struct oproto_msg *a)
{
    const bool tx = ts.txrx_mode == TRX_MODE_TX;
    if (hv_on) {
        if (hv_state == HV_WAIT && tx) hv_state = HV_RUN;
        const bool op = Board_PttDahLinePressed() || Board_DitLinePressed();
        const bool stop = !Pmr171Hell_ModeOk()                           /* the mode changed */
            || op || ts.tune                                             /* the radio's own PTT, key or TUNE */
            || (hv_state != HV_IDLE && hv_lsb != (ts.dmod_mode == DEMOD_LSB))        /* the sideband flipped */
            || ((hv_state != HV_IDLE || !hv_held) && keys_down() != 0u)    /* a panel key, as FT8's send */
            || (hv_owner >= 0 && !Pmr171Oproto_InControl(hv_owner))      /* session ended, control taken back */
            || (hv_state == HV_RUN && !tx && !hv_eot)                    /* TX dropped: a protection, the TX timer */
            || (hv_state == HV_WAIT && !tx && (int32_t)(now - hv_wait_ms) >= (int32_t)HV_WAIT_MS)    /* refused */
            || Pmr171Crypt_ClearRefuse(PMR171_CRYPT_NO_FT8);             /* Crypt came on: waiting or on the air */
        if (stop) {
            hv_cancel(!op);
        } else if (hv_state == HV_RUN && !tx) {
            hv_on = 0;               /* after the end: TX let go */
            hv_state = HV_IDLE;
            hv_eot = 0;
        } else if (hv_state == HV_RUN && hv_done && !hv_eot) {
            const uint32_t pm = __get_PRIMASK();
            __disable_irq();
            if (hv_on) {             /* the text and the dots are out */
                hv_eot = 1;
                hv_eotpush = 1;
                hv_audio = 1;
                hv_asked = 0;
                RadioManagement_Request_TxOff();
            }
            __set_PRIMASK(pm);
        } else if (hv_state == HV_IDLE && !hv_held) {   /* a Send from receive */
            if (tx || ts.ptt_req || hv_others() || hv_tx_no())
                hv_cancel(false);    /* TX came up or was asked since: dropped, never waits to key */
            else if (!hv_audio)
                hv_move(now);        /* else the last send's silence goes first, below */
        }
    }
    if ((!hv_on || hv_state == HV_IDLE) && hv_audio == 1u && !tx) hv_audio = 0;
    if (hv_owner < 0) {              /* A-CALL's: no link to tell */
        hv_drop = hv_eotpush = hv_had = 0;
        return -1;
    }
    if (hv_drop) {                   /* queued 0 with all the room and no end push before it: dropped */
        hv_drop = 0;
        hv_had = 1;
        hv_push_ms = now;
        Pmr171Hell_TextState(a);
        a->u.text_state.queued = 0;
        a->u.text_state.room = HV_ROOM;
        return hv_owner;
    }
    if (hv_on) {                     /* the end's push (queued 0, room 0) at once */
        if (!hv_eotpush && (int32_t)(now - hv_push_ms) < (int32_t)HV_PUSH_MS) return -1;
        hv_eotpush = 0;
        hv_had = 1;
    } else if (hv_had) {
        hv_had = 0;
    } else {
        return -1;
    }
    hv_push_ms = now;
    Pmr171Hell_TextState(a);
    return hv_owner;
}

_Bool Pmr171Hell_TakeDrop(void)
{
    const bool d = hv_dropped != 0;
    hv_dropped = 0;
    return d;
}

/* the EXTI: the operator's PTT or key ends the send; their TX from here */
void Pmr171Hell_PttPress(void)
{
    if (!hv_on) return;
    if (hv_state == HV_WAIT && ts.txrx_mode != TRX_MODE_TX) ts.ptt_req = false;
    hv_cancel(false);
}

/* text held (typed, its Send not asked) isn't a send: a press keys, and drops the text */
_Bool Pmr171Hell_Sending(void) { return hv_on && (hv_state != HV_IDLE || !hv_held); }
void Pmr171Hell_PttStop(void) { if (hv_on) hv_cancel(true); }
void Pmr171Hell_LinkGone(int port)          /* link-stops: port's session or control ended */
{
    if (hv_on && port >= 0 && hv_owner == port) hv_cancel(!(Board_PttDahLinePressed() || Board_DitLinePressed()));
}
/* window-guard: one tone, where it goes out now */
void Pmr171Hell_TxHz(uint16_t *from_hz, uint16_t *to_hz)
{
    *from_hz = *to_hz = (uint16_t)sbflip_hz(hv_state != HV_IDLE ? hv_lsb != 0u : ts.dmod_mode == DEMOD_LSB, HV_HZ);
}
_Bool Pmr171Hell_Keyed(void) { return hv_asked != 0; }
uint8_t Pmr171Hell_TxAudio(void) { return hv_audio; }

/* the audio interrupt, while hv_audio is 2 and TX is up: n samples at 48 kHz, fewer at the end */
uint32_t Pmr171Hell_TxFill(float *out, uint32_t n)
{
    const uint32_t c0 = DWT->CYCCNT;
    const uint32_t got = hv_done ? 0u : (uint32_t)hell_tx_render(&H, out, n);
    if (got < n) hv_done = 1;
    const uint32_t c = DWT->CYCCNT - c0;
    if (c > pmr171_hell_fill_cyc) pmr171_hell_fill_cyc = c;
    return got;
}
#endif /* !PMR171_RX_ONLY */
