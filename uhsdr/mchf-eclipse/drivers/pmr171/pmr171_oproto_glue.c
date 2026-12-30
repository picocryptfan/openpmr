/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the open protocol on USB (pmr171_oproto_glue.h). */
#include "uhsdr_board.h"
#include "pmr171_ft8_glue.h"
#include "pmr171_chanui_glue.h"   // chan-txoff: Pmr171ChanUi_
#include "pmr171_uikeys_glue.h"   /* dial-fix */
#include "pmr171_tuner_glue.h"
#include "pmr171_swrsweep_glue.h"
#include "pmr171_chanui_glue.h"   /* ctl-scan */
#include "pmr171_uimodes_glue.h"  /* ctl-scan: Pmr171UiModes_Up */
#include "pmr171_aprs_glue.h"
#include "pmr171_vox_glue.h"
#include "pmr171_wsprtx_glue.h"
#include "pmr171_gps_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_keyer_glue.h"
#include "pmr171_pttstop_glue.h"
#include "pmr171_fwupdate_glue.h"
#include "pmr171_chan_glue.h"      /* store-v3-2: Pmr171Chan_IsChs2, HELLO_ACK bit 30 */
#include "pmr171_nb.h"
#include "pmr171_lmsnr.h"
#include "pmr171_notch.h"
#include "pmr171_version.h"
#include "usb_device.h"
#include "audio_driver.h"
#include "audio_filter.h"
#include "radio_management.h"
#include "pmr171_uiapps_glue.h"   /* fix-66-4: Pmr171UiApps_LinkWhy, ERROR 3's detail */
#include "ui_driver.h"
#include "ui_spectrum.h"
#include "ui_lcd_hy28.h"
#include "pmr171_font.h"
#include "uhsdr_keypad.h"
#include "pmr171_cat_glue.h"
#include "pmr171_mainview_glue.h"   /* ctl-vfo: the strip shows split, RIT and XIT */
#include "pmr171_txpolicy_glue.h"
#include "wattset.h"   /* the link's watts or step (watts-power) */
#include "pmr171_eepromcal_glue.h"
#include "pmr171_txprotect_glue.h"
#include "pmr171_txcarrier_glue.h"   /* spur-guard */
#include "pmr171_rfpath_glue.h"
#include "pmr171_meters_glue.h"
#include "pmr171_txswitch_glue.h"   /* tx_policy asks the V/UHF mode rule in the receive-only image too */
#ifndef PMR171_RX_ONLY
#include "dac.h"                 /* TX_STATE reads DAC1's two outputs back */
#include "txrefuse.h"
#include "uikeys.h"              /* sweep-app: uk_bands */
#endif
#include "pmr171_js8_glue.h"   /* after UHSDR's headers: its <stdbool.h> would change their bool */
#include "oproto.h"
#include "usbq.h"
#include "cat_dispatch.h"   /* cat-modes: the mode rule CAT shares */
#include "keymsg.h"
#include "pmr171_crypt_glue.h"
#include "pmr171_scope_glue.h"   /* Pmr171Scope_Overlay */
#include "pmr171_sat_glue.h"
#include "serupd.h"
#include "diaglink.h"
#include "bank2.h"
#include "meters.h"                /* pmr171_txlast */
#include "pmr171_power_glue.h"   /* pmr171_diag */
#include "pmr171_fault.h"
#include "uhsdr_flash.h"
#include "gps.h"                /* after UHSDR's headers: its <stdbool.h> would change their bool */
#include "rtsrule.h"
#include "opctl.h"
#include "kissport.h"
#include "memmap.h"
#include "pmr171_tune_glue.h"
#include "menuwalk.h"
#include "pmr171_menu_glue.h"
#include "pmr171_keys_glue.h"
#include "pmr171_modekey_glue.h"
#include "pmr171_txrefuse_glue.h"   /* ft8-stall-3: Pmr171TxRefuse_Keyed */
#include "keys.h"
#include "pmr171_bt_glue.h"
#include "pmr171_dec_glue.h"
#include "pmr171_cwtext_glue.h"
#include "pmr171_koch_glue.h"
#include "pmr171_kbdrx_glue.h"
#include <string.h>
#ifndef PMR171_NO_RX_AUDIO
#include "oprxaudio.h"
#include "opiq.h"
/* app-rx-audio: the receive audio on stream 5, USB only (oprxaudio.h); the cap bit only when built in */
static struct oprxa rxa;
#define OP_RXA_CAPS(kind)  oprxa_caps(kind)
void Pmr171Oproto_RxAudioTap(const float *x, unsigned n) { oprxa_tap(&rxa, x, n); }
/* fall-hd: the receiver's I/Q on stream 7, USB only (opiq.h) */
static struct opiq iq;
void Pmr171Oproto_IqTap(const float *i, const float *q, unsigned n) { opiq_tap(&iq, i, q, n); }
#else
#define OP_RXA_CAPS(kind)  0u
#endif

#define OP_RESERVE     256u       /* CDC room a stream frame leaves for replies */
#define OP_NOTICE_MS   3000u      /* how long "control taken back" stays up */
#ifdef PMR171_RX_ONLY
#define OP_CAPS        0x1BAE4Fu  /* state, meters, PTT, spectrum; bit 6 memories, 9 channels, 10 settings, 11 keys, 13 FT8, 15 PACKET, 16 GPS, 17 JS8, 19 crypt, 20 hop (HOP_STATE, TIME_SET) */
#else
#define OP_CAPS        0x1FFE6Fu  /* and 5 text to send (TEXT_SEND: the CW keyer, RTTY, PSK), 12 the text queue (TEXT_STATE), 14 FT8 sending, 18 JS8 sending */
#endif
#define LK_HOLD_MS     5000u      /* a link's held key is let go after this */
#define OP_KEY_ALLOW   BUTTON_STEPP_PRESSED   /* RIGHT */
#define OP_KEY_REFUSE  BUTTON_STEPM_PRESSED   /* LEFT */

/* bye-simple: the USB ring, its gap and packet-start marks, and the open and BYE flags (usbq.h) */
static struct usbq opq;
static const struct usbq_io opq_io;
static struct rtsrule     rts;              /* fed by the USB interrupt; HELLO and close with it masked */
static CdcVcp_CtrlLines_t rts_view;
static bool inited, was_connected;
static bool pass_due = true;               /* review-pf2b: pass_begin once a main-loop pass (Pmr171Oproto_PassStart) */
static volatile uint32_t op_lines;          /* DTR changes, counted where the line state arrives */
static volatile uint32_t op_rx_ms;          /* when the last packet of ours arrived */
static bool     op_dtr;                     /* the last request's DTR (interrupt) */
static uint8_t  shown_what;                 /* on the panel: 0 nothing, 1 the prompt, 2 the notice */
static bool     notice;
static uint32_t panel_ms, notice_ms;
static bool     key_down, ptt_line;         /* a key held and the radio's PTT, as the last pass saw them */
static uint32_t key_down_ms;                /* when the last key press began */
static uint8_t  lk_code = KEYS_NONE;        /* the stock key code the link holds down */
static uint8_t  lk_hold = KEYS_NONE;        /* the key of the link's last HOLD, until another key or a press */
static uint32_t lk_until;                   /* when it is let go: a press's length or a hold's 5 s */
static int32_t  lk_turn;                    /* encoder steps from the link, not yet taken */

static uint8_t  spec_src[OPROTO_SRC_POINTS], spec_out[OPROTO_SRC_POINTS];

/* One per port, 0 USB and 1 Bluetooth: each its own decoder, session, access and streams;
 * opctl_share lets one at a time hold control.  P is the port being served: set at each
 * main-loop entry, never read by the USB interrupt (it uses ports[0] by name). */
#define OP_PORTS 2
struct op_port {
    struct oproto_link link;
    struct oproto_keydone kd;               /* link-keys: a KEY_DONE held until its key has acted */
    struct opctl ctl;
    char client[OPROTO_NAME_MAX + 1];
    bool settings_on;                       /* this session read the menu or a setting: pushes go */
    bool ft8_on;                            /* this session sent an FT8 command: FT8_LIST pushes go */
    struct { uint8_t rate; uint16_t points; uint32_t last_ms; } sub[OPS_END];
    uint32_t tx_state_ms;                   /* link-keyed: this port's last TX_STATE; one shared time let the first port starve the second */
    bool gps_once;                          /* a SUBSCRIBE to stream 6: one GPS at once */
    struct oproto_state last_state;
    bool state_due;
    uint16_t spec_frame;
    uint8_t work;                           /* frames handled this pass (MW_PASS_FRAMES) */
    struct oproto_pager chan_pg;            /* CHAN_READ's reply, as the port has room (link-fix) */
};
static struct op_port *set_port;            /* the port whose SET_VALUE goes on over passes */
static uint8_t set_seq, set_type;           /* the SET_VALUE or SET_STEP in progress */
static struct op_port ports[OP_PORTS];
uint8_t pmr171_usb_control = OPCTL_USB_DEFAULT;   /* usb-control: the store sets it (EEPROM_PMR171_USB_CONTROL) */
static const struct opctl *const port_ctl[OP_PORTS] = { &ports[0].ctl, &ports[1].ctl };
static struct op_port *P = &ports[0];
static struct op_port *shown_port, *notice_port = &ports[0];   /* whose prompt or notice is up */
static struct kiss_port kp[OP_PORTS];       /* KISS on each port, split from ours and the A5 CAT (kissport.h) */
static uint32_t kiss_refused, kiss_out_drops;
static uint32_t bt_drops, bt_rx_ms;         /* Bluetooth's drops (as op_lines) and its last byte of ours */

/* A KISS data frame from a port: to the APRS send, which the KISS TNC setting gates; KISS has no reply */
static void kiss_rx(void *ctx, const uint8_t *f, size_t n)
{
    if (Pmr171Aprs_SendKiss(ctx == &ports[1] ? 1 : 0, f, n > 0xFFFFu ? 0xFFFFu : (uint16_t)n) != 0)
        kiss_refused++;
}
static void kiss_access(struct kiss_port *k)
{
    if (!k->set_new) return;
    if (Pmr171Aprs_KissAccess(&k->seen) != 0) return;   /* held at the question: again at the next byte (bt-cat-ask) */
    k->set_new = false;
    k->taken = k->seen;
}

/* ---- USB interrupt ---------------------------------------------------- */
static bool port_hold(const struct op_port *p);
static uint32_t opq_lock(void) { const uint32_t pm = __get_PRIMASK(); __disable_irq(); return pm; }
static void opq_unlock(uint32_t pm) { __set_PRIMASK(pm); }
/* master's gate for a fresh packet: ours (C3 5A, or the decoder mid-frame) or KISS's, and the
 * CAT not in a frame of its own. The interrupt asks while nothing of ours is queued (the main
 * loop then leaves the decoder and kp[0] alone); the main loop asks for a packet behind a BYE. */
static bool kiss_edge;                      /* the last byte drained ended a KISS frame and a full USB packet with it */
/* cat-unkey-5: that FEND may open the next frame too: this packet, the next one, goes on with it. Only a packet a
 * frame's rest can be: its FEND is in it, or it is full. Never one with an FT-817 PTT off before that FEND. */
static bool kiss_goes_on(const uint8_t *p, size_t n, uint32_t now)
{
    const bool edge = kiss_edge && now - kp[0].last_ms < KISS_PORT_IDLE_MS;
    kiss_edge = false;
    if (!edge || p[0] == KISS_FEND || p[0] == 0xA5)
        return false;
    size_t i = 0, zeros = 0;
    bool on = false;                        /* an FT-817 PTT on before that FEND: data may hold one, so it stays KISS's */
    for (; i < n && p[i] != KISS_FEND; i++) {
        if (p[i] == 0x88 && zeros >= 4u)
            return false;
        zeros = p[i] == 0 ? zeros + 1u : 0;
        on |= p[i] == 0x08 && i % 5u == 4u;
    }
    /* the CAT's are whole commands: behind bytes of any other number it would read the FEND and the next frame as commands too */
    kp[0].in = i < n ? on || i % 5u != 0 || i > OPROTO_PACKET_MIN : n == USBQ_PKT;
    return kp[0].in;
}
static bool opq_wants(void *ctx, const uint8_t *p, size_t n, uint32_t now)
{
    (void)ctx;
    return Pmr171Cat_UsbLinkMay() && (oproto_link_wants(&ports[0].link, p, n, now) || kiss_goes_on(p, n, now) || kiss_port_wants(&kp[0], p, n, now));
}
static bool opq_link(void *ctx, uint8_t b, bool gap, uint32_t rx_ms)
{
    (void)ctx;
    if (gap)                                /* bytes lost before this one: the open KISS frame goes */
        kiss_port_cut(&kp[0]);
    const uint32_t bad = kp[0].dec.dropped, whole = P->link.dec.frames;
    const int r = kiss_port_take(&kp[0], oproto_dec_busy(&P->link.dec, rx_ms), b, rx_ms, kiss_rx, &ports[0]);
    if (r < 0)
        oproto_link_rx(&P->link, &b, 1, rx_ms);
    else if (r == 0 && kp[0].dec.dropped == bad)
        P->link.heard_ms = rx_ms;           /* cat-unkey-3: a whole KISS frame keeps the session open, as one of ours */
    /* cat-unkey-5: the FEND that ended it may open the next frame too: what follows is KISS's up to the next FEND, in
     * the packets behind this one as well */
    const uint32_t nx = opq.tail;
    const bool last = nx == opq.pass_head || (opq.start[nx >> 3] & (1u << (nx & 7u))) != 0;   /* of its packet */
    kiss_edge = r == 0 && last && (nx + USBQ_RING - opq.pkt_at) % USBQ_RING == USBQ_PKT;
    if (r == 0 && !last && opq.buf[nx] != OPROTO_SYNC0)
        kp[0].in = true;
    return P->link.dec.frames != whole;
}
static bool opq_cat(void *ctx, const uint8_t *p, size_t n, bool behind) { (void)ctx; return Pmr171Cat_UsbHandOff(p, (uint32_t)n, opq.pkt_ms, behind) != 0; }
static void opq_cat_lost(void *ctx) { (void)ctx; Pmr171Cat_UsbLost(); }
static uint32_t opq_cat_len(void *ctx, const uint8_t *p, uint32_t n) { (void)ctx; return Pmr171Cat_LinkAt(p, n); }
/* cat-unkey-3: a CAT program's PTT off in the queue ends what the link and the CAT keyed over USB */
static void opq_stop(void *ctx, bool first)
{
    (void)ctx;
    Pmr171Oproto_CatStop(0);
    if (first || Pmr171Cat_KeyedOn(0, 0))
        Pmr171Cat_UsbStop();
}
/* cat-unkey-3: and a frame of ours or KISS's behind a stock CAT frame waits for the CAT to read that one. Not a C3 or C0
 * in the rest of a stock frame cut in two: that is what the CAT waits for */
static bool opq_hold(void *ctx)
{
    (void)ctx;
    const uint8_t b = opq.buf[opq.tail];
    return port_hold(P) || ((b == OPROTO_SYNC0 || b == KISS_FEND) && Pmr171Cat_UsbUnread() && Pmr171Cat_UsbLinkMay());
}
static void opq_cut(void *ctx) { (void)ctx; kiss_port_cut(&kp[0]); oproto_dec_cut(&ports[0].link.dec); }   /* the frames opq_wants reads */
static void opq_fall(void *ctx) { (void)ctx; Pmr171Cat_UsbFall(); }
/* usb-rx-flow: the packet at rx_ms came late because the port wasn't taking any: a frame it goes on
 * with isn't idle */
static void opq_resume(void *ctx, uint32_t rx_ms)
{
    (void)ctx;
    ports[0].link.dec.last_ms = rx_ms;
    kp[0].last_ms = rx_ms;
}
static const struct usbq_io opq_io = { NULL, opq_lock, opq_unlock, opq_wants, opq_link, opq_cat, opq_hold, opq_cat_lost, opq_cut, opq_fall, opq_resume, opq_stop, opq_cat_len };
/* ours or KISS's frame is open, or was when the port stopped taking packets: its rest is to come */
static bool usb_busy(uint32_t now)
{
    if (oproto_dec_busy(&ports[0].link.dec, now) || kiss_port_busy(&kp[0], now))
        return true;
    return (ports[0].link.dec.n > 0 || kp[0].in) && (CDC_Rx_IsHeld() || usbq_resuming(&opq, now));
}

int Pmr171Oproto_UsbReceive(const uint8_t *buf, uint32_t len)
{
    /* Once a HELLO claimed the port, every packet is ours until DTR falls (protocol.md 1) or the
     * main loop decodes a BYE (bye-simple: usbq.h); KISS's and ours as they start. */
    const int r = usbq_put(&opq, &opq_io, buf, len, rts.hello, HAL_GetTick());
    if (r > 0)
        op_rx_ms = HAL_GetTick();           /* the keep-alive and the idle timeout count from here */
    return r;                               /* review-264d M2: -1, the ring full: dropped, counted */
}
int Pmr171Oproto_UsbQueued(void) { return opq.open; }
uint32_t Pmr171Oproto_UsbRoom(void) { return usbq_room(&opq); }
void Pmr171Oproto_UsbResumed(uint32_t held_ms) { usbq_resumed(&opq, held_ms, HAL_GetTick()); }
/* fix-376, USB interrupt: a new configuration: the old session is over, as DTR falling and more: its
 * queued bytes go unread (usb_pass) */
void Pmr171Oproto_UsbNew(void)
{
    usbq_new(&opq);
    rtsrule_close(&rts);
    op_dtr = false;
    op_lines++;
}

void Pmr171Oproto_UsbLines(uint16_t wValue)
{
    const bool dtr = (wValue & 1u) != 0;
    if (dtr != op_dtr) {                    /* a close and reopen between two passes still counts */
        op_dtr = dtr;
        op_lines++;
        usbq_close(&opq, &opq_io);          /* review-264d M1: the packets after it are judged fresh */
        if (!dtr)                           /* usbq-fall: the CAT told where the drain reaches it */
            usbq_fall(&opq, &opq_io);
    }
    (void)rtsrule_lines(&rts, dtr, (wValue & 2u) != 0, HAL_GetTick());
}

CdcVcp_CtrlLines_t *Pmr171Oproto_RtsLines(void)
{
    rts_view.dtr = cdcvcp_ctrllines.dtr;
    rts_view.rts = rtsrule_keyed(&rts) ? 1 : 0;
    return &rts_view;
}

int Pmr171Oproto_PttActive(void)    { return ports[0].ctl.ptt || ports[1].ctl.ptt; }

/* The serial update in the running app (docs/serial-update.md §4): UPDATE_GET's hash, a pass at a time */
static su_hash_t upd_hash;
static int upd_hash_port;
static uint8_t upd_hash_seq;

static const uint8_t *upd_flash_at(void *c, uint32_t off, uint32_t len) { (void)c; (void)len; return (const uint8_t *)(FW_APP_BASE + off); }

static void upd_state_to(int port, int seq, uint8_t state, uint8_t reason, uint32_t size, const uint8_t *sha)
{
    if (port < 0 || port >= OP_PORTS) return;
    struct oproto_msg a = { .type = OP_UPDATE_STATE };
    a.u.upd_state.state = state; a.u.upd_state.reason = reason; a.u.upd_state.size = size;
    if (sha) memcpy(a.u.upd_state.sha256, sha, 32);
    oproto_link_send(&ports[port].link, &a, seq);
}

void Pmr171Oproto_UpdateState(int port, uint8_t state, uint8_t reason) { upd_state_to(port, -1, state, reason, 0, NULL); }

static void upd_hash_poll(void)
{
    uint8_t out[32];
    if (upd_hash.busy && su_hash_step(&upd_hash, upd_flash_at, NULL, SU_HASH_STEP, out) == 1)
        upd_state_to(upd_hash_port, upd_hash_seq, OPROTO_UPD_IDLE, 0, upd_hash.size, out);
}
static int menu_port = -1;               /* the port changing a menu row right now */
int Pmr171Oproto_MenuPort(void) { return menu_port; }
static int text_port = -1;   /* mode-row-push: the port whose SET_TEXT runs now */
int Pmr171Oproto_AskPort(void) { return menu_port >= 0 ? menu_port : text_port; }
int Pmr171Oproto_InControl(int port) { return inited && port >= 0 && port < OP_PORTS && ports[port].link.hello && ports[port].ctl.access == OPA_CONTROL; }
/* in control now, and no line drop seen that the next pass has yet to act on */
int Pmr171Oproto_Holds(int port) { return Pmr171Oproto_InControl(port) && ports[port].ctl.lines == (port == 0 ? op_lines : bt_drops); }
int Pmr171Oproto_PortClaimed(void)  { return rts.hello; }
int Pmr171Oproto_UsbGrantNow(void)  { return inited && opctl_grant_now(&ports[0].ctl, HAL_GetTick()); }

/* ---- sending: never waits ---------------------------------------------- */
static uint32_t cdc_room(void)
{
    return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED ? CDC_Tx_Free() : 0;
}

/* Bluetooth's room: its transmit ring; USB's: the CDC buffer. */
static uint32_t port_room(void)
{
    return P == &ports[1] ? Pmr171Bt_TxFree() : cdc_room();
}

static void link_send(void *ctx, const uint8_t *frame, size_t n)
{
    if (ctx == &ports[1]) {
        (void)Pmr171Bt_Send(frame, (uint32_t)n);   /* whole or not at all */
        return;
    }
    if (n <= cdc_room())                    /* a reply that can't fit would overwrite the ring */
        CDC_Transmit_FS((uint8_t *)frame, (uint16_t)n);
}

/* The port's room, so oproto_link_send says when a frame didn't go (link-fix). */
static size_t link_room(void *ctx)
{
    return ctx == &ports[1] ? Pmr171Bt_TxFree() : cdc_room();
}

/* A stream frame goes only when it fits with room left for replies. */
static bool stream_fits(size_t n)
{
    return port_room() >= n + OP_RESERVE;
}

/* CHAN_READ's frames (link-fix): one CHAN at a time, built when the port has room for it. */
static uint8_t chan_buf[OPROTO_PAYLOAD_MAX];
static bool chan_item(void *ctx, uint16_t i, struct oproto_msg *m)
{
    const struct oproto_link *l = &((struct op_port *)ctx)->link;
    const size_t cap = l->client_max > 2u && l->client_max - 2u < sizeof chan_buf ? l->client_max - 2u : sizeof chan_buf;
    return memmap_chan_get(i, chan_buf, cap, m) == OPE_OK;
}
static void chan_last(void *ctx, uint16_t end, struct oproto_msg *m)
{
    (void)ctx;
    m->type = OP_CHAN_END;
    m->u.chan_end.next = end;
}

/* CHAN_INFO and CHAN_SET: this model's receive range (the tuning table, keyed by the model). */
static struct memmap_chan_limits chan_limits(void)
{
    const rfp_tune_limits_t t = Pmr171Tune_Limits();
    struct memmap_chan_limits lim;
    memset(&lim, 0, sizeof lim);
    lim.n_ranges = 1;
    lim.range[0].lo_hz = t.lo_hz;
    lim.range[0].hi_hz = t.hi_hz;
    return lim;
}

static void send_error_why(uint8_t code, uint8_t type, uint8_t seq, uint8_t detail)
{
    struct oproto_msg e = { .type = OP_ERROR };
    e.u.error.code = code; e.u.error.about_type = type; e.u.error.about_seq = seq; e.u.error.detail = detail;
    oproto_link_send(&P->link, &e, seq);
}
static void send_error(uint8_t code, uint8_t type, uint8_t seq) { send_error_why(code, type, seq, 0); }
/* fix-66-4 (Q10): a table row's ERROR 3 says why (protocol.md, ERROR codes); taken before each set too */
static uint8_t set_why(int e) { const uint8_t w = Pmr171UiApps_LinkWhy(NULL); return e == 3 ? w : 0u; }

void Pmr171Oproto_SendError(int port, uint8_t code, uint8_t type, uint8_t seq)
{
    if (!inited || port < 0 || port >= OP_PORTS || !ports[port].link.hello) return;
    struct oproto_msg e = { .type = OP_ERROR };
    e.u.error.code = code; e.u.error.about_type = type; e.u.error.about_seq = seq;
    oproto_link_send(&ports[port].link, &e, seq);
}

/* ctl-tune: a start taken from this port, refused at the next tick (the radio changed in between): told as the answer
   to its TUNER_CTL would have been */
static uint8_t tune_seq[OP_PORTS];
static bool    tune_asked[OP_PORTS];   /* its tune was asked for by TUNER_CTL, not by a key press: a refusal is answered */
static int8_t  key_port;               /* the port the last KEY came from */
int Pmr171Oproto_KeyPort(void) { return key_port; }
/* b11-fix: that port, whose long press of TUNE is about to start a tune: its refusal is the screen's alone */
int Pmr171Oproto_KeyTunes(void)
{
    tune_asked[key_port] = false;
    return key_port;
}
void Pmr171Oproto_TuneRefused(int port, int why)
{
    if (!inited || port < 0 || port >= OP_PORTS || !ports[port].link.hello || !tune_asked[port]) return;
    struct op_port *const was = P;
    P = &ports[port];
    send_error_why((uint8_t)(why >> 8), OP_TUNER_CTL, tune_seq[port], (uint8_t)why);
    P = was;
}

/* ---- state, through UHSDR's own fields and calls --------------------------- */
static uint32_t freq_delta(void)
{
    if (ts.xlat == 0 && ts.tx_audio_source == TX_AUDIO_DIGIQ)
        return (uint32_t)AudioDriver_GetTranslateFreq();
    return 0;
}

static VfoReg *other_vfo(void)
{
    return &vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode];
}

static uint8_t mode_out(void)
{   /* cat-modes: by the shared rule; DIGI's side as 6 (LSB) or 7, as STATE_SET takes it */
    struct cat_rsel s;
    Pmr171Cat_ModeNow(ts.dmod_mode, &s);
    return Pmr171Cat_CwCode(1, is_vfo_b(), cat_rsel_to_link(&s));   /* cat-b9: CW by the code STATE_SET named it by */
}

int32_t Pmr171UiKeys_XitHz(void);   /* pmr171_uikeys_glue.c (dead-keys) */
/* ctl-vfo-2: the frequency a key-up checks and keys from this dial value: RadioManagement_SwitchTxRx adds R/X's
   XIT (txp_tx_hz) and then clamps to the tuning range (radio_management.c, dead-keys and tx-fix), before every TX check */
static uint32_t keyup_hz(uint32_t dial)
{
    if (ts.txrx_mode == TRX_MODE_TX)   /* on the air: the key-up put XIT, the clamp and in split the TX VFO in it */
        return df.tune_new;
    return Pmr171Tune_Clamp(txp_tx_hz(dial, Pmr171UiKeys_XitHz()));
}

/* full-power: STATE's held, worked out four times a second: STATE is filled at every pass of the main loop */
static struct { uint32_t at, hz; uint8_t by; int8_t c; } held_was;
static void fill_held(struct oproto_state *s)
{
    const uint32_t now = HAL_GetTick();
    if (held_was.hz != s->tx_hz || now - held_was.at >= 250u)
    {
        held_was.at = now;
        held_was.hz = s->tx_hz;
        held_was.by = Pmr171EepromCal_HeldBy(s->tx_hz, &held_was.c);
    }
    s->held = held_was.by;
    s->held_c = held_was.c;
}

static void fill_state(struct oproto_state *s)
{
    memset(s, 0, sizeof *s);
    s->rx_hz = df.tune_new + freq_delta();
    s->tx_hz = is_splitmode() ? keyup_hz(other_vfo()->dial_value) : keyup_hz(df.tune_new) + freq_delta();   /* ctl-vfo-2: what a key-up keys */
    s->mode = mode_out();
    s->flags = (ts.txrx_mode == TRX_MODE_TX ? 1u : 0u) | (is_splitmode() ? 2u : 0u)
             | (is_vfo_b() ? 4u : 0u) | (RadioManagement_IsTxDisabled() ? 8u : 0u)
             | (pmr171_region_lock ? 16u : 0u);
    if (ts.filter_path < AUDIO_FILTER_PATH_NUM)
        s->filter_hz = FilterInfo[FilterPathInfo[ts.filter_path].id].width;
    s->power_dw = RadioManagement_PowerLevels() != &mchf_power_levelsInfo ? Pmr171EepromCal_PwrSetDw(s->tx_hz)   /* watts-power: the watts set, 0 by step; vu-watts: the band's own */
                : ts.power > 0 ? (uint16_t)(ts.power / 100) : 0;
    s->power_step = RadioManagement_PowerStepUse(RadioManagement_PowerStepSet());   /* power-steps (1.6): the step set, 0 not steps; tuner-floor: raised to the floor */
    s->step_top = RadioManagement_PowerStepTopIn(0);   /* steps-30-fix: the picker's tops, 0 not steps */
    s->step_fm_top = RadioManagement_PowerStepTopIn(1);
    s->rit_hz = (int16_t)(ts.rit_value * 20);          /* vfo-keep: as RadioManagement adds it on receive */
    s->xit_hz = (int16_t)Pmr171UiKeys_XitHz();         /* vfo-keep: R/X's XIT, added at key-up */
    fill_held(s);       /* full-power: why the power is under what is set; pushed when it changes */
}

static void send_state(int seq)
{
    struct oproto_msg m = { .type = OP_STATE };
    fill_state(&m.u.state);
    P->last_state = m.u.state;          /* without the five below: the supply moves them, and STATE is pushed when it differs */
    if (Pmr171EepromCal_WattsHere())    /* watts-app */
    {
        Pmr171EepromCal_LinkDw(m.u.state.tx_hz, &m.u.state.drive_dw, &m.u.state.top_dw);
        Pmr171Tuner_PowerLimits(m.u.state.tx_hz, &m.u.state.trip_dw, &m.u.state.tune_dw);
        if ((m.u.state.drive_dw != 0u || m.u.state.top_dw != 0u) && !Pmr171EepromCal_PwrRead())
            m.u.state.flags |= OPROTO_STATE_ABOUT;      /* watts-join: as the radio's screens say "about" */
    }
    oproto_link_send(&P->link, &m, seq);
}

/* ---- the radio's side of opctl --------------------------------------------- */
static uint8_t tx_policy(void *ctx, uint32_t hz)
{
    (void)ctx;
    /* hz is keyup_hz's (radio(), opctl's one caller): the TX VFO, XIT and the clamp are in it, so nothing is added here */
    return (uint8_t)Pmr171TxPolicy_Check(hz, ts.dmod_mode);   /* its numbers are the wire's, 70 and 76 (V/UHF's modes) too */
}

static uint8_t tx_protect(void *ctx)
{
    (void)ctx;
    const int why = Pmr171TxProtect_KeyUp();
    /* link-chan-txoff: the channel in use has its TX off: the reply says so (64), and the screen as before. A scan or a
     * change not applied yet names another channel, or none, by the key-up: left to the key-up's own check */
    if (why != 0 || Pmr171ChanUi_KeyUpWait())
        return (uint8_t)why;
    /* TX lock and the TX policy's other reasons come first in the reply, so nothing else is noted on the screen then */
    const uint32_t hz = txp_tx_hz(RadioManagement_GetTXDialFrequency(), Pmr171UiKeys_XitHz());
    if (Pmr171TxPolicy_Check(hz, ts.dmod_mode) != TXP_OK)
        return 0;
    if (Pmr171ChanUi_TxOff()) {
        Pmr171TxRefuse_Note(TXR_CHAN_TX_OFF);
        return txr_wire(TXR_CHAN_TX_OFF);
    }
    /* spur-guard: 10 m or 6 m: the same, at the frequency that would go out (split's, with XIT) */
    if (Pmr171TxCarrier_SpurRefused(hz)) {
        Pmr171TxRefuse_Note(TXR_SPUR);
        return txr_wire(TXR_SPUR);
    }
    return 0;
}

static void radio(struct opctl_radio *r)
{
    /* fix-368-3: a carrier (TUNE, a tune, the sweep) is no other source: the link's PTT stops it, as CAT's does, and is
     * on the air once it has ended. Until then that carrier's TX isn't the link's either */
    /* app-hand: nor is TX that another holder has just let go, the release asked for and not yet taken: a PTT on in that
     * pass is asked every check and holds the over from there, as CAT's does. A stop is no release (LettingGo), and it is
     * free only while nobody else holds TX or has asked since: a release under another's PTT waits for that one's end */
    const bool let_go = RadioManagement_LettingGo() && !ts.ptt_req && !CatDriver_CatPttActive() && !Board_PttDahLinePressed();
    const bool own = Pmr171PttStop_ProgramWaits() || (!P->ctl.ptt && (Pmr171PttStop_Carrier() || let_go));
    r->on_air = Pmr171PttStop_OnAir();   /* fix-368-4: another question: may the dial move */
    r->tx = ts.txrx_mode == TRX_MODE_TX && !own;
    r->tx_req = ts.ptt_req && !own;
    r->tx_disabled = RadioManagement_IsTxDisabled();
    r->split = is_splitmode();
    r->rx_hz = keyup_hz(df.tune_new);              /* ctl-vfo-2: with XIT, as the key-up checks it */
    r->tx_hz = keyup_hz(other_vfo()->dial_value);
    r->policy = tx_policy;
    r->protect = tx_protect;
    r->ctx = NULL;
}

static void run(uint8_t tx)
{
    if (tx == OPCTL_TX_ON) {
        Pmr171Ptt_LinkPress();               /* a link's PTT stops any automatic send first */
        RadioManagement_Request_TxOn();      /* the TX check again, in RadioManagement_SwitchTxRx */
    } else if (tx == OPCTL_TX_OFF)
        RadioManagement_Request_TxOffCmd();
}

/* The nearest of UHSDR's filter paths for the mode, as the encoder would select it. */
static void set_filter(uint32_t hz)
{
    const uint16_t fmode = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);
    uint8_t best = 0;
    uint32_t best_d = UINT32_MAX;
    for (uint8_t p = 1; p < AUDIO_FILTER_PATH_NUM; p++) {   /* 0 is "none" in the path memory */
        if (!AudioFilter_IsApplicableFilterPath(PATH_ALL_APPLICABLE, fmode, p))
            continue;
        const uint32_t w = FilterInfo[FilterPathInfo[p].id].width;
        const uint32_t d = w > hz ? w - hz : hz - w;
        if (d < best_d) { best_d = d; best = p; }
    }
    if (best == 0 || best == ts.filter_path)
        return;
    ts.filter_path_mem[fmode][0] = best;    /* the path the chain takes as last used */
    AudioDriver_SetProcessingChain(ts.dmod_mode, false);
    UiDriver_UpdateDisplayAfterParamChange();
}

/* false: refused with an ERROR, nothing changed */
static bool set_state(const struct oproto_msg *m, uint8_t seq)
{
    const uint8_t mask = m->u.state_set.mask;
    const struct oproto_state *v = &m->u.state_set.v;
    struct opctl_radio r;
    radio(&r);
    if ((mask & (OPROTO_SET_RX | OPROTO_SET_TX | OPROTO_SET_MODE)) && !opctl_may_retune(&P->ctl, &r)) {
        send_error(OPE_BUSY, m->type, seq);  /* never while keyed: TX would move past the key-up's check */
        return false;
    }
    /* fix-374-2: before a scan's end: split on, a channel's own only for a TX frequency alone (STATE told it) */
    const bool sp = Pmr171ChanUi_SplitSet() || (!(mask & OPROTO_SET_RX) && is_splitmode());
    const uint8_t by = (mask & OPROTO_SET_BY) ? m->u.state_set.by : OPROTO_BY_PROGRAM;   /* app-hand: a person's tap, or a program */
    struct cat_rsel sm;
    Pmr171Cat_ModeNow(ts.dmod_mode, &sm);
    if ((mask & OPROTO_SET_RX) && v->rx_hz > freq_delta())   /* scan-remote-stop: before the set; a refused one ends no scan */
        (void)Pmr171ChanUi_RemoteSet(v->rx_hz - freq_delta());
    else if ((mask & OPROTO_SET_MODE) && cat_rsel_from_link(v->mode, &sm) && Pmr171Cat_ModeTaken(&sm))
        (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_MODE);
    if ((mask & OPROTO_SET_RX) && v->rx_hz > freq_delta()) {
        Pmr171ChanUi_FreqMoved(df.tune_new, v->rx_hz - freq_delta());   /* chan-txoff (review-251b R1): only a real move */
        Pmr171ModeKey_Hand(by != OPROTO_BY_PROGRAM);
        if (by == OPROTO_BY_DIAL)
            Pmr171UiKeys_TuneDial(v->rx_hz - freq_delta());
        else
            Pmr171UiKeys_TuneBand(v->rx_hz - freq_delta());   /* dial-fix: as a typed frequency, the band with it */
        Pmr171ChanUi_RemoteApply();   /* before this message's TX frequency, mode and power, and the next one's */
        Pmr171ModeKey_Hand(0);
    }
    if ((mask & OPROTO_SET_TX) && (sp || is_splitmode()))
        Pmr171ChanUi_RemoteB(v->tx_hz, sp);             /* without split TX is RX */
    if (mask & OPROTO_SET_MODE) {
        struct cat_rsel s;   /* cat-modes: CAT 0x0A's rule: AM, NFM with the I/Q shift, USB/LSB not held to the auto side */
        Pmr171Cat_ModeNow(ts.dmod_mode, &s);
        Pmr171ModeKey_Hand(by != OPROTO_BY_PROGRAM);
        if (ts.txrx_mode != TRX_MODE_TX && cat_rsel_from_link(v->mode, &s)) {
            if (Pmr171Cat_ModeApply(&s, 1))
                UiDriver_UpdateDisplayAfterParamChange();
            Pmr171Cat_CwTold(1, is_vfo_b(), v->mode);
        }
        Pmr171ModeKey_Hand(0);
    }
    if ((mask & OPROTO_SET_FILTER) && ts.txrx_mode != TRX_MODE_TX)
        set_filter(v->filter_hz);           /* STATE answers with the path's own width */
    const int in_steps = RadioManagement_PowerLevels() != &mchf_power_levelsInfo;   /* tx-review-5 finding 5: by the table */
    /* watts-power: in steps, the watts or the step: which one, against the STATE last told (docs/protocol.md) */
    const wattset_link_t pick = !in_steps ? WATTSET_LINK_STEP
        : wattset_link_pick((mask & OPROTO_SET_STEP) != 0, v->power_step, (mask & OPROTO_SET_POWER) != 0, v->power_dw,
                            P->last_state.power_step, P->last_state.power_dw);
    if (pick == WATTSET_LINK_WATTS && Pmr171EepromCal_RemotePwrW(v->power_dw) != NULL) {
        send_error(OPE_BAD_VALUE, m->type, seq);    /* the power stays; what came before it in the message is set */
        return false;
    }
    if ((mask & OPROTO_SET_STEP) && in_steps && pick == WATTSET_LINK_STEP) {   /* fix-374-2: a running scan ends first; the step held as the setter holds it */
        const uint8_t top = RadioManagement_PowerStepTop(), st = v->power_step < 1u ? 1u : v->power_step > top ? top : v->power_step;
        Pmr171ChanUi_RemoteWill(PMR171_RK_POWER, (uint8_t)(PMR171_POWER_STEPS - st));
    }
    if ((mask & OPROTO_SET_STEP) && pick == WATTSET_LINK_STEP)   /* pa-panel: the setter the PA panel shares; it holds the step to the model's 1-PMR171_POWER_STEPS */
        (void)RadioManagement_SetPowerStep(v->power_step);   /* steps-usb: 26-30 as the radio's keys set them (radio-rx-3 R4 read 25) */
    if ((mask & OPROTO_SET_POWER) && !in_steps) {   /* power-steps: UHSDR's nearest level */
        uint32_t best = 0;
        int32_t best_d = INT32_MAX;
        for (uint32_t i = 0; i < mchf_power_levelsInfo.count; i++) {
            int32_t d = mchf_power_levelsInfo.levels[i].mW - (int32_t)v->power_dw * 100;
            if (d < 0) d = -d;
            if (d < best_d) { best_d = d; best = i; }
        }
        Pmr171ChanUi_RemoteWill(PMR171_RK_POWER, (uint8_t)best);
        RadioManagement_SetPowerLevel(ts.band, (power_level_t)best);
    }
    return true;
}

/* ctl-vfo: VFO_CTL through the code the radio's own keys run: A/B (UK_A_SWAP_AB), A=B (A/B held,
   UK_A_COPY_AB), SPLIT (UK_A_SPLIT: CAT's setter) and R/X's RIT and XIT (CAT's setters, 20 Hz steps). Each moves
   the RX or TX frequency, so none while keyed or a key-up is asked on any route (ERROR 7), as a scan's start, nor with
   a send in hand between two key-ups (typed CW, a beacon, FT8 before its slot): its next one keys on the dial, split
   and XIT of that moment, and RIT picked turns XIT off. A key-up
   in split or with XIT is checked later by RadioManagement_SwitchTxRx on the frequency it keys, as any key-up.
   false: refused with an ERROR, nothing changed.  ctl-vfo-2: A=B is also refused whenever the A=B key's own test
   refuses it (a tune, CAT, Bluetooth or another port's PTT, VOX holding), so the app never hears done for no copy */
int UiDriver_AbCopyKeyed(void);   /* ui_driver.c: its bool is an int (uhsdr_types.h), and this file has <stdbool.h> by now */
static int16_t vfo_steps(int16_t hz)   /* to UHSDR's 20 Hz steps, the nearest, as uikeys.c uk_rx_hz */
{
    return (int16_t)(hz >= 0 ? (hz + 10) / 20 : -((-hz + 10) / 20));
}

static bool vfo_ctl(const struct oproto_msg *m, uint8_t seq)
{
    struct opctl_radio r;
    radio(&r);
    if (!opctl_may_retune(&P->ctl, &r) || Pmr171TxRefuse_Keyed() || Pmr171PttStop_Sending()) {
        send_error(OPE_BUSY, m->type, seq);
        return false;
    }
    const uint8_t what = m->u.vfo_ctl.action;
    const bool swap = what == OPROTO_VFO_SWAP || (what == OPROTO_VFO_A && is_vfo_b()) || (what == OPROTO_VFO_B && !is_vfo_b());
    /* a scan, or a channel's settings not yet applied: the radio's swap and A=B refuse, with a note on its screen only */
    if ((what == OPROTO_VFO_COPY && UiDriver_AbCopyKeyed()) || ((swap || what == OPROTO_VFO_COPY) && Pmr171ChanUi_AbBusy())) {
        send_error(OPE_BUSY, m->type, seq);
        return false;
    }
    const int16_t v = m->u.vfo_ctl.value;
    switch (m->u.vfo_ctl.action) {
    case OPROTO_VFO_SWAP:  UiDriver_Pmr171Action(P171_UA_SWAP); break;
    case OPROTO_VFO_A:     if (is_vfo_b()) UiDriver_Pmr171Action(P171_UA_SWAP); break;
    case OPROTO_VFO_B:     if (!is_vfo_b()) UiDriver_Pmr171Action(P171_UA_SWAP); break;
    case OPROTO_VFO_COPY:  UiDriver_Pmr171Action(P171_UA_COPY); break;
    case OPROTO_VFO_SPLIT: if ((v != 0) != (is_splitmode() != 0)) Pmr171Cat_SetSplit(v != 0); Pmr171MainView_Refresh(); break;
    case OPROTO_VFO_RIT:   Pmr171UiKeys_SetRit(vfo_steps(v)); Pmr171MainView_Refresh(); break;
    case OPROTO_VFO_XIT:   Pmr171UiKeys_SetXit(vfo_steps(v)); Pmr171MainView_Refresh(); break;
    default:               send_error(OPE_BAD_VALUE, m->type, seq); return false;   /* the decoder refuses it first */
    }
    return true;
}

/* ---- the operator's panel: the prompt, and the notice when control is taken back ---- */
#define OP_PANEL_ROWS 42   /* panel_draw's three lines, 14 rows apart */
static void panel_draw(uint8_t what, bool show, const struct op_port *p)
{
    char line[OPROTO_NAME_MAX + 24];
    const uint16_t x = sd.Slayout->full.x, y = sd.Slayout->full.y + 4, w = sd.Slayout->full.w;
    const uint16_t fg = show ? Yellow : Black;
/* each line centred over the scope in our font (legacy-fonts; UHSDR's 8x12 bold before), on black */
#define PANEL_LINE(dy, s, c) Pmr171Font_PrintCentered(x, (uint16_t)(y + (dy)), w, (s), (c), Black, P171_FONT_13)
    if (what == 3) {                        /* a Bluetooth connection's first mic PTT, CAT set or KISS frame */
        PANEL_LINE(0, "Allow this Bluetooth device", fg);
        PANEL_LINE(14, "to control and transmit?", fg);
        PANEL_LINE(28, "RIGHT: allow   LEFT: refuse", show ? White : Black);
    } else if (what == 1) {
        strcpy(line, "Allow ");
        strcat(line, p->client[0] ? p->client : "a client");
        strcat(line, p == &ports[1] ? " on Bluetooth" : " on USB");
        PANEL_LINE(0, line, fg);
        PANEL_LINE(14, "to control and transmit?", fg);
        PANEL_LINE(28, "RIGHT: allow   LEFT: refuse", show ? White : Black);
    } else {
        PANEL_LINE(0, p == &ports[1] ? "Bluetooth control taken back" : "USB control taken back", fg);
        PANEL_LINE(14, "the link is listen-only", show ? White : Black);
    }
}
#undef PANEL_LINE

static void panel_poll(uint32_t now)
{
    if (notice && now - notice_ms >= OP_NOTICE_MS)
        notice = false;
    struct op_port *asking = NULL;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].ctl.prompt != OPCTL_PROMPT_NONE)
            asking = &ports[i];             /* one at a time (opctl_share) */
    const bool mic = !asking && Pmr171Bt_MicAsking();   /* a port's prompt first */
    const uint8_t want = asking ? 1 : mic ? 3 : notice ? 2 : 0;
    static bool told;
    if (Pmr171Update_Up())   /* stock-back-4: the update's question or notice has the screen and the keys: this one waits, and its
                              * answer counts from when it is drawn after it */
    {
        if (shown_what) { shown_what = 0; Pmr171Scope_Overlay(0, 0); }
        return;
    }
    if (Pmr171ChanUi_ListUp())   /* chan-draw: the channels list has the keys, so no question draws over it: its line says one waits */
    {
        if ((want == 1 || want == 3) && !told) { UiDriver_LcdBlankingStartTimer(); Pmr171ChanUi_Note("A link asks to transmit: close the list"); }
        told = want == 1 || want == 3;
        if (shown_what) { shown_what = 0; Pmr171Scope_Overlay(0, 0); }
        return;
    }
    told = false;
    struct op_port *const who = asking ? asking : mic ? &ports[1] : notice_port;
    if (shown_what && (shown_what != want || shown_port != who)) {
        panel_draw(shown_what, false, shown_port);
        shown_what = 0;
        Pmr171Scope_Overlay(0, 0);   /* the prompt's rows back to the scope (the photos of 9 Dec: black boxes left) */
    }
    if (want && (shown_what != want || now - panel_ms >= 250u)) {   /* the scope draws over it */
        Pmr171Scope_Overlay(sd.Slayout->full.y + 4, sd.Slayout->full.y + 4 + OP_PANEL_ROWS);   /* the scope draws under it, not over it */
        panel_draw(want, true, who);
        shown_what = want;
        shown_port = who;
        panel_ms = now;
        if (want == 1 || want == 3)
            UiDriver_LcdBlankingStartTimer();   /* a dark screen lights when a prompt shows, and stays lit while it asks */
        if (want == 1)
            opctl_shown(&asking->ctl, now);  /* a key press must begin after this (opctl.h) */
        else if (want == 3)
            Pmr171Bt_MicShown(now);          /* the same guard (btmod.h) */
    }
}

/* link-stops: the FT8, JS8 or KEYER clip a port's client started, by a message or by a KEY on the panel's screen, ends with
 * its session or its control, as its WSPR beacon does: asked here too, as a new session may be in control before their next tick */
static void link_key_gone(int port);
void Pmr171Acall_LinkGone(int port);       /* pmr171_acall_glue.c */
void Pmr171Hell_LinkGone(int port);        /* pmr171_hell_glue.c */
void Pmr171Olivia_LinkGone(int port);      /* pmr171_olivia_glue.c */
static void runs_gone(int port)
{
    link_key_gone(port);                   /* first: a key of its own still on its way starts nothing more */
#ifndef PMR171_RX_ONLY
    Pmr171Ft8_LinkGone(port);
    Pmr171Js8_LinkGone(port);
    Pmr171Keyer_LinkGone(port);
    Pmr171Acall_LinkGone(port);
    Pmr171CwText_LinkGone(port);           /* the CW beacon, and text it typed in CW, RTTY or PSK */
    Pmr171Hell_LinkGone(port);
    Pmr171Olivia_LinkGone(port);
#endif
}

/* A key for opctl; the panel says so when the operator took control back. */
static bool key_in(uint8_t key, uint32_t press_ms, bool hold, uint32_t now)
{
    bool any = false;
    for (int i = 0; i < OP_PORTS; i++) {    /* only one port can be asking or in control */
        bool used = false;
        P = &ports[i];
        const uint8_t was = P->ctl.access;
        const uint8_t tx = opctl_key(&P->ctl, &P->link, key, press_ms, hold, now, &used);
        if (tx == OPCTL_TX_OFF)
        {
            CatDriver_DropPtt();            /* a take-back: a CAT key-up ends with the link's */
        }
        run(tx);
        if (was == OPA_CONTROL && P->ctl.access == OPA_LISTEN) {
            Pmr171WsprTx_LinkGone(i);
            runs_gone(i);
            notice = true;
            notice_ms = now;
            notice_port = P;
            RadioManagement_TailStop();     /* let go a moment before: its last words end too */
        }
        any = any || used;
    }
    return any;
}

int Pmr171Oproto_Key(uint32_t button)
{
    const uint8_t k = button == OP_KEY_ALLOW ? OPCTL_KEY_ALLOW : button == OP_KEY_REFUSE ? OPCTL_KEY_REFUSE : 0;
    if (!inited || k == 0)
        return 0;
    if (!Pmr171Keys_FromPanel(k == OPCTL_KEY_ALLOW ? KEY_RIGHT : KEY_LEFT))
        return 0;                           /* the link's own LEFT or RIGHT: a plain key, never the prompt's */
    const uint32_t now = HAL_GetTick();
    if (shown_what == 3)                    /* the mic's prompt is up, no port's */
        return Pmr171Bt_MicAnswer(k == OPCTL_KEY_ALLOW, key_down_ms, ks.press_hold, now) ? 1 : key_in(k, key_down_ms, ks.press_hold, now) ? 1 : 0;
    return key_in(k, key_down_ms, ks.press_hold, now) ? 1 : 0;
}

int Pmr171Oproto_LinkState(int port, const char **client)
{
    if (!inited || port < 0 || port >= OP_PORTS)
        return 0;
    const struct op_port *p = &ports[port];
    if (client)
        *client = p->client;
    return (p->link.hello ? 1 : 0) | (p->link.hello && p->ctl.access == OPA_CONTROL ? 2 : 0) |
           (p->ctl.prompt != OPCTL_PROMPT_NONE ? 4 : 0);
}

/* Our key glue's short press of RIGHT (allow) or LEFT: since ui-keys these keys reach UHSDR's
 * key handling (Pmr171Oproto_Key) no more. As there, only the panel's own press counts, never
 * a link's LEFT or RIGHT; the prompt's guard (OPCTL_KEY_GUARD_MS after it was drawn) is
 * checked against when the key glue saw the press begin. */
int Pmr171Oproto_PanelKey(int allow)
{
    const uint8_t k = allow ? OPCTL_KEY_ALLOW : OPCTL_KEY_REFUSE, code = allow ? KEY_RIGHT : KEY_LEFT;
    uint32_t began;
    if (!inited)
        return 0;
    if (!Pmr171Keys_FromPanel(code) || !Pmr171Keys_Began(code, &began))
        return 0;                           /* the link's own LEFT or RIGHT: a plain key, never the prompt's */
    const uint32_t now = HAL_GetTick();
    if (shown_what == 3)                    /* the mic's prompt is up, no port's */
        return Pmr171Bt_MicAnswer(allow, began, 0, now) ? 1 : key_in(k, began, false, now) ? 1 : 0;
    return key_in(k, began, false, now) ? 1 : 0;
}

/* A prompt is on the panel (a port's or the Bluetooth mic's): the key glue gives it the radio's
 * short RIGHT and LEFT before the menu, a mode's screen or the apps screens. */
int Pmr171Oproto_Asking(void)
{
    return inited && (shown_what == 1 || shown_what == 3);
}

void Pmr171Oproto_TxRefused(uint8_t txcheck)
{
    if (!inited)
        return;
    for (int i = 0; i < OP_PORTS; i++) {
        P = &ports[i];
        run(opctl_refused(&P->ctl, &P->link, txcheck, HAL_GetTick()));   /* nothing on a port not keyed */
    }
}

void Pmr171Oproto_TxRefusedAll(uint8_t txcheck, int listeners)
{
    if (!inited)
        return;
    for (int i = 0; i < OP_PORTS; i++) {
        P = &ports[i];
        if (P->ctl.ptt)
            run(opctl_refused(&P->ctl, &P->link, txcheck, HAL_GetTick()));
        else if (listeners && P->link.hello)   /* not keyed: told, nothing else changes */
            oproto_link_ptt_result(&P->link, -1, false, OPP_TX_CHECK, txcheck, HAL_GetTick());
    }
}

static void on_ptt_drop(void *ctx, struct oproto_link *l, uint8_t reason)
{
    (void)l;
    P = ctx;
    run(opctl_drop(&P->ctl, reason));
}

static void ctl_msg(struct oproto_link *l, uint8_t seq, const struct oproto_msg *m, uint32_t now)
{
    struct opctl_radio r;
    radio(&r);
    const uint8_t tx = opctl_msg(&P->ctl, l, seq, m, &r, now);
    run(tx);
    if (tx == OPCTL_TX_OFF && m->type == OP_PTT)   /* the PTT let go; every other end of the link's TX is at once */
        RadioManagement_Released(P == &ports[1] ? 1u + CAT_IF_BT : 1u + CAT_IF_USB);
}

/* ---- keys and settings from the link ---------------------------------------- */
/* KEY's ids (oproto.h) to the stock key codes the scan reports (firmware/keys). */
static int key_code(uint8_t k)
{
    if (k <= 9u) return KEY_DIGIT0 + k;
    switch (k) {
    case OPKEY_MODE: return KEY_MODE;   case OPKEY_BAND: return KEY_BAND;   case OPKEY_RF: return KEY_RF;
    case OPKEY_BW: return KEY_BW;       case OPKEY_AF: return KEY_AF;       case OPKEY_PA: return KEY_PA;
    case OPKEY_MENU: return KEY_MENU;   case OPKEY_UP: return KEY_UP;       case OPKEY_DOWN: return KEY_DOWN;
    case OPKEY_LEFT: return KEY_LEFT;   case OPKEY_RIGHT: return KEY_RIGHT;
    case OPKEY_KNOB: return KEY_KNOB;   /* dial-fix-2: the knob press, as the panel's */
    default: return -1;
    }
}

/* link-keys: the port's held KEY_DONE, sent now with its KEY's seq */
static void keydone_flush(struct op_port *pt)
{
    struct oproto_msg m;
    uint8_t seq;
    if (oproto_keydone_take(&pt->kd, &m, &seq))
        oproto_link_send(&pt->link, &m, seq);
}

/* link-keys: the port's held KEY_DONE has its key's effect behind it: the scan has given the
 * key's event and the key queue has applied it (review-fixes-2) */
static bool keydone_due_now(const struct op_port *pt)
{
    const uint8_t s = Pmr171Keys_LinkScan();
    return oproto_keydone_due(&pt->kd, lk_turn + Pmr171Keys_LinkStepsLeft(),
                              lk_code == KEYS_NONE && !(s & PMR171_LINK_BUSY), (s & PMR171_LINK_LONG) != 0,
                              Pmr171UiKeys_Queued());
}

static void link_keys_off(void)
{
    for (int i = 0; i < OP_PORTS; i++) {
        if (keydone_due_now(&ports[i])) {   /* its key has acted: KEY_DONE, not ERROR 7 (review-fixes-2) */
            keydone_flush(&ports[i]);
            continue;
        }
        struct oproto_msg m;                /* link-keys: a held KEY_DONE whose key was let go unused: ERROR 7 */
        uint8_t seq;
        if (oproto_keydone_take(&ports[i].kd, &m, &seq))
            Pmr171Oproto_SendError(i, 7u, OP_KEY, seq);
    }
    lk_code = KEYS_NONE;
    lk_turn = 0;
    Pmr171Keys_LinkForget();                /* let go is no press: what the scan has of it goes too */
}

/* A HELLO on pt: the last session's held KEY_DONE has no one to go to, and goes unsent
 * (review-fixes-2); a port in control lets go of its key */
static void link_keys_hello(struct op_port *pt, bool control)
{
    struct oproto_msg m;
    uint8_t seq;
    (void)oproto_keydone_take(&pt->kd, &m, &seq);
    if (control)
        link_keys_off();
}

/* Each pass: a press's end or a hold's 5 s, the update's question and the end of control let
 * the link's key go; each KEY_DONE goes once its key has acted */
static void link_keys_poll(uint32_t now, bool held)
{
    if (lk_code != KEYS_NONE && (int32_t)(now - lk_until) >= 0)
        lk_code = KEYS_NONE;                /* a press's end, or a hold's 5 s */
    if (Pmr171Update_Up())
        link_keys_off();                    /* the update's question: a held link key is let go */
    if (!held)
        link_keys_off();                    /* control ended: let go now */
    for (int i = 0; i < OP_PORTS; i++)
        if (keydone_due_now(&ports[i]))
            keydone_flush(&ports[i]);
}

/* For the key scan (pmr171_keys_glue.c): the link's key as a pressed code, and its turns. */
uint32_t Pmr171Oproto_LinkKeys(void) { return lk_code == KEYS_NONE ? 0 : 1ul << lk_code; }
int32_t  Pmr171Oproto_LinkTurn(void) { const int32_t t = lk_turn; lk_turn = 0; return t; }

/* MENU_ITEMs and pushes go only with room left for replies; one reply always goes. */
static int menu_send(const struct oproto_msg *m, int seq)
{
    return port_room() >= 2u * OP_RESERVE && oproto_link_send(&P->link, m, seq);
}
/* Pushes: to each port whose session reads settings (one hash, so one pass for all). */
static int push_to(const struct oproto_msg *m, int seq, int but)
{
    struct op_port *const was = P;
    int sent = 0, any = 0;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].settings_on && i != but) {
            P = &ports[i];
            any = 1;
            sent |= menu_send(m, seq);
        }
    P = was;
    return any ? sent : 1;                  /* no port to send to: nothing owed */
}
static int push_send(const struct oproto_msg *m, int seq) { return push_to(m, seq, -1); }
static int push_but(const struct oproto_msg *m, int but) { return push_to(m, -1, but); }   /* mode-row-push */
/* FT8_LIST: to each port that sent an FT8 command or reads settings; -1 when none does,
 * else whether one took it */
int Pmr171Oproto_PushFt8(const struct oproto_msg *m)
{
    struct op_port *const was = P;
    int sent = 0, any = 0;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].ft8_on || ports[i].settings_on) {
            any = 1;
            P = &ports[i];
            sent |= menu_send(m, -1);
        }
    P = was;
    return any ? sent : -1;
}
/* CRYPT_STATE, HOP_STATE: to each session past HELLO; -1 when none, 0 when one had no room */
int Pmr171Oproto_PushAll(const struct oproto_msg *m)
{
    struct op_port *const was = P;
    int sent = 1, any = 0;
    for (int i = 0; i < OP_PORTS; i++)
        if (inited && ports[i].link.hello) {
            any = 1;
            P = &ports[i];
            if (port_room() < 2u * OP_RESERVE || oproto_link_offer(&P->link, m, -1) == OPL_NOT_SENT) sent = 0;
        }
    P = was;
    return any ? sent : -1;
}
/* DECODE (0x94) and PACKET (0x98) to each session that turned on settings or FT8; -1 when none */
int Pmr171Oproto_PushDecode(const struct oproto_msg *m)
{
    struct op_port *const was = P;
    int sent = 0, any = 0;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].ft8_on || ports[i].settings_on) {
            any = 1;
            P = &ports[i];
            /* a full link waits; a record bigger than this client takes is dropped for it (link.too_big) */
            sent |= port_room() >= 2u * OP_RESERVE && oproto_link_offer(&P->link, m, -1) != OPL_NOT_SENT;
        }
    P = was;
    return any ? sent : -1;
}
static int reply_send(const struct oproto_msg *m, int seq)
{
    return oproto_link_send(&P->link, m, seq);
}
static bool tx_busy(void)
{
    return ts.txrx_mode == TRX_MODE_TX || Pmr171Oproto_PttActive();
}

/* A HOLD of this key still runs: the link holds it, or its release isn't through the key scan yet.
 * Another HOLD would join it as one long press */
static bool hold_runs(uint8_t code)
{
    return lk_hold == code && (lk_code == code || (Pmr171Keys_LinkScan() & PMR171_LINK_BUSY) != 0);
}

static void key_msg(struct oproto_link *l, uint8_t seq, const struct oproto_msg *m, uint32_t now)
{
    const uint8_t act = m->u.key.action;
    const int code = key_code(m->u.key.key);
    bool ok = true;
    if (m->u.key.key == OPKEY_ENCODER)
        ok = act == OPKA_TURN;
    else
        ok = code >= 0 && act != OPKA_TURN;
    if (!ok) { send_error(3u, m->type, seq); return; }
    if (Pmr171Update_Up()) {            /* the update's question: only the radio's own keys answer it */
        link_keys_off();
        send_error(7u, m->type, seq);
        return;
    }
    if (act == OPKA_HOLD && hold_runs((uint8_t)code)) {   /* refused, the first left as it is: its KEY_DONE and its 5 s */
        send_error(7u, m->type, seq);
        return;
    }
    key_port = (int8_t)(P - ports);
    if (act == OPKA_TURN)
        lk_turn += m->u.key.steps;
    else if (act == OPKA_PRESS || act == OPKA_HOLD) {
        lk_code = (uint8_t)code;            /* down through the scan's own debounce and long press */
        lk_hold = act == OPKA_HOLD ? (uint8_t)code : KEYS_NONE;
        lk_until = now + (act == OPKA_HOLD ? LK_HOLD_MS : keys_default_timing.debounce_ms + 100u);
    } else if (lk_code == (uint8_t)code)
        lk_code = KEYS_NONE;
    struct op_port *const pt = l == &ports[1].link ? &ports[1] : &ports[0];
    keydone_flush(pt);                      /* link-keys: an earlier KEY's answer goes first, as it stands */
    oproto_keydone_hold(&pt->kd, m->u.key.key, act, seq, now);   /* answered once applied (Pmr171Oproto_Poll) */
    if (act == OPKA_RELEASE && lk_code != KEYS_NONE && lk_code != (uint8_t)code)
        keydone_flush(pt);                  /* not the key the link holds: nothing to wait for (review-fixes-2) */
}

/* ---- messages -------------------------------------------------------------- */
/* FT8_STATE and FT8_TX to the port being served, as pushes */
static void ft8_push_state(void)
{
    struct oproto_msg a = { .type = OP_FT8_STATE };
    Pmr171Ft8_StateMsg(&a);
    oproto_link_send(&P->link, &a, -1);
    if (Pmr171Ft8_TxMsg(&a))
        oproto_link_send(&P->link, &a, -1);
#ifndef PMR171_RX_ONLY
    if (Pmr171Js8_TxMsg(&a))
        oproto_link_send(&P->link, &a, -1);
#endif
}

/* SAT_STATE (cap bit 25): to the port being served (after HELLO, on taking control) */
static void sat_push_here(void)
{
    static struct oproto_msg a;
    Pmr171Sat_State(&a);
    oproto_link_send(&P->link, &a, -1);
}

/* TUNER_STATE (cap bit 23): to the port being served (after HELLO, on taking control) */
static void tuner_push_here(void)
{
    struct oproto_msg a = { .type = OP_TUNER_STATE };
    if (Pmr171Tuner_State(&a.u.tuner_state.state, &a.u.tuner_state.band, &a.u.tuner_state.swr_x100,
                          &a.u.tuner_state.readings, &a.u.tuner_state.end))
        oproto_link_send(&P->link, &a, -1);
}

/* TUNER_STATE on a change: to every port with a session; -1 when none has one,
 * else whether each took it (room left for replies) */
int Pmr171Oproto_PushTuner(void)
{
    struct oproto_msg a = { .type = OP_TUNER_STATE };
    if (!inited || !Pmr171Tuner_State(&a.u.tuner_state.state, &a.u.tuner_state.band, &a.u.tuner_state.swr_x100,
                                      &a.u.tuner_state.readings, &a.u.tuner_state.end))
        return -1;
    struct op_port *const was = P;
    int open = 0, sent = 1;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].link.hello) {
            open = 1;
            P = &ports[i];
            sent &= menu_send(&a, -1) ? 1 : 0;
        }
    P = was;
    return open ? sent : -1;
}

/* SAT_STATE (cap bit 25) while tracking and on a change: to every port with a session; -1 when none
 * has one, else whether each took it */
int Pmr171Oproto_PushSat(void)
{
    static struct oproto_msg a;
    if (!inited) return -1;
    Pmr171Sat_State(&a);
    struct op_port *const was = P;
    int open = 0, sent = 1;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].link.hello) {
            open = 1;
            P = &ports[i];
            sent &= menu_send(&a, -1) ? 1 : 0;
        }
    P = was;
    return open ? sent : -1;
}

/* SCAN_STATE (cap bit 22, ctl-scan): the scan the radio's keys or SCAN_CTL started */
static void scan_state(struct oproto_msg *a)
{
    memset(a, 0, sizeof *a);
    a->type = OP_SCAN_STATE;
    Pmr171ChanUi_ScanInfo(&a->u.scan_state.state, &a->u.scan_state.kind, &a->u.scan_state.stop, &a->u.scan_state.flags,
                          &a->u.scan_state.mem, &a->u.scan_state.hz);
}
static void scan_push_here(void)
{
    struct oproto_msg a;
    scan_state(&a);
    oproto_link_send(&P->link, &a, -1);
}
/* a start or skip: never while keyed, a carrier's included, or with a key-up asked for on any route, as VFO_CTL; a start
   only where the radio's own scan keys start one: no menu, app, page or question over the main screen */
static bool scan_may(uint8_t action)
{
    struct opctl_radio r;
    radio(&r);
    if (!opctl_may_retune(&P->ctl, &r) || Pmr171TxRefuse_Keyed()) return false;
    return action != OPROTO_SCAN_START
        || !(ts.menu_mode || Pmr171MainView_Covered() || Pmr171UiModes_Up() || Pmr171UiApps_Up() || Pmr171Update_Up());
}
/* on a change to every session; a frequency change alone at most every 250 ms (a band scan steps about every 70) */
static void scan_poll(void)
{
    static uint8_t was[4];
    static uint16_t was_mem;
    static uint32_t was_hz, sent_ms;
    if (!inited) return;
    uint8_t is[4];   /* state, kind, stop, flags */
    uint16_t mem;
    uint32_t hz;
    Pmr171ChanUi_ScanInfo(&is[0], &is[1], &is[2], &is[3], &mem, &hz);
    const uint32_t now = HAL_GetTick();
    if (!memcmp(is, was, sizeof is) && mem == was_mem && (hz == was_hz || now - sent_ms < 250u)) return;
    struct oproto_msg a;
    scan_state(&a);
    if (Pmr171Oproto_PushAll(&a) != 0) { memcpy(was, is, sizeof was); was_mem = mem; was_hz = hz; sent_ms = now; }
}

#ifndef PMR171_RX_ONLY
/* WSPR_STATE (second word, bit 6): the beacon as its page shows it, without the station's call sign and grid */
static void wspr_state(struct oproto_msg *a)
{
    struct pmr171_wsprtx_view v;
    Pmr171WsprTx_View(&v);
    const char *t = v.no ? v.no : v.ended;
    const int32_t s = v.run == 3u ? v.left_s : v.until_s;     /* WSPRT_SENDING */
    memset(a, 0, sizeof *a);
    a->type = OP_WSPR_STATE;
    a->u.wspr_state.run = v.run;
    a->u.wspr_state.flags = (uint8_t)((v.next ? OPROTO_WSPR_F_NEXT : 0u) | (v.by_link ? OPROTO_WSPR_F_LINK : 0u) | (v.no ? OPROTO_WSPR_F_NOT : 0u));
    a->u.wspr_state.every = v.every;
    a->u.wspr_state.hours = v.hours;
    a->u.wspr_state.stop = v.stop;
    a->u.wspr_state.dw = v.row_dw;
    a->u.wspr_state.gives_dw = v.dw;
    a->u.wspr_state.last_dw = v.last_dw;
    a->u.wspr_state.last_swr = v.last_swr;
    a->u.wspr_state.tone = v.tone;
    a->u.wspr_state.air_hz = v.air_hz;
    a->u.wspr_state.sent = v.sent;
    a->u.wspr_state.next_s = s < 0 ? OPROTO_WSPR_NO_TIME : (uint16_t)s;
    a->u.wspr_state.end_s = (uint32_t)v.end_s;                /* -1: none */
    a->u.wspr_state.text = (const uint8_t *)t;
    const size_t len = strlen(t);
    a->u.wspr_state.len = (uint16_t)(len < OPROTO_WSPR_TEXT_MAX ? len : OPROTO_WSPR_TEXT_MAX);
}
static bool wspr_told_on;   /* a port was told of a beacon since the last push to all: the next one goes out, changed or not */
static void wspr_push_here(void)
{
    struct oproto_msg a;
    wspr_state(&a);
    wspr_told_on |= a.u.wspr_state.run != 0u;
    (void)reply_send(&a, -1);
}
/* a start for this link's client, in control by now (oproto_needs_control): its leaving ends it (Pmr171WsprTx_Tick) */
static void wspr_ctl(const struct oproto_msg *m, uint8_t seq)
{
    const uint8_t act = m->u.wspr_ctl.action;
    if (act == OPROTO_WSPR_STOP) Pmr171WsprTx_Stop();         /* off in the next pass: the push says so */
    else if (Pmr171WsprTx_Rows(m->u.wspr_ctl.dw, m->u.wspr_ctl.hours, m->u.wspr_ctl.tone)) {
        send_error(OPE_BAD_VALUE, m->type, seq);
        return;
    } else if (Pmr171WsprTx_LinkStart((int)(P - ports), act == OPROTO_WSPR_START ? m->u.wspr_ctl.every : 0u, act == OPROTO_WSPR_NEXT)) {
        wspr_push_here();                                     /* the words, before the refusal */
        send_error(OPE_TX_REFUSED, m->type, seq);
        return;
    }
    struct oproto_msg a;
    wspr_state(&a);
    wspr_told_on |= a.u.wspr_state.run != 0u;
    (void)reply_send(&a, seq);
}
/* on a change to every session, asked twice a second; the seconds alone every 10 s while it is on */
static void wspr_poll(void)
{
    static uint32_t was, asked_ms, sent_ms;
    const uint32_t now = HAL_GetTick();
    if (!inited || now - asked_ms < 500u) return;
    asked_ms = now;
    struct oproto_msg a;
    uint8_t b[OPROTO_WSPR_STATE_LEN + OPROTO_WSPR_TEXT_MAX];
    wspr_state(&a);
    const uint16_t next_s = a.u.wspr_state.next_s;
    const uint32_t end_s = a.u.wspr_state.end_s;
    a.u.wspr_state.next_s = 0;
    a.u.wspr_state.end_s = 0;
    const int n = oproto_msg_encode(&a, b, sizeof b);
    uint32_t h = 2166136261u;                                 /* FNV-1a */
    for (int i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    if (h == was && !wspr_told_on && (!a.u.wspr_state.run || now - sent_ms < 10000u)) return;
    a.u.wspr_state.next_s = next_s;
    a.u.wspr_state.end_s = end_s;
    if (Pmr171Oproto_PushAll(&a) != 0) { was = h; sent_ms = now; wspr_told_on = false; }
}
#else
#define wspr_push_here() ((void)0)
#define wspr_poll() ((void)0)
#endif

/* ---- sweep-app: the SWR sweep over the link. Pmr171SwrSweep_Start alone begins one, and its own tick keys it, through
 * every check of a key-up. A start is taken in control only (oproto_needs_control), a stop from any link. ---- */
#ifndef PMR171_RX_ONLY
static int8_t  sweep_port = -1;          /* the port that started sweep number sweep_n; -1: the radio's own */
static uint8_t sweep_n;
static bool sweep_mine(int port)         /* started by its message, or by its KEY on the radio's screen */
{
    return Pmr171SwrSweep_Running() && ((port == sweep_port && Pmr171SwrSweep_Count() == sweep_n) || port == Pmr171SwrSweep_KeyPort());
}

/* port's sweep ends: it closed, lost control or began a new session. Another's, and the radio's own, runs on */
static void sweep_gone(int port) { if (sweep_mine(port)) Pmr171SwrSweep_Stop(); }

static uint8_t sweep_watts(const sws_t *s) { return Pmr171Tuner_SweepWatts(s->cfg.lo_hz, Pmr171SwrSweep_Step()); }

/* no: why a start was refused, else NULL */
static void sweep_state(struct oproto_msg *a, const char *no)
{
    const sws_t *s = Pmr171SwrSweep_State();
    const bool runs = Pmr171SwrSweep_Running() != 0, any = runs || s->stop != SWS_STOP_NONE;
    const char *t = no ? no : runs || !any ? NULL : Pmr171SwrSweep_EndLine();
    memset(a, 0, sizeof *a);
    a->type = OP_SWEEP;
    a->u.sweep.op = OPROTO_SWEEP_STATE;
    if (any) {
        a->u.sweep.run = runs ? OPROTO_SWEEP_RUNS : OPROTO_SWEEP_ENDED;
        a->u.sweep.end = runs ? 0u : (uint8_t)s->stop;
        a->u.sweep.flags = (uint8_t)((sweep_port >= 0 && sweep_n == Pmr171SwrSweep_Count() ? OPROTO_SWEEP_F_LINK : 0u)
                                     | (!runs && sws_flat(s) ? OPROTO_SWEEP_F_FLAT : 0u) | (s->cfg.live ? OPROTO_SWEEP_F_LIVE : 0u));
        a->u.sweep.id = Pmr171SwrSweep_Count();
        a->u.sweep.done = s->idx < s->cfg.points ? s->idx : s->cfg.points;
        a->u.sweep.total = s->cfg.points;
        a->u.sweep.lo_hz = s->cfg.lo_hz;
        a->u.sweep.hi_hz = s->cfg.hi_hz;
        a->u.sweep.watts = sweep_watts(s);
    }
    if (no) a->u.sweep.flags |= OPROTO_SWEEP_F_NOT;
    const size_t len = t ? strlen(t) : 0u;
    a->u.sweep.len = (uint16_t)(len < OPROTO_SWEEP_TEXT_MAX ? len : OPROTO_SWEEP_TEXT_MAX);
    a->u.sweep.data = (const uint8_t *)t;
}

/* points first to first + n - 1, 1 to OPROTO_SWEEP_ROWS of them, their rows in b */
static void sweep_points(struct oproto_msg *a, uint8_t *b, uint16_t first, uint16_t n)
{
    const sws_t *s = Pmr171SwrSweep_State();
    for (uint16_t i = 0; i < n; i++) {
        const uint32_t hz = sws_freq(s, (uint16_t)(first + i));
        const uint16_t v = s->swr[first + i];
        uint8_t *r = b + i * OPROTO_SWEEP_ROW;
        r[0] = (uint8_t)hz; r[1] = (uint8_t)(hz >> 8); r[2] = (uint8_t)(hz >> 16); r[3] = (uint8_t)(hz >> 24);
        r[4] = (uint8_t)v; r[5] = (uint8_t)(v >> 8);
    }
    memset(a, 0, sizeof *a);
    a->type = OP_SWEEP;
    a->u.sweep.op = OPROTO_SWEEP_POINTS;
    a->u.sweep.id = Pmr171SwrSweep_Count();
    a->u.sweep.first = first;
    a->u.sweep.len = (uint16_t)(n * OPROTO_SWEEP_ROW);
    a->u.sweep.data = b;
}

static void sweep_push_here(void)
{
    struct oproto_msg a;
    sweep_state(&a, NULL);
    (void)reply_send(&a, -1);
}

/* 0: begun, or this port's runs already (a second start never stops it); else the ERROR's code << 8 | detail, *no the words */
static int sweep_start(const char **no)
{
    const uint32_t hz = df.tune_new;
    if (Pmr171SwrSweep_Running()) {
        if (sweep_mine((int)(P - ports))) return 0;
        *no = "An SWR sweep is running";
        return OPE_BUSY << 8 | OPROTO_TUNE_BUSY_SWEEP;
    }
    const bool lock = Pmr171TxPolicy_CheckTx(hz, DEMOD_CW, NULL) == TXP_REFUSED_TX_LOCK;   /* before all else, as TUNER_CTL's */
    if (lock || RadioManagement_IsTxDisabled()) {
        const txr_reason_t why = lock ? TXR_TX_LOCK : TXR_TX_DISABLED;
        *no = txr_text(why);
        return OPE_TX_REFUSED << 8 | txr_wire(why);
    }
    if (Pmr171TxRefuse_Keyed()) {
        *no = "The radio is transmitting";
        return OPE_BUSY << 8 | OPROTO_TUNE_BUSY_SENDING;
    }
    if (Pmr171PttStop_Sending() && !Pmr171PttStop_Carrier()) {   /* a send between its overs: the sweep would take its next one */
        *no = "Stop the sending first";
        return OPE_BUSY << 8 | OPROTO_TUNE_BUSY_SENDING;
    }
    if (Pmr171SwrSweep_RestMs()) {
        *no = "Just swept: wait a few seconds";
        return OPE_BUSY << 8 | OPROTO_TUNE_BUSY_REST;
    }
    unsigned b = 0;   /* the band the radio is on, never another in its place */
    while (b < uk_band_count && (hz < uk_bands[b].lo || hz > uk_bands[b].hi)) b++;
    if (b == uk_band_count) {
        *no = "No sweep here: tune to a band first";
        return OPE_TX_REFUSED << 8;
    }
    *no = Pmr171SwrSweep_Start(uk_bands[b].lo, uk_bands[b].hi, false);
    if (!Pmr171SwrSweep_Running()) return OPE_TX_REFUSED << 8;
    sweep_port = (int8_t)(P - ports);
    sweep_n = Pmr171SwrSweep_Count();
    return 0;
}

static void sweep_msg(const struct oproto_msg *m, uint8_t seq)
{
    struct oproto_msg a;
    if (m->u.sweep.op > OPROTO_SWEEP_ASK) {   /* the radio's own two */
        send_error(OPE_BAD_VALUE, m->type, seq);
        return;
    }
    if (m->u.sweep.op == OPROTO_SWEEP_STOP) Pmr171SwrSweep_Stop();   /* off in the next pass: the push says so */
    if (m->u.sweep.op == OPROTO_SWEEP_START) {
        const char *no = NULL;
        const int e = sweep_start(&no);
        if (e) {
            sweep_state(&a, no);              /* the words, before the refusal */
            (void)reply_send(&a, -1);
            send_error_why((uint8_t)(e >> 8), m->type, seq, (uint8_t)e);
            return;
        }
    }
    sweep_state(&a, NULL);
    const uint16_t done = a.u.sweep.done;
    if (reply_send(&a, seq) <= 0 || m->u.sweep.op != OPROTO_SWEEP_ASK) return;
    uint8_t b[OPROTO_SWEEP_ROWS * OPROTO_SWEEP_ROW];
    for (uint16_t i = 0; i < done; i = (uint16_t)(i + OPROTO_SWEEP_ROWS)) {
        const uint16_t left = (uint16_t)(done - i);
        sweep_points(&a, b, i, left < OPROTO_SWEEP_ROWS ? left : (uint16_t)OPROTO_SWEEP_ROWS);
        if (reply_send(&a, -1) <= 0) return;
    }
}

/* To every session: a sweep's state when it begins, changes its power or ends, and its points as they are read, those of a
 * sweep that has just ended before its end. What found no room goes at the next poll. */
static void sweep_poll(void)
{
    static uint8_t sweep_was[6];               /* run, end, flags, id, watts, and 1 once told */
    static uint32_t sweep_told;                /* points of that sweep told, all its passes counted */
    if (!inited) return;
    if (sweep_was[5] && sweep_was[0] != OPROTO_SWEEP_RUNS && !Pmr171SwrSweep_Running() && sweep_was[3] == Pmr171SwrSweep_Count())
        return;                          /* its end was told: three times a pass, for good, so cheap */
    const sws_t *s = Pmr171SwrSweep_State();
    struct oproto_msg a;
    sweep_state(&a, NULL);
    const uint8_t is[6] = { a.u.sweep.run, a.u.sweep.end, a.u.sweep.flags, a.u.sweep.id, a.u.sweep.watts, 1u };
    const bool fresh = is[3] != sweep_was[3], news = memcmp(is, sweep_was, sizeof is) != 0;
    const uint32_t n = s->cfg.points;
    uint32_t at = is[0] == OPROTO_SWEEP_NONE ? 0u : s->sweeps * n + (s->idx < n ? s->idx : 0u);
    if (news && (fresh || is[0] != OPROTO_SWEEP_ENDED)) {
        if (Pmr171Oproto_PushAll(&a) == 0) return;
        memcpy(sweep_was, is, sizeof sweep_was);
        if (fresh) sweep_told = 0;
        return;
    }
    if (sweep_told < at) {
        if (at - sweep_told > n) sweep_told = at - n;
        const uint32_t first = sweep_told % n, most = n - first < OPROTO_SWEEP_ROWS ? n - first : OPROTO_SWEEP_ROWS;
        const uint32_t k = at - sweep_told < most ? at - sweep_told : most;
        uint8_t b[OPROTO_SWEEP_ROWS * OPROTO_SWEEP_ROW];
        sweep_points(&a, b, (uint16_t)first, (uint16_t)k);
        if (Pmr171Oproto_PushAll(&a) != 0) sweep_told += k;
        return;
    }
    if (news && Pmr171Oproto_PushAll(&a) != 0) memcpy(sweep_was, is, sizeof sweep_was);
}
#else
#define sweep_push_here() ((void)0)
#define sweep_poll() ((void)0)
#define sweep_gone(port) ((void)(port))
#endif
/* ---- sweep-app: end ---- */

/* NOISE_STATE (cap bit 24): the noise tools as the DSP box shows them */
static void noise_state(struct oproto_msg *a)
{
    memset(a, 0, sizeof *a);
    a->type = OP_NOISE_STATE;
    const uint32_t d = ts.dsp.active;
    a->u.noise_state.flags = (uint8_t)(((d & DSP_NR_ENABLE) ? OPROTO_NOISE_NR : 0u)
        | ((ts.dsp.nb_setting > 0 && (d & DSP_NB_ENABLE)) ? OPROTO_NOISE_NB : 0u)    /* as audio_driver.c gates the blanker */
        | ((d & DSP_NOTCH_ENABLE) ? OPROTO_NOISE_AUTO_NOTCH : 0u) | ((d & DSP_MNOTCH_ENABLE) ? OPROTO_NOISE_NOTCH : 0u)
        | ((d & DSP_MPEAK_ENABLE) ? OPROTO_NOISE_TONE : 0u));
    a->u.noise_state.nr_type = pmr171_nr_type ? 1u : 0u;
    a->u.noise_state.nb_pulses = pmr171_nb_pulses;
    a->u.noise_state.notch_hz = (uint16_t)ts.dsp.notch_frequency;
    a->u.noise_state.notch_bw_hz = pmr171_notch_bw_hz;
}
/* to the port being served (after HELLO, on taking control) */
static void noise_push_here(void)
{
    struct oproto_msg a;
    noise_state(&a);
    oproto_link_send(&P->link, &a, -1);
}
/* on a change to every session, the pulse count alone at most once a second; a port with no room: next pass */
static void noise_poll(void)
{
    static struct oproto_msg was;
    static uint32_t sent_ms;
    if (!inited) return;
    struct oproto_msg a;
    noise_state(&a);
    const uint32_t now = HAL_GetTick();
    if (a.u.noise_state.flags == was.u.noise_state.flags && a.u.noise_state.nr_type == was.u.noise_state.nr_type
        && a.u.noise_state.notch_hz == was.u.noise_state.notch_hz && a.u.noise_state.notch_bw_hz == was.u.noise_state.notch_bw_hz
        && (a.u.noise_state.nb_pulses == was.u.noise_state.nb_pulses || now - sent_ms < 1000u)) return;
    if (Pmr171Oproto_PushAll(&a) != 0) { was = a; sent_ms = now; }
}

#ifndef PMR171_NO_RX_AUDIO
static void rxa_told(uint8_t rate)
{
    struct oproto_msg r = { .type = OP_SUBSCRIBED };
    r.u.sub.stream = OPS_AUDIO;
    r.u.sub.rate = rate;
    oproto_link_send(&ports[0].link, &r, -1);
}
#endif

#ifndef PMR171_NO_RX_AUDIO
/* 0 Hz of the I/Q in rx_hz's terms: the LO, off the dial by the shift */
static uint32_t iq_middle(void)
{
    return df.tune_new + freq_delta()
        + (uint32_t)(ts.dmod_mode == DEMOD_CW ? RadioManagement_GetCWDialOffset() : 0)
        + (uint32_t)AudioDriver_GetTranslateFreq();
}
#endif

static dl_hash_t dl_hash;                /* diag-link: DIAG_GET section 3, a slice each poll */
#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
/* PEEK never reads these: a KEY_SET's frame passes through them, the KISS decoders when its start was lost */
DPK_NO(ports); DPK_NO(opq); DPK_NO(kp);
DPK_NO(upd_hash); DPK_NO(dl_hash);   /* a hash keeps the last 64 bytes it was given: of any flash sector, the stored keys' too */
static struct { bool on; uint8_t seq; uint16_t x, y, w, h; } scr_ask;   /* screen-usb: a SCREEN_GET, read at the next pass */
#endif
static uint8_t dl_hash_port, dl_hash_seq;

/* the port's session ends (HELLO, BYE, closed): its pushes, and a sector's hash it asked for (review-358 L8) */
static void streams_off(void)
{
#ifndef PMR171_NO_RX_AUDIO
    if (P == &ports[0])
        oprxa_set(&rxa, false), opiq_set(&iq, false);   /* the audio interrupt stops filling frames */
#endif
    memset(P->sub, 0, sizeof P->sub);
    P->gps_once = false;
    if (dl_hash_port == (uint8_t)(P - ports)) dl_hash.busy = 0;
    (void)Pmr171Tuner_Stop((int)(P - ports));   /* ctl-tune: its tune goes, as its PTT; here, as a HELLO and a CONTROL
                                                 * read in one poll leave tune_owner_check nothing to see */
    sweep_gone((int)(P - ports));               /* sweep-app: and its SWR sweep */
#ifdef PMR171_DEV_PEEK
    if (P == &ports[0]) scr_ask.on = false;
#endif
}

/* diag-link: the radio's insides and a restart over the link (docs/protocol.md, DIAG_GET and RESTART) */
extern meters_txlast_t pmr171_txlast;
extern volatile uint32_t pmr171_autosave[3];
static dl_restart_t dl_restart;
static uint8_t dl_restart_port;          /* the port that asked: a dropped restart is said there */

/* A tune or an SWR sweep between its key-ups, or its CW not yet given back: RESTART waits, it doesn't end them */
static BANK2_CODE bool tune_up(void)
{
    const sws_t *s = Pmr171SwrSweep_State();
    return (s && sws_running(s)) || Pmr171SwrSweep_CwHeld() || Pmr171Tuner_Busy() || Pmr171Tuner_CwHeld();
}

static BANK2_CODE void diag_env(dl_env_t *e, bool near)
{
#ifndef PMR171_RX_ONLY
    e->keyed = tx_busy() || Pmr171TxSwitch_Keyed();
#else
    e->keyed = tx_busy();                   /* the receive image has no TX switch */
#endif
    e->pending = ts.ptt_req || tune_up();
    e->asking = Pmr171Update_Up() != 0;
    e->near = near;
    e->moving = Pmr171ChanUi_Waiting() != 0;
}

static BANK2_CODE void diag_get(const struct oproto_msg *m, uint8_t seq)
{
    enum { N = sizeof pmr171_diag / 4u };
    uint32_t w[2u + PMR171_FAULT_WORDS + N + 1u];
    struct oproto_msg a = { .type = OP_DIAG };
    a.u.diag.section = m->u.diag.section; a.u.diag.data = (const uint8_t *)w;
    if (m->u.diag.section == OPROTO_DIAG_START) {
        w[0] = pmr171_diag.rcc_rsr;
        w[1] = HAL_GetTick();
        Pmr171Fault_Words(&w[2]);
        for (unsigned i = 0; i < N; i++) w[2u + PMR171_FAULT_WORDS + i] = ((const volatile uint32_t *)&pmr171_diag)[i];
        w[2u + PMR171_FAULT_WORDS + N] = Pmr171Fault_LastEnd();   /* boot-rescue: a client skips the backup after a crash */
        a.u.diag.len = sizeof w;
    } else if (m->u.diag.section == OPROTO_DIAG_KEYUP) {
        a.u.diag.data = (const uint8_t *)&pmr171_txlast;
        a.u.diag.len = METERS_TXLAST_WORDS * 4u;
    } else if (m->u.diag.section == OPROTO_DIAG_STORE) {
        Pmr171Flash_StoreDiag(w);
        for (unsigned i = 0; i < 3u; i++) w[PMR171_STORE_DIAG_WORDS + i] = pmr171_autosave[i];
        a.u.diag.len = (PMR171_STORE_DIAG_WORDS + 3u) * 4u;
    } else {                                /* a sector's hash: answered when it is done, diag_hash_poll */
        dl_env_t e;
        diag_env(&e, true);
        const int why = dl_hash_start(&dl_hash, m->u.diag.arg, e.keyed, Pmr171Flash_Writes(m->u.diag.arg));
        if (why) send_error((uint8_t)why, OP_DIAG_GET, seq);
        else { dl_hash_port = (uint8_t)(P - ports); dl_hash_seq = seq; }
        return;
    }
    reply_send(&a, seq);
}

static BANK2_CODE void diag_hash_poll(void)
{
    uint8_t sha[32];
    dl_env_t e;
    diag_env(&e, true);
    const int r = dl_hash_step(&dl_hash, Pmr171Flash_HashRead, e.keyed, Pmr171Flash_Writes(dl_hash.sector), sha);
    if (r == DL_MORE || !ports[dl_hash_port].link.hello) return;
    P = &ports[dl_hash_port];
    if (r != DL_DONE) {
        send_error_why(r == DL_UNREADABLE ? OPE_BAD_VALUE : OPE_BUSY, OP_DIAG_GET, dl_hash_seq,
                       r == DL_KEYED ? 0u : r == DL_CHANGED ? OPROTO_WHY_SECTOR_WRITTEN : 1u);
        return;
    }
    struct oproto_msg a = { .type = OP_DIAG };
    a.u.diag.section = OPROTO_DIAG_SECTOR; a.u.diag.arg = dl_hash.sector; a.u.diag.len = 32; a.u.diag.data = sha;
    reply_send(&a, dl_hash_seq);
}

/* Bank 1: the save writes the store */
#ifdef PMR171_DEV_PEEK
/* dev-peek: RAM and a few registers, read only, in the main loop, answered at once, keyed too (docs/protocol.md, PEEK) */
static void peek_get(const struct oproto_msg *m, uint8_t seq)
{
    static uint8_t out[OPROTO_PAYLOAD_MAX];
    DPK_NO(out);
    struct oproto_msg a = { .type = OP_PEEK_DATA };
    if (P != &ports[0]) { send_error_why(OPE_LINK_REFUSED, OP_PEEK, seq, OPROTO_WHY_NOT_USB); return; }
    const uint8_t why = Pmr171DevPeek_Answer(m->u.peek.data, m->u.peek.len, out, P->link.client_max, &a.u.peek.len);
    if (why) { send_error_why(OPE_BAD_VALUE, OP_PEEK, seq, why); return; }
    a.u.peek.data = out;
    reply_send(&a, seq);
}

/* RELAY_TRY (docs/protocol.md, 0xDE): the tuner's relays held while receiving */
static void relay_try(const struct oproto_msg *m, uint8_t seq)
{
    uint8_t out[RT_LEN];
    if (P != &ports[0]) { send_error_why(OPE_LINK_REFUSED, OP_RELAY_TRY, seq, OPROTO_WHY_NOT_USB); return; }
    const int why = Pmr171Tuner_RelayTry(m->u.peek.data, out);
    if (why) { send_error_why(OPE_BAD_VALUE, OP_RELAY_TRY, seq, (uint8_t)why); return; }
    const struct oproto_msg a = { .type = OP_RELAY_TRY, .u.peek = { .len = RT_LEN, .data = out } };
    reply_send(&a, seq);
}

/* screen-usb (docs/protocol.md, SCREEN_GET): the panel's own pixels. A message may arrive between two parts of a pass,
 * so the panel is read where a pass begins (Pmr171Oproto_Poll): no draw is open there, one read a pass. */
static void screen_get(const struct oproto_msg *m, uint8_t seq)
{
    if (P != &ports[0]) { send_error_why(OPE_LINK_REFUSED, OP_SCREEN_GET, seq, OPROTO_WHY_NOT_USB); return; }
    if (scr_ask.on) { send_error_why(OPE_BUSY, OP_SCREEN_GET, seq, DPK_SCR_WAITING); return; }
    const uint8_t why = dpk_scr_check(m->u.screen.x, m->u.screen.y, m->u.screen.w, m->u.screen.h, P->link.client_max);
    if (why) { send_error_why(OPE_BAD_VALUE, OP_SCREEN_GET, seq, why); return; }
    scr_ask.x = m->u.screen.x; scr_ask.y = m->u.screen.y; scr_ask.w = m->u.screen.w; scr_ask.h = m->u.screen.h;
    scr_ask.seq = seq;
    scr_ask.on = true;
}

static void screen_poll(void)
{
    static uint8_t scr_px[OPROTO_PAYLOAD_MAX - OPROTO_SCREEN_HEAD];
    _Static_assert(DPK_SCR_HEAD == OPROTO_SCREEN_HEAD, "scrread.h's head is SCREEN_DATA's");
    dl_env_t e;
    scr_ask.on = false;
    P = &ports[0];
    if (!P->link.hello) return;
    diag_env(&e, true);
    uint8_t why = e.keyed || ts.ptt_req ? DPK_SCR_TX : e.pending ? DPK_SCR_TUNING : e.asking ? DPK_SCR_UPDATE : DPK_SCR_OK;
    struct oproto_msg a = { .type = OP_SCREEN_DATA };
    if (!why) why = UiLcdHy28_Pmr171_ScreenRead(scr_ask.x, scr_ask.y, scr_ask.w, scr_ask.h, scr_px, &a.u.screen.draws);
    if (why) { send_error_why(OPE_BUSY, OP_SCREEN_GET, scr_ask.seq, why); return; }
    a.u.screen.x = scr_ask.x; a.u.screen.y = scr_ask.y; a.u.screen.w = scr_ask.w; a.u.screen.h = scr_ask.h;
    a.u.screen.len = (uint16_t)(2u * scr_ask.w * scr_ask.h); a.u.screen.px = scr_px;
    reply_send(&a, scr_ask.seq);
}
#endif

static void restart_get(const struct oproto_msg *m, uint8_t seq)
{
    dl_env_t e;
    struct op_port *const from = P;                   /* the save may serve another port */
    diag_env(&e, oproto_link_near(P->link.kind));
    const int why = !Pmr171Oproto_InControl((int)(P - ports)) ? OPE_LISTEN_ONLY : dl_restart_ask(&e, m->u.restart.how);
    if (why) { send_error_why((uint8_t)why, OP_RESTART, seq, why == OPE_LINK_REFUSED ? OPROTO_WHY_NOT_NEAR : 0u); return; }
    struct oproto_msg a = *m;
    if (a.u.restart.how == OPROTO_RESTART_SAVE) {     /* the radio stays as it is, a channel applied too: PTT may still win */
        if (!UiDriver_SaveForReset()) a.u.restart.how = OPROTO_RESTART_NOT_SAVED;   /* no restart to lose the settings */
        Pmr171UiApps_Restore();                       /* the save's text off now: a dropped restart draws nothing keyed */
    }
    P = from;
    reply_send(&a, seq);
    dl_restart_port = (uint8_t)(P - ports);
    if (a.u.restart.how != OPROTO_RESTART_NOT_SAVED) dl_restart_arm(&dl_restart, HAL_GetTick(), seq);
}

static void restart_poll(uint32_t now)
{
    dl_env_t e;
    diag_env(&e, true);
    const int r = dl_restart_poll(&dl_restart, &e, now);
    if (r == DL_R_DROPPED) Pmr171Oproto_SendError(dl_restart_port, OPE_BUSY, OP_RESTART, dl_restart.seq);
    if (r != DL_R_GO) return;
    *(__IO uint32_t *)(SRAM2_BASE) = 0;     /* never the bootloader's 0x99: this restart comes back to the app */
    Pmr171Fault_StartsClear();              /* asked for: not a start that failed */
    __DSB();
    SCB_CleanDCache();
    NVIC_SystemReset();
}

/* review-353-4 M1, M2: the app's PTT off, or its stop of a send (the forms of these that need no control),
 * is a person's stop: it locks VOX as CAT's TX-off does (vox.h). A send's own end isn't one. */
static void vox_stop(const struct oproto_msg *m)
{
    const uint8_t t = m->type;
    if ((t == OP_PTT || t == OP_FT8_SEND || t == OP_JS8_SEND || t == OP_TEXT_SEND || t == OP_SSTV_SEND || t == OP_WSPR_CTL)
        && !oproto_needs_control(m)) {
        Pmr171Vox_TxOffCmd();
        Pmr171WsprTx_Stop();          /* wspr-send-2: "stop sending", whichever mode's */
        Pmr171Keyer_LinkStop();       /* link-stops: a KEYER clip, or its loop between two sends */
        if (t != OP_PTT)
            RadioManagement_TailStop();   /* the app's Stop sends these too, after its PTT off: off now */
    }
    if (t == OP_PTT && !m->u.ptt.on)
        Pmr171PttStop_ProgramOff();   /* tune-cat-stop: with no key-up of the app's own, opctl asks for no TX off */
}

/* page-roll: the last message that wasn't only a look at the radio's state */
static uint32_t worked_ms;
static bool worked;
uint32_t Pmr171Oproto_WorkedMs(void) { return worked ? HAL_GetTick() - worked_ms : 0xFFFFFFFFu; }
static void work_note(uint8_t type)
{
    switch (type) {
    case OP_HELLO: case OP_BYE: case OP_PING: case OP_PONG: case OP_ERROR: case OP_STATE_GET: case OP_SUBSCRIBE:
    case OP_SET_GET: case OP_SET_DESC: case OP_TEXT_STATE_GET: case OP_TUNER_MEM: case OP_TIME_SET:
        break;
    default:
        worked_ms = HAL_GetTick();
        worked = true;
    }
}

/* sec-fixes-1: a message that only stops, unkeys or gives control back, and HELLO and BYE, which the link has
 * acted on by now: run at once, whatever the pass has done */
static bool link_stop(const struct oproto_msg *m)
{
    const uint8_t t = m->type;             /* no "case" here: the tests cut on_msg's cases out of this file by name */
    if (t == OP_HELLO || t == OP_BYE) return true;
    if (t == OP_CONTROL) return m->u.control.want == 0;
    return (t == OP_PTT || t == OP_FT8_SEND || t == OP_JS8_SEND || t == OP_SSTV_SEND || t == OP_TEXT_SEND || t == OP_SAT_CTL
            || t == OP_TUNER_CTL || t == OP_SCAN_CTL || t == OP_WSPR_CTL || (t == OP_SWEEP && m->u.sweep.op == OPROTO_SWEEP_STOP))
        && !oproto_needs_control(m);
}

static void link_key_gone(int port) { if (key_port == port) link_keys_off(); }
/* link-stops: a stop from the link whose KEY is still on its way (its debounce, its 100 ms) takes that KEY back: nothing starts
 * after a Stop. HELLO and BYE have runs_gone */
static void link_key_stop(const struct oproto_msg *m)
{
    if (m->type != OP_HELLO && m->type != OP_BYE && link_stop(m)) link_key_gone((int)(P - ports));
}

/* a message past the pass's work: refused as busy, never kept (its bytes are the decoder's, gone after this call) */
static void link_busy(struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    if (m->type == OP_PTT)
        oproto_link_ptt_result(l, seq, false, OPP_TX_CHECK, txr_wire(TXR_BUSY), l->now_ms);
    else if (m->type != OP_ERROR)
        send_error(OPE_BUSY, m->type, seq);
}

static void on_msg(void *ctx, struct oproto_link *l, uint8_t seq, const struct oproto_msg *m)
{
    P = ctx;
    /* The drains stop at the cap (port_hold), so on a good link nothing comes here past it. Only a damaged
     * frame that held good ones in its length gives many at once. */
    if ((set_port == P || P->work >= MW_PASS_FRAMES) && !link_stop(m)) {
        link_busy(l, seq, m);
        return;
    }
    P->work++;
    link_key_stop(m);
    vox_stop(m);
    work_note(m->type);
    const uint32_t now = l->now_ms;
    switch (m->type) {
    case OP_HELLO: {
        P->settings_on = false;                /* a new session asks again */
        P->chan_pg.active = 0;                 /* the last session's CHAN_READ ends, no CHAN_END */
        P->ft8_on = false;
        Pmr171Sstv_SessionEnd((int)(P - ports));   /* the last session's armed picture goes */
        Pmr171WsprTx_LinkGone((int)(P - ports));   /* and its WSPR beacon */
        Pmr171LinkDiag_Clear();             /* encoder-first: the dial counters start over */
        link_keys_hello(P, P->ctl.access == OPA_CONTROL);   /* its own held key only; before runs_gone, which would answer it */
        runs_gone((int)(P - ports));
        Pmr171Menu_PushReset();
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        if (P == &ports[0]) {
            rtsrule_hello(&rts);                /* RTS keys nothing now, until DTR falls */
            usbq_hello(&opq, &opq_io);          /* bye-simple: claimed again, the rest queued is ours */
        }
        __set_PRIMASK(primask);
        uint8_t n = 0;
        for (uint8_t i = 0; i < m->u.hello.name_len && n < OPROTO_NAME_MAX; i++) {
            const uint8_t c = m->u.hello.name[i];
            P->client[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';   /* the LCD's font is ASCII */
        }
        P->client[n] = 0;
        streams_off();
        ctl_msg(l, seq, m, now);            /* listen-only, the prompt and any key-up gone */
        ft8_push_state();
        tuner_push_here();
        sat_push_here();
        noise_push_here();
        scan_push_here();
        wspr_push_here();
        sweep_push_here();
        break;
    }
    case OP_BYE:
        if (P == &ports[0])                 /* bye-simple: the claim ends; what's queued behind goes through the gate */
            usbq_bye(&opq, &opq_io);
        Pmr171Sstv_SessionEnd((int)(P - ports));
        Pmr171WsprTx_LinkGone((int)(P - ports));
        runs_gone((int)(P - ports));
        streams_off();
        ctl_msg(l, seq, m, now);
        break;
    case OP_CONTROL:
        ctl_msg(l, seq, m, now);
        if (P->ctl.access != OPA_CONTROL) {
            Pmr171WsprTx_LinkGone((int)(P - ports));   /* given back, though it may ask again in this pass */
            runs_gone((int)(P - ports));
            (void)Pmr171Tuner_Stop((int)(P - ports));  /* its tune and its SWR sweep, as at streams_off */
            sweep_gone((int)(P - ports));
        }
        if (P->ctl.access == OPA_CONTROL) {
            ft8_push_state();
            tuner_push_here();
        sat_push_here();
            noise_push_here();
            scan_push_here();
            wspr_push_here();
            sweep_push_here();
        }
        break;
    case OP_STATE_GET:
        send_state(seq);
        break;
    case OP_STATE_SET:
        if (set_state(m, seq))
            send_state(seq);
        break;
    case OP_VFO_CTL:   /* ctl-vfo */
        if (vfo_ctl(m, seq))
            send_state(seq);
        break;
    case OP_SUBSCRIBE: {
        struct oproto_msg r = { .type = OP_SUBSCRIBED };
        r.u.sub = m->u.sub;
        if (r.u.sub.stream >= OPS_STATE && r.u.sub.stream <= OPS_SPECTRUM) {
            oproto_stream_clamp(P->link.kind, r.u.sub.stream, &r.u.sub.rate, &r.u.sub.points);
            P->sub[r.u.sub.stream].rate = r.u.sub.rate;
            P->sub[r.u.sub.stream].points = r.u.sub.points;
            P->sub[r.u.sub.stream].last_ms = now - 1000u;
            if (r.u.sub.stream == OPS_STATE && r.u.sub.rate)
                P->state_due = true;
        } else if (r.u.sub.stream == OPS_GPS) {
            r.u.sub.rate = r.u.sub.rate ? 1u : 0u;   /* once a second; 0: this one and stop */
            r.u.sub.points = 0;
            P->sub[OPS_GPS].rate = r.u.sub.rate;
            P->sub[OPS_GPS].points = 0;
            P->sub[OPS_GPS].last_ms = now;
            P->gps_once = true;
        } else if (r.u.sub.stream == OPS_TEXT) {
            r.u.sub.rate = r.u.sub.rate ? 1u : 0u;   /* on or off: the decoders' batches as they close */
            r.u.sub.points = 0;
            P->sub[OPS_TEXT].rate = r.u.sub.rate;
#ifndef PMR171_NO_RX_AUDIO
        } else if (r.u.sub.stream == OPS_AUDIO) {
            uint8_t rate;                   /* 50 frames a second on USB; 0 on Bluetooth */
            const uint8_t e = oprxa_subscribe(&rxa, P->link.kind, P->link.client_max, r.u.sub.rate, &rate);
            if (e != OPE_OK) {              /* a client too small for a frame, or a backup running: told why */
                send_error(e, m->type, seq);
                break;
            }
            r.u.sub.rate = rate;
            r.u.sub.points = 0;
            P->sub[OPS_AUDIO].rate = r.u.sub.rate;
            if (P == &ports[0])
                oprxa_set(&rxa, r.u.sub.rate != 0);
        } else if (r.u.sub.stream == OPS_IQ) {
            uint8_t rate;                   /* 214 frames a second on USB; 0 on Bluetooth */
            const uint8_t e = opiq_subscribe(P->link.kind, P->link.client_max, r.u.sub.rate, &rate);
            if (e != OPE_OK) {
                send_error(e, m->type, seq);
                break;
            }
            r.u.sub.rate = rate;
            r.u.sub.points = 0;
            P->sub[OPS_IQ].rate = rate;
            if (P == &ports[0]) {
                if (rate) iq.centre = iq_middle();   /* the interrupt may fill a frame before the next poll: not with the last run's dial */
                opiq_set(&iq, rate != 0);
            }
#endif
        } else {
            r.u.sub.rate = 0;               /* audio: not on this link */
            r.u.sub.points = 0;
        }
        oproto_link_send(l, &r, seq);
        break;
    }
    case OP_PTT:
        if (!m->u.ptt.on) Pmr171Aprs_Stop();   /* a stop ends an APRS send as any */
        ctl_msg(l, seq, m, now);
        break;
    case OP_MEM_GET: {                      /* the channel store, through memmap */
        struct oproto_msg a;
        const int e = memmap_get(m->u.mem_get.index, &a);
        if (e) send_error((uint8_t)e, m->type, seq);
        else oproto_link_send(l, &a, seq);
        break;
    }
    case OP_MEM_SET: {                      /* the link lets it through only in control */
        const rfp_tune_limits_t t = Pmr171Tune_Limits();
        const struct memmap_limits lim = { t.lo_hz, t.hi_hz };
        struct oproto_msg a;
        const int e = memmap_set(m, &lim, &a);
        if (!e) Pmr171ChanUi_ChanTouched(m->u.mem.index);   /* recall-keyed-8 */
        if (e) send_error((uint8_t)e, m->type, seq);
        else oproto_link_send(l, &a, seq);
        break;
    }
    case OP_CHAN_INFO_GET: {                /* the model's limits, as MEM_SET's */
        const struct memmap_chan_limits lim = chan_limits();
        struct oproto_msg a;
        memset(&a, 0, sizeof a);
        a.type = OP_CHAN_INFO;
        memmap_chan_info(&lim, &a.u.chan_info);
        oproto_link_send(l, &a, seq);
        break;
    }
    case OP_CHAN_READ: {                    /* one CHAN per channel in the range, then CHAN_END: as the port has room */
        uint16_t end;
        const int e = memmap_chan_range(m->u.chan_read.first, m->u.chan_read.count, &end);
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        if (!oproto_pager_start(&P->chan_pg, m->u.chan_read.first, end, seq)) {
            send_error(OPE_BUSY, m->type, seq);   /* the last CHAN_READ is still going: ERROR 7 */
            break;
        }
        (void)oproto_pager_pump(&P->chan_pg, l, OP_RESERVE);   /* the rest from the poll */
        break;
    }
    case OP_CHAN_SET: {                     /* the link lets it through only in control */
        static uint8_t buf[OPROTO_PAYLOAD_MAX];
        if (ts.txrx_mode == TRX_MODE_TX) { send_error(OPE_BUSY, m->type, seq); break; }
        const struct memmap_chan_limits lim = chan_limits();
        const size_t cap = l->client_max > 2u && l->client_max - 2u < sizeof buf ? l->client_max - 2u : sizeof buf;
        struct oproto_msg a;
        const int e = memmap_chan_set(m, &lim, buf, cap, &a);
        if (!e) Pmr171ChanUi_ChanTouched(m->u.chan.index);   /* recall-keyed-8 */
        if (e) send_error((uint8_t)e, m->type, seq);
        else oproto_link_send(l, &a, seq);
        break;
    }
    case OP_MENU_READ: {                    /* MENU_ITEMs while they fit, then MENU_END with where to go on */
        P->settings_on = true;
        struct oproto_msg a;
        memset(&a, 0, sizeof a);
        a.type = OP_MENU_END;
        a.u.menu_end.next = Pmr171Menu_Read(m->u.menu_read.first, m->u.menu_read.count, seq, menu_send);
        oproto_link_send(l, &a, seq);
        break;
    }
    case OP_SET_GET: {
        P->settings_on = true;
        const int e = Pmr171Menu_Get(m->u.set_get.item, seq, reply_send);
        if (e) send_error((uint8_t)e, m->type, seq);
        break;
    }
    case OP_SET_DESC: {
        P->settings_on = true;
        const size_t room = l->client_max && l->client_max < OPROTO_PAYLOAD_MAX ? l->client_max : OPROTO_PAYLOAD_MAX;
        const int e = Pmr171Menu_Desc(m->u.set_desc.item, m->u.set_desc.from, room, seq, reply_send);
        if (e) send_error((uint8_t)e, m->type, seq);
        break;
    }
    case OP_SET_TEXT: {                     /* the link lets this through only in control */
        text_port = (int)(P - ports);
        const int e = Pmr171Menu_Text(m->u.set_text.item, m->u.set_text.text, m->u.set_text.text_len, tx_busy(), seq, reply_send);
        text_port = -1;
        if (e) send_error((uint8_t)e, m->type, seq);
        break;
    }
    case OP_SET_STEP: {                     /* the link lets these through only in control */
        menu_port = (int)(P - ports);
        (void)set_why(0);
        const int e = Pmr171Menu_Step(m->u.set_step.item, m->u.set_step.steps, tx_busy(), seq, reply_send);
        menu_port = -1;
        if (e == MW_PENDING) { set_port = P; set_seq = seq; set_type = m->type; }   /* the pass's cap: on next pass */
        else if (e) send_error_why((uint8_t)e, m->type, seq, set_why(e));
        break;
    }
    case OP_SET_VALUE: {
        menu_port = (int)(P - ports);
        (void)set_why(0);
        const int e = Pmr171Menu_Set(m->u.set_value.item, m->u.set_value.value, tx_busy(), seq, reply_send);
        menu_port = -1;
        if (e == MW_PENDING) { set_port = P; set_seq = seq; set_type = m->type; }   /* its steps go on next pass */
        else if (e) send_error_why((uint8_t)e, m->type, seq, set_why(e));
        break;
    }
    case OP_KEY:
        key_msg(l, seq, m, now);
        break;
    case OP_TUNER_CTL: {                    /* ctl-tune: the radio's own long TUNE press; a stop from any link */
#ifdef PMR171_RX_ONLY
        send_error(OPE_RX_ONLY, m->type, seq);   /* no tune in this image; its capability bit is off */
#else
        if (m->u.tuner_ctl.action == OPROTO_TUNE_STOP)
            (void)Pmr171Tuner_Stop(PMR171_TUNE_ANY);   /* a start not yet taken up too */
        else {
            const int no = Pmr171Tuner_LinkStart((int)(P - ports));
            if (no < 0) { send_error(OPE_UNKNOWN_TYPE, m->type, seq); break; }   /* no tuner on this board */
            if (no) { send_error_why((uint8_t)(no >> 8), m->type, seq, (uint8_t)no); break; }
            tune_seq[P - ports] = seq;
            tune_asked[P - ports] = true;
        }
        struct oproto_msg a = { .type = OP_TUNER_STATE };
        if (!Pmr171Tuner_State(&a.u.tuner_state.state, &a.u.tuner_state.band, &a.u.tuner_state.swr_x100,
                               &a.u.tuner_state.readings, &a.u.tuner_state.end)) {
            send_error(OPE_UNKNOWN_TYPE, m->type, seq);
            break;
        }
        reply_send(&a, seq);                /* as it stands; the end follows as a push */
#endif
        break;
    }
    case OP_FT8_CTL:                        /* the link lets these through only in control */
    case OP_FT8_CLOCK: {
        if (m->type == OP_FT8_CTL && txr_mode_busy(Pmr171TxRefuse_Keyed(), m->u.ft8.mode, pmr171_ft8_mode)) {
            send_error(OPE_BUSY, m->type, seq);   /* ft8-stall-2: no new decoder while keyed (its screen's open is one long pass); 0, a stop, goes through */
            break;
        }
        if (m->type == OP_FT8_CTL) { const unsigned was = Pmr171ModeKey_Now(); Pmr171Ft8_SetMode(m->u.ft8.mode); Pmr171ModeKey_DecSide(was); }
        else Pmr171Ft8_SetUtc(m->u.ft8.utc_ms);
        P->ft8_on = true;
        struct oproto_msg a = { .type = OP_FT8_STATE };
        a.u.ft8.mode = Pmr171Ft8_State(&a.u.ft8.clock, &a.u.ft8.utc_ms, &a.u.ft8.slice_cycles);
        reply_send(&a, seq);
        break;
    }
    case OP_JS8_CTL: {                      /* the link lets it through only in control */
        if (txr_mode_busy(Pmr171TxRefuse_Keyed(), m->u.js8_ctl.mode ? JS8_MODE_FIRST + m->u.js8_ctl.mode - 1u : 0u, pmr171_ft8_mode)) {
            send_error(OPE_BUSY, m->type, seq);   /* ft8-stall-3: as FT8_CTL, no new decoder while keyed; 0, a stop, goes through */
            break;
        }
        const unsigned was = Pmr171ModeKey_Now();
        Pmr171Js8_SetCtl(m->u.js8_ctl.mode, m->u.js8_ctl.offset_ms);
        Pmr171ModeKey_DecSide(was);
        P->ft8_on = true;
        struct oproto_msg a = { .type = OP_JS8_CTL };
        Pmr171Js8_Ctl(&a.u.js8_ctl.mode, &a.u.js8_ctl.offset_ms);
        reply_send(&a, seq);
        break;
    }
    case OP_JS8_TABLE: {                    /* an ask: listen-only too, and the session's JS8 pushes start */
        if (!m->u.js8_table.ask) { send_error(OPE_BAD_VALUE, m->type, seq); break; }
        P->ft8_on = true;
        static uint8_t rows[400];
        int at = 0;
        for (int part = 0; part < 8; part++) {      /* the inbox's 16 at most fit in 8 */
            struct oproto_msg a = { .type = OP_JS8_TABLE };
            a.u.js8_table.table = m->u.js8_table.table;
            a.u.js8_table.flags = Pmr171Js8_TablePart(a.u.js8_table.table, &at, rows, sizeof rows, &a.u.js8_table.n, &a.u.js8_table.len);
            a.u.js8_table.rows = rows;
            reply_send(&a, seq);
            if (a.u.js8_table.flags & OPROTO_FT8_LAST) break;
        }
        break;
    }
    case OP_FT8_STATION: {                  /* the link lets these through only in control */
        P->ft8_on = true;
        const int e = Pmr171Ft8_SetStation(m->u.ft8_station.text, m->u.ft8_station.len);
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        char t[OPROTO_FT8_STATION_MAX + 1];
        Pmr171Ft8_StationText(t, sizeof t);
        struct oproto_msg a = { .type = OP_FT8_STATION };
        a.u.ft8_station.len = (uint16_t)strlen(t);
        a.u.ft8_station.text = (const uint8_t *)t;
        reply_send(&a, seq);
        break;
    }
    case OP_FT8_SEND: {
        P->ft8_on = true;
        const int e = Pmr171Ft8_Send((int)(P - ports), m->u.ft8_send.action, m->u.ft8_send.parity, m->u.ft8_send.hz,
                                     m->u.ft8_send.text, m->u.ft8_send.len);
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        struct oproto_msg a = { .type = OP_FT8_TX };
        if (Pmr171Ft8_TxMsg(&a))
            reply_send(&a, seq);
        break;
    }
    case OP_JS8_SEND: {                     /* the link lets it through only in control, but a stop */
        P->ft8_on = true;
#ifdef PMR171_RX_ONLY
        send_error(OPE_RX_ONLY, m->type, seq);   /* no send code in this image */
#else
        const int e = Pmr171Js8_Send((int)(P - ports), m->u.js8_send.action, m->u.js8_send.value,
                                     m->u.js8_send.text, m->u.js8_send.len);
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        struct oproto_msg a = { .type = OP_JS8_TX };
        if (Pmr171Js8_TxMsg(&a))
            reply_send(&a, seq);
#endif
        break;
    }
    case OP_SSTV_SEND: {                    /* the link lets it through only in control, but a stop */
        P->ft8_on = true;                   /* SSTV_TX reaches it */
#ifdef PMR171_RX_ONLY
        send_error(OPE_RX_ONLY, m->type, seq);   /* no send code in this image */
#else
        const int e = Pmr171Sstv_Send((int)(P - ports), m->u.sstv_send.action, m->u.sstv_send.mode);
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        struct oproto_msg a;
        Pmr171Sstv_TxMsg(&a);
        reply_send(&a, seq);
#endif
        break;
    }
    case OP_SSTV_PUT: {                     /* a row's part to send: no answer, SSTV_TX's want moves */
#ifdef PMR171_RX_ONLY
        send_error(OPE_RX_ONLY, m->type, seq);
#else
        const int e = Pmr171Sstv_Put(m->u.sstv_row.mode, m->u.sstv_row.row, m->u.sstv_row.x0, m->u.sstv_row.px, m->u.sstv_row.n);
        if (e) send_error((uint8_t)e, m->type, seq);
#endif
        break;
    }
    case OP_PACKET: {                       /* flags bit 0: send this frame on FM, through the TX check */
        if (!(m->u.packet.flags & OPROTO_PACKET_OWN)) { send_error(OPE_BAD_VALUE, m->type, seq); break; }
#ifdef PMR171_RX_ONLY
        const int e = OPE_RX_ONLY;          /* no send code in this image */
#else
        const int e = Pmr171Aprs_SendFrame((int)(P - ports), seq, m->u.packet.frame, m->u.packet.len);
#endif
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        reply_send(m, seq);                 /* the frame as it goes; PACKET again when it is sent */
        break;
    }
    case OP_FLASH_READ: {                   /* the backup: sectors 1-9, and 10-11 as far as the image goes (su_last) */
        if (!Pmr171Oproto_InControl((int)(P - ports))) { send_error(OPE_LISTEN_ONLY, m->type, seq); break; }
        if (!fw_guard_range(FW_APP_BASE + m->u.flash_read.offset, m->u.flash_read.len)
            || m->u.flash_read.offset + m->u.flash_read.len > su_last(Pmr171Flash_ImageEnd()) * FW_SECTOR_SIZE) { send_error(OPE_BAD_VALUE, m->type, seq); break; }
        struct oproto_msg a = { .type = OP_FLASH_DATA };
        a.u.flash_data.offset = m->u.flash_read.offset; a.u.flash_data.len = m->u.flash_read.len;
        a.u.flash_data.data = (const uint8_t *)(FW_APP_BASE + m->u.flash_read.offset);
#ifndef PMR171_NO_RX_AUDIO
        if (P == &ports[0] && oprxa_hold(&rxa, HAL_GetTick()))
            rxa_told(0);                    /* the receive audio pauses for the backup: SUBSCRIBED rate 0 */
#endif
        reply_send(&a, seq);
        break;
    }
    case OP_DIAG_GET:
        diag_get(m, seq);
        break;
    case OP_RESTART:
        restart_get(m, seq);
        break;
#ifdef PMR171_DEV_PEEK
    case OP_PEEK:
        peek_get(m, seq);
        break;
    case OP_SCREEN_GET:
        screen_get(m, seq);
        break;
    case OP_RELAY_TRY:
        relay_try(m, seq);
        break;
#endif
    case OP_UPDATE_GET:                     /* idle; the hash, when a size is given, over main loop passes */
        if (!m->u.upd_get.has_size) {       /* the notice up after a BEGIN: confirm, so the app waits on it */
            static uint16_t held;           /* the image doesn't change while the app runs: read once */
            static bool held_read;
            if (!held_read) { held = su_held((const uint8_t *)FW_APP_BASE, FW_SECTOR_SIZE, su_last(Pmr171Flash_ImageEnd())); held_read = true; }
            struct oproto_msg a = { .type = OP_UPDATE_STATE };
            a.u.upd_state.state = Pmr171Update_SerialUp() ? OPROTO_UPD_CONFIRM : OPROTO_UPD_IDLE;
            a.u.upd_state.held = held;      /* the backup reads these; 0 read as none held (6 Dec 2026) */
            oproto_link_send(&P->link, &a, seq);
            break;
        }
        if (m->u.upd_get.size > su_last(Pmr171Flash_ImageEnd()) * FW_SECTOR_SIZE || su_hash_start(&upd_hash, m->u.upd_get.size) != 0) { send_error(OPE_BAD_VALUE, m->type, seq); break; }
        upd_hash_port = (int)(P - ports); upd_hash_seq = seq;   /* a later GET takes over a hash under way */
        upd_hash_poll();
        break;
    case OP_UPDATE_BEGIN: {                 /* the checks, then the notice on the radio; after its 5 s, the writer */
        if (!Pmr171Oproto_InControl((int)(P - ports))) { send_error(OPE_LISTEN_ONLY, m->type, seq); break; }
        fw_begin_t b;
        b.size = m->u.upd_begin.size; memcpy(b.sha256, m->u.upd_begin.sha256, 32);
        b.model = m->u.upd_begin.model; b.variant = m->u.upd_begin.variant; b.chunk = m->u.upd_begin.chunk;
        memcpy(b.first, m->u.upd_begin.first, 32);
        b.stock = (m->u.upd_begin.flags & OPROTO_UPD_FLAG_STOCK) ? 1u : 0u;
        b.erase = (m->u.upd_begin.flags & OPROTO_UPD_FLAG_ERASE) ? 1u : 0u;
        uint8_t why = 0;
        const uint8_t st = Pmr171Update_SerialBegin(&b, (int)(P - ports), &why);
        upd_state_to((int)(P - ports), seq, st, why, 0, NULL);
        break;
    }
    case OP_FW_UPDATE: {                    /* the restart into the USB updater: answered at once, the notice on the radio */
        if (!Pmr171Oproto_InControl((int)(P - ports))) { send_error(OPE_LISTEN_ONLY, m->type, seq); break; }
        struct oproto_msg a = { .type = OP_FW_UPDATE_STATE };
        a.u.fw_update.answer = Pmr171Update_Notice(&a.u.fw_update.why);
        reply_send(&a, seq);
        break;
    }
    case OP_TIME_SET:                       /* the app's UTC into the time base; no answer */
        if (!Pmr171Oproto_InControl((int)(P - ports))) { send_error(OPE_LISTEN_ONLY, m->type, seq); break; }
        Pmr171Crypt_TimeSet(m->u.time_set.utc_ms, m->u.time_set.rtt_ms);
        break;
    case OP_KEY_LIST:                       /* the key slots; the link takes KEY_SET on USB and Bluetooth only, */
    case OP_KEY_SET:                        /* KEY_SET and KEY_CLEAR in control only, and wipes the master after */
    case OP_KEY_CLEAR: {
        static struct keymsg_list a;
        if (m->type != OP_KEY_LIST && ts.txrx_mode == TRX_MODE_TX) { send_error(OPE_BUSY, m->type, seq); break; }   /* no flash write in TX */
        const int e = keymsg_answer(Pmr171Crypt_Io(), m, &a);
        if (e) send_error((uint8_t)e, m->type, seq);
        else oproto_link_send(l, &a.msg, seq);
        if (!e && m->type != OP_KEY_LIST) Pmr171Crypt_KeysChanged();   /* the held keys again */
        break;
    }
    case OP_SAT_LIST:                       /* the satellite sets, RAM only; the link takes SET and CLEAR in control only */
    case OP_SAT_SET:
    case OP_SAT_CLEAR: {
        static struct oproto_msg a;
        uint8_t why = 0;
        if (m->type == OP_SAT_SET)
            why = Pmr171Sat_Set(m->u.sat_set.slot, m->u.sat_set.name, m->u.sat_set.name_len, m->u.sat_set.l1, m->u.sat_set.l2);
        else if (m->type == OP_SAT_CLEAR)
            Pmr171Sat_Clear(m->u.sat_clear.slot);
        if (why) {                          /* ERROR 3, the core's reason as detail */
            struct oproto_msg e = { .type = OP_ERROR };
            e.u.error.code = OPE_BAD_VALUE; e.u.error.about_type = m->type; e.u.error.about_seq = seq; e.u.error.detail = why;
            oproto_link_send(l, &e, seq);
        } else {
            Pmr171Sat_List(&a);
            oproto_link_send(l, &a, seq);
        }
        break;
    }
    case OP_TUNER_MEM:                      /* tuner-link-mem: the saved matches; the link takes CLEAR in control only */
    case OP_TUNER_MEM_CLEAR: {
        static struct oproto_msg a;
        const int why = m->type != OP_TUNER_MEM_CLEAR ? 0
            : Pmr171Tuner_ClearWhy(m->u.tuner_mem_clear.slot == OPROTO_TUNER_MEM_ALL ? -1 : (int)m->u.tuner_mem_clear.slot);
        if (why) {                          /* ERROR 7, the reason as detail: 1 TX, 2 a tune, 3 no tuner */
            struct oproto_msg e = { .type = OP_ERROR };
            e.u.error.code = OPE_BUSY; e.u.error.about_type = m->type; e.u.error.about_seq = seq; e.u.error.detail = (uint8_t)why;
            oproto_link_send(l, &e, seq);
            break;
        }
        memset(&a, 0, sizeof a);
        a.type = OP_TUNER_MEM; a.u.tuner_mem.n = OPROTO_TUNER_MEM_SLOTS;
        for (unsigned k = 0; k < OPROTO_TUNER_MEM_SLOTS; k++)
            (void)Pmr171Tuner_MemEntry(k, &a.u.tuner_mem.slot[k]);
        oproto_link_send(l, &a, seq);
        break;
    }
    case OP_SCAN_CTL: {                     /* ctl-scan: the radio's own scan keys; a stop from any link */
        const uint8_t sa = m->u.scan_ctl.action;
        if (sa != OPROTO_SCAN_STOP && !scan_may(sa)) { send_error(OPE_BUSY, m->type, seq); break; }
        if (Pmr171ChanUi_LinkScan(sa, m->u.scan_ctl.kind, m->u.scan_ctl.dir) != 0) { send_error(OPE_BUSY, m->type, seq); break; }
        struct oproto_msg a;
        scan_state(&a);                     /* as it stands: the start and stop follow as pushes */
        oproto_link_send(l, &a, seq);
        break;
    }
    case OP_WSPR_CTL:                       /* wspr-send-3: the link lets a start through only in control, a stop from any */
#ifdef PMR171_RX_ONLY
        send_error(OPE_RX_ONLY, m->type, seq);   /* no send code in this image; its capability bit is off */
#else
        wspr_ctl(m, seq);
#endif
        break;
    case OP_SWEEP:                          /* sweep-app: a start in control only, a stop and an ask from any link */
#ifdef PMR171_RX_ONLY
        send_error(OPE_RX_ONLY, m->type, seq);   /* no sweep in this image; its capability bit is off */
#else
        sweep_msg(m, seq);
#endif
        break;
    case OP_SAT_CTL: {                      /* the link takes a track in control only, a stop from any */
        static struct oproto_msg a;
        Pmr171Sat_Ctl(m->u.sat_ctl.action, m->u.sat_ctl.slot, m->u.sat_ctl.down_hz, m->u.sat_ctl.up_hz,
                      m->u.sat_ctl.pos, m->u.sat_ctl.lat_e7, m->u.sat_ctl.lon_e7, m->u.sat_ctl.alt_dm);
        Pmr171Sat_State(&a);
        oproto_link_send(l, &a, seq);
        break;
    }
#ifndef PMR171_RX_ONLY
    case OP_TEXT_SEND: {                    /* the link lets it through only in control, but the plain clear */
        const int e = Pmr171CwText_Send((int)(P - ports), m->u.text.source, m->u.text.flags, m->u.text.text, m->u.text.len);
        if (e) { send_error((uint8_t)e, m->type, seq); break; }
        struct oproto_msg a;
        Pmr171CwText_State(m->u.text.source, &a);
        reply_send(&a, seq);
        break;
    }
    case OP_TEXT_STATE_GET: {
        struct oproto_msg a;
        Pmr171CwText_State(m->u.text_state.target, &a);
        reply_send(&a, seq);
        break;
    }
#endif
    case OP_PING: case OP_PONG: case OP_ERROR:
        break;
    default:                                /* log, audio; text in the receive-only image: not listed in the caps */
        send_error(OPE_UNKNOWN_TYPE, m->type, seq);
        break;
    }
}

/* The second capability word, whole: the one place it is made (review of #414: a HELLO once lost the tune bit the
 * start had set, and the app hid Tune and Stop). */
static uint32_t caps2_now(uint8_t kind)
{
    uint32_t c = OPROTO_CAP2_DIAG | OPROTO_CAP2_HAND | (Pmr171Chan_NewStore() ? OPROTO_CAP2_STORE : 0u);
#ifndef PMR171_NO_RX_AUDIO
    c |= opiq_caps(kind);                               /* fall-hd: not on Bluetooth */
#else
    (void)kind;
#endif
#ifndef PMR171_RX_ONLY
    c |= OPROTO_CAP2_WSPR;                              /* wspr-send-3 */
    c |= OPROTO_CAP2_SWEEP;                             /* sweep-app */
    c |= OPROTO_CAP2_HELL;                              /* hell-send */
    if (Pmr171Tuner_Present()) c |= OPROTO_CAP2_TUNE;   /* ctl-tune */
#endif
    if (Pmr171EepromCal_WattsHere()) c |= OPROTO_CAP2_WATTS;   /* watts-app */
    return c;
}
/* store-v3-fix-3 (store-v3-review note 5): bit 30 as the store is at each HELLO, so a migration a later
 * save completes shows without a restart */
static uint32_t link_caps(void *ctx, uint32_t caps)
{
    struct op_port *p = ctx;                  /* link_ack reads caps2 after this call */
    p->link.caps2 = caps2_now(p->link.kind);
#ifdef PMR171_DEV_PEEK
    if (p == &ports[0]) p->link.caps2 |= OPROTO_CAP2_PEEK | OPROTO_CAP2_SCREEN;   /* the USB cable's alone, at every HELLO */
#endif
    caps |= OPROTO_CAP_UPD11;                 /* layout-11: this image's writer takes sectors 1-11 */
    return Pmr171Chan_IsChs2() ? caps | OPROTO_CAP_CHS2 : caps & ~OPROTO_CAP_CHS2;
}
static const struct oproto_handlers handlers = { link_send, on_msg, on_ptt_drop, link_room, link_caps };

/* ---- streams ------------------------------------------------------------------ */
static bool due(uint8_t s, uint32_t now)
{
    return P->sub[s].rate && now - P->sub[s].last_ms >= 1000u / P->sub[s].rate;
}

/* GPS (0x99): the fix now, the grid to 8; fix 0 and no position with GPS off or no fix */
static void send_gps(void)
{
    struct gps_fix f;
    char grid[9];
    const int g = Pmr171Gps_Now(&f, grid);
    struct oproto_msg m = { .type = OP_GPS };
    m.u.gps.fix = f.fix;
    m.u.gps.flags = f.flags;
    m.u.gps.sats = f.sats;
    m.u.gps.lat_e7 = f.lat_e7;
    m.u.gps.lon_e7 = f.lon_e7;
    m.u.gps.alt_dm = f.alt_dm;
    m.u.gps.speed_dkmh = f.speed_dkmh;
    m.u.gps.course_dd = f.course_dd;
    m.u.gps.year = f.year;
    m.u.gps.month = f.month;
    m.u.gps.day = f.day;
    m.u.gps.utc_ms = f.utc_ms;
    m.u.gps.len = g > 0 ? (uint16_t)g : 0u;
    m.u.gps.grid = (const uint8_t *)grid;
    oproto_link_send(&P->link, &m, -1);
}

/* TEXT (stream 4): a decoder batch to each session that takes the stream and has room;
 * 1 sent to one at least, 0 none had room (it waits), -1 no session takes it (it goes) */
static int text_push(const struct oproto_msg *m)
{
    struct op_port *const was = P;
    int sent = 0, any = 0;
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].link.hello && ports[i].sub[OPS_TEXT].rate) {
            any = 1;
            P = &ports[i];
            if (stream_fits(OPROTO_HEADER + 4u + m->u.text.len)) {
                oproto_link_send(&P->link, m, -1);
                sent = 1;
            }
        }
    P = was;
    return any ? sent : -1;
}

static void streams_poll(uint32_t now)
{
    if ((P->gps_once || due(OPS_GPS, now))
        && stream_fits(OPROTO_HEADER + 2u + OPROTO_GPS_HEAD + OPROTO_GPS_GRID_MAX)) {
        P->gps_once = false;
        P->sub[OPS_GPS].last_ms = now;
        send_gps();
    }
    if (P->sub[OPS_STATE].rate) {
        struct oproto_state s;
        fill_state(&s);
        if (memcmp(&s, &P->last_state, sizeof s) != 0)
            P->state_due = true;
        if (P->state_due && due(OPS_STATE, now) && stream_fits(OPROTO_HEADER + 2u + OPROTO_STATE_MAX)) {
            P->state_due = false;              /* the latest state, sent once it fits */
            P->sub[OPS_STATE].last_ms = now;
            send_state(-1);
        }
    }
    if (due(OPS_METERS, now) && stream_fits(OPROTO_HEADER + 2u + 10u)) {
        struct oproto_msg m = { .type = OP_METERS };
        int16_t pa = 0;
        P->sub[OPS_METERS].last_ms = now;
        m.u.meters.signal_dbm_x10 = (int16_t)(sm.dbm * 10.0f);
        if (ts.txrx_mode == TRX_MODE_TX) {
            m.u.meters.fwd_dw = (uint16_t)(swrm.fwd_pwr * 10.0f);
            m.u.meters.swr_x100 = (uint16_t)(swrm.vswr * 100.0f);
        }
        m.u.meters.battery_mv = (uint16_t)(pwmt.voltage * 10u);   /* pwmt.voltage is in 10 mV */
        if (Pmr171Meters_PaTempC(&pa))
            m.u.meters.pa_temp_x10 = (int16_t)(pa * 10);
        oproto_link_send(&P->link, &m, -1);
    }
#ifndef PMR171_RX_ONLY
    /* power-limit: our TX state while keyed, at 5 Hz whatever the meters' rate, to a link taking METERS */
    if (P->sub[OPS_METERS].rate && ts.txrx_mode == TRX_MODE_TX && (uint32_t)(now - P->tx_state_ms) >= 200u
        && stream_fits(OPROTO_HEADER + 2u + 24u)) {
        struct oproto_msg m = { .type = OP_TX_STATE };
        int16_t pa = 0;
        const float swr = Pmr171TxProtect_SwrLast();   /* the trip's, untrimmed */
        P->tx_state_ms = now;
        m.u.tx_state.tx_hz = RadioManagement_GetTXDialFrequency();
        m.u.tx_state.band = Pmr171TxProtect_Band(m.u.tx_state.tx_hz);
        m.u.tx_state.pins = (uint8_t)(((PMR171_FULL_TX_HF_PORT->ODR & PMR171_FULL_TX_HF_PIN) ? 1u : 0u)
                          | ((PMR171_FULL_TX_VU_PORT->ODR & PMR171_FULL_TX_VU_PIN) ? 2u : 0u)
                          | (pmr171_txsw_pins_up ? 0x80u : 0u));   /* the output latches, as driven */
        m.u.tx_state.dac1 = (uint16_t)HAL_DAC_GetValue(&hdac, DAC_CHANNEL_1);
        m.u.tx_state.dac2 = (uint16_t)HAL_DAC_GetValue(&hdac, DAC_CHANNEL_2);
        m.u.tx_state.factor_x1000 = (uint16_t)(ts.tx_power_factor > 65.0f ? 65535u : ts.tx_power_factor * 1000.0f + 0.5f);
        m.u.tx_state.fwd_dw = oproto_x10(swrm.fwd_pwr);   /* NaN and negatives 0 (tx-review-3 finding 7) */
        m.u.tx_state.rev_dw = oproto_x10(swrm.rev_pwr);
        m.u.tx_state.swr_x100 = (swr >= 1.0f && swr < 655.0f) ? (uint16_t)(swr * 100.0f) : 0u;
        m.u.tx_state.pa_temp_x10 = Pmr171Meters_PaTempC(&pa) ? (int16_t)(pa * 10) : INT16_MIN;
        m.u.tx_state.supply_mv = (uint16_t)(pwmt.voltage * 10u);
        m.u.tx_state.mode = mode_out();
        m.u.tx_state.watt_limit = Pmr171TxProtect_WattLimit(m.u.tx_state.tx_hz);
        oproto_link_send(&P->link, &m, -1);
    }
#endif
#ifndef PMR171_NO_RX_AUDIO
    if (P == &ports[0] && oprxa_hold_poll(&rxa, now))
        rxa_told(OPRXA_RATE);               /* the backup's reads stopped: the audio sends again */
    if (P == &ports[0] && P->sub[OPS_AUDIO].rate)   /* whole frames, each only with OP_RESERVE left for replies */
        (void)oprxa_pump(&rxa, &P->link, port_room(), OP_RESERVE, OPRXA_SLOTS);
    if (P == &ports[0] && P->sub[OPS_IQ].rate) {    /* after the sound; none while the radio sends or a backup runs */
        const bool tx = ts.txrx_mode == TRX_MODE_TX;
        if (tx)
            opiq_cut(&iq);                  /* the frame begun before it doesn't go on after it; the middle stays: in split the dial is TX's now */
        else
            iq.centre = iq_middle();
        opiq_polled(&iq, now);
        (void)opiq_pump(&iq, &P->link, port_room(), OPIQ_SLOTS, tx || rxa.held);
    }
#endif
    if (due(OPS_SPECTRUM, now)) {
        const uint16_t n = P->sub[OPS_SPECTRUM].points;
        P->sub[OPS_SPECTRUM].last_ms = now;
        if (!stream_fits(OPROTO_HEADER + 2u + OPROTO_SPECTRUM_HEAD + n))
            return;                         /* the CDC is busy: this frame is skipped */
        if (Pmr171Spectrum_Read(spec_src, OPROTO_SRC_POINTS) != OPROTO_SRC_POINTS
            || oproto_reduce(spec_src, OPROTO_SRC_POINTS, spec_out, n) != n)
            return;
        struct oproto_msg m = { .type = OP_SPECTRUM };
        m.u.spectrum.frame = P->spec_frame++;
        /* the points' middle, in rx_hz's terms. Pmr171Spectrum_Read puts the receive point (the dial plus
           the CW dial offset) on the FFT's bin just under the middle (UiSpectrum_Pmr171Bins), so the middle
           is half a bin up: 47 Hz at 48 kHz and 512 bins. Fewer points cover the same span: the same middle */
        m.u.spectrum.span_hz = IQ_SAMPLE_RATE >> sd.magnify;
        m.u.spectrum.centre_hz = df.tune_new + freq_delta()
            + (uint32_t)(ts.dmod_mode == DEMOD_CW ? RadioManagement_GetCWDialOffset() : 0)
            + (m.u.spectrum.span_hz + sd.spec_len) / (2u * sd.spec_len);
        UiSpectrum_Pmr171Scale(&m.u.spectrum.floor_dbm_x10, &m.u.spectrum.step_x10);   /* dB re full scale, not dBm */
        m.u.spectrum.count = n;
        m.u.spectrum.points = spec_out;
        oproto_link_send(&P->link, &m, -1);
    }
}

/* ---- the main loop --------------------------------------------------------------- */
/* cat-unkey-3: a CAT program's PTT off came on this port: a key-up of the link's there ends with it */
void Pmr171Oproto_CatStop(int port)
{
    if (inited && port >= 0 && port < OP_PORTS)
        run(opctl_stopped(&ports[port].ctl, &ports[port].link, HAL_GetTick()));
}
/* cat-unkey-3: a HELLO on a port whose CAT program transmits is refused, so that program's PTT off still reaches the
 * CAT: on USB the port isn't claimed, and what is queued behind the HELLO is judged afresh, as behind a BYE */
static uint8_t link_hello_why(void *ctx)
{
    struct op_port *const p = ctx;
    const bool usb = p == &ports[0];
    if (!Pmr171Cat_KeyedOn(usb ? 0 : 1, usb && rtsrule_holds(&rts, p->link.now_ms)))
        return 0;
    if (usb && !p->link.hello)
        usbq_bye(&opq, &opq_io);
    return OPE_WHY_CAT_KEYED;
}
/* The port closed (and perhaps opened again): the session ends, a new HELLO is needed. */
static void port_closed(struct op_port *p, uint32_t count)
{
    P = p;
    streams_off();
    if (p->ctl.access == OPA_CONTROL)
        link_keys_off();                    /* a held key goes at once */
    p->settings_on = false;
    p->ft8_on = false;
    Pmr171Sstv_SessionEnd((int)(p - ports));   /* an armed picture goes with its session */
    Pmr171WsprTx_LinkGone((int)(p - ports));
    runs_gone((int)(p - ports));
    kiss_port_close(&kp[p - ports]);       /* no KISS out until it sends KISS again */
    Pmr171Aprs_KissClosed((int)(p - ports));   /* its queued KISS frame dropped, its KISS send ended */
    if (set_port == p) {
        set_port = NULL;
        Pmr171Menu_SetCancel();
    }
    run(opctl_lines(&p->ctl, &p->link, count));   /* drops a keyed PTT, closes the link */
    Pmr171Update_LinkGone((int)(p - ports));   /* the question or notice it asked for goes with it, unanswered */
}
/* ctl-tune: a tune a link started ends when that link has no control (closed, taken back, given back), as its PTT does;
   a tune from the radio's own key is no link's and runs on. The PTT's keep-alive is not asked: a client that hangs with
   its port open keeps its control, and its tune runs to the tune's own time limit. */
static void tune_owner_check(void)
{
    for (int i = 0; i < OP_PORTS; i++)
        if (ports[i].ctl.access != OPA_CONTROL)
            (void)Pmr171Tuner_Stop(i), sweep_gone(i);   /* sweep-app: its SWR sweep by the same rule */
}
static void link_closed(void) { port_closed(&ports[0], op_lines); }

/* ---- Bluetooth: USART1's bytes of ours, split from the A5 CAT by btmod ---------- */
int Pmr171Oproto_BtFeed(uint8_t b)
{
    if (!inited)
        return 0;
    P = &ports[1];
    bt_rx_ms = HAL_GetTick();
    oproto_link_rx(&P->link, &b, 1, bt_rx_ms);
    return oproto_dec_busy(&P->link.dec, bt_rx_ms) ? 1 : 0;
}
void Pmr171Oproto_BtClosed(void) { bt_drops++; }

/* KISS's bytes on USART1, split by btmod at a FEND outside ours and the A5 CAT */
int Pmr171Oproto_BtKiss(uint8_t b)
{
    if (!inited) return -1;
    const int r = kiss_port_take(&kp[1], false, b, HAL_GetTick(), kiss_rx, &ports[1]);
    if (pmr171_kiss_tnc == 0u) kiss_port_unset(&kp[1]);   /* passed over, not kept for a later device's first setting */
    kiss_access(&kp[1]);
    return r;
}

/* A Bluetooth device refused, or gone: the KISS settings held at its question go with it. USB's are never held. */
void Pmr171Oproto_BtKissDrop(void) { kiss_port_unset(&kp[1]); }

/* A frame decoded on the air: KISS data to each port that sent KISS since it opened, whole or not at all */
void Pmr171Oproto_KissOut(const uint8_t *f, uint16_t n)
{
    static uint8_t out[KISS_ENC_MAX(OPROTO_PACKET_MAX)];
#ifdef PMR171_DEV_PEEK
    DPK_NO(out);                                /* an opened message */
#endif
    if (!inited) return;
    const size_t k = kiss_encode(0, KISS_DATA, f, n, out, sizeof out);
    for (int i = 0; i < OP_PORTS; i++) {
        if (!kp[i].heard) continue;
        const uint32_t room = i ? Pmr171Bt_TxFree() : cdc_room();
        if (k && room >= k) link_send(&ports[i], out, k);
        else kiss_out_drops++;
    }
}

static bool port_hold(const struct op_port *p)
{
    return set_port == p || p->work >= MW_PASS_FRAMES;
}
/* page-roll: no packet from USB waits */
int Pmr171Oproto_RxEmpty(void)
{
    return !inited || opq.head == opq.tail;
}
int Pmr171Oproto_BtHold(void) { return inited && port_hold(&ports[1]); }

/* Each pass: a new count of frames, and a SET_VALUE in progress goes on. */
static void pass_begin(void)
{
    Pmr171Menu_PassBegin(tx_busy());
    for (int i = 0; i < OP_PORTS; i++) {
        P = &ports[i];
        P->work = 0;
        if (set_port == P && !opctl_in_control(&P->ctl)) {
            set_port = NULL;                /* taken back: the rest of its steps never run */
            Pmr171Menu_SetCancel();
            send_error(OPE_LISTEN_ONLY, set_type, set_seq);
        }
        if (set_port == P) {
            menu_port = i;
            (void)set_why(0);
            const int e = Pmr171Menu_SetMore(tx_busy(), reply_send);
            menu_port = -1;
            if (e == MW_PENDING)
                continue;
            set_port = NULL;
            if (e)
                send_error_why((uint8_t)e, set_type, set_seq, set_why(e));
        }
    }
}

static void bt_pass(uint32_t now)
{
    struct op_port *const b = &ports[1];
    if (b->link.hello && now - bt_rx_ms >= RTSRULE_IDLE_MS) {
        bt_drops++;                         /* no frame for 5 s: gone, as USB's idle rule */
        Pmr171Cat_PortSilent(1);            /* cat-unkey-3: and a CAT key-up that came on it */
        Pmr171Bt_MicDrop();                 /* and the mic PTT with it, asked again (link-fixes B) */
    }
    if (bt_drops != b->ctl.lines) {
        port_closed(b, bt_drops);           /* unkeys, lets its keys go, a new HELLO needed */
        Pmr171Oproto_BtKissDrop();
    }
}

static void usb_pass(uint32_t now)
{
    P = &ports[0];
    was_connected = true;
    if (opq.renew) {                        /* fix-376: plugged in anew, seen or not */
        usbq_reset(&opq, &opq_io);
        opq_cut(NULL);
    }
    if (op_lines != P->ctl.lines)
        link_closed();                      /* DTR moved since the last pass: before this pass's bytes */

    /* a byte at a time, the rest waiting at the cap; the bytes and their packet's time together */
    const uint32_t rx_ms = usbq_pass(&opq, &opq_io, &op_rx_ms);
    kiss_access(&kp[0]);
    /* cat-unkey-3: only whole frames keep the session, so a CAT program's packets don't; with some still queued
     * (a SET_VALUE under way), the last packet's time, as those aren't read yet */
    const bool session = !opq.byed;
    if (rtsrule_idle(&rts, opq.tail != opq.pass_head ? rx_ms : P->link.heard_ms, now)) {
        const uint32_t primask = __get_PRIMASK();   /* no frame for 5 s: closed, as DTR falling (HUPCL off) */
        __disable_irq();
        rtsrule_close(&rts);                /* bytes go to the CAT again; RTS keys after a new DTR rise */
        op_lines++;
        usbq_close_idle(&opq, &opq_io);     /* review-264d M1: as DTR falling, at the head rx_ms came with */
        __set_PRIMASK(primask);
        link_closed();
        if (session)                        /* not the claim a BYE left behind: the port is the CAT's by then */
            Pmr171Cat_PortSilent(0);
    }
    usbq_settle(&opq, &opq_io, usb_busy(now));
}

/* review-pf2b: the main loop's pass begins (CatDriver_HandleProtocol). Pmr171Cat_ServiceMid calls
 * Pmr171Oproto_Poll twice more a pass, so the per-pass caps (MW_PASS_FRAMES, the menu's steps,
 * MW_PASS_STEPS_TX in TX) reset here, once a pass, not at each call. */
void Pmr171Oproto_PassStart(void) { pass_due = true; }

void Pmr171Oproto_Poll(int connected)
{
    noise_poll();
    const bool hashing = upd_hash.busy;
    tune_owner_check();
    scan_poll();
    wspr_poll();
    sweep_poll();
    upd_hash_poll();
    if (dl_hash.busy && !hashing) diag_hash_poll();   /* one hash's slice a poll, up to three a pass */
    const uint32_t now = HAL_GetTick();
    if (dl_restart.armed) restart_poll(now);
    if (!inited) {
        for (int i = 0; i < OP_PORTS; i++) {
            oproto_link_init(&ports[i].link, i ? OPL_BT : OPL_USB, pmr171_rfpath_model, 0, OP_CAPS | OP_RXA_CAPS(i ? OPL_BT : OPL_USB) | OPROTO_CAP_NOISE | OPROTO_CAP_VFO | OPROTO_CAP_SCAN | (Pmr171Tuner_Present() ? OPROTO_CAP_TUNER : 0u) | OPROTO_CAP_SAT | OPROTO_CAP_SSTV | OPROTO_CAP_WEFAX | OPROTO_CAP_TEXT
                            | OPROTO_CAP_UPDATE | OPROTO_CAP_SETTAB, &handlers, &ports[i]);   /* bit 28: the serial update passed on the radio (6 Dec 2026) */
            ports[i].link.release = Pmr171_FirmwareName();   /* HELLO_ACK's release name (1.3) */
            ports[i].link.caps2 = caps2_now(ports[i].link.kind);
            ports[i].link.hello_why = link_hello_why;
            opctl_init(&ports[i].ctl);
            opctl_share(&ports[i].ctl, port_ctl, OP_PORTS);
            kiss_port_init(&kp[i]);
            ports[i].chan_pg = (struct oproto_pager){ chan_item, chan_last, &ports[i], 0, 0, 0, 0 };
        }
        rtsrule_init(&rts);
        inited = true;
    }
    if (pass_due) {
        pass_due = false;
#ifdef PMR171_DEV_PEEK
        if (scr_ask.on) screen_poll();   /* one read a pass: about 3 ms */
#endif
        pass_begin();
    }
    for (int i = 0; i < OP_PORTS; i++)      /* usb-control: Allow on the cable alone (port 0); Bluetooth keeps the prompt */
        opctl_usb_control(&ports[i].ctl, i == 0, pmr171_usb_control);
    if (!connected) {
        if (was_connected) {
            const uint32_t primask = __get_PRIMASK();
            __disable_irq();
            usbq_reset(&opq, &opq_io);      /* the bytes are gone, their marks and a BYE's drain */
            rtsrule_close(&rts);
            op_dtr = false;
            op_lines++;                     /* gone: as DTR falling */
            __set_PRIMASK(primask);
            link_closed();
            was_connected = false;
        }
    } else
        usb_pass(now);
    bt_pass(now);
    for (int i = 0; i < OP_PORTS; i++)      /* CHAN_READ's frames as each port has room (link-fix) */
        (void)oproto_pager_pump(&ports[i].chan_pg, &ports[i].link, OP_RESERVE);

    Pmr171Koch_Poll();                      /* the Koch sender's next group (no TX) */
    const bool line = Board_PttDahLinePressed() != 0 || Pmr171PttStop_Taken();   /* one that stopped a send too */
    if (line && !ptt_line)
        (void)key_in(OPCTL_KEY_PTT, now, false, now);   /* the radio's PTT ends a link's key-up */
    ptt_line = line;
    if (ks.button_pressed && !key_down)
        key_down_ms = now;                  /* the keypad's press began */
    key_down = ks.button_pressed;

    bool held = false;
    for (int i = 0; i < OP_PORTS; i++) {
        struct opctl_radio r;
        P = &ports[i];
        radio(&r);
        run(opctl_poll(&P->ctl, &P->link, &r, now));  /* the keep-alive, a refused or ended key-up, the prompt's timeout */
        held = held || P->ctl.access == OPA_CONTROL;
        streams_poll(now);
    }
    panel_poll(now);
    for (int n = 0; n < 4; n++) {           /* decoder text (stream 4), a few batches a pass at most */
        static struct oproto_msg kb;
        if (!Pmr171KbdRx_Poll(now, &kb) || text_push(&kb) == 0) break;
        Pmr171KbdRx_Sent();
    }
    link_keys_poll(now, held);
#ifndef PMR171_RX_ONLY
    {
        static struct oproto_msg ts_msg;    /* TEXT_STATE: the CW queue's stop rules, and its push */
        const int p = Pmr171CwText_Poll(now, &ts_msg);
        if (p >= 0 && p < OP_PORTS && ports[p].link.hello)
            oproto_link_send(&ports[p].link, &ts_msg, -1);
    }
#endif
    if (ports[0].settings_on || ports[1].settings_on)
        Pmr171Menu_PushPoll(push_send, push_but);
}
