/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the PMR-171 CAT protocol on top of UHSDR.
 * See pmr171_cat_glue.h.  The radio-side calls follow what the FT-817
 * emulation in drivers/cat/cat_driver.c does, so TX goes through the same
 * RadioManagement_Request_TxOn()/_TxOff() path and the same checks.
 */
#include "uhsdr_board.h"
#include "codec.h"   /* Codec_VolumeLineOut: HVOL (dead-settings) */
#include "pmr171_pttstop_glue.h"
#include "pmr171_wsprtx_glue.h"
#include "pmr171_usb_glue.h"
#include "pmr171_chanui_glue.h"
#include "wattset.h"
#include "pmr171_eepromcal_glue.h"   /* watts-power: the percent as watts */
#include "pmr171_cat_glue.h"
#include "pmr171_modekey_glue.h"   /* sb-digi: Pmr171ModeKey_DigiStart */
#include "pmr171_cwtext_glue.h"
#include "pmr171_fm_glue.h"
#include "pmr171_compass_glue.h"
#ifdef PMR171_BOARD
#include "pmr171_lights_glue.h"
#endif
#include "pmr171_txpolicy_glue.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"
#include "pmr171_afx.h"
#include "audio_driver.h"
#include "radio_management.h"
#include "ui_driver.h"
#include "ui_configuration.h"
#include "ui_spectrum.h"
#include "scope.h"                /* scope_set_floor: the spectrum/waterfall reference (CAT 0x23) */
#include "audio_nr.h"
#include "audio_agc.h"
#include "pmr171_pll_glue.h"
#include "pmr171_rfpath_glue.h"
#include "rxpanel.h"
#include "pmr171_rxsql_glue.h"
#include "cwpanel.h"
#include "cw_gen.h"
#include "cw_decoder.h"
#include "softdds.h"
#include "audio_filter.h"
#include "uhsdr_rtc.h"
#include "uikeys.h"               /* UK_MENU_*, UK_RX_STEP_HZ */
#include "settings.h"             /* ST_R_SPEC_SPEED */
#include "pmr171_menu_glue.h"
#include "pmr171_uikeys_glue.h"
#include "pmr171_uiapps_glue.h"
#include "mainview.h"             /* mv_disp_by_spec */
#include "pmr171_tuner_glue.h"
#include "pmr171_txrefuse_glue.h"  /* fix-376: a PTT on that came too late */
#include <string.h>

/* UHSDR's bool is an int typedef (uhsdr_types.h); the portable modules use
 * <stdbool.h>, which redefines bool as _Bool from here on.  The cat_driver.h
 * exports below keep UHSDR's type. */
typedef bool uhsdr_bool;
#include "menuwalk.h"             /* mw_ee_write (ft817-ee-guard); brings <stdbool.h>, so after the typedef */

/* UHSDR's FT-817 driver, built beside this glue under its own prefix (pmr171_ft817.c). */
int        Ft817Cat_InterfaceBufferAddData(uint8_t c);
int        Ft817Cat_AddDataOn(uint8_t c, uint8_t port, uint32_t at_ms);   /* pmr171_ft817.c: the byte, its link, when it came */
void       Ft817Cat_NoteNew(void);                       /* fix-376: a new USB configuration (its interrupt) */
void       Ft817Cat_DropOld(uint8_t port);               /* and the main loop: that link's bytes from before it */
uint32_t   Ft817Cat_Room(void);                          /* pmr171_ft817.c: free bytes in its buffer */
void       Ft817Cat_UsbResumed(uint32_t held_ms);        /* the port takes packets again: a cut command waits on */
void       Ft817Cat_DropPort(uint8_t port);              /* pmr171_ft817.c: a link's bytes not yet taken */
uint8_t    Ft817Cat_KeyPort(void);                       /* the link of the command that keyed */
void       Ft817Cat_NoteFall(void);                      /* cat-unkey: USB DTR fell (the USB interrupt) */
uhsdr_bool Ft817Cat_TakeFall(uint32_t *fall);            /* the live fall's count; retired once passed */
uint32_t   Ft817Cat_KeyAt(void);                         /* that count up to the command that keyed */
uhsdr_bool Ft817Cat_KeyRts(void);                        /* the key-up was the virtual RTS PTT's */
uhsdr_bool Ft817Cat_KeyedNext(uint8_t port);         /* cat-unkey-3: keyed on this link once its waiting commands ran */
uint8_t    Ft817Cat_CmdPort(void);                       /* the link of the command running now */
void       Ft817Cat_HandleProtocol(void);
uhsdr_bool Ft817Cat_CatPttActive(void);

#include "cat_dispatch.h"
#include "cwtext.h"               /* cat-cwtext: cwt_code */
#include "oproto.h"               /* OPROTO_TS_NOW, OPE_TX_REFUSED */
#include "txrefuse.h"             /* txr_from_txp */
#include "cal_hold.h"             /* cat-cal-ram: CAT's power calibration held in RAM */
#include "cat_status.h"
#include "channel_manager.h"
#ifdef PMR171_BOARD
#include "pmr171_uart_glue.h"
#include "pmr171_oproto_glue.h"
#include "pmr171_aprs_glue.h"      /* pmr171_kiss_tnc */
#include "pmr171_crypt_glue.h"
#include "pmr171_bt_glue.h"
#include "pmr171_nor_glue.h"   /* the SPI NOR, read only */
#include "pmr171_hop_glue.h"   /* Pmr171Hop_Cat: CAT 0x49 */
#include "pmr171_txrefuse_glue.h"   /* cat-tx-idle: TXR_CAT_IDLE */
#endif

/* ---- USB receive ring: written by the CDC interrupt, read by the main loop */
#define PMR171_RX_SIZE 512u
static volatile uint8_t  rx_buf[PMR171_RX_SIZE];
static volatile uint32_t rx_head, rx_tail;

static struct cat_ctx ctx;
static bool inited, was_connected, cat_ptt_active;
static enum cat_iface cat_ptt_iface;   /* the link CAT's key-up came on (cat-ptt-unplug) */
static enum cat_iface ft817_ptt_iface; /* the link the FT-817 driver's key-up came on */

/* cat-unkey: the host program let go of the port: DTR falling (it closed the port, or died, with
 * HUPCL on). The USB interrupt notes how many bytes each CAT path had been given at the fall; a
 * USB key-up made by bytes given before it ends, one made by later bytes stays, so a program that
 * runs with DTR low keys as before. In CW, where DTR is the CW key (cw_gen.c), a key-up ends only once DTR has
 * stayed low (PMR171_CAT_IDLE_CW_MS), CW text by CAT 0x08 at once. */
static volatile uint32_t rx_in;                        /* bytes put in rx_buf (USB interrupt) */
static uint32_t rx_out;                                /* bytes the main loop took from rx_buf */
static volatile uint32_t cat_fall_at;                  /* rx_in at the last DTR fall */
/* cat-unkey-2 (Aram's note 4 on #216): a fall is live until the main loop has taken every byte
 * before it and checked the key-up; no sentinel count, so the counts may wrap */
static volatile bool cat_fell;
static volatile bool usb_dtr;                          /* the last line-state request's DTR */
static uint32_t cat_ptt_at;                            /* rx_out when our USB key-up was asked */

/* cat-tx-idle: a USB CAT key-up, the FT-817 command set's or ours (A5 A5 frames), ends after 120 s
 * with no CAT byte from the PC, so a program that crashed keyed (Hamlib programs never drop DTR)
 * doesn't hold TX until the TX timer. The 120 s runs only once a CAT byte has come 10 s or more
 * into that key-up (#328, the owner's option A and Q109): Hamlib's FT-817 driver reads the TX
 * status right after each key-up it sends (ft817.c), so bytes in the first 10 s don't count; each
 * PTT on, a re-key included, starts its own 10 s. With the TX timer at 40 s to 2 min the timer ends a CAT
 * key-up first; with it longer or off, this rule ends it 120 s after the last CAT byte that came 10 s or more
 * into it. A protection trip drops the CAT flags (Pmr171TxProtect_Unkey), so the rule never acts on
 * a key-up that has already ended. Both times here only (Q110). */
#define PMR171_CAT_IDLE_MS       120000u   /* the quiet time that ends a USB CAT key-up */
#define PMR171_CAT_IDLE_GRACE_MS 10000u    /* CAT bytes this soon after the key-up don't arm it */
/* cat-cwtext: in CW DTR is the key, so its falling alone doesn't say the program closed the port. DTR low this long since a
 * fall after a USB key-up, with no CAT byte either, does: the key-up ends. A program that keys by DTR pauses
 * 1.7 s between words at 5 words a minute, but fldigi with RigCAT also holds its PTT while it waits for typing, and asks the
 * radio nothing: 15 s leaves its operator time to think */
#define PMR171_CAT_IDLE_CW_MS    15000u
static bool cw_fell[2];               /* per path (ours, FT-817): such a fall, DTR low since */
static uint32_t cw_fall[2];           /* and its count */
static enum cat_iface cat_text_iface; /* the link CAT 0x08's text came on */
static uint32_t cat_text_at;          /* rx_out when it was taken */
static volatile uint32_t usb_cat_n;   /* CAT bytes from the PC on USB (the USB interrupt, or the hand-off masked) */
static uint32_t idle_n, idle_ms, idle_up[2], idle_key[2];   /* main loop: usb_cat_n as last seen, when it last moved; per path, when a look first saw the key-up, and its PTT on's count */
static bool idle_was[2], idle_armed[2];   /* per path (FT-817, ours): keyed at the last look; a byte came since */
#ifdef PMR171_BOARD
#define CAT_IDLE_NOTE() Pmr171TxRefuse_Note(TXR_CAT_IDLE)   /* the links and the screen are told */
#else
#define CAT_IDLE_NOTE() ((void)0)
#endif

/* A PMR-171 frame is open: set by the USB interrupt on an A5 A5 packet, cleared by
 * the main loop once the ring is drained and the parser holds no partial frame
 * (the frame ended, or the parser dropped it).  While it is open every packet goes
 * to firmware/cat, so a frame split across packets is kept whole.  Better than the
 * stock, which sorts each packet on its own first two bytes and so sends a split
 * frame's tail to its other CAT path. */
static volatile bool pmr_open;
/* cat-kiss-model: where the bytes put in rx_buf stand, by the stock frames' own lengths, as the parser counts them:
 * whose the next packet is depends on this, never on how far the main loop has read */
struct stock_at { uint8_t sync, left; };               /* the A5s so far, 4 at most; the frame's bytes still to come */
static volatile struct stock_at stock_in;              /* of the open frames (pmr_open) */
static void stock_count(struct stock_at *s, uint8_t b)
{
    if (s->left != 0)
        s->left--;
    else if (b == 0xA5)
        s->sync += s->sync < 4u;
    else {
        s->left = s->sync == 4u && b >= 3u && b <= CAT_MAX_LEN ? b : 0;
        s->sync = 0;
    }
}

/* The link UHSDR's FT-817 driver last took bytes from: its replies go there. */
static volatile uint8_t ft817_port = CAT_IF_USB;
/* The link that last sent CAT bytes of either kind: GPS sentences go there (Pmr171Cat_GpsLine); USB until one has. */
static volatile uint8_t gps_port = CAT_IF_USB;
/* and when: for GPS_CAT_QUIET_MS after a CAT byte no sentence goes out. An FT-817 program (5 bytes, no header) would read one that
 * comes between its request and the answer as a frequency */
#define GPS_CAT_QUIET_MS 2000u
static volatile uint32_t gps_cat_ms;
static void cat_from(enum cat_iface port)
{
    gps_port = (uint8_t)port;
    gps_cat_ms = HAL_GetTick();
}
struct pmr171_ft817_link pmr171_ft817_link;
static int ft817_put(enum cat_iface port, uint8_t c, uint32_t at_ms)
{
    if (port == CAT_IF_USB)
        usb_cat_n++;                   /* cat-tx-idle */
    const int r = Ft817Cat_AddDataOn(c, (uint8_t)port, at_ms);
    if (r) {                           /* a refused byte doesn't move the replies to its link */
        ft817_port = (uint8_t)port;
        cat_from(port);
    }
    return r;
}
/* fix-376: a PTT on that comes late never keys: over 1 s after its last byte came to the radio, or,
 * on USB, from before the port closed (DTR fell) or was configured anew. In CW a DTR that falls is the
 * key going up, no closed port (fix-376-2): there the 1 s alone stops a PTT on from a program gone. */
#define PTT_LATE_MS 1000u
static uint32_t rx_at[PMR171_RX_SIZE];                 /* when each byte in rx_buf came (ms) */
static uint32_t rx_chunk_ms;                           /* main loop: and those being parsed */
/* main loop: this pass's start and the one before: the serial port and Bluetooth note no time, so a
 * byte of theirs counts from the last time they were read */
static uint32_t pass_ms, pass_was_ms;
static volatile uint32_t usb_fall_ms;                  /* the last DTR fall */
static volatile bool usb_new;                          /* a new configuration the main loop hasn't seen */
static volatile uint32_t rx_new_head, rx_new_in;       /* rx_head and rx_in at it */
_Static_assert(CAT_IF_USB == 0, "pmr171_ft817.c's Ft817Cat_AddDataOn takes 0 for USB");
_Static_assert(CAT_IF_COUNT <= 8, "pmr171_ft817.c keeps a bit for each link (FT817_LINKS)");
static uint32_t pmr_last_ms;           /* main loop: when the open frame last grew */
static volatile uint32_t rx_first_ms;  /* USB interrupt: when the oldest byte in rx_buf came */
#define PMR171_FRAME_IDLE_MS 500u      /* a partial frame idle this long is dropped */

CatInterfaceState CatDriver_GetInterfaceState(void)
{
    return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED ? CAT_CONNECTED : CAT_DISCONNECTED;
}

/* USB interrupt.  No room left returns 0 (byte dropped). */
static int pmr_ring_put(uint8_t c, uint32_t at_ms)
{
    uint32_t next = (rx_head + 1) % PMR171_RX_SIZE;
    usb_cat_n++;                       /* cat-tx-idle: from the PC, kept or not */
    if (next == rx_tail)
        return 0;
    if (rx_head == rx_tail)
        rx_first_ms = HAL_GetTick();
    rx_buf[rx_head] = c;
    rx_at[rx_head] = at_ms;
    rx_head = next;
    rx_in++;
    return 1;
}

/* USB interrupt: one CDC OUT packet, sorted by its first two bytes as the stock
 * does.  The stock's "--" packets (a text path not traced yet) go to the FT-817
 * driver with every other packet. */
static void cat_take(const uint8_t *buf, uint32_t len, uint32_t at_ms);
static uint32_t pmr_ring_room(void)
{
    return PMR171_RX_SIZE - 1u - (rx_head - rx_tail + PMR171_RX_SIZE) % PMR171_RX_SIZE;
}
/* a packet the stock CAT's frames start in. cat-unkey-3: a lone A5 too, where an FT-817 command would start (none
 * starts so), as a frame cut behind its first byte lost its PTT off */
static bool stock_first(const uint8_t *buf, uint32_t len)
{
    if (len == 1 && buf[0] == 0xA5)
        return (PMR171_FT817_ROOM - Ft817Cat_Room()) % 5u == 0;
    return len >= 2 && buf[0] == 0xA5 && buf[1] == 0xA5;
}
/* usb-rx-flow: which ring the next packet goes to is known only once it is here, so each needs the
 * room. All three are emptied by every main-loop pass in every mode, so none holds the port for
 * good. What else fills them (the serial port, the hand-off behind a BYE) leaves this room alone. */
int Pmr171Cat_UsbRoom(void)
{
    return pmr_ring_room() >= PMR171_USB_PKT && Ft817Cat_Room() >= PMR171_USB_PKT
#ifdef PMR171_BOARD
        && Pmr171Oproto_UsbRoom() >= PMR171_USB_PKT
#endif
        ;
}
void Pmr171Cat_UsbResumed(uint32_t held_ms)
{
    Ft817Cat_UsbResumed(held_ms);
#ifdef PMR171_BOARD
    Pmr171Oproto_UsbResumed(held_ms);
#endif
}
/* fix-376, USB interrupt: the class's Init: plugged in anew, or a bus reset. What the rings hold is
 * from before: the main loop drops it (cat_usb_service, usb_pass), however long it was held. */
void Pmr171Cat_UsbNew(void)
{
    rx_new_head = rx_head;
    rx_new_in = rx_in;
    usb_new = true;
    pmr_open = false;
    usb_dtr = false;
    Ft817Cat_NoteNew();
#ifdef PMR171_BOARD
    Pmr171Oproto_UsbNew();
#endif
}
int Pmr171Cat_PttLate(uint8_t port, uint32_t at_ms, int fell, int keyed)
{
    const uint32_t age = HAL_GetTick() - at_ms;
    /* the fall's time for a command the open protocol's queue handed over after the fall's note */
    const bool closed = ts.dmod_mode != DEMOD_CW && (fell || HAL_GetTick() - usb_fall_ms < age);
    if (age <= PTT_LATE_MS && !(port == CAT_IF_USB && (usb_new || closed)))
        return 0;
    if (!keyed && ts.txrx_mode != TRX_MODE_TX)   /* a refusal's note ends a send under way */
        Pmr171TxRefuse_Note(TXR_PTT_LATE);
    return 1;
}
#ifdef PMR171_BOARD
void Ft817Cat_DropPtt(void);
/* review-264d M2, USB interrupt: a packet the open protocol's full ring dropped whole (counted
 * there, opq.drops). An FT-817 PTT off in it is acted on as the driver would (FT817_PTT_OFF:
 * CatDriver_CatEnableTX(false), glue_set_ptt(false)), flags only; TX off is the safe side. */
static void usb_dropped(const uint8_t *buf, uint32_t len)
{
    if (len % 5u != 0 || (len >= 2 && ((buf[0] == 0xC3 && buf[1] == 0x5A) || (buf[0] == 0xA5 && buf[1] == 0xA5))))
        return;
    for (uint32_t i = 4; i < len; i += 5)
        if (buf[i] == 0x88) {
            cat_ptt_active = false;
            Ft817Cat_DropPtt();
            RadioManagement_Request_TxOffCmd();
            return;
        }
}
#endif
void Pmr171Cat_UsbReceive(const uint8_t *buf, uint32_t len)
{
    if (len == 0)
        return;
#ifdef PMR171_BOARD
    /* the open protocol first (C3 5A, or one of its frames open).
     * bye-simple: while its ring holds packets (a BYE's drain hands them over in
     * the main loop), every packet queues behind them, so none overtakes. */
    const int r = Pmr171Oproto_UsbReceive(buf, len);
    if (r < 0)                              /* review-264d M2: the ring full: never silent */
        usb_dropped(buf, len);
    if (r != 0)
        return;
#endif
    cat_take(buf, len, HAL_GetTick());
}

#ifdef PMR171_BOARD
/* cat-unkey-3: a frame of ours or KISS's may begin here: C3 5A (or a C3 the packet ends on), or a FEND. The gate then has
 * the last word: an FT-817 EEPROM read or write at an address starting C0 is still the CAT's (kiss_port_wants) */
static bool link_first(const uint8_t *p, uint32_t n)
{
    if (n == 0)
        return false;
    return p[0] == 0xC3 ? n == 1 || p[1] == 0x5A : p[0] == 0xC0;
}
/* cat-unkey-3: where in a CAT packet such a frame begins, n for nowhere: only where a command would, behind whole stock
 * frames or FT-817 commands. The USB interrupt, or the main loop's drain. */
uint32_t Pmr171Cat_LinkAt(const uint8_t *p, uint32_t n)
{
    uint32_t i = 0;
    if (pmr_open || (n >= 2 && p[0] == 0xA5 && p[1] == 0xA5)) {
        struct stock_at s = { pmr_open ? stock_in.sync : 0, pmr_open ? stock_in.left : 0 };
        while (i < n) {                      /* a frame may have begun in an earlier packet: CW text is longer than one */
            const bool in = s.left != 0;
            stock_count(&s, p[i++]);
            if (in && s.left == 0 && link_first(p + i, n - i))
                return i;
        }
        return n;
    }
    const uint32_t part = (PMR171_FT817_ROOM - Ft817Cat_Room()) % 5u;   /* a command begun by an earlier packet */
    for (i = (5u - part) % 5u; i < n; i += 5u)
        if (i != 0 && link_first(p + i, n - i))
            return i;
    return n;
}
/* cat-unkey-3: FT-817 bytes behind a frame of ours in one packet, copied without their PTT ons: whatever a sender put
 * there, data must not key. Returns the bytes kept. */
static uint32_t ft817_no_key(uint8_t *to, const uint8_t *buf, uint32_t len)
{
    uint32_t n = 0, at = (PMR171_FT817_ROOM - Ft817Cat_Room()) % 5u;
    for (uint32_t i = 0; i < len; i++) {
        to[n++] = buf[i];
        if (++at < 5u)
            continue;
        at = 0;
        if (buf[i] == 0x08 && n < 5u) {      /* its first bytes came in an earlier packet */
            Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
            at = (PMR171_FT817_ROOM - Ft817Cat_Room()) % 5u;   /* cat-unkey-5: the serial port's cut command stays */
            n = 0;
        } else if (buf[i] == 0x08)
            n -= 5u;
    }
    return n;
}
/* cat-unkey-3, main loop: a CAT program holds TX over this port (0 USB, 1 Bluetooth), or will once the commands that
 * came before have run. rts_held: USB's RTS has keyed for a while (rtsrule_holds) */
int Pmr171Cat_KeyedOn(int bt, int rts_held)
{
    const enum cat_iface i = bt ? CAT_IF_BT : CAT_IF_USB;
    return (cat_ptt_active && cat_ptt_iface == i) || Ft817Cat_KeyedNext((uint8_t)i)
        || (rts_held && Ft817Cat_CatPttActive() && Ft817Cat_KeyRts())
        || (Pmr171CwText_Cat() && cat_text_iface == i);
}
/* cat-unkey-3, main loop: a CAT PTT off came inside a link session on USB: what that port's CAT keyed ends, and TX off
 * is asked as by any CAT PTT off. The link's own key-up: Pmr171Oproto_CatStop */
void Pmr171Cat_UsbStop(void)
{
    if (cat_ptt_iface == CAT_IF_USB)
        cat_ptt_active = false;
    if (Ft817Cat_CatPttActive() && Ft817Cat_KeyPort() == (uint8_t)CAT_IF_USB)
        Ft817Cat_DropPtt();
    RadioManagement_Request_TxOffCmd();
}
/* the open protocol or KISS may take the next packet: no stock frame goes on into it (the interrupt, or the drain) */
int Pmr171Cat_UsbLinkMay(void) { return !pmr_open || (stock_in.sync == 0 && stock_in.left == 0); }
/* and main loop: the stock frames before it aren't all read yet, so it waits its turn */
int Pmr171Cat_UsbUnread(void) { return pmr_open; }
/* main loop: a packet behind a BYE the open protocol didn't take: the gate's CAT side, as the interrupt */
int Pmr171Cat_UsbHandOff(const uint8_t *buf, uint32_t len, uint32_t at_ms, int behind)
{
    if (len == 0)
        return 1;
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    /* review-264 R3a: the FT-817 buffer takes the whole packet or none of it (0); the stock
     * ring the same (review-264b N4). usb-rx-flow: and leaves a packet's room, the one asked for */
    const int room = (pmr_open || stock_first(buf, len)
                      ? pmr_ring_room() : Ft817Cat_Room()) >= len + PMR171_USB_PKT;
    uint8_t kept[PMR171_USB_PKT];
    if (room && behind && len <= sizeof kept && !pmr_open && !stock_first(buf, len)) {
        len = ft817_no_key(kept, buf, len);
        buf = kept;
    }
    if (room && len != 0)
        cat_take(buf, len, at_ms);
    __set_PRIMASK(primask);
    return room;
}
/* main loop: USB bytes behind a BYE were lost: the FT-817 driver drops the USB command they cut,
 * whole commands kept (review-264 R3b, review-264b N1) */
void Pmr171Cat_UsbLost(void) { Ft817Cat_DropPort((uint8_t)CAT_IF_USB); }
#endif

/* cat-unkey-3: a stop behind a stock frame cut short, which would take its bytes for its own until 500 ms of quiet
 * dropped them all: the FT-817's in packets of whole commands, noted here; the stock's in cat_usb_service */
static volatile bool usb_ft_off;
static void note_ft_off(const uint8_t *buf, uint32_t len)
{
    static const uint8_t off[5] = { 0, 0, 0, 0, 0x88 };
    if (len % 5u == 0)
        for (uint32_t i = 0; i < len; i += 5u)
            if (memcmp(buf + i, off, sizeof off) == 0)
                usb_ft_off = true;
}
/* USB interrupt (or the hand-off, masked): a packet that isn't the open protocol's */
static void cat_take(const uint8_t *buf, uint32_t len, uint32_t at_ms)
{
    if (pmr_open || stock_first(buf, len)) {
        struct stock_at s = { 0, 0 };
        if (pmr_open) {
            note_ft_off(buf, len);
            s.sync = stock_in.sync;
            s.left = stock_in.left;
        }
        pmr_open = true;
        for (uint32_t i = 0; i < len; i++) {
            stock_count(&s, buf[i]);
            (void)pmr_ring_put(buf[i], at_ms);
        }
        stock_in.sync = s.sync;
        stock_in.left = s.left;
    } else {
        /* cat-kiss-model-2: a PTT off of either kind that the FT-817 driver, five bytes by five, won't read as one. One it
         * reads is left to it, in its turn: a PTT on behind it stands. The queue looks for its own (usbq_stop) */
        static uint8_t ft_zeros, ft_off_n;
        bool off = false;
        for (uint32_t i = 0; i < len; i++) {
            off |= buf[i] == 0x88 && ft_zeros == 4u && (PMR171_FT817_ROOM - Ft817Cat_Room()) % 5u != 4u;
            off |= cat_off_feed(&ft_off_n, buf[i]);
            ft_zeros = buf[i] != 0 ? 0 : ft_zeros < 4u ? ft_zeros + 1u : 4u;
            (void)ft817_put(CAT_IF_USB, buf[i], at_ms);
        }
#ifdef PMR171_BOARD
        if (off && !Pmr171Oproto_UsbQueued())
            usb_ft_off = true;
#else
        (void)off;
#endif
    }
}

/* One byte, as a one-byte packet. */
int CatDriver_InterfaceBufferAddData(uint8_t c)
{
    if (pmr_open)
        return pmr_ring_put(c, HAL_GetTick());
    return ft817_put(CAT_IF_USB, c, HAL_GetTick());
}

static void glue_send(enum cat_iface iface, const uint8_t *frame, size_t len)
{
    if (len == 0 || len > 0xFFFFu)
        return;
#ifdef PMR171_BOARD
    if (iface == CAT_IF_RS232) {
        (void)Pmr171Uart_Send(frame, (uint32_t)len);   /* queued, never waits */
        return;
    }
    if (iface == CAT_IF_BT) {
        (void)Pmr171Bt_Send(frame, (uint32_t)len);     /* USART1, never waits */
        return;
    }
#endif
    if (iface != CAT_IF_USB)
        return;
    /* usb-rx-flow: whole or not at all: over a full ring it would wipe out what waits in it */
    if (CatDriver_GetInterfaceState() == CAT_CONNECTED && len <= CDC_Tx_Free())
        CDC_Transmit_FS((uint8_t *)frame, (uint16_t)len);
}

#ifdef PMR171_BOARD
/* stock-small M17, the stock's GPS_TRANS: a sentence of the GPS module, whole, to the link that last sent CAT bytes. Main
 * loop. Never into a link our own app has open, nor among KISS's packets: both frame what they send; nor while a program sends
 * CAT: that one is left out, the next is a second away. 1 when it was offered */
int Pmr171Cat_GpsLine(const uint8_t *line, uint32_t n)
{
    const uint32_t last = gps_cat_ms;   /* before the clock is read: a byte may come in between */
    if (HAL_GetTick() - last < GPS_CAT_QUIET_MS)
        return 0;
    const enum cat_iface to = (enum cat_iface)gps_port;
    if (to != CAT_IF_RS232 && (pmr171_kiss_tnc || (Pmr171Oproto_LinkState(to == CAT_IF_BT ? 1 : 0, NULL) & 1)))
        return 0;
    glue_send(to, line, n);
    return 1;
}
#endif

/* ---- helpers --------------------------------------------------------------- */
/* Same correction as the FT-817 emulation: in digital IQ output mode the host
 * sees the real tune frequency, not the translated one. */
static uint32_t freq_delta(void)
{
    if (ts.xlat == 0 && ts.tx_audio_source == TX_AUDIO_DIGIQ)
        return (uint32_t)AudioDriver_GetTranslateFreq();
    return 0;
}

static void sandbox_note(void)
{
    if (ts.flags1 & FLAGS1_CAT_IN_SANDBOX)
        ts.cat_band_index = ts.band->band_mode;
}

static VfoReg *other_vfo(void)
{
    return &vfo[is_vfo_b() ? VFO_A : VFO_B].band[ts.band->band_mode];
}

/* cat-modes: UHSDR's demod mode as the mode rule CAT and the link share (cat_dispatch.h); SAM is AM,
 * and a mode none of these is CAT_RM_COUNT (read back as USB; any set moves it). */
void Pmr171Cat_ModeNow(uint8_t dmod, struct cat_rsel *s)
{
    s->cw_lsb = ts.cw_lsb;
    s->digi_lsb = ts.digi_lsb;
    switch (dmod) {
    case DEMOD_USB:  s->mode = CAT_RM_USB;  break;
    case DEMOD_LSB:  s->mode = CAT_RM_LSB;  break;
    case DEMOD_CW:   s->mode = CAT_RM_CW;   break;
    case DEMOD_AM:
    case DEMOD_SAM:  s->mode = CAT_RM_AM;   break;
    case DEMOD_FM:   s->mode = CAT_RM_FM;   break;
    case DEMOD_DIGI: s->mode = CAT_RM_DIGI; break;
    default:         s->mode = CAT_RM_COUNT; break;
    }
}

uint8_t Pmr171Cat_ModeDemod(uint8_t rm)
{
    static const uint8_t d[CAT_RM_COUNT] = { DEMOD_LSB, DEMOD_USB, DEMOD_CW, DEMOD_AM, DEMOD_FM, DEMOD_DIGI };
    return rm < CAT_RM_COUNT ? d[rm] : DEMOD_USB;
}

/* cat-b9: the code a program last named CW by, by wire (0 the stock CAT, 1 the link, 2 the FT-817's CAT) and VFO, 0 none:
 * held while that VFO stays in CW, looked at each pass of the main loop. CW picked on the radio reads as 3 on the stock
 * CAT, which Hamlib calls CW (2 is its CWR), and as 2, CW, on the other two */
static uint8_t cw_told[3][2];
void Pmr171Cat_CwTold(int link, int b, uint8_t code)
{
    if ((b == (int)is_vfo_b() ? ts.dmod_mode : other_vfo()->decod_mode) != DEMOD_CW)
        cw_told[link][b] = 0;
    else if (code == CAT_M_CWR || code == CAT_M_CWL)
        cw_told[link][b] = code;
}
uint8_t Pmr171Cat_CwCode(int link, int b, uint8_t code)
{
    Pmr171Cat_CwTold(link, b, 0);
    return cat_cw_answer(link == 0 && cw_told[link][b] == 0 ? CAT_M_CWL : cw_told[link][b], code);
}
static void cw_told_pass(void)
{
    for (int i = 0; i < 6; i++) Pmr171Cat_CwTold(i >> 1, i & 1, 0);
}

static uint8_t mode_to_cat(uint8_t dmod)
{
    struct cat_rsel s;
    Pmr171Cat_ModeNow(dmod, &s);
    return cat_rsel_to_cat(&s);
}

/* scan-remote-stop: 1 when a set to this mode is taken (or is on already), 0 refused: the check ModeApply makes */
int Pmr171Cat_ModeTaken(const struct cat_rsel *want)
{
    return cat_mode_applies(cat_rsel_to_cat(want), 1); // am-fm-translation: FM always, as ModeApply
}

/* The mode a set leaves: 1 when it moved.  Plain DIGI, no codec, unless a DIGI mode is on already. */
int Pmr171Cat_ModeApply(const struct cat_rsel *want, int digi_named)
{
    struct cat_rsel now, w = *want;
    Pmr171Cat_ModeNow(ts.dmod_mode, &now);
    ts.digi_lsb = now.digi_lsb;       /* sideband-free: never the auto side; a side CAT or the link names is the user's pick */
    if (!digi_named)
        w.digi_lsb = now.digi_lsb;    /* none named: the side stays the user's */
    const int names = digi_named || w.mode == CAT_RM_LSB || w.mode == CAT_RM_USB;   /* sb-pick: the set names a side */
    if (!cat_rsel_set(&now, &w, 1)) {   // am-fm-translation: FM always; SetDemodMode turns the I/Q shift on when it is off
        if (names && now.mode == w.mode)
            Pmr171ModeKey_ProgSide();   /* the side in use already: held all the same */
        return 0;
    }
    const uint8_t d = Pmr171Cat_ModeDemod(now.mode);
    const int into_digi = d == DEMOD_DIGI && ts.dmod_mode != DEMOD_DIGI;
    if (into_digi)
        ts.digital_mode = DigitalMode_None;
    ts.cw_lsb = false;   /* sideband-free round 5: CW's one side, whatever the wire said */
    ts.digi_lsb = now.digi_lsb;
    if (into_digi && !digi_named)
        Pmr171ModeKey_DigiStart();   /* sb-digi: plain DIGI's own pick, USB until one, never a side another mode left */
    RadioManagement_SetDemodMode(d);
    if (names)
        Pmr171ModeKey_ProgSide();   /* sb-pick: remembered by the user's rule, at the dial it was set at, and held */
    else
        (void)Pmr171ModeKey_Now();
    return 1;
}

/* ---- struct cat_radio_ops ---------------------------------------------- */
/* fix-374-2: a frequency set carries the other VFO's as the program last knew it. b_told: that frequency as the last
 * status told it, 0 when the program had set it itself (b_set). b_held: one sent back and not written, for a split on */
static uint32_t b_told, b_set, b_held;
static uint32_t tell_b(uint32_t hz)
{
    b_told = hz == b_set ? 0 : hz;
    if (b_told) b_set = 0;
    b_held = 0;
    return hz;
}

/* am-level: the mode a program just set by CAT (0x0A) holds through the next frequency it sets (0x09), onto a new band too,
 * whose sideband (or the air band's AM) would else be picked. Not once the mode, the band, the VFO or the dial was changed
 * since, even back again: looked at each pass of the main loop (am-level-2) */
static uint32_t cat_kept, cat_kept_band, cat_kept_hz;   /* the demod + 1, 0 none, the band and the dial it was set on */
/* side-lows: the mode code + 1 of VFO A and B as the program last sent or read it, 0 none. Hamlib sends both VFOs' in every
 * frame, one of them only as it last knew it */
static uint32_t cat_kept_m[2];
static bool cat_kept_now(void)
{
    if (cat_kept != ts.dmod_mode + 1u || cat_kept_band != ts.band->band_mode || cat_kept_hz != df.tune_new)
        cat_kept = 0;
    return cat_kept != 0;
}

static void glue_set_freq(uint32_t a_hz, uint32_t b_hz)
{
    const bool on_b = is_vfo_b();
    const uint32_t act = on_b ? b_hz : a_hz, oth = on_b ? a_hz : b_hz;
    const bool told = oth == b_told, split = Pmr171ChanUi_SplitSet();
    bool oth_chan = false;

    if (Pmr171PttStop_OnAir())
        return;   /* review-fixes: never in TX, as the link's STATE_SET (the dispatcher drops it too) */
    if (act) {
        const uint32_t f = act - freq_delta();
        oth_chan = Pmr171ChanUi_RemoteSet(f);   /* scan-remote-stop: a running scan ends */
        if (f != df.tune_new) {
            const bool keep = cat_kept_now();
            cat_kept = 0;
            Pmr171ChanUi_FreqMoved(df.tune_new, f);   /* chan-txoff (review-251 F3): no channel's frequency */
            if (ts.flags1 & FLAGS1_CAT_IN_SANDBOX) {
                sandbox_note();
                df.tune_new = f;          /* applied by the main loop; the sandbox keeps the band memory out */
            } else if (keep)
                Pmr171UiKeys_TuneBandKeep(f);
            else
                Pmr171UiKeys_TuneBand(f); /* dial-fix-2: as the link's STATE_SET, the band memory moves with the frequency */
            Pmr171ChanUi_RemoteApply();   /* before the other VFO, and a power or split set in the same pass */
        }
    }
    if (!oth)
        return;
    /* scan-remote-stop: with split off, the frequency the radio told sent back is no set, neither over the TX frequency of
     * the channel the scan ended on nor, a channel's, into the VFO's own. fix-374-2: with split on it is where TX goes.
     * fix-374-3: nor when the program sends it again before it reads the status */
    const bool again = oth == b_held;
    b_held = 0;
    if (told && !split && (oth_chan || again))
        b_held = oth;
    else if (told && !split)
        other_vfo()->dial_value = oth;    /* dial-fix-2: after the band move, the new band's other VFO */
    else {
        b_set = oth;
        Pmr171ChanUi_RemoteB(oth, split);
    }
}

static void glue_set_mode(uint8_t a_mode, uint8_t b_mode)
{
    const bool on_b = is_vfo_b();
    struct cat_rsel s;

    if (Pmr171PttStop_OnAir())
        return;   /* tx-vu-2: no mode change in TX, as the link's SET and the Mode key (the dispatcher drops it too) */
    Pmr171Cat_ModeNow(ts.dmod_mode, &s);
    if (cat_rsel_from_cat(on_b ? b_mode : a_mode, &s) && Pmr171Cat_ModeTaken(&s))
        (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_MODE);   /* scan-remote-stop: a refused mode ends no scan */
    const uint8_t oth_was = other_vfo()->decod_mode;
    Pmr171Cat_ModeNow(other_vfo()->decod_mode, &s);
    const bool oth_sent = cat_rsel_from_cat(on_b ? a_mode : b_mode, &s);
    if (oth_sent)
        other_vfo()->decod_mode = Pmr171Cat_ModeDemod(s.mode);
    const bool oth_new = other_vfo()->decod_mode != oth_was;
    if (oth_sent)
        Pmr171ModeKey_ProgOther(other_vfo()->decod_mode, oth_new);   /* side-lows: its side, held at the program's swap */
    const bool along = cat_kept_m[!on_b] == (on_b ? a_mode : b_mode) + 1u;   /* the other VFO's as the program knew it: not what it sets */
    if (a_mode != 0xFFu) cat_kept_m[0] = a_mode + 1u;
    if (b_mode != 0xFFu) cat_kept_m[1] = b_mode + 1u;
    Pmr171Cat_CwTold(0, !on_b, on_b ? a_mode : b_mode);
    Pmr171Cat_CwTold(0, on_b, on_b ? b_mode : a_mode);   /* in CW already: the code may be the other one */

    Pmr171Cat_ModeNow(ts.dmod_mode, &s);   /* cat-modes: the link's rule (cat_mode_applies), AM included */
    if (!cat_rsel_from_cat(on_b ? b_mode : a_mode, &s))
        return;
    /* Hamlib sends both VFOs' modes: only the other one's new is no set of this one's, but for one sent along as the program
     * knew it (side-lows: from the band before, each band has its own VFO B) */
    if (ts.dmod_mode == Pmr171Cat_ModeDemod(s.mode) && oth_new && !along)
        return;
    if (Pmr171Cat_ModeApply(&s, 0)) {
        sandbox_note();
        UiDriver_UpdateDisplayAfterParamChange();
    }
    Pmr171Cat_CwTold(0, on_b, on_b ? b_mode : a_mode);
    if (ts.dmod_mode == Pmr171Cat_ModeDemod(s.mode)) {
        cat_kept = ts.dmod_mode + 1u;
        cat_kept_band = ts.band->band_mode;
        cat_kept_hz = df.tune_new;   /* after the mode: CW's shift moves the dial */
    }
}

/* Same as CatDriver_CatEnableTX() in the FT-817 driver. */
static void glue_set_ptt(bool tx)
{
    if (tx) {
        if (Pmr171Cat_PttLate((uint8_t)ctx.active, ctx.active == CAT_IF_USB ? rx_chunk_ms : pass_was_ms,
                              cat_fell && (int32_t)(cat_fall_at - rx_out) >= 0, cat_ptt_active))
            return;
        if (!cat_ptt_active)
            Pmr171Ptt_LinkPress();            /* CAT's PTT stops any automatic send first */
        if (RadioManagement_IsTxDisabled() == false) {
            cat_ptt_active = RadioManagement_Request_TxOnCat();   /* the stock's PTT source 2 (keyup-exp-2); a refused key-up holds nothing */
            cat_ptt_iface = ctx.active;
            cat_ptt_at = rx_out;              /* cat-unkey: the bytes taken up to this request */
        }
    } else {
        cat_ptt_active = false;
        RadioManagement_Request_TxOffCmd();
    }
}

/* the program's own PTT command. Its off is a plain release; glue_set_ptt's other callers end TX at once
 * (a lost link, a closed port, no command in 10 s) */
static void glue_ptt_cmd(bool tx)
{
    glue_set_ptt(tx);
#ifdef PMR171_BOARD
    if (!tx && ctx.active == CAT_IF_BT)
        Pmr171Oproto_CatStop(1);              /* cat-unkey-3: a stop always works: the app's over on the same link ends too */
#endif
    if (!tx)
        RadioManagement_Released((uint8_t)(1u + (unsigned)ctx.active));
}
/* cat-cwtext: CAT 0x08's text goes out by the radio's own CW text sender, so by RadioManagement_Request_TxOn and every check
 * of a key-up, under the rules of CAT's PTT. Whole or not at all: refused out of CW, on a character with no Morse code, while
 * anything sends, is keyed or asked for, while a scan runs, and when it comes late, as a PTT on does. DTR falling behind it means the program
 * closed the port, in CW too: nobody keys by DTR in a text. It ends by itself; every program's TX off ends it sooner
 * (Pmr171PttStop_ProgramOff) */
#ifndef PMR171_RX_ONLY
static void glue_cw_text(const uint8_t *text, uint8_t n)
{
    const bool usb = ctx.active == CAT_IF_USB;
    const uint32_t at_ms = usb ? rx_chunk_ms : pass_was_ms;
    bool code = false;
    for (uint8_t i = 0; i < n; i++) {
        if (text[i] != ' ' && cwt_code((char)text[i]) == 0)
            return;
        code = code || text[i] != ' ';
    }
    if (!code || ts.dmod_mode != DEMOD_CW)
        return;
    if (Pmr171PttStop_OnAir() || Pmr171PttStop_Sending() || Pmr171PttStop_Taken() || Pmr171CwText_Busy() || ts.ptt_req
        || CatDriver_CatPttActive() || Board_PttDahLinePressed() || Board_DitLinePressed()
        || Pmr171ChanUi_Scanning())           /* a key-up stops a scan on its own channel and mode, not the text's */
        return;                               /* no note: a refusal's note ends a send under way */
    if (Pmr171Cat_PttLate((uint8_t)ctx.active, at_ms, 0, 0))
        return;
    const uint32_t fell_ms = usb_fall_ms, now = HAL_GetTick();
    if (usb && ((cat_fell && (int32_t)(cat_fall_at - rx_out) >= 0) || now - fell_ms < now - at_ms)) {
        Pmr171TxRefuse_Note(TXR_PTT_LATE);
        return;
    }
    const int no = Pmr171CwText_Send(PMR171_CWT_CAT, 1, OPROTO_TS_NOW, text, n);
    if (no == 0) {
        cat_text_iface = ctx.active;
        cat_text_at = rx_out;
    } else if (no == OPE_TX_REFUSED) {
        const txp_result_t p = Pmr171TxPolicy_Check(Pmr171UiKeys_KeyUpHz(), ts.dmod_mode);
        if (p != TXP_OK)                      /* else Crypt, which says so itself */
            Pmr171TxRefuse_Note(txr_from_txp(p));
    }
}
#endif
void Pmr171Cat_Ft817Released(void) { RadioManagement_Released((uint8_t)(1u + (unsigned)ft817_ptt_iface)); }

static void glue_select_vfo(bool want_b)
{
    if (Pmr171PttStop_OnAir())
        return;   /* tx-vu-3: no VFO swap in TX (the dispatcher drops it too); UiAction_ToggleVfoAB refuses it as well */
    if (want_b != is_vfo_b()) {
        b_told = b_set = b_held = 0;   /* fix-374-2: the other VFO is another one now */
        cat_kept = 0;
        Pmr171ModeKey_Prog(1);    /* sb-pick: a side the program set stays */
        UiAction_ToggleVfoAB();
        Pmr171ModeKey_Prog(0);
    }
}


static void glue_set_split(bool on)
{
    if (Pmr171PttStop_OnAir())
        return;   /* tx-vu-3: no split change in TX: it would move the TX frequency with no TX check */
    if (on != is_splitmode())
        UiDriver_SetSplitMode(on);
}

/* fix-374-2: 0x1C: a running scan ends first; on, TX goes to the other VFO's frequency as the program last sent it */
static void cat_set_split(bool on)
{
    if (Pmr171PttStop_OnAir())
        return;   /* as glue_set_split: refused, so it ends no scan */
    Pmr171ChanUi_RemoteWill(PMR171_RK_SPLIT, on);
    glue_set_split(on);
    if (on && b_held) {
        b_set = b_held;
        Pmr171ChanUi_RemoteB(b_held, true);
    }
    b_held = 0;
}

static void cat_power(power_level_t lvl)
{
    Pmr171ChanUi_RemoteWill(PMR171_RK_POWER, (uint8_t)lvl);   /* fix-374-2: a running scan ends first */
    RadioManagement_SetPowerLevel(ts.band, lvl);
}

static power_level_t percent_to_level(int32_t pct)
{
    if (pct >= 90) return PA_LEVEL_FULL;
    if (pct >= 60) return PA_LEVEL_HIGH;
    if (pct >= 30) return PA_LEVEL_MEDIUM;
    if (pct >= 10) return PA_LEVEL_LOW;
    return PA_LEVEL_MINIMAL;
}

static const rxp_row_t *rx_row(void)
{
    return rxp_row(pmr171_rfpath_model, RXP_ANY);
}

/* A receive panel control's value (firmware/rxpanel, already in its range) on the
 * UHSDR field rx-panels names, applied as UHSDR's own menu or encoder applies it.
 * UHSDR's menus keep their own ranges. */
static void glue_rx_ctl(rxp_ctl_t c, int32_t f)
{
    switch (c) {
    case RXP_RFG:  Pmr171Pll_SetGain((uint8_t)f); break;
    case RXP_AMP:  /* B narrows RFG to 0-48: clip it, then resend the gain word */
        pmr171_ab = (uint8_t)f;
        Pmr171Pll_SetGain((uint8_t)rxp_clamp(rx_row(), RXP_RFG, pmr171_ab, pmr171_rfg));
        break;
    case RXP_IFG:  /* UHSDR's AGC threshold: set, then AudioDriver_AgcWdsp_Set */
        agc_wdsp_conf.thresh = (int)f;
        AudioDriver_AgcWdsp_Set();
        break;
    case RXP_AGC:  /* UHSDR's AGC mode: switch_mode, so AGC_prep really switches */
        agc_wdsp_conf.mode = (uint8_t)f;
        agc_wdsp_conf.switch_mode = 1;
        AudioDriver_AgcWdsp_Set();
        break;
    case RXP_SQL:  *Pmr171RxSql_Now() = (uint8_t)f; break;
    case RXP_NR:   /* UHSDR's NR strength: the alpha only, while NR is on */
        ts.dsp.nr_strength = (uint8_t)f;
        if (ts.dsp.active & DSP_NR_ENABLE)
            nr_params.alpha = 0.799 + ((float32_t)ts.dsp.nr_strength / 1000.0);
        break;
    case RXP_NB:   /* read by the blanker each block, as the encoder sets it */
        ts.dsp.nb_setting = (uint8_t)f;
        break;
    case RXP_PEAK: ts.dsp.peak_frequency = f; AudioDriver_SetProcessingChain(ts.dmod_mode, false); break;
    case RXP_BAS:  ts.dsp.bass_gain = (int)f; AudioDriver_SetProcessingChain(ts.dmod_mode, false); break;
    case RXP_TRB:  ts.dsp.treble_gain = (int)f; AudioDriver_SetProcessingChain(ts.dmod_mode, false); break;
    case RXP_SVOL:   /* fix-78: the user's volume limit too (Sound), as UHSDR's encoder */
        f = rxp_svol_limit(f, ts.rx_gain[RX_AUDIO_SPKR].max);
        ts.rx_gain[RX_AUDIO_SPKR].value = (uint8_t)(f > AUDIO_GAIN_MAX ? AUDIO_GAIN_MAX : f);
        break;
    case RXP_HVOL: pmr171_hvol = (uint8_t)f; Codec_VolumeLineOut(ts.txrx_mode); break;  /* dead-settings: register 3 now */
    default: break;
    }
}

static const cwp_row_t *cw_row(void)
{
    return cwp_row(pmr171_rfpath_model, RXP_ANY);
}

/* The CW_SET panel's KEY MODE on UHSDR's keyer mode and paddle reverse
 * (bw-cat-trace § 5a item 2): AUTO-L iambic A, AUTO-R iambic A reversed, KEY
 * straight. UHSDR's other iambic modes read as AUTO-L or AUTO-R. */
static int32_t cw_key_mode(void)
{
    if (ts.cw_keyer_mode == CW_KEYER_MODE_STRAIGHT) return CWP_KEY_KEY;
    return ts.cw_paddle_reverse ? CWP_KEY_AUTO_R : CWP_KEY_AUTO_L;
}

/* A CW panel control's value (firmware/rxpanel/cwpanel, already in its range) on
 * UHSDR's field, applied as UHSDR applied it. */
static void glue_cw_ctl(cwp_ctl_t c, int32_t f)
{
    const bool cw = ts.dmod_mode == DEMOD_CW;
    switch (c) {
    case CWP_KEY:
        ts.cw_keyer_mode = f == CWP_KEY_KEY ? CW_KEYER_MODE_STRAIGHT : CW_KEYER_MODE_IAM_A;
        ts.cw_paddle_reverse = f == CWP_KEY_AUTO_R;
        break;
    case CWP_STG:
        ts.cw_sidetone_gain = (uint8_t)f;
        if (cw) UiDriver_RefreshEncoderDisplay();
        break;
    case CWP_STF:
        ts.cw_sidetone_freq = (uint32_t)f;
        if (cw) {
            float freq[2] = { ts.cw_sidetone_freq, 0.0 };
            softdds_configRunIQ(freq, ts.samp_rate, 0);
            UiDriver_FrequencyUpdateLOandDisplay(false);
            CwDecode_Filter_Set();
            Pmr171Afx_SetEdges(true);   /* the filter still passes the pitch */
        }
        break;
    case CWP_DELAY:    ts.cw_rx_delay = (uint8_t)f; break;
    case CWP_C33:      pmr171_usb_sdr = f == 2 ? PMR171_USB_SDR_IQ : PMR171_USB_SDR_AUDIO; break;   /* Settings' USB row */
    case CWP_PRACTICE: pmr171_cw_practice = (uint8_t)f; break;
    case CWP_SPEED:
        ts.cw_keyer_speed = (uint8_t)f;
        if (cw) { CwGen_SetSpeed(); UiDriver_RefreshEncoderDisplay(); }
        break;
    case CWP_DECODE:
        ts.cw_decoder_enable = (uint8_t)f;
        if (cw) UiDriver_UpdateDemodSpecificDisplayAfterParamChange();
        break;
    case CWP_THRESH:   cw_decoder_config.thresh = (uint32_t)f * 1000u; break;
    default: break;
    }
}

/* The stock's power range (0x28's scale, stepped by 0x2C): RAM only, range 0 at
 * start. Changing it moves no UHSDR setting: only the scale of the next 0x28. */
#define PMR171_PWR_RANGES 2u
static uint8_t pmr171_pwr_range;

/* Ids 5, 6 and 7 are UHSDR's dBm, voltmeter and frequency calibration
 * (docs/reports/cat-cal-fields.md): read and set as the SET page's System rows
 * do, with their clamps, side effects and TX check, but only until power-off
 * (pmr171_cal_hold). The rest have no UHSDR field yet: kept per band in RAM, read
 * back, used by nothing and never saved. */
static int16_t pmr171_cal_ram[11][MAX_BAND_NUM];

static unsigned cal_row(uint8_t id)
{
    return id == 5 ? ST_R_DBM_CAL : id == 6 ? ST_R_VOLT_CAL : id == 7 ? ST_R_FREQ_CAL : ST_ROWS;
}

/* cat-cal-ram: id 1's pwr_adj cells and ids 5-7's fields as set over CAT; a save writes what the store had (the owner,
 * 22 Dec 2026: a CAT calibration change lasts only until power-off). */
static cal_hold pmr171_cal_hold;
_Static_assert(sizeof(ts.pwr_adj) + 3u <= CAL_HOLD_MAX, "cal_hold: every pwr_adj cell and ids 5-7 fit");
_Static_assert(sizeof ts.dbm_constant == 4u && sizeof ts.voltmeter_calibrate == 4u && sizeof ts.freq_cal == 4u, "cal_hold: 32-bit cells");

void Pmr171Cat_CalSaveView(int saving) { cal_hold_view(&pmr171_cal_hold, saving != 0); }
void Pmr171Cat_CalDrop(const volatile void *cell) { cal_hold_drop(&pmr171_cal_hold, cell); }
uint16_t Pmr171Cat_VoltCalSaved(void) { return (uint16_t)cal_hold_saved(&pmr171_cal_hold, &ts.voltmeter_calibrate); }

static volatile void *cal_cell(uint8_t id)
{
    return id == 5 ? (volatile void *)&ts.dbm_constant : id == 6 ? (volatile void *)&ts.voltmeter_calibrate
                                                                 : (volatile void *)&ts.freq_cal;
}

static uint32_t cal_band(void)
{
    const uint32_t b = ts.band ? ts.band->band_mode : 0;
    return b < MAX_BAND_NUM ? b : 0;
}

/* Id 1 is the per-band TX power table: UHSDR's power factor for the band and
 * the current level's table, as UHSDR's power menu read it. */
static int32_t glue_cal_get(uint8_t id)
{
    if (id == 1)
        return ts.pwr_adj[RadioManagement_PowerIsHigh() ? ADJ_FULL_POWER : ADJ_REF_PWR][cal_band()];
    if (cal_row(id) < ST_ROWS)
        return Pmr171UiApps_RowGet(cal_row(id));
    return id < 11 ? pmr171_cal_ram[id][cal_band()] : 0;
}

/* RAM only, clamped as UHSDR's calibration menu clamps: ids 1 and 5-7 through pmr171_cal_hold, so the
 * save (ui_configuration.c) writes the stored value and the radio uses this one until power-off. */
static void glue_cal_set(uint8_t id, int32_t v)
{
    if (id == 1) {
        const int32_t hi = RadioManagement_IsPowerFactorReduce(df.tune_old)
                         ? (int32_t)TX_POWER_FACTOR_MAX : (int32_t)(TX_POWER_FACTOR_MAX / 4);
        if (cal_hold_set(&pmr171_cal_hold,
                         &ts.pwr_adj[RadioManagement_PowerIsHigh() ? ADJ_FULL_POWER : ADJ_REF_PWR][cal_band()],
                         (uint8_t)(v < TX_POWER_FACTOR_MIN ? TX_POWER_FACTOR_MIN : v > hi ? hi : v)))
            RadioManagement_SetPowerLevel(ts.band, ts.power_level);   /* as the menu */
        return;
    }
    if (cal_row(id) < ST_ROWS) {   /* refused in TX (frequency cal is a TX row) */
        volatile void *cell = cal_cell(id);
        const int32_t saved = cal_hold_saved(&pmr171_cal_hold, cell);   /* the row's set lets go of the hold */
        if (Pmr171UiApps_RowSetLink(cal_row(id), v) == 0)   /* keeps the page's own message */
            (void)cal_hold_keep32(&pmr171_cal_hold, cell, saved);
        return;
    }
    if (id < 11) {
        const int32_t lo = id == 3 ? -100 : 0, hi = lo + 255;
        pmr171_cal_ram[id][cal_band()] = (int16_t)(v < lo ? lo : v > hi ? hi : v);
    }
}

/* Receive panel levels go through firmware/rxpanel (offsets, clamps, A/B); the
 * rest without a line here have no UHSDR mapping yet and are ignored, the way the
 * dispatcher ignores an unsupported command. 0x0F (mic) and 0x10 stay as before;
 * 0x2A (UHSDR has no XIT) sets nothing. 0x23 is wired (CAT_REF_LEVEL below); 0x24 sets
 * the scope speed through the Settings row (31 - d0; d0 31 is off; what byte 16 of
 * 0x2E reads back for off is set where that byte is filled, below). */
/* The spectrum source, for CAT 0x39 and the open protocol's push (any rate:
 * it copies the current frame, never waits for a new one).  At magnify 0 the
 * 48 kHz span is rotated so the carrier sits in the middle and the DC bin (the
 * LO, off the carrier while the IF is translated) is filled: no offset, no
 * spike.  `points` (1-512) are picked from the 512. */
uint16_t Pmr171Spectrum_Read(uint8_t *out, uint16_t points)
{
    static uint8_t v[CAT_SPEC_POINTS];
    if (points == 0 || points > CAT_SPEC_POINTS
        || UiSpectrum_Pmr171Bins(v) != CAT_SPEC_POINTS)
    {
        return 0;
    }
    const int32_t t = AudioDriver_GetTranslateFreq();
    if (sd.magnify == 0 && t != 0)
    {
        cat_spectrum_centre(v, (int32_t)CAT_SPEC_POINTS / 2 - t * (int32_t)CAT_SPEC_POINTS / IQ_SAMPLE_RATE,
                            (int32_t)CAT_SPEC_POINTS / 2 - 1);
    }
    for (uint32_t k = 0; k < points; k++)
    {
        out[k] = v[k * CAT_SPEC_POINTS / points];
    }
    return points;
}

static bool glue_spectrum_read(uint8_t out[CAT_SPEC_POINTS])
{
    return Pmr171Spectrum_Read(out, CAT_SPEC_POINTS) != 0;
}

extern uint8_t pmr171_meter_top, pmr171_meter_btm;   /* ui_driver.c (cat-fill) */
void UiAction_CopyVfoABQuiet(void);                   /* ui_driver.c: UHSDR's A=B, no 3 s note (cat-fill-2) */

/* cat25-regionx: CAT 0x25, the stock's Spectrum Type (0 both, 1 scope, 2 waterfall): the layout, as Settings' row sets it */
static void glue_spec_type(uint8_t t) { Pmr171UiApps_RowSet(ST_R_LAYOUT, mv_disp_by_spec(pmr171_mv_disp, t)); }

/* cat-fill: a CAT control (cat_ctl_map) through the setter the radio's own keys, knob or menus use */
static void glue_ctl(uint8_t ctl, int32_t v)
{
    switch (ctl) {
    case CAT_CTL_COMP:    Pmr171Menu_ModeSet(UK_MENU_COMP, v); break;     /* the quick menu's COMP, -1..13 */
    case CAT_CTL_NR:      Pmr171Menu_ModeSet(UK_MENU_NR, v); break;       /* the NR key's on or off */
    case CAT_CTL_NB:      Pmr171Menu_ModeSet(UK_MENU_NB_ON, v); break;    /* the NB key's on or off */
    case CAT_CTL_TONE_TX: Pmr171Menu_ModeSet(UK_MENU_TONE_TX, v); break;  /* the menu's tones: its TX check */
    case CAT_CTL_TONE_RX: Pmr171Menu_ModeSet(UK_MENU_TONE_RX, v); break;
    case CAT_CTL_TONE_BURST: Pmr171UiApps_RowSet(ST_R_FM_BURST, v); break; /* Settings' row: 0-2, refused in TX */
    case CAT_CTL_SPEC_SPEED: Pmr171UiApps_RowSet(ST_R_SPEC_SPEED, v); break;   /* Settings' row, kept in 0-30 */
    case CAT_CTL_XIT:     Pmr171UiKeys_SetXit((int16_t)v); break;         /* R/X's XIT, read at the next key-up */
    case CAT_CTL_TUNE:    Pmr171UiKeys_Note(Pmr171Tuner_CatKey((int)v)); break;   /* the TUNE key, short or long: its own TX path; refused by Watt protection, the key's note */
    case CAT_CTL_FILTER:  /* the stock's direct set (0x0805143c): from path v - 1 up to the next one the mode has,
                           * kept as the mode's last used, then applied as the link's filter set does */
    {
        const uint16_t fm = AudioFilter_GetFilterModeFromDemodMode(ts.dmod_mode);
        const uint8_t p = AudioFilter_NextApplicableFilterPath(PATH_ALL_APPLICABLE | PATH_UP | PATH_DONT_STORE, fm, (uint8_t)(v - 1));
        if (p && p != ts.filter_path) {
            ts.filter_path_mem[fm][0] = p;
            AudioDriver_SetProcessingChain(ts.dmod_mode, false);
            UiDriver_UpdateDisplayAfterParamChange();
        }
        break;
    }
    default: break;
    }
}

static void glue_vfo_copy(void)
{
    if (ts.txrx_mode != TRX_MODE_TX)
        UiAction_CopyVfoABQuiet();
}

/* recall-keyed-17 (review-260k R2): 0x1B gets no reply when the swap or A=B would be refused; a select of the VFO in
 * use does nothing, so is never refused */
static int glue_vfo_ab_busy(uint8_t d0)
{
    if (d0 != 2 && (d0 == 1) == is_vfo_b()) return 0;
    return Pmr171ChanUi_AbBusy();
}

/* 0x0C, the stock's sleep (0x0806d374): the screen dark and the speaker amp off, the radio running on and taking CAT and
 * the app; 1 wakes, and so does any key (pmr171_cat_asleep). Refused while anything sends or waits to. */
static void glue_sleep(int on)
{
    if (!on)
        pmr171_cat_asleep = 0;
    else if ((ts.txrx_mode == TRX_MODE_RX || RadioManagement_LettingGo()) && !ts.ptt_req && !Pmr171PttStop_Sending()
             && !Pmr171WsprTx_Sending())
        pmr171_cat_asleep = 1;
}

/* 0x52: the RTC set as the GPS's clock sets it, then the time base takes it again */
static void glue_set_clock(const uint8_t t[6])
{
    static const uint8_t k[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    const int y = 2000 + t[0] - (t[1] < 3);
    const int wd = (y + y / 4 - y / 100 + y / 400 + k[t[1] - 1] + t[2]) % 7;   /* 0 Sunday */
    RTC_TimeTypeDef h;
    RTC_DateTypeDef d;
    memset(&h, 0, sizeof h);
    memset(&d, 0, sizeof d);
    h.Hours = t[3]; h.Minutes = t[4]; h.Seconds = t[5];
    h.TimeFormat = RTC_HOURFORMAT12_AM;
    h.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
    h.StoreOperation = RTC_STOREOPERATION_RESET;
    d.Year = t[0]; d.Month = t[1]; d.Date = t[2];
    d.WeekDay = (uint8_t)(wd == 0 ? RTC_WEEKDAY_SUNDAY : wd);   /* HAL: 1 Monday .. 7 Sunday */
    HAL_RTC_SetTime(&hrtc, &h, RTC_FORMAT_BIN);
    HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN);
    Pmr171Crypt_RtcSet();
}

/* 0x23 REF: the spectrum/waterfall reference level (1..20), kept for the 0x2E echo. Maps to the
 * AGC floor row (scope_set_floor), rows = value 1:1. Not checked on a radio: the scale and the
 * direction the picture moves when REF changes — rescale or swap the sign here if it moves wrong. */
static uint8_t pmr171_ref_level = 5;   /* 5 ~ SCOPE_FLOOR_ROWS default */

static void glue_set_level(uint8_t cmd, int32_t v)
{
    rxp_ctl_t c;
    int32_t f;
    if (v >= 0 && v <= 255 && rxp_from_cat(rx_row(), cmd, (uint8_t)v, pmr171_ab, &c, &f))
    {
        glue_rx_ctl(c, f);
        return;
    }
    cwp_ctl_t w;
    if (v >= 0 && v <= 255 && cwp_from_cat(cw_row(), cmd, (uint8_t)v, &w, &f))
    {
        glue_cw_ctl(w, f);
        return;
    }
    switch (cmd) {
    case CAT_RIT:           /* d0 - 60 on UHSDR's RIT, on while nonzero */
        Pmr171UiKeys_SetRit((int16_t)(v < MIN_RIT_VALUE ? MIN_RIT_VALUE : v > MAX_RIT_VALUE ? MAX_RIT_VALUE : v));   /* dead-keys: R/X's RIT */
        break;
    case CAT_MIC_GAIN:      /* 0..100 -> the Mic gain row's 2..99, applied at the next TX switch */
        ts.tx_gain[TX_AUDIO_MIC] = (uint8_t)(v < MIC_GAIN_MIN ? MIC_GAIN_MIN : v > MIC_GAIN_MAX ? MIC_GAIN_MAX : v);
        break;
    case CAT_POWER_LEVEL:   /* the stock's scale for the range, as a percent, onto
                             * UHSDR's five levels: never past UHSDR's own FULL */
        /* power-steps: the stock's step for the range (cat_power_step); tx-review-5 finding 5: in steps by
         * the levels table, never a UHSDR level there (a step 0 is held to step 1 by SetPowerLevel) */
        if (RadioManagement_PowerLevels() != &mchf_power_levelsInfo)
        {   /* tuner-floor: the link's and the panel's setter; fix-374-2: a running scan ends first, as for the link's */
            if (Pmr171EepromCal_PctOn())   /* watts-power: "100 % means 20 W": 0.2 W each; refused, the power stays */
            {
                (void)Pmr171EepromCal_RemotePwrW(wattset_percent_dw((uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v)));
                Pmr171UiKeys_PowerNote();
                break;
            }
            const uint8_t st = cat_power_step(pmr171_pwr_range, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v));
            Pmr171ChanUi_RemoteWill(PMR171_RK_POWER, (uint8_t)(PMR171_POWER_STEPS - st));
            (void)RadioManagement_SetPowerStep(st);
            Pmr171UiKeys_PowerNote();
        }
        else
        cat_power(percent_to_level(cat_power_percent(
            pmr171_pwr_range, cat_power_scale(pmr171_pwr_range, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v)))));
        break;
    case CAT_SPAN:          /* 0x22: code c spans 48 kHz >> c (cat_span_hz, the
                             * stock's order), UHSDR's magnify c, as its menu */
        if (v >= MAGNIFY_MIN && v <= MAGNIFY_MAX && sd.magnify != (uint8_t)v)
        {
            sd.magnify = (uint8_t)v;
            UiDriver_SpectrumChangeLayoutParameters();
        }
        break;
    case CAT_HPOWER:        /* 0x2C: d0 equal to the range steps it, wrapping */
        pmr171_pwr_range = cat_power_range_step(pmr171_pwr_range, (uint8_t)v, PMR171_PWR_RANGES);
        break;
    case CAT_REF_LEVEL:     /* 0x23: the spectrum/waterfall reference. 1..20 -> the AGC floor row
                             * (scope_set_floor); higher raises the trace/colours. Echoed in 0x2E
                             * (CAT_P_REF). Stays set until changed; the AGC still tracks around it. */
        pmr171_ref_level = cat_ref_level(v);
        scope_set_floor((float)pmr171_ref_level);
        break;
    default: {
        struct cat_ctl_set m[3];
        const uint8_t n = cat_ctl_map(cmd, v, m);
        for (uint8_t i = 0; i < n; i++)
            glue_ctl(m[i].ctl, m[i].v);
        break;
    }
    }
}

static int glue_chan_read(uint16_t idx, uint8_t out24[24])
{
    return chan_read_wire(idx, out24);
}

static int glue_chan_write(uint16_t idx, const uint8_t rec[32])
{
    const int e = chan_write_wire(idx, rec);
    if (!e) Pmr171ChanUi_ChanTouched(idx);   /* review-260f 3: the channel applied, from its new record */
    return e;
}

static uint8_t glue_fill_status(uint8_t out[27])
{
    cat_status_t s;
    memset(&s, 0, sizeof(s));
    const bool on_b = is_vfo_b();
    const VfoReg *o = other_vfo();
    const uint8_t  act_m = Pmr171Cat_CwCode(0, on_b, mode_to_cat(ts.dmod_mode)), oth_m = Pmr171Cat_CwCode(0, !on_b, mode_to_cat(o->decod_mode));
    const uint32_t act_f = df.tune_new + freq_delta(), oth_f = tell_b(o->dial_value);

    s.tx     = ts.txrx_mode == TRX_MODE_TX;
    s.mode_a = on_b ? oth_m : act_m;
    s.mode_b = on_b ? act_m : oth_m;
    cat_kept_m[0] = s.mode_a + 1u; cat_kept_m[1] = s.mode_b + 1u;   /* side-lows: as the program reads them */
    s.freq_a = on_b ? oth_f : act_f;
    s.freq_b = on_b ? act_f : oth_f;
    s.rit    = (int8_t)(ts.rit_value < MIN_RIT_VALUE ? MIN_RIT_VALUE
                      : ts.rit_value > MAX_RIT_VALUE ? MAX_RIT_VALUE : ts.rit_value);
    s.vfo_b  = on_b;                  /* d11: the VFO, 0 A, 1 B, as the stock */
    s.high_power = RadioManagement_PowerIsHigh();   /* steps-30-fix-4: H at the board's top step */
    /* d21 bit6, ours: the tuner setting, on every band (a short TUNE press toggles it on V/UHF
     * too, where tun_band finds no band and nothing is recalled); 0 in an image with no tuner. */
    s.tuner_on = Pmr171Tuner_Present() && pmr171_tuner_on != 0;
    /* bt, gps, lora, ecompass: no such hardware support in UHSDR, reported off.
     * cat-fill: XIT, filter, span, volts, the RTC's time and the meters as the stock's builder reads them */
    RTC_TimeTypeDef t;
    Rtc_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
    const cat_live_t l = { .tx = s.tx, .nr = Pmr171Menu_ModeGet(UK_MENU_NR) != 0, .nb = (ts.dsp.active & DSP_NB_ENABLE) != 0,
                           .xit = (int16_t)(Pmr171UiKeys_XitHz() / UK_RX_STEP_HZ),
                           .filter_path = ts.filter_path, .span_code = sd.magnify, .volt_10mv = pwmt.voltage,
                           .h = t.Hours, .m = t.Minutes, .s = t.Seconds,
                           .top = s.tx ? cat_po_bar_w(pmr171_pwr_range, swrm.fwd_pwr) : pmr171_meter_top, .btm = pmr171_meter_btm, .meter_kind = ts.tx_meter_mode };
    cat_status_live(&s, &l);
    return cat_status_encode(&s, out);
}

/* The quick panels (pmr171_uikeys_glue): a receive or CW panel control's value as
 * 0x2E reads it, and set through the same path as CAT, kept in its range first. */
int32_t Pmr171Cat_RxGet(int c)
{
    switch (c) {
    case RXP_RFG:  return pmr171_rfg;
    case RXP_AMP:  return pmr171_ab;
    case RXP_IFG:  return agc_wdsp_conf.thresh;
    case RXP_AGC:  return agc_wdsp_conf.mode;
    case RXP_SQL:  return *Pmr171RxSql_Now();
    case RXP_NR:   return ts.dsp.nr_strength;
    case RXP_NB:   return ts.dsp.nb_setting;
    case RXP_PEAK: return ts.dsp.peak_frequency;
    case RXP_BAS:  return ts.dsp.bass_gain;
    case RXP_TRB:  return ts.dsp.treble_gain;
    case RXP_SVOL: return ts.rx_gain[RX_AUDIO_SPKR].value;
    case RXP_HVOL: return pmr171_hvol;
    default:       return 0;
    }
}

void Pmr171Cat_RxSet(int c, int32_t v)
{
    if (c >= 0 && c < RXP_COUNT)
        glue_rx_ctl((rxp_ctl_t)c, rxp_clamp(rx_row(), (rxp_ctl_t)c, pmr171_ab, v));
}

int32_t Pmr171Cat_CwGet(int c)
{
    switch (c) {
    case CWP_KEY:   return cw_key_mode();
    case CWP_STF:   return (int32_t)ts.cw_sidetone_freq;
    case CWP_SPEED: return ts.cw_keyer_speed;
    default:        return 0;
    }
}

void Pmr171Cat_CwSet(int c, int32_t v)
{
    if (c == CWP_KEY || c == CWP_STF || c == CWP_SPEED)
        glue_cw_ctl((cwp_ctl_t)c, cwp_clamp(cw_row(), (cwp_ctl_t)c, v));
}

/* 0x2E: the 30 bytes in the stock's order (enum cat_param_pos), each the byte its
 * level command takes. Bytes 14, 15, 19, 20 (no UHSDR field) report 0. */
static uint8_t glue_fill_params(uint8_t out[30])
{
    const rxp_row_t *r = rx_row();
    const cwp_row_t *w = cw_row();
    const uint8_t ab = pmr171_ab;
    memset(out, 0, 30);
    out[CAT_P_SVOL]   = rxp_param_byte(r, RXP_SVOL, ab, ts.rx_gain[RX_AUDIO_SPKR].value);
    out[CAT_P_HVOL]   = rxp_param_byte(r, RXP_HVOL, ab, pmr171_hvol);
    out[CAT_P_MIC]    = ts.tx_gain[TX_AUDIO_MIC];
    out[CAT_P_CMP]    = (uint8_t)(ts.tx_comp_level + 1);   /* cat-fill: as 0x10 sets it */
    out[CAT_P_REF]    = cat_p_ref(pmr171_ref_level);   /* 0x23 read back (cat_dispatch.h) */
    out[CAT_P_SPEC_SPEED] = cat_p_spec_speed(ts.scope_speed);   /* 0x24 read back */
    out[CAT_P_17]     = (uint8_t)ts.fm_subaudible_tone_gen_select;   /* 0x26's d0, d1 */
    out[CAT_P_18]     = (uint8_t)ts.fm_subaudible_tone_det_select;
    out[CAT_P_BASS]   = rxp_param_byte(r, RXP_BAS, ab, ts.dsp.bass_gain);
    out[CAT_P_TREBLE] = rxp_param_byte(r, RXP_TRB, ab, ts.dsp.treble_gain);
    out[CAT_P_RFG]    = rxp_param_byte(r, RXP_RFG, ab, pmr171_rfg);
    out[CAT_P_IFG]    = rxp_param_byte(r, RXP_IFG, ab, agc_wdsp_conf.thresh);
    out[CAT_P_SQL]    = rxp_param_byte(r, RXP_SQL, ab, *Pmr171RxSql_Now());
    out[CAT_P_AGC]    = rxp_param_byte(r, RXP_AGC, ab, agc_wdsp_conf.mode);
    out[CAT_P_AB]     = ab;
    out[CAT_P_NR]     = rxp_param_byte(r, RXP_NR, ab, ts.dsp.nr_strength);
    out[CAT_P_NB]     = rxp_param_byte(r, RXP_NB, ab, ts.dsp.nb_setting);
    out[CAT_P_PEAK]   = rxp_param_byte(r, RXP_PEAK, ab, ts.dsp.peak_frequency);
    out[CAT_P_KEY_MODE] = cwp_to_cat(w, CWP_KEY, cw_key_mode());
    out[CAT_P_DELAY]    = cwp_to_cat(w, CWP_DELAY, ts.cw_rx_delay);
    out[CAT_P_TRAINING] = cwp_to_cat(w, CWP_PRACTICE, pmr171_cw_practice);
    out[CAT_P_STF]      = cwp_to_cat(w, CWP_STF, (int32_t)ts.cw_sidetone_freq);
    out[CAT_P_STG]      = cwp_to_cat(w, CWP_STG, ts.cw_sidetone_gain);
    out[CAT_P_SPEED]    = cwp_to_cat(w, CWP_SPEED, ts.cw_keyer_speed);
    out[CAT_P_DECODE]   = cwp_to_cat(w, CWP_DECODE, ts.cw_decoder_enable);
    out[CAT_P_THRESH]   = cwp_to_cat(w, CWP_THRESH, (int32_t)(cw_decoder_config.thresh / 1000u));
    out[CAT_P_33]       = cwp_to_cat(w, CWP_C33, pmr171_usb_sdr + 1);
    return CAT_P_COUNT;
}

/* Stock band index (0 160 m, 1-12 80 m ... 2 m, 13 70 cm; cat_band_from_wire) to
 * UHSDR's band ids, which run 80 m ... 70 cm from 0 with 160 m at 16; 14 is 4 m, 15 2200 m, 16 630 m. */
static void glue_set_band(uint8_t b)
{
    static const uint8_t late[] = { BAND_MODE_4, BAND_MODE_2200, BAND_MODE_630 };
    if (b > 16 || Pmr171PttStop_OnAir())
        return;
    (void)Pmr171ChanUi_RemoteSet(PMR171_REMOTE_BAND);
    const uint32_t was = df.tune_new;
    Pmr171ModeKey_Prog(1);    /* sb-pick: a side the program set stays */
    UiDriver_SelectBandMemory(get_active_vfo(), b == 0 ? BAND_MODE_160 : b >= 14 ? late[b - 14] : (uint8_t)(b - 1));
    Pmr171ModeKey_Prog(0);
    Pmr171ChanUi_FreqMoved(was, df.tune_new);   /* review-251b R2: the CAT band select */
    Pmr171ChanUi_RemoteApply();
}

static bool glue_in_tx(void)
{
    return Pmr171PttStop_OnAir();
}

static uint32_t glue_tick(void)
{
    return HAL_GetTick();
}

/* 0x54: the menu's Region, in the stock's numbers (0 all, 1-3 ITU regions 1-3, 4 air:
 * docs/hardware-reference.md); air has no region here and is refused.  Canada and the US
 * read back as 2.  Never during TX; with Region Lock off it changes nothing TX can do,
 * and the filter and PA bound holds whatever the region. */
static const uint8_t region_stock[TXP_REGION_COUNT] = { 0, 1, 2, 3, 2, 2 };   /* by txp_region_t */
static int glue_region(int set)
{
    const uint8_t now = pmr171_region < TXP_REGION_COUNT ? region_stock[pmr171_region] : 0;
    if (set >= 0 && set <= 3 && set != now && ts.txrx_mode != TRX_MODE_TX)
        (void)Pmr171TxPolicy_SetRegion((uint8_t)set);   /* 0-3 are txp_region_t's none and ITU 1-3 */
    return pmr171_region < TXP_REGION_COUNT ? region_stock[pmr171_region] : 0;
}

#ifdef PMR171_BOARD
/* stock-small M19: CAT 0x02 to 0x04, the broadcast FM radio opened and tuned, 0x07 01 closes it. A seek takes up to some
 * seconds here (the stock waits in it), so its reply, cmd 02 and the frequency in 10 kHz units, goes out from the main
 * loop when it has ended, to the link that asked. One asked while the chip starts waits for it; one asked during a seek is dropped. */
static uint8_t bc_wait, bc_up;         /* 1: asked, 2: seeking */
static enum cat_iface bc_if;
static void glue_broadcast(uint8_t what)
{
    if (what == CAT_BC_OPEN)
        (void)Pmr171Fm_Open();         /* refused in TX, as RADIO's */
    else if (!pmr171_fm_open)
        return;
    else if (what == CAT_BC_CLOSE)
        Pmr171Fm_Close();
    else if (bc_wait != 2)
    {
        bc_up = what == CAT_BC_UP;
        bc_if = ctx.active;
        bc_wait = 1;
    }
}
static void broadcast_poll(void)
{
    fa_screen_t s;
    if (!bc_wait)
        return;
    if (bc_wait == 1)
        Pmr171Fm_Seek(bc_up);          /* nothing until the chip is ready: asked again next pass */
    Pmr171Fm_Screen(&s);
    if (!s.open)
        bc_wait = 0;                   /* closed: no reply, as the stock */
    else if (s.seeking)
        bc_wait = 2;
    else if (bc_wait == 2)
    {
        const uint8_t d[2] = { (uint8_t)(s.freq >> 8), (uint8_t)s.freq };
        uint8_t f[CAT_MAX_FRAME];
        bc_wait = 0;
        glue_send(bc_if, f, cat_frame_build(f, 0x02, d, sizeof d));
    }
}
#endif

static const struct cat_radio_ops glue_ops = {
#ifdef PMR171_BOARD
    .broadcast   = glue_broadcast,           /* 0x02-0x04 */
#endif
    .region      = glue_region,
    .set_freq    = glue_set_freq,
    .set_mode    = glue_set_mode,
    .set_ptt     = glue_ptt_cmd,
#ifndef PMR171_RX_ONLY
    .cw_text     = glue_cw_text,             /* 0x08 */
#endif
    .select_vfo  = glue_select_vfo,
    .set_split   = cat_set_split,
    .set_band    = glue_set_band,
    .set_level   = glue_set_level,
    .chan_read   = glue_chan_read,
    .chan_write  = glue_chan_write,
    .fill_status = glue_fill_status,
    .fill_params = glue_fill_params,
    .fill_meter  = NULL,  /* 0x2D: 0x0B's d22, d23 (the dispatcher) */
    .vfo_copy    = glue_vfo_copy,
    .vfo_ab_busy = glue_vfo_ab_busy,
    .set_clock   = glue_set_clock,
    .spectrum_read = glue_spectrum_read,
    .chan_summary  = chan_summary_wire,  /* 0x44 */
    .spec_type     = glue_spec_type,         /* 0x25 */
    .chan_mode     = Pmr171ChanUi_CatMode,   /* 0x42 */
    .hop_set       = Pmr171Hop_Cat,          /* 0x49 */
    .sleep       = glue_sleep,
#ifdef PMR171_BOARD
    .bt_allowed  = Pmr171Bt_Allowed,         /* bt-cat-ask: the mic's prompt */
    .tune_busy   = Pmr171Tuner_Busy,
#endif
    .in_tx       = glue_in_tx,
    .tick        = glue_tick,
    .now_ms      = HAL_GetTick,          /* the parsers' idle drop */
    .cal_get     = glue_cal_get,
    .cal_set     = glue_cal_set,
};

#ifdef PMR171_BOARD
#include "pmr171_chan_glue.h"   /* channels in flash sectors 12-13 */
#else
/* ---- channel storage: RAM only off the board ---------------------------- */
/* Holds what chan_write_wire() sets; 32 bytes x 1000 channels. */
typedef struct {
    uint32_t rx_hz, tx_hz, flags;
    uint8_t  rx_mode, tx_mode, rx_ctcss, tx_ctcss, band;
    char     name[CHAN_NAME_LEN];
} chan_ram_t;

static chan_ram_t chan_ram[CHAN_COUNT];

static void chan_ram_load(uint16_t idx, chan_record_t *r)
{
    /* TODO(flash): read the record from the config flash area once the stock
     * layout is known.  Until then channels live in RAM and start empty. */
    if (idx >= CHAN_COUNT)
        return;
    const chan_ram_t *e = &chan_ram[idx];
    r->rx_hz = e->rx_hz;       r->tx_hz = e->tx_hz;       r->flags = e->flags;
    r->rx_mode = e->rx_mode;   r->tx_mode = e->tx_mode;
    r->rx_ctcss = e->rx_ctcss; r->tx_ctcss = e->tx_ctcss; r->band = e->band;
    memcpy(r->name, e->name, CHAN_NAME_LEN);
}

static int chan_ram_store(uint16_t idx, const chan_record_t *r)
{
    /* TODO(flash): write the record to the config flash area (see load). */
    if (idx >= CHAN_COUNT)
        return -1;
    chan_ram_t *e = &chan_ram[idx];
    e->rx_hz = r->rx_hz;       e->tx_hz = r->tx_hz;       e->flags = r->flags;
    e->rx_mode = r->rx_mode;   e->tx_mode = r->tx_mode;
    e->rx_ctcss = (uint8_t)r->rx_ctcss; e->tx_ctcss = (uint8_t)r->tx_ctcss;
    e->band = r->band;
    memcpy(e->name, r->name, CHAN_NAME_LEN);
    return 0;
}

static const struct chan_backend chan_be = {
    .load = chan_ram_load,
    .store = chan_ram_store,
    .band_from_hz = NULL,     /* PMR-171 band numbering not mapped yet */
};
#endif

void Pmr171Cat_Init(void)
{
    if (inited)
        return;
#ifdef PMR171_BOARD
    Pmr171Chan_Init();
    chan_init(Pmr171Chan_Backend());
#else
    chan_init(&chan_be);
#endif
    cat_ctx_init(&ctx, &glue_ops, glue_send);
    /* the board's model; the identity byte from the saved model, else the default */
    cat_ctx_set_model(&ctx, CAT_MODEL_PMR171, pmr171_rfpath_model <= 7 ? pmr171_rfpath_model
                                                                    : CAT_MODEL_ID_DEFAULT);
    inited = true;
}

/* ---- the rest of the cat_driver.h exports -------------------------------- */
uhsdr_bool CatDriver_CatPttActive(void)
{
#ifdef PMR171_BOARD
    if (Pmr171Oproto_PttActive() || Pmr171Bt_PttActive())
        return true;
#endif
    return cat_ptt_active || Ft817Cat_CatPttActive();
}

/* page-roll: 1: nothing that came in on USB or Bluetooth waits for the main loop */
uhsdr_bool Ft817Cat_RxEmpty(void);
uint32_t Ft817Cat_PutCount(void);                       /* bytes the FT-817 driver was given */
int Pmr171Cat_RxEmpty(void)
{
    return rx_head == rx_tail && Ft817Cat_RxEmpty() && Pmr171Oproto_RxEmpty() && Pmr171Bt_RxEmpty();
}
static uint32_t bt_in;   /* CAT bytes from Bluetooth */
/* page-roll (review-366 M4): since a program last sent CAT, either kind; the main loop's look, so as often as it is asked */
uint32_t Pmr171Cat_QuietMs(void)
{
    static uint32_t seen, at;
    const uint32_t n = rx_in + Ft817Cat_PutCount() + bt_in + 1u;   /* 0 only before the first look */
    if (n != seen) { seen = n; at = HAL_GetTick(); }
    return HAL_GetTick() - at;
}

void Ft817Cat_DropPtt(void);
void CatDriver_DropPtt(void)
{
    cat_ptt_active = false;
    Ft817Cat_DropPtt();
}

uhsdr_bool CatDriver_CWKeyPressed(void)
{
#ifdef PMR171_BOARD
    if (Pmr171Oproto_PortClaimed())
        return false;          /* our apps key CW with text, never with DTR */
#endif
    return cdcvcp_ctrllines.dtr != 0;
}

/* Main loop: close the open frame once the ring is drained and the parser is
 * between frames; drop a partial frame left idle, so FT-817 packets are not held
 * behind it for good. */
static void pmr_frame_poll(bool grew)
{
    if (!pmr_open)
        return;
    const uint32_t now = HAL_GetTick();
    if (grew)
        pmr_last_ms = now;
    else if (ctx.parser[CAT_IF_USB].len != 0 && now - pmr_last_ms >= PMR171_FRAME_IDLE_MS)
        cat_parser_init(&ctx.parser[CAT_IF_USB]);
    if (ctx.parser[CAT_IF_USB].len == 0) {
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        if (rx_tail == rx_head)
            pmr_open = false;
        __set_PRIMASK(primask);
    }
}

#ifdef PMR171_BOARD
/* RS-232 (UART7), a byte stream with no packets: A5 A5 opens a PMR-171 frame,
 * which goes to firmware/cat on its own parser until that parser is between
 * frames again; every other byte goes to the FT-817 driver.  Told apart by the
 * sync, never by burst length (the stock's length test takes an A5 frame of
 * LEN 5, 10 or 15 for FT-817 commands: uart-trace).  A lone A5 is held until
 * the next byte, or for PMR171_RS232_HOLD_MS. */
#define PMR171_RS232_HOLD_MS 20u
static bool rs232_frame, rs232_held;
static uint32_t rs232_last_ms;

static void rs232_byte(uint8_t b)
{
    if (rs232_frame) {
        cat_from(CAT_IF_RS232);
        cat_rx(&ctx, CAT_IF_RS232, &b, 1);
        if (ctx.parser[CAT_IF_RS232].len == 0)
            rs232_frame = false;
        return;
    }
    if (rs232_held) {
        rs232_held = false;
        if (b == CAT_SYNC0) {
            static const uint8_t sync2[2] = { CAT_SYNC0, CAT_SYNC0 };
            rs232_frame = true;
            cat_rx(&ctx, CAT_IF_RS232, sync2, 2);
            return;
        }
        (void)ft817_put(CAT_IF_RS232, CAT_SYNC0, pass_was_ms);
    }
    if (b == CAT_SYNC0)
        rs232_held = true;
    else
        (void)ft817_put(CAT_IF_RS232, b, pass_was_ms);
}

/* Main loop: drain UART7; a held A5 or a partial frame left idle is let go. */
static void rs232_poll(void)
{
    uint8_t chunk[64];
    uint32_t n;
    bool grew = false;
    while ((n = Pmr171Uart_Poll(chunk, sizeof chunk)) != 0) {
        grew = true;
        for (uint32_t i = 0; i < n; i++)
            rs232_byte(chunk[i]);
    }
    const uint32_t now = HAL_GetTick();
    if (grew) {
        rs232_last_ms = now;
    } else if (rs232_held && now - rs232_last_ms >= PMR171_RS232_HOLD_MS) {
        rs232_held = false;
        (void)ft817_put(CAT_IF_RS232, CAT_SYNC0, pass_was_ms);
    } else if (rs232_frame && now - rs232_last_ms >= PMR171_FRAME_IDLE_MS) {
        cat_parser_init(&ctx.parser[CAT_IF_RS232]);
        rs232_frame = false;
    }
}
#endif

#ifdef PMR171_BOARD
/* USART1 from firmware/btmod's split: an A5 frame on its own parser. */
int Pmr171Cat_BtFeed(uint8_t b)
{
    bt_in++;
    static uint8_t bt_off_n;
    const bool off = cat_off_feed(&bt_off_n, b);
    cat_from(CAT_IF_BT);
    cat_rx(&ctx, CAT_IF_BT, &b, 1);
    if (off && ctx.parser[CAT_IF_BT].len != 0)   /* cat-unkey-3: a PTT off a cut frame before it swallowed */
        glue_ptt_cmd(false);
    return ctx.parser[CAT_IF_BT].len != 0;
}

static void cat_link_gone(enum cat_iface i);
/* the module's DISCONNECT (pmr171_bt_glue.c): a CAT key-up that came on Bluetooth ends */
void Pmr171Cat_BtGone(void)
{
    cat_link_gone(CAT_IF_BT);
}
#endif

uint8_t Pmr171Cat_Ft817Send(uint8_t *buf, uint16_t len)
{
#ifdef PMR171_BOARD
    if (ft817_port == CAT_IF_RS232)
        return Pmr171Uart_Send(buf, len) ? USBD_OK : USBD_FAIL;
#endif
    return len <= CDC_Tx_Free() ? CDC_Transmit_FS(buf, len) : USBD_FAIL;
}

/* Main loop (ui_driver.c), never the USB interrupt. */
static void cat_usb_service(void);
static void cat_dtr_gone(bool ft817);

/* The FT-817 driver's loop. A key-up it makes notes the link of the command that made it,
 * tagged when its bytes were queued, so a byte on another link, before the pass or after,
 * doesn't move it (cat-ptt-unplug); the driver notes it as it keys (Ft817Cat_TxOnCat), so a
 * PTT-off then a PTT-on from another link in one pass gives the PTT-on's. */
/* cat-tx-idle, after the driver's pass: the bytes a key-up was asked with were counted before the
 * look that first sees it, so only a byte counted after that look, and 10 s or more after it, starts
 * its 120 s. Not the virtual
 * RTS PTT's key-up (the RTS rule's to end), nor one that came on another link. */
static bool idle_in_tx;   /* txr8-lows L3: the radio was in TX at the last look */
static void cat_tx_idle(void)
{
    /* txr8-lows L3: a transmission that ends with a CAT flag still on and no request standing was
     * ended by a path that switches to RX itself: a CAT PTT that stops the front panel's carrier
     * (uikeys_glue.c), or the tuner turning its carrier off (Tune(false)). CAT's flags go with it,
     * so the rule never ends a later key-up. The link's TX off can't end a CAT key-up (HandlePttOnOff
     * leaves TX only when no CAT flag is on), and a key-up still running is never dropped here:
     * only a TX-to-RX edge with no request standing reaches the drop */
    const bool in_tx = ts.txrx_mode != TRX_MODE_RX;
    if (idle_in_tx && !in_tx && !ts.ptt_req && (cat_ptt_active || Ft817Cat_CatPttActive()))
        CatDriver_DropPtt();
    idle_in_tx = in_tx;
    const uint32_t now = HAL_GetTick(), n = usb_cat_n;
    const bool moved = n != idle_n;
    if (moved) {
        idle_n = n;
        idle_ms = now;
    }
    const bool keyed[2] = {
        Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB && !Ft817Cat_KeyRts(),
        cat_ptt_active && cat_ptt_iface == CAT_IF_USB,
    };
    /* each PTT on moves its path's count (a re-key on the same link too): a new 10 s (fix-328-4) */
    const uint32_t key[2] = { Ft817Cat_KeyAt(), cat_ptt_at };
    for (int k = 0; k < 2; k++) {
        if (!keyed[k])
            idle_armed[k] = false;
        else if (!idle_was[k] || key[k] != idle_key[k]) {
            idle_up[k] = now;
            idle_armed[k] = false;
        }
        else if (moved && now - idle_up[k] >= PMR171_CAT_IDLE_GRACE_MS)
            idle_armed[k] = true;
        idle_was[k] = keyed[k];
        idle_key[k] = key[k];
        if (!idle_armed[k] || now - idle_ms < PMR171_CAT_IDLE_MS)
            continue;
        if (k == 0) {
            Ft817Cat_DropPtt();                 /* CatDriver_CatEnableTX(false) in cat_driver.c */
            RadioManagement_Request_TxOffCmd();     /* a CAT TX-off, as below: VOX locked, or the PC's sound keys next */
        } else {
            glue_set_ptt(false);
        }
        idle_was[k] = idle_armed[k] = false;
        CAT_IDLE_NOTE();
    }
}

static void ft817_service(void)
{
    Ft817Cat_HandleProtocol();
    if (Ft817Cat_CatPttActive())
        ft817_ptt_iface = (enum cat_iface)Ft817Cat_KeyPort();
    cat_dtr_gone(true);
    cat_tx_idle();
}

void CatDriver_HandleProtocol(void)
{
    pass_was_ms = pass_ms;
    pass_ms = HAL_GetTick();
    Pmr171Pll_Poll();      /* a gain change held through TX */
    Pmr171Cat_Init();
    (void)cat_kept_now();  /* a mode set by CAT holds no longer than the dial stays */
    cw_told_pass();
#ifdef PMR171_BOARD
    Pmr171Chan_Poll();     /* a channel save that waited for TX to end */
    Pmr171Bt_Poll();       /* the Bluetooth module: probe, set-up, USART1 stream */
#endif
#ifdef PMR171_BOARD
    Pmr171Fm_Poll();       /* broadcast FM: the chip's start-up, STC and status polls */
    broadcast_poll();      /* a CAT seek's reply */
    Pmr171About_TxPoll();  /* the first transmission's day, for ABOUT */
    Pmr171Compass_Poll();  /* the compass module: the start-up probe, then its set-up */
    Pmr171Lights_Poll();   /* the fan rule; PG12 set up on the first pass */
    Pmr171Nor_Poll();      /* the SPI NOR, read only: the probe, then a chunk nor-read asked for */
    Pmr171Oproto_PassStart();   /* review-pf2b: the protocol's per-pass caps, once a pass (ServiceMid polls it too) */
#endif

    cat_usb_service();

    /* FT-817 commands, and UHSDR's PTT over virtual RTS, which
     * the FT-817 driver's loop runs (through RadioManagement_Request_TxOn, as before). */
#ifdef PMR171_BOARD
    Pmr171Crypt_Tick();                         /* the time base into sealed frames; CRYPT_STATE, HOP_STATE */
    rs232_poll();
#endif
    pmr171_ft817_link.dev_state = ft817_port == CAT_IF_RS232 ? USBD_STATE_CONFIGURED
                                                             : hUsbDeviceFS.dev_state;
    ft817_service();
    CDC_Rx_Poll();
}

/* parity-fix-2: the USB bytes parsed and answered (the stock frames, the open protocol) at more
 * points of the main loop's pass than its start, so a reply doesn't wait behind the panel draws
 * or a retune's relay waits. Main loop context only, as at the pass's start. */
/* cat-ptt-unplug: link i went: USB unplugged or suspended by the host (dev_state leaves
 * CONFIGURED), at the point the open protocol's link drops its own (Pmr171Oproto_Poll), or
 * the Bluetooth module's DISCONNECT. A CAT key-up that came on it, ours or the FT-817
 * driver's, ends as that driver's own unkey does; the release then runs as usual. A key-up
 * from another link stays; the serial port has no line state to watch. */
static void cat_link_gone(enum cat_iface i)
{
    RadioManagement_TailLinkGone((uint8_t)(1u + (unsigned)i));
    if (cat_ptt_active && cat_ptt_iface == i)
        glue_set_ptt(false);
    if (Ft817Cat_CatPttActive() && ft817_ptt_iface == i) {
        Ft817Cat_DropPtt();                     /* CatDriver_CatEnableTX(false) in cat_driver.c */
        RadioManagement_Request_TxOffCmd();
    }
    if (Pmr171CwText_Cat() && cat_text_iface == i)
        RadioManagement_Request_TxOffCmd();     /* cat-cwtext: ends the text too (Pmr171PttStop_ProgramOff) */
}

#ifdef PMR171_BOARD
/* cat-unkey-3: a link session on USB (0) or Bluetooth (1) ended with 5 s of silence: a CAT key-up from it ends too */
void Pmr171Cat_PortSilent(int bt)
{
    cat_link_gone(bt ? CAT_IF_BT : CAT_IF_USB);
}
#endif

/* cat-unkey: the USB interrupt's line-state request (usbd_cdc_if.c), beside the RTS rule's.
 * A fall notes where each CAT path's bytes had got to. */
void Pmr171Cat_UsbLines(uint16_t wValue)
{
    const bool dtr = (wValue & 1u) != 0;
    if (usb_dtr && !dtr) {
        cat_fall_at = rx_in;
        cat_fell = true;
        usb_fall_ms = HAL_GetTick();
        Ft817Cat_NoteFall();
    }
    usb_dtr = dtr;
}

/* usbq-fall (cat-unkey-2 note 5b), main loop: usbq's drain reached a DTR fall. The bytes it handed
 * over before that point were queued before the fall, so the fall is noted again after them; the
 * interrupt's note, taken before they were counted, only ends less. Bytes after it count as later. */
void Pmr171Cat_UsbFall(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    cat_fall_at = rx_in;
    cat_fell = true;
    Ft817Cat_NoteFall();
    __set_PRIMASK(primask);
}

/* cat-unkey: a USB key-up whose bytes all came before the last DTR fall ends, as that driver's
 * own unkey does (cat_link_gone). Each path is checked after its own pass over its bytes, so a
 * new program's PTT-on queued behind the fall counts first. The virtual RTS PTT's key-up is the
 * RTS rule's to end: DTR falling unkeys it there (rtsrule.h). */
/* cat-unkey-2: the live fall's rx_in, read with the interrupt masked; once the main loop has
 * taken every byte before it, the check after this ends what it ends and the fall is retired:
 * a later key-up needs later bytes */
static int cat_fall_take(uint32_t *fall)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const int live = cat_fell;
    *fall = cat_fall_at;
    if (live && (int32_t)(rx_out - *fall) >= 0)
        cat_fell = false;
    __set_PRIMASK(primask);
    return live;
}

static void cat_dtr_gone(bool ft817)
{
    const bool cw = ts.dmod_mode == DEMOD_CW;
    uint32_t fall;
    const bool live = ft817 ? Ft817Cat_TakeFall(&fall) != 0 : cat_fall_take(&fall) != 0;
    if (!ft817 && live && Pmr171CwText_Cat() && cat_text_iface == CAT_IF_USB && (int32_t)(fall - cat_text_at) >= 0)
        RadioManagement_Request_TxOffCmd();     /* cat-cwtext: at once: in a text DTR isn't the key */
    const bool keyed = ft817 ? Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB && !Ft817Cat_KeyRts()
                             : cat_ptt_active && cat_ptt_iface == CAT_IF_USB;
    const uint32_t at = ft817 ? Ft817Cat_KeyAt() : cat_ptt_at;
    const int k = ft817 ? 1 : 0;
    if (live && cw) {
        cw_fall[k] = fall;
        cw_fell[k] = true;
    }
    if (!keyed || usb_dtr)
        cw_fell[k] = false;
    const uint32_t fell_ms = usb_fall_ms, now = HAL_GetTick();   /* in this order: a fall between them is no old one */
    const bool shut = cw_fell[k] && (int32_t)(cw_fall[k] - at) >= 0 && now - fell_ms >= PMR171_CAT_IDLE_CW_MS
                      && usb_cat_n == idle_n && now - idle_ms >= PMR171_CAT_IDLE_CW_MS;
    if (!keyed || !(shut || (live && !cw && (int32_t)(fall - at) >= 0)))
        return;
    cw_fell[k] = false;
    if (!ft817) {
        glue_set_ptt(false);
    } else {
        Ft817Cat_DropPtt();                     /* CatDriver_CatEnableTX(false) in cat_driver.c */
        RadioManagement_Request_TxOffCmd();
    }
}

static void cat_usb_service(void)
{
    static bool in;
    if (in)
        return;
    in = true;
    if (usb_new || CatDriver_GetInterfaceState() == CAT_DISCONNECTED) {
        if (was_connected || usb_new) {
            /* cat-unkey-2 (Aram's notes 2 and 3 on #216): the ring and its count emptied as one,
             * so a packet of the next connection can't land between them; DTR forgotten with
             * the link, as the open protocol's op_dtr */
            const uint32_t primask = __get_PRIMASK();
            __disable_irq();
            if (usb_new) {                      /* fix-376: the unplugging seen or not: what came since stays */
                usb_new = false;
                rx_tail = rx_new_head;
                rx_out = rx_new_in;
                Ft817Cat_DropOld((uint8_t)CAT_IF_USB);
            } else {
                rx_tail = rx_head;
                rx_out = rx_in;
                pmr_open = false;
                usb_dtr = false;
            }
            __set_PRIMASK(primask);
            cat_parser_init(&ctx.parser[CAT_IF_USB]);
            was_connected = false;
        }
        /* every pass, not the edge only: a USB PTT-on still queued can key after the edge,
         * once a serial byte makes the driver's link the serial port (review-162) */
        cat_link_gone(CAT_IF_USB);
    }
    if (CatDriver_GetInterfaceState() == CAT_CONNECTED) {
        uint8_t chunk[64];
        size_t n = 0;
        const bool grew = rx_tail != rx_head;
        /* cat-unkey: the bytes up to here, and the last fall: a later fall comes after them all
         * (a retired fall only splits a chunk) */
        const uint32_t head = rx_head, fall = cat_fall_at;
        was_connected = true;
        /* usb-rx-flow: a frame's rest that came in time isn't idle because the main loop was held */
        cat_parser_t *const up = &ctx.parser[CAT_IF_USB];
        if (grew && up->len != 0 && (int32_t)(rx_first_ms - up->last_ms) < (int32_t)PMR171_FRAME_IDLE_MS)
            up->last_ms = HAL_GetTick();
        /* usb-rx-flow: with the answers' ring nearly full the rest waits a pass or 20 ms (CDC_Tx_Wait) */
        static uint8_t usb_off_n;               /* cat-unkey-3: the stock's PTT off so far */
        while (rx_tail != head && !usb_new && !(n == 0 && CDC_Tx_Wait())) {
            const bool off = cat_off_feed(&usb_off_n, rx_buf[rx_tail]);
            chunk[n++] = rx_buf[rx_tail];
            rx_chunk_ms = rx_at[rx_tail];
            rx_tail = (rx_tail + 1) % PMR171_RX_SIZE;
            rx_out++;
            cat_from(CAT_IF_USB);
            /* a chunk ends at the fall, and where the bytes' arrival changes */
            if (off || n == sizeof(chunk) || rx_out == fall || (rx_tail != head && rx_at[rx_tail] != rx_chunk_ms)) {
                cat_rx(&ctx, CAT_IF_USB, chunk, n);
                n = 0;
#ifdef PMR171_BOARD
                if (off && up->len != 0)        /* cat-unkey-3: a PTT off a cut frame before it swallowed */
                    Pmr171Cat_UsbStop();
#endif
            }
        }
        if (n)
            cat_rx(&ctx, CAT_IF_USB, chunk, n);
#ifdef PMR171_BOARD
        if (usb_ft_off) {
            usb_ft_off = false;
            Pmr171Cat_UsbStop();
        }
#endif
        cat_dtr_gone(false);
        pmr_frame_poll(grew);
    }
#ifdef PMR171_BOARD
    Pmr171Oproto_Poll(CatDriver_GetInterfaceState() == CAT_CONNECTED);
#endif
    CDC_Rx_Poll();
    in = false;
}

void Pmr171Cat_ServiceMid(void)
{
    if (inited)                          /* after the pass start's Pmr171Cat_Init */
        cat_usb_service();
}

/* dead-keys: the SPLIT key's split on or off, CAT's own setter (none in TX) */
void Pmr171Cat_SetSplit(int on)
{
    glue_set_split(on != 0);
}

/* ft817-ee-guard: UHSDR's FT-817 EEPROM write above 0x7FFF never writes the store raw. Refused while keyed or with a
 * PTT asked for on any link (the Settings page's TX rule, the link's tx_busy and the FT-817 driver's own PTT); a
 * slot with a settings row on this model takes the row's own set with SET_VALUE's range; any other slot is refused.
 * fix-347-2: refused too without the USB port's control grant, and for the rows that decide what may transmit or
 * which link may control (mw_ee_never).
 * txr8-l4: the grant is the link's the write came on: USB's on USB; the serial port has no control grant
 * (the open protocol's ports are USB and Bluetooth), so a write there is refused, and so is one whose bytes
 * came on more than one link. The other links learn
 * of the change from the menu glue's push scan (Pmr171Menu_PushPoll), as of a change made on the radio.
 * ft817-supply: a calibration, or a row a protection works from, is refused too (mw_ee_never); the first such
 * refusal since power-on is said on the screen, once: a program that restores a backup sends hundreds. */
int Pmr171Cat_EeWrite(uint16_t slot, uint16_t value, int cat_ptt)
{
    const int keyed = cat_ptt || ts.txrx_mode == TRX_MODE_TX || ts.ptt_req || Pmr171Oproto_PttActive();
    /* fix-347-2: the link's grant for a SET_VALUE on the cable, without the prompt this path can't wait on */
    const int granted = Ft817Cat_CmdPort() == CAT_IF_USB && Pmr171Oproto_UsbGrantNow() != 0;
    const int r = mw_ee_write(ST_M_PMR171, slot, value, keyed != 0, granted != 0, Pmr171UiApps_RowSetLink);
    static uint8_t told;
    const char *note = r == MW_ERR_BAD && !told ? mw_ee_note(ST_M_PMR171, slot) : NULL;
    if (note != NULL)
    {
        Pmr171UiKeys_Note(note);
        told = Pmr171UiKeys_Message() != NULL;   /* NULL: the screen isn't up yet, so the next one says it */
    }
    return r;
}

#ifdef PMR171_DEV_PEEK
#include "pmr171_devpeek_glue.h"
/* PEEK never reads these: USB's bytes, a KEY_SET's when its start was lost; calibration values an app wrote */
DPK_NO(rx_buf); DPK_NO(ctx); DPK_NO(pmr171_cal_ram); DPK_NO(pmr171_cal_hold);
#endif
