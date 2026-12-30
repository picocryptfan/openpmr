/* SPDX-License-Identifier: GPL-3.0-or-later
 * cat-ptt-unplug: a CAT key-up carried by USB ends when the USB link goes (unplugged, or the
 * host suspends it), on both CAT paths, ours and the FT-817 driver's, and one carried by
 * Bluetooth ends on the module's DISCONNECT. cat-unkey: a USB key-up ends when DTR falls after
 * the bytes that asked for it (the program closed the port), not when DTR is low all along. glue_set_ptt, ft817_service, Pmr171Cat_BtGone,
 * cat_link_gone, cat_usb_service, pmr_ring_put, Pmr171Cat_UsbLines, cat_fall_take, cat_dtr_gone and
 * glue_cw_text (cat-cwtext: CW text by CAT 0x08) are taken from pmr171_cat_glue.c by the Makefile, as
 * written, with stubs for what they call. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cat_dispatch.h"
#include "txrefuse.h"
#include "cwtext.h"
#include "oproto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef enum { CAT_DISCONNECTED = 0, CAT_CONNECTED } CatInterfaceState;
static CatInterfaceState link_state = CAT_CONNECTED;
static CatInterfaceState CatDriver_GetInterfaceState(void) { return link_state; }

/* the glue's state, as in pmr171_cat_glue.c */
#define PMR171_RX_SIZE 512u
#define PMR171_USB_PKT 64u
#define PMR171_FT817_ROOM 511u
#define PMR171_FRAME_IDLE_MS 500u
static uint32_t rx_first_ms;
static void CDC_Rx_Poll(void) {}            /* the port's waits: test_usbrx_glue */
static int CDC_Tx_Wait(void) { return 0; }
static volatile uint8_t rx_buf[PMR171_RX_SIZE];
static volatile uint32_t rx_head, rx_tail;
static struct cat_ctx ctx;
static bool was_connected, cat_ptt_active;
static enum cat_iface cat_ptt_iface;
static volatile bool pmr_open;
static volatile uint8_t ft817_port = CAT_IF_USB;
static void cat_from(enum cat_iface port) { (void)port; }   /* its own test: test_gpsout.c */
static enum cat_iface ft817_ptt_iface;
static volatile uint32_t rx_in_v;
/* Aram's note 3 on #216: a USB packet can land at any read of rx_in; armed, the next read
 * runs it there, or, with the interrupt masked, when the mask lifts (__set_PRIMASK) */
static volatile uint32_t *rx_in_at(void);
#define rx_in (*rx_in_at())
static uint32_t rx_out;
static volatile uint32_t cat_fall_at;
static volatile bool cat_fell;
static volatile bool usb_dtr;
/* fix-376: a PTT on's age and a new configuration: test_usbrx_glue */
static volatile bool usb_new;
static volatile uint32_t rx_new_head, rx_new_in, usb_fall_ms;
static uint32_t rx_at[PMR171_RX_SIZE], rx_chunk_ms, pass_was_ms;
static int late;
static int Pmr171Cat_PttLate(uint8_t port, uint32_t at_ms, int fell, int keyed) { (void)port; (void)at_ms; (void)fell; (void)keyed; return late; }
static uint32_t cat_ptt_at;
/* cat-tx-idle: the glue's idle state, the clock and the refusal note */
static volatile uint32_t usb_cat_n;
static uint32_t idle_n, idle_ms, idle_up[2], idle_key[2], now_ms;
static bool idle_was[2], idle_armed[2], idle_in_tx;
static inline uint32_t HAL_GetTick(void) { return now_ms; }
static int idle_notes;
static txr_reason_t idle_noted;
/* PMR171_CAT_IDLE_MS and PMR171_CAT_IDLE_GRACE_MS: the glue's own, at the head of CATPTT */
#define CAT_IDLE_NOTE() (idle_notes++, idle_noted = TXR_CAT_IDLE)

/* the radio and the FT-817 driver */
static int tx_on, tx_off, tx_off_cmd, presses;   /* tx_off_cmd: those that lock VOX too */
static bool tx_disabled;
static void Pmr171Ptt_LinkPress(void) { presses++; }
#define Pmr171Ptt_Press Pmr171Ptt_LinkPress
static bool RadioManagement_IsTxDisabled(void) { return tx_disabled; }
static bool RadioManagement_Request_TxOnCat(void) { tx_on++; return true; }
__attribute__((unused)) static void RadioManagement_Request_TxOff(void) { tx_off++; }
static int text_on;                         /* cat-cwtext: CAT's text is in the sender */
static void RadioManagement_Request_TxOffCmd(void) { tx_off++; tx_off_cmd++; text_on = 0; }   /* the glue's: it locks VOX too */
static void RadioManagement_TailLinkGone(uint8_t by) { (void)by; }   /* test_pttend */
/* the driver's buffer, each byte with its link, as pmr171_ft817.c keeps them; its loop
 * takes whole 5-byte commands, and a PTT-on (08) keys with the link of its last byte */
/* The driver's own code, as pmr171_ft817.c builds it, cut out by the Makefile: its ring and
 * PTT flag (cat_driver.c), and the link tags and key-up note (pmr171_ft817.c). Only the
 * command loop, which needs the whole driver, is modelled (Ft817Cat_HandleProtocol below). */
#define __IO volatile
#define CAT_BUFFER_SIZE 512
static __IO uint8_t cat_buffer[CAT_BUFFER_SIZE];
static __IO int32_t cat_head, cat_tail;
typedef struct { bool cat_ptt_active; uint32_t lastbufferadd_time; } CatDriver;
static CatDriver cat_driver;
#define TRX_MODE_RX 0
static struct { uint32_t sysclock; uint8_t dmod_mode, txrx_mode; bool ptt_req, tune; } ts;
#define DEMOD_CW 2
#define TRX_MODE_TX 1
static uint32_t irq_masked;
static uint32_t __get_PRIMASK(void) { return irq_masked; }
static void __disable_irq(void) { irq_masked = 1; }
static int race_armed, race_pend, in_isr;
static void usb_bytes(const char *s, int n);
static void race_fire(void)
{
    race_armed = race_pend = 0;
    in_isr = 1;
    usb_bytes("\x01\x02\x03", 3);       /* a packet of a program on the new connection */
    in_isr = 0;
}
static void __set_PRIMASK(uint32_t m) { irq_masked = m; if (!m && race_pend) race_fire(); }
static volatile uint32_t *rx_in_at(void)
{
    if (race_armed && !in_isr) {
        if (irq_masked)
            race_pend = 1;
        else
            race_fire();
    }
    return &rx_in_v;
}
#define CatDriver_InterfaceBufferAddData Ft817Cat_InterfaceBufferAddData
#define CatDriver_CatPttActive           Ft817Cat_CatPttActive
bool Ft817Cat_TxOnCat(void);
#define RadioManagement_Request_TxOnCat  Ft817Cat_TxOnCat
#ifndef PMR171_BOARD
#define PMR171_BOARD                            /* the radio's build: its key-up stops the radio's own sends */
#define UNBOARD
#endif
#ifndef PMR171_CAT
#define PMR171_CAT
#define UNCAT
#endif
#include FT817DRV
#ifdef UNBOARD
#undef PMR171_BOARD
#endif
#ifdef UNCAT
#undef PMR171_CAT
#endif
#undef RadioManagement_Request_TxOnCat
static uint8_t ft817_tag[CAT_BUFFER_SIZE];
static uint8_t ft817_run[CAT_BUFFER_SIZE];
#define FT817_PORT_MIXED 0xFFu
static uint8_t ft817_key_port;
static volatile uint32_t ft817_put_n;
static volatile uint32_t ft817_fall_n;
static volatile bool ft817_fell;
static uint32_t ft817_key_at;
static bool ft817_key_rts;
static uint32_t ft817_at[CAT_BUFFER_SIZE];
static volatile uint32_t ft817_new_n;
static volatile bool ft817_waited;
static bool rts_keyed;                      /* the RTS rule's answer, as the driver reads it */
static bool CatDriver_PTTKeyPressed(void) { return rts_keyed; }
#include FT817TAG

/* txr8-l4: the FT-817 EEPROM write's glue (Pmr171Cat_EeWrite, cut below) and what it asks */
int Pmr171Cat_EeWrite(uint16_t slot, uint16_t value, int cat_ptt);
uint8_t Ft817Cat_CmdPort(void);
#define ST_M_PMR171 1u
static int usb_grant = 1, ee_calls, ee_granted;
/* ft817-supply: the refusal said on the screen, once; slot 178 stands for a row mw_ee_write never sets */
#define MW_ERR_BAD 3
static int ee_notes, ui_ready;
static const char *ui_msg;
static const char *mw_ee_note(unsigned model, uint16_t slot) { (void)model; return slot == 178 ? "refused" : NULL; }
static void Pmr171UiKeys_Note(const char *s) { ee_notes++; if (ui_ready) ui_msg = s; }
static const char *Pmr171UiKeys_Message(void) { return ui_msg; }
static int Pmr171Oproto_UsbGrantNow(void) { return usb_grant; }
static int Pmr171Oproto_PttActive(void) { return 0; }
static int Pmr171UiApps_RowSetLink(unsigned row, int32_t v) { (void)row; (void)v; return 0; }
static int mw_ee_write(unsigned model, uint16_t slot, uint16_t raw, bool keyed, bool granted,
                       int (*set)(unsigned, int32_t))
{
    (void)model; (void)raw; (void)keyed; (void)set;
    ee_calls++;
    ee_granted = granted;
    return !granted ? -1 : slot == 178 || slot == 97 ? MW_ERR_BAD : 0;
}

/* the driver's command loop: whole 5-byte commands; PTT-on (08) and PTT-off (88) call
 * CatDriver_CatEnableTX as cat_driver.c's FT817_PTT_ON and FT817_PTT_OFF do */
static void Ft817Cat_HandleProtocol(void)
{
    uint8_t cmd[5];
    while (CatDriver_InterfaceBufferHasData() >= 5) {
        for (int k = 0; k < 5; k++)
            (void)cat_buffer_remove(&cmd[k]);
        if (cmd[4] == 0x08)
            CatDriver_CatEnableTX(true);
        else if (cmd[4] == 0x88)
            CatDriver_CatEnableTX(false);
        else if (cmd[4] == 0xBC)        /* FT817_EEPROM_WRITE above 0x7FFF, as cat_driver.c's case */
            (void)Pmr171Cat_EeWrite((uint16_t)(((cmd[0] << 8) | cmd[1]) & 0x7FFF),
                                    (uint16_t)((cmd[3] << 8) | cmd[2]), cat_driver.cat_ptt_active);
    }
}

/* cat-cwtext: the sender and what the glue asks before it hands a text over */
#define PMR171_CWT_CAT (-2)
static int on_air, sending_now, ptt_taken, dah_down, dit_down, other_text, scanning;
static int Pmr171ChanUi_Scanning(void) { return scanning; }
static int sent_n, sent_len, send_no, notes;
static uint8_t sent_text[256];
static txr_reason_t noted;
static txp_result_t policy;
static int Pmr171PttStop_OnAir(void) { return on_air; }
static int Pmr171PttStop_Sending(void) { return sending_now; }
static int Pmr171PttStop_Taken(void) { return ptt_taken; }
static int Board_PttDahLinePressed(void) { return dah_down; }
static int Board_DitLinePressed(void) { return dit_down; }
static int Pmr171CwText_Cat(void) { return text_on; }
static int Pmr171CwText_Busy(void) { return text_on || other_text; }
static int Pmr171CwText_Send(int port, uint8_t target, uint8_t flags, const uint8_t *text, uint16_t len)
{
    if (port != PMR171_CWT_CAT || target != 1 || flags != OPROTO_TS_NOW)
        return OPE_BAD_VALUE;
    if (send_no)
        return send_no;
    memcpy(sent_text, text, len);
    sent_len = len;
    sent_n++;
    text_on = 1;
    return 0;
}
static uint32_t Pmr171UiKeys_KeyUpHz(void) { return 7030000u; }
static txp_result_t Pmr171TxPolicy_Check(uint32_t hz, uint8_t mode) { (void)hz; (void)mode; return policy; }
static void Pmr171TxRefuse_Note(txr_reason_t r) { notes++; noted = r; }
static void glue_cw_text(const uint8_t *text, uint8_t n);

static int rx_calls, parser_inits;
static void glue_set_ptt(bool tx);
bool cat_off_feed(uint8_t *n, uint8_t b) { (void)n; (void)b; return false; }   /* test_usbrx_glue */
void cat_parser_init(cat_parser_t *p) { (void)p; parser_inits++; }
/* firmware/cat's parser, modelled: a byte EE is a whole PTT-on frame, DD a whole 0x08 with the text CQ */
void cat_rx(struct cat_ctx *c, enum cat_iface iface, const uint8_t *data, size_t len)
{
    rx_calls++;
    for (size_t k = 0; k < len; k++)
        if (data[k] == 0xEE) {
            c->active = iface;
            glue_set_ptt(true);
        } else if (data[k] == 0xDD) {
            c->active = iface;
            glue_cw_text((const uint8_t *)"CQ", 2);
        }
}
static void pmr_frame_poll(bool grew) { (void)grew; }

static void cat_link_gone(enum cat_iface i);
static void cat_dtr_gone(bool ft817);
bool Ft817Cat_KeyedNext(uint8_t port);
#undef CatDriver_CatPttActive
bool CatDriver_CatPttActive(void) { return cat_ptt_active || Ft817Cat_CatPttActive(); }
#include CATPTT
/* fix-328-4: the protection glue's unkey (Pmr171TxProtect_Unkey), cut out by the Makefile, as a
 * trip (the TX timer's too) runs it; the radio's own switch to RX counted */
#define TRX_MODE_RX 0
static int to_rx;
static bool RadioManagement_Tune(bool on) { return on; }
static bool RadioManagement_SwitchTxRx_Possible(void) { return true; }
static void RadioManagement_SwitchTxRx(int mode, bool b) { (void)mode; (void)b; to_rx++; }
#define PMR171_CAT 1
#include TXUNKEY

/* bytes of a USB packet for our CAT's ring, as Pmr171Cat_UsbReceive puts them */
static void usb_bytes(const char *s, int n)
{
    for (int k = 0; k < n; k++)
        (void)pmr_ring_put((uint8_t)s[k], 0);
}

/* an FT-817 PTT-on queued from link i, the driver's pass not yet run */
static void ft817_queue(enum cat_iface i)
{
    static const uint8_t ptt_on[5] = { 0, 0, 0, 0, 0x08 };
    for (int k = 0; k < 5; k++)
        (void)ft817_put(i, ptt_on[k], 0);
}

/* an FT-817 frequency read (03) from link i: a whole command, so the driver's 5-byte framing holds */
static void ft817_poll(enum cat_iface i)
{
    static const uint8_t poll[5] = { 0, 0, 0, 0, 0x03 };
    for (int k = 0; k < 5; k++)
        (void)ft817_put(i, poll[k], now_ms);
}

/* what CatDriver_CatPttActive() reads from the two CAT paths */
static bool cat_keyed(void) { return cat_ptt_active || Ft817Cat_CatPttActive(); }

static void reset(void)
{
    link_state = CAT_CONNECTED;
    cat_ptt_active = false;
    cat_driver.cat_ptt_active = false;
    cat_head = cat_tail = 0;
    ft817_port = CAT_IF_USB;
    tx_on = tx_off = presses = 0;
    cat_fell = ft817_fell = false;
    usb_dtr = false;
    usb_fall_ms = 0;
    cw_fell[0] = cw_fell[1] = false;
    on_air = sending_now = ptt_taken = dah_down = dit_down = other_text = scanning = late = 0;
    text_on = sent_n = sent_len = send_no = notes = 0;
    policy = TXP_OK;
    noted = TXR_NONE;
    ts.ptt_req = false;
    rts_keyed = false;
    ts.dmod_mode = 0;
    now_ms = idle_ms = 0;
    idle_n = usb_cat_n;
    idle_was[0] = idle_was[1] = idle_armed[0] = idle_armed[1] = false;
    idle_up[0] = idle_up[1] = idle_key[0] = idle_key[1] = 0;
    idle_notes = 0;
    idle_noted = TXR_NONE;
    cat_usb_service();                      /* connected, nothing keyed */
}

/* the FT-817 driver keys on a command whose bytes came on link i */
static void ft817_key(enum cat_iface i)
{
    static const uint8_t ptt_on[5] = { 0, 0, 0, 0, 0x08 };
    for (int k = 0; k < 5; k++)
        (void)ft817_put(i, ptt_on[k], 0);
    ft817_service();
}

/* fix-328-4: a whole FT-817 command (op) on interface i, and the driver's pass: whole commands,
 * so a key-up after it is parsed as one */
static void ft817_cmd(enum cat_iface i, uint8_t op)
{
    for (int k = 0; k < 4; k++)
        (void)ft817_put(i, 0x00, now_ms);
    (void)ft817_put(i, op, now_ms);
    ft817_service();
}

/* a PMR-171 CAT frame keys on interface i */
static void cat_key(enum cat_iface i)
{
    ctx.active = i;
    glue_set_ptt(true);
}

/* an FT-817 EEPROM write (0xBC) to store slot 0x10, its bytes on link i */
static const uint8_t ee_wr[5] = { 0x80, 0x10, 0x01, 0x00, 0xBC };
static void ee_put(enum cat_iface i)
{
    for (int k = 0; k < 5; k++)
        (void)ft817_put(i, ee_wr[k], now_ms);
}

/* cat-cwtext: one pass of the main loop */
static void pass(void)
{
    cat_usb_service();
    ft817_service();
}

/* a text by CAT 0x08: what is sent, and each guard alone keeps it from going */
static void cw_text(void)
{
    static const struct { const char *text; int sent; } t[] = {
        { "CQ", 1 }, { "cq de test k", 1 }, { "!\"$'(),-./:;=?@_", 1 }, { " CQ", 1 }, { "CQ ", 1 },
        { " ", 0 }, { "   ", 0 }, { "CQ|", 0 }, { "C\x80Q", 0 }, { "CQ\xFF", 0 }, { "<AR>", 0 }, { "{CALL}", 0 }, { "CQ\n", 0 }, { "~", 0 },
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
        reset();
        ts.dmod_mode = DEMOD_CW;
        ctx.active = CAT_IF_USB;
        const size_t n = strlen(t[i].text);
        glue_cw_text((const uint8_t *)t[i].text, (uint8_t)n);
        if (sent_n != t[i].sent) printf("text %zu\n", i);
        CHECK(sent_n == t[i].sent && (!sent_n || ((size_t)sent_len == n && memcmp(sent_text, t[i].text, n) == 0)));
    }
    int *const guard[] = { &on_air, &sending_now, &ptt_taken, &dah_down, &dit_down, &other_text, &scanning, &late };
    for (size_t i = 0; i < sizeof guard / sizeof guard[0]; i++) {
        reset();
        ts.dmod_mode = DEMOD_CW;
        *guard[i] = 1;
        usb_bytes("\xDD", 1);
        pass();
        if (sent_n) printf("guard %zu\n", i);
        CHECK(sent_n == 0 && notes == 0);
        *guard[i] = 0;                      /* and it isn't kept for later */
        pass();
        CHECK(sent_n == 0);
    }
    reset();                                /* TX asked for */
    ts.dmod_mode = DEMOD_CW;
    ts.ptt_req = true;
    usb_bytes("\xDD", 1);
    pass();
    CHECK(sent_n == 0);
    reset();                                /* CAT's own PTT */
    ts.dmod_mode = DEMOD_CW;
    usb_bytes("\xEE\xDD", 2);
    pass();
    CHECK(sent_n == 0 && cat_ptt_active);
    reset();                                /* out of CW */
    usb_bytes("\xDD", 1);
    pass();
    CHECK(sent_n == 0);
    reset();                                /* a second one while the first sends */
    ts.dmod_mode = DEMOD_CW;
    usb_bytes("\xDD\xDD", 2);
    pass();
    CHECK(sent_n == 1 && text_on);
    /* the TX policy's no is said; Crypt says its own; a full sender is silent */
    static const struct { int no; txp_result_t p; int notes; txr_reason_t why; } r[] = {
        { OPE_TX_REFUSED, TXP_REFUSED_TX_LOCK, 1, TXR_TX_LOCK }, { OPE_TX_REFUSED, TXP_OK, 0, TXR_NONE }, { OPE_BUSY, TXP_OK, 0, TXR_NONE },
    };
    for (size_t i = 0; i < sizeof r / sizeof r[0]; i++) {
        reset();
        ts.dmod_mode = DEMOD_CW;
        send_no = r[i].no;
        policy = r[i].p;
        usb_bytes("\xDD", 1);
        pass();
        CHECK(!text_on && notes == r[i].notes && noted == r[i].why);
        send_no = 0;
        pass();
        CHECK(sent_n == 0);
    }

    /* its ends: DTR falling, at once and in CW; the cable; Bluetooth's end; a PTT off. Never one that came on another link */
    for (int link = 0; link < 3; link++) {
        static const enum cat_iface on[] = { CAT_IF_USB, CAT_IF_BT, CAT_IF_RS232 };
        for (int end = 0; end < 4; end++) {
            reset();
            ts.dmod_mode = DEMOD_CW;
            Pmr171Cat_UsbLines(3);
            if (link == 0) {
                usb_bytes("\xDD", 1);
                pass();
            } else {
                cat_rx(&ctx, on[link], (const uint8_t *)"\xDD", 1);
            }
            pass();
            CHECK(sent_n == 1 && text_on && tx_off == 0);
            CHECK(Pmr171Cat_KeyedOn(0, 0) == (link == 0) && Pmr171Cat_KeyedOn(1, 0) == (link == 1));
            if (end == 0) Pmr171Cat_UsbLines(0);
            if (end == 1) link_state = CAT_DISCONNECTED;
            if (end == 2) Pmr171Cat_BtGone();
            if (end == 3) glue_set_ptt(false);
            pass();
            const int ends = end == 3 || (link == 0 && end < 2) || (link == 1 && end == 2);
            if (text_on == ends) printf("link %d end %d\n", link, end);
            CHECK(text_on == !ends && tx_off == ends);
            CHECK(Pmr171Cat_KeyedOn(0, 0) == (link == 0 && !ends));
        }
    }
    /* DTR low all along: no fall, it goes on. A fall before the frame's bytes: another program's, it goes on */
    reset();
    ts.dmod_mode = DEMOD_CW;
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(0);
    usb_bytes("\xDD", 1);
    now_ms = 100;
    rx_at[(rx_head + PMR171_RX_SIZE - 1) % PMR171_RX_SIZE] = now_ms;
    pass();
    pass();
    CHECK(sent_n == 1 && text_on && tx_off == 0);
    /* a fall behind the frame before it is read: not begun, and said */
    reset();
    ts.dmod_mode = DEMOD_CW;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xDD", 1);
    Pmr171Cat_UsbLines(0);
    pass();
    CHECK(sent_n == 0 && notes == 1 && noted == TXR_PTT_LATE);
    /* the same where the open protocol's queue handed the frame over after the fall's note was retired */
    reset();
    ts.dmod_mode = DEMOD_CW;
    now_ms = 500;
    usb_bytes("\xDD", 1);                   /* came at 0 */
    usb_fall_ms = 400;
    pass();
    CHECK(sent_n == 0 && noted == TXR_PTT_LATE);
    now_ms = 0;
    ts.dmod_mode = 0;
}

/* cat-cwtext: a CW key-up by CAT's PTT, and the program killed: DTR falls and stays low, no byte comes */
static void cw_shut(void)
{
    for (int ft = 0; ft < 2; ft++)
        for (int kind = 0; kind < 7; kind++) {
            reset();
            ts.dmod_mode = DEMOD_CW;
            now_ms = 1000;
            if (kind == 1)                  /* DTR low before the key-up: a program that runs so */
                Pmr171Cat_UsbLines(3), Pmr171Cat_UsbLines(0);
            else
                Pmr171Cat_UsbLines(3);
            if (ft) ft817_key(CAT_IF_USB);
            else usb_bytes("\xEE", 1);
            pass();
            CHECK(cat_keyed());
            now_ms = 2000;
            if (kind != 1 && kind != 5)
                Pmr171Cat_UsbLines(0);
            pass();
            CHECK(cat_keyed() && tx_off == 0);   /* a fall is a key's */
            for (now_ms = 2010; now_ms < 2000 + PMR171_CAT_IDLE_CW_MS; now_ms += 10) {
                if (kind == 2 && now_ms == 5000) Pmr171Cat_UsbLines(3);                  /* keys on */
                if (kind == 3 && now_ms == 5000) Pmr171Cat_UsbLines(3), Pmr171Cat_UsbLines(0);   /* one element */
                if (kind == 4 && now_ms == 5000) usb_cat_n++;                            /* a poll */
                pass();
                CHECK(cat_keyed() && tx_off == 0);
            }
            if (kind == 6) usb_cat_n++;     /* a poll in the very pass that would end it */
            pass();
            const bool ends = kind == 0;
            if (cat_keyed() == ends) printf("ft %d kind %d\n", ft, kind);
            CHECK(cat_keyed() == !ends && tx_off == ends);
            now_ms = 5000 + PMR171_CAT_IDLE_CW_MS;
            pass();
            CHECK(cat_keyed() == (kind == 1 || kind == 2 || kind == 5 || kind == 6));
        }
    /* the time itself: fldigi with RigCAT holds its PTT through a pause in the typing, DTR low, asking nothing. 14 s keeps it */
    reset();
    ts.dmod_mode = DEMOD_CW;
    now_ms = 1000;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    pass();
    now_ms = 2000;
    Pmr171Cat_UsbLines(0);
    for (; now_ms <= 16000; now_ms += 10) pass();
    CHECK(cat_keyed() && tx_off == 0);
    now_ms = 17010;
    pass();
    CHECK(!cat_keyed() && tx_off == 1);
    /* keyed afresh behind the fall, DTR still low: the new one stays */
    reset();
    ts.dmod_mode = DEMOD_CW;
    now_ms = 1000;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    pass();
    Pmr171Cat_UsbLines(0);
    pass();
    usb_bytes("\xEE", 1);
    pass();
    now_ms = 20000;
    pass();
    CHECK(cat_ptt_active && tx_off == 0);
    now_ms = 0;
    ts.dmod_mode = 0;
}

int main(void)
{
    cw_text();
    cw_shut();
    /* 1. our CAT keys on USB, the cable goes: released as a CAT unkey */
    reset();
    cat_key(CAT_IF_USB);
    CHECK(cat_keyed() && tx_on == 1);
    cat_usb_service();                      /* still connected: stays keyed */
    CHECK(cat_keyed() && tx_off == 0);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed());
    CHECK(tx_off == 1);
    cat_usb_service();                      /* still gone: once only */
    CHECK(tx_off == 1);
    /* the cable comes back: nothing keys again on its own */
    link_state = CAT_CONNECTED;
    cat_usb_service();
    cat_usb_service();
    CHECK(!cat_keyed() && tx_on == 1 && tx_off == 1);

    /* 2. the same through a suspend (dev_state leaves CONFIGURED: CAT_DISCONNECTED too) and a resume */
    reset();
    cat_key(CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    link_state = CAT_CONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_on == 1);

    /* 3. the FT-817 driver keyed on USB: dropped, then TX off as its own unkey */
    reset();
    ft817_key(CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    link_state = CAT_CONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_on == 1);      /* the driver's one key-up, none after */

    /* 4. both keyed on USB: both dropped */
    reset();
    cat_key(CAT_IF_USB);
    ft817_key(CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off >= 1);

    /* 5. a disconnect with no CAT PTT changes nothing */
    reset();
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 0 && tx_on == 0);

    /* 6. a key-up from the serial port or Bluetooth stays when USB goes */
    reset();
    cat_key(CAT_IF_RS232);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(cat_ptt_active && tx_off == 0);
    reset();
    cat_key(CAT_IF_BT);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(cat_ptt_active && tx_off == 0);
    reset();
    ft817_key(CAT_IF_RS232);                /* the FT-817 driver keyed on the serial port */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 8. another link's bytes after the key-up don't move it (review-162 finding 1) */
    reset();
    ft817_key(CAT_IF_USB);
    ft817_port = CAT_IF_RS232;              /* then a byte on the serial port */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    cat_key(CAT_IF_USB);
    ctx.active = CAT_IF_RS232;              /* then a frame on the serial port */
    ft817_port = CAT_IF_RS232;
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    ft817_key(CAT_IF_USB);
    ft817_port = CAT_IF_RS232;
    ft817_service();                        /* a later pass while keyed keeps the key-up's link */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    ft817_key(CAT_IF_RS232);
    ft817_port = CAT_IF_USB;                /* a serial key-up, then a byte on USB: it stays */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 8b. a serial byte, or a whole serial command, queued between a USB PTT-on and the
     * driver's pass: the key-up keeps USB, and an unplug ends it */
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0, 0);
    (void)ft817_put(CAT_IF_RS232, 0x00, 0);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0, 0);
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_RS232, k == 4 ? 0xE7 : 0, 0);   /* a serial status read */
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 1);
    /* and the other way: a serial PTT-on, then a USB byte before the pass, stays on an unplug */
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_RS232, k == 4 ? 0x08 : 0, 0);
    (void)ft817_put(CAT_IF_USB, 0x00, 0);
    ft817_service();
    CHECK(ft817_ptt_iface == CAT_IF_RS232);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 8c. a USB PTT-on queued, USB gone before the driver's pass, then a serial byte makes
     * the driver's link the serial port and the pass keys from the USB bytes: the next pass
     * ends it (review-162 item 1) */
    reset();
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0, 0);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();                      /* the edge: nothing keyed yet */
    (void)ft817_put(CAT_IF_RS232, 0x00, 0);
    CHECK(irq_masked == 0);                 /* the mask is put back */
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB);
    cat_usb_service();                      /* still gone */
    CHECK(!cat_keyed() && tx_off == 1);

    /* 8d. serial keyed; a serial PTT-off then a USB PTT-on in one pass: USB keyed it, and an
     * unplug ends it (review-162 item 2) */
    reset();
    ft817_key(CAT_IF_RS232);
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_RS232, k == 4 ? 0x88 : 0, 0);
    for (int k = 0; k < 5; k++)
        (void)ft817_put(CAT_IF_USB, k == 4 ? 0x08 : 0, 0);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_USB && tx_on == 2);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed() && tx_off == 2);     /* the serial PTT-off's, then the drop's */
    /* a USB PTT-on while the serial key-up holds doesn't take it over: an unplug leaves it */
    reset();
    ft817_key(CAT_IF_RS232);
    ft817_key(CAT_IF_USB);
    CHECK(Ft817Cat_CatPttActive() && ft817_ptt_iface == CAT_IF_RS232);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 9. Bluetooth's DISCONNECT ends a Bluetooth key-up, as an unplug does a USB one */
    reset();
    cat_key(CAT_IF_BT);
    Pmr171Cat_BtGone();
    CHECK(!cat_keyed() && tx_off == 1);
    Pmr171Cat_BtGone();                     /* a second DISCONNECT changes nothing */
    CHECK(tx_off == 1 && tx_on == 1);
    /* and leaves USB and serial key-ups, on both paths, alone */
    reset();
    cat_key(CAT_IF_USB);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    cat_key(CAT_IF_RS232);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    ft817_key(CAT_IF_USB);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    ft817_key(CAT_IF_RS232);
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);
    reset();
    ft817_key(CAT_IF_USB);                  /* a Bluetooth frame after a USB key-up: no move */
    ctx.active = CAT_IF_BT;
    Pmr171Cat_BtGone();
    CHECK(cat_keyed() && tx_off == 0);

    /* 7. a refused key-up (TX disabled) leaves nothing to drop */
    reset();
    tx_disabled = true;
    cat_key(CAT_IF_USB);
    tx_disabled = false;
    CHECK(!cat_keyed());
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(tx_off == 0);

    /* 10. cat-unkey: the program closes the port (DTR falls) while our CAT holds its USB key-up */
    reset();
    Pmr171Cat_UsbLines(3);                  /* opened: DTR and RTS up */
    usb_bytes("\x01\xEE\x02", 3);
    cat_usb_service();
    CHECK(cat_ptt_active && tx_on == 1);
    Pmr171Cat_UsbLines(2);                  /* DTR falls */
    CHECK(cat_ptt_active);                  /* the main loop's pass ends it, not the interrupt */
    cat_usb_service();
    CHECK(!cat_ptt_active && tx_off == 1);
    cat_usb_service();
    CHECK(tx_off == 1);                     /* once */
    /* 10b. the same for the FT-817 driver's USB key-up */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_key(CAT_IF_USB);
    CHECK(Ft817Cat_CatPttActive() && tx_on == 1);
    Pmr171Cat_UsbLines(0);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1);
    cat_usb_service();
    CHECK(tx_off == 1);
    /* 10c. the key-up's bytes came before the fall, the driver's pass after: ended in that pass */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_queue(CAT_IF_USB);
    Pmr171Cat_UsbLines(0);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_on == 1 && tx_off == 1);
    /* 10d. ours: a PTT-on, the fall, then more bytes, all in one pass: the chunk ends at the
     * fall, so the PTT-on is known to be before it */
    reset();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01\xEE", 2);
    Pmr171Cat_UsbLines(0);
    usb_bytes("\x03\x04", 2);
    cat_usb_service();
    CHECK(!cat_ptt_active && tx_on == 1 && tx_off == 1);

    /* 10e. keyed, the program closes (fall), the next opens and asks for PTT again before the
     * pass: its request is after the fall, so both paths stay keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    Pmr171Cat_UsbLines(0);
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_queue(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    cat_usb_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 11. DTR held low the whole time (no edge): both paths key and stay keyed */
    reset();
    Pmr171Cat_UsbLines(0);
    Pmr171Cat_UsbLines(2);
    usb_bytes("\xEE", 1);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_on == 2 && tx_off == 0);
    /* 11b. opened, DTR lowered (as a program set to hold it low does), then the PTT-ons, all
     * before one pass: the fall came first, so both stay keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(2);
    usb_bytes("\x01\xEE", 2);
    ft817_queue(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_on == 2 && tx_off == 0);
    /* 11c. ours: a byte, the fall, then the PTT-on, in one pass: keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01", 1);
    Pmr171Cat_UsbLines(0);
    usb_bytes("\xEE\x04", 2);
    cat_usb_service();
    cat_usb_service();
    CHECK(cat_ptt_active && tx_off == 0);
    /* 11d. a program closes (fall), the next opens and keys: its key-up stays */
    reset();
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(0);
    cat_usb_service();
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 12. USB's fall leaves key-ups from other links: serial (FT-817) and Bluetooth (ours) */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_key(CAT_IF_RS232);
    cat_key(CAT_IF_BT);
    Pmr171Cat_UsbLines(0);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);
    Pmr171Cat_BtGone();                     /* Bluetooth as before: its own DISCONNECT */
    CHECK(!cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 1);

    /* 13. the virtual RTS PTT's key-up is left to the RTS rule (it unkeys on DTR falling) */
    reset();
    Pmr171Cat_UsbLines(3);
    for (int k = 0; k < 5; k++)             /* a USB command the driver takes: its last byte is USB's */
        (void)ft817_put(CAT_IF_USB, 0, 0);
    ft817_service();
    rts_keyed = true;
    const int p0 = presses;
    CatDriver_CatEnableTX(true);            /* as the driver's RTS loop keys */
    CHECK(presses == p0 + 1);               /* it stops what the radio sends, as CAT's own PTT */
    CatDriver_CatEnableTX(true);
    CHECK(presses == p0 + 1);               /* held: no second stop */
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && Ft817Cat_KeyRts() && ft817_ptt_iface == CAT_IF_USB);
    Pmr171Cat_UsbLines(2);
    ft817_service();
    cat_usb_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);

    /* 14. CW: DTR is the CW key while CAT holds PTT, so its falls end nothing */
    reset();
    ts.dmod_mode = DEMOD_CW;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    ft817_key(CAT_IF_USB);
    cat_usb_service();
    Pmr171Cat_UsbLines(2);                  /* key up, key down: one element */
    Pmr171Cat_UsbLines(3);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 15. the unplug still ends a key-up after a fall the CW rule kept */
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    CHECK(!cat_keyed());
    ts.dmod_mode = 0;

    /* 16. Aram's note 2 on #216: DTR is forgotten with the link. Unplugged with DTR up, the next
     * host's program sends a PTT-on, then its first line state, DTR low: no fall, both stay keyed */
    reset();
    Pmr171Cat_UsbLines(3);
    link_state = CAT_DISCONNECTED;
    cat_usb_service();
    link_state = CAT_CONNECTED;
    cat_usb_service();
    usb_bytes("\xEE", 1);
    ft817_queue(CAT_IF_USB);
    Pmr171Cat_UsbLines(0);
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 17. note 3: a packet lands while the main loop empties the ring at the unplug; its bytes
     * and the count stay together, so a later fall still ends a key-up made before it */
    reset();
    link_state = CAT_DISCONNECTED;
    race_armed = 1;
    cat_usb_service();
    CHECK(!race_armed && !race_pend);       /* the packet landed */
    link_state = CAT_CONNECTED;
    cat_usb_service();
    CHECK(rx_out == rx_in);
    Pmr171Cat_UsbLines(3);
    usb_bytes("\xEE", 1);
    cat_usb_service();
    CHECK(cat_ptt_active);
    Pmr171Cat_UsbLines(2);
    cat_usb_service();
    CHECK(!cat_ptt_active && tx_off == 1);

    /* 18. note 4: the counts run past 2^31 with no fall yet: key-ups stay (both paths) */
    reset();
    rx_in = rx_out = 0x7FFFFFFEu;
    ft817_put_n = 0x7FFFFFFEu;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01\x02\xEE", 3);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    CHECK(rx_in == 0x80000001u && ft817_put_n == 0x80000003u);
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);
    Pmr171Cat_UsbLines(2);                  /* and a fall past 2^31 still ends them */
    cat_usb_service();
    ft817_service();
    CHECK(!cat_keyed() && tx_off == 2);
    /* 18b. the same across 2^32 */
    reset();
    rx_in = rx_out = 0xFFFFFFFEu;
    ft817_put_n = 0xFFFFFFFEu;
    Pmr171Cat_UsbLines(3);
    usb_bytes("\x01\x02\xEE", 3);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);
    Pmr171Cat_UsbLines(2);
    cat_usb_service();
    ft817_service();
    CHECK(!cat_keyed() && tx_off == 2);
    /* 18c. a fall, then more than 2^31 bytes (jumped here) before a key-up: the old fall ends nothing */
    reset();
    Pmr171Cat_UsbLines(3);
    Pmr171Cat_UsbLines(2);
    cat_usb_service();
    ft817_service();
    rx_in = rx_out = rx_out + 0x80000005u;
    ft817_put_n += 0x80000005u;
    usb_bytes("\xEE", 1);
    cat_usb_service();
    ft817_key(CAT_IF_USB);
    CHECK(cat_ptt_active && Ft817Cat_CatPttActive() && tx_off == 0);

    /* 19. note 5: a USB PTT-on queued, DTR falls, then a cut USB command the drop takes back
     * (Pmr171Cat_UsbLost): the key-up's count stays before the fall, so the pass ends it */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_queue(CAT_IF_USB);
    Pmr171Cat_UsbLines(0);
    (void)ft817_put(CAT_IF_USB, 0x01, 0);
    (void)ft817_put(CAT_IF_USB, 0x02, 0);
    Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
    CHECK(CatDriver_InterfaceBufferHasData() == 5);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1);
    /* 19b. the bytes before a drop keep their counts for a later fall too */
    reset();
    Pmr171Cat_UsbLines(3);
    ft817_queue(CAT_IF_USB);
    (void)ft817_put(CAT_IF_USB, 0x01, 0);
    Ft817Cat_DropPort((uint8_t)CAT_IF_USB);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive());
    Pmr171Cat_UsbLines(0);
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1);
    Pmr171Cat_UsbLines(1);                  /* a new program keys after the fall: it stays */
    ft817_queue(CAT_IF_USB);
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 1);

    /* 20. cat-tx-idle (#328, the owner's yes to Q104, Q109, Q110): a USB FT-817 CAT key-up with no
     * CAT byte after its first 10 s stays keyed, the TX timer its end (fldigi sends nothing while
     * keyed); a byte 10 s or more into the key-up starts the 120 s, and 120 s quiet after it
     * unkeys once, 69 */
    reset();
    ft817_poll(CAT_IF_USB);                 /* a poll before the key-up starts nothing */
    ft817_service();
    now_ms = 1000;
    ft817_key(CAT_IF_USB);
    now_ms = 600000;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    ft817_poll(CAT_IF_USB);                 /* a poll during the key-up */
    ft817_service();
    now_ms = 719999;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    now_ms = 720000;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1 && idle_noted == TXR_CAT_IDLE);
    now_ms = 780000;
    ft817_service();
    CHECK(tx_off == 1 && idle_notes == 1);   /* once */
    ft817_key(CAT_IF_USB);                  /* the program keys again: no byte since, no 120 s */
    now_ms = 900000;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1);
    ft817_poll(CAT_IF_USB);                 /* a poll during the new key-up: its own 120 s */
    ft817_service();
    now_ms = 1020000;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 2 && idle_notes == 2);
    /* 20-2. #328 with #353: the idle rule's end is a CAT TX-off, on both paths, so it locks VOX: the PC's sound may
     * play on after its program went silent, and would key the radio again */
    for (int ours = 0; ours < 2; ours++) {
        reset();
        if (ours)
            cat_key(CAT_IF_USB);
        else
            ft817_key(CAT_IF_USB);
        ft817_service();
        now_ms = 20000;
        ft817_poll(CAT_IF_USB);
        ft817_service();
        tx_off = tx_off_cmd = 0;
        now_ms = 140000;
        ft817_service();
        CHECK(!cat_keyed() && idle_notes == 1 && tx_off == 1 && tx_off_cmd == 1);
    }
    /* 20a. txr8-lows L3: a CAT key-up whose carrier a path switching to RX itself ends (a CAT PTT
     * that stops the front panel's carrier, or the tuner's Tune(false)), with no request standing,
     * takes CAT's flags with it, so the quiet rule neither ends another source's later key-up nor
     * notes 69. (The link's TX off can't end a CAT key-up: HandlePttOnOff holds TX while a CAT flag
     * is on.) */
    reset();
    ft817_key(CAT_IF_USB);
    idle_in_tx = false;                     /* the glue's last look: RX */
    ts.txrx_mode = 1;                       /* in TX */
    ft817_service();
    now_ms = 20000;
    ft817_poll(CAT_IF_USB);                 /* a poll after the first 10 s: the rule armed */
    ft817_service();
    ts.txrx_mode = TRX_MODE_RX;             /* the carrier ends: RX, no request, no CAT byte */
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && !cat_ptt_active);
    ts.txrx_mode = 1;                       /* another source keys; the program stays quiet */
    now_ms = 200000;
    ft817_service();
    CHECK(tx_off == 0 && idle_notes == 0);
    ts.txrx_mode = TRX_MODE_RX;
    ft817_service();
    CHECK(tx_off == 0 && idle_notes == 0);
    /* 20a-2. txr8-lows L3: the drop never unkeys a CAT key-up still running: in TX the flags stay
     * through the glue's looks, and a TX-to-RX gap with a request standing (a tune's gap, a CAT
     * re-key) keeps them; only then does the quiet rule end it, at its own 120 s */
    reset();
    ft817_key(CAT_IF_USB);
    idle_in_tx = false;
    ts.txrx_mode = 1;
    ft817_service();
    now_ms = 20000;
    ft817_poll(CAT_IF_USB);                 /* a poll after the first 10 s: the rule armed */
    ft817_service();
    for (now_ms = 30000; now_ms <= 130000; now_ms += 10000)
        ft817_service();
    now_ms = 130000;                        /* the loop left it at 140000 */
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    ts.ptt_req = true;                      /* a request stands across the gap */
    ts.txrx_mode = TRX_MODE_RX;
    ft817_service();
    ts.txrx_mode = 1;
    ft817_service();
    ts.ptt_req = false;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    now_ms = 139999;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    now_ms = 140000;                        /* 120 s quiet after the poll: the rule's own end */
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1);
    ts.txrx_mode = TRX_MODE_RX;
    idle_in_tx = false;
    /* 20b. any CAT byte after the first 10 s restarts the 120 s: an FT-817 poll, a lone byte, a
     * byte for our CAT */
    reset();
    ft817_key(CAT_IF_USB);
    now_ms = 20000;
    {
        static const uint8_t poll[5] = { 0, 0, 0, 0, 0x03 };   /* read the frequency */
        for (int k = 0; k < 5; k++)
            (void)ft817_put(CAT_IF_USB, poll[k], now_ms);
    }
    ft817_service();
    now_ms = 100000;
    (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
    ft817_service();
    now_ms = 200000;
    usb_bytes("\xA5", 1);
    cat_usb_service();
    ft817_service();
    now_ms = 319999;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    now_ms = 320000;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1);
    /* 20c. bytes on another link don't hold a USB key-up */
    reset();
    ft817_key(CAT_IF_USB);
    now_ms = 15000;
    (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
    ft817_service();
    now_ms = 100000;
    (void)ft817_put(CAT_IF_RS232, 0x00, now_ms);
    ft817_service();
    now_ms = 134999;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);
    now_ms = 135000;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1);
    /* 20d. other key-ups untouched, a USB byte during them or not: the FT-817 command set and our
     * CAT on RS-232 or Bluetooth, the virtual RTS PTT's; the app's and the radio's PTT are no CAT
     * path the rule reads */
    static const enum cat_iface other[2] = { CAT_IF_RS232, CAT_IF_BT };
    for (int k = 0; k < 2; k++) {
        reset();
        ft817_key(other[k]);
        now_ms = 11000;
        (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
        ft817_service();
        now_ms = 600000;
        ft817_service();
        CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
        reset();
        cat_key(other[k]);
        ft817_service();
        now_ms = 11000;
        usb_bytes("\xA5", 1);
        cat_usb_service();
        ft817_service();
        now_ms = 600000;
        cat_usb_service();
        ft817_service();
        CHECK(cat_ptt_active && tx_off == 0 && idle_notes == 0);
    }
    reset();
    rts_keyed = true;
    ft817_key(CAT_IF_USB);
    now_ms = 11000;
    (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
    ft817_service();
    now_ms = 600000;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    reset();
    now_ms = 600000;                        /* nothing keyed: nothing to end */
    ft817_service();
    CHECK(tx_off == 0 && idle_notes == 0);
    /* 20e. the TX timer still acts: a polling program's key-up ends by the backstop
     * (CatDriver_DropPtt), and the quiet time after it unkeys nothing more */
    reset();
    ft817_key(CAT_IF_USB);
    for (now_ms = 10000; now_ms <= 50000; now_ms += 10000) {
        (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
        ft817_service();
    }
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0);
    cat_ptt_active = false;                 /* CatDriver_DropPtt */
    Ft817Cat_DropPtt();
    now_ms = 300000;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    /* 20e2 (fix-328-4, review-328-3 M2). The TX timer trips during a USB FT-817 key-up whose program
     * polled to 50 s, then hung with the port open: the trip's own unkey drops the CAT flag. The mic
     * keys at 165 s (nothing the CAT glue sees): no CAT end (TX off) and no 69 by 300 s. */
    reset();
    now_ms = 0;
    ft817_key(CAT_IF_USB);
    for (now_ms = 10000; now_ms <= 50000; now_ms += 10000) {
        (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
        ft817_service();
    }
    now_ms = 60000;
    Pmr171TxProtect_Unkey();
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && to_rx > 0);
    {
        const int off0 = tx_off;
        for (now_ms = 165000; now_ms <= 300000; now_ms += 5000)
            ft817_service();
        CHECK(tx_off == off0 && idle_notes == 0);
    }
    /* 20e3. the same for our CAT's key-up (A5 A5 frames), armed by a byte at 20 s */
    reset();
    now_ms = 0;
    usb_bytes("\xA5\xA5", 2);
    cat_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    now_ms = 20000;
    usb_bytes("\xA5", 1);
    cat_usb_service();
    ft817_service();
    now_ms = 60000;
    Pmr171TxProtect_Unkey();
    cat_usb_service();
    ft817_service();
    CHECK(!cat_ptt_active);
    {
        const int off0 = tx_off;
        for (now_ms = 165000; now_ms <= 300000; now_ms += 5000) {
            cat_usb_service();
            ft817_service();
        }
        CHECK(tx_off == off0 && idle_notes == 0);
    }
    /* 20e4 (review-328-3 L1). A re-key on the same link while keyed gets its own 10 s: Hamlib's
     * status read right after it doesn't start the 120 s */
    reset();
    now_ms = 0;
    ft817_key(CAT_IF_USB);
    now_ms = 11000;
    ft817_cmd(CAT_IF_USB, 0xF7);            /* a status read: armed */
    now_ms = 20000;
    ft817_key(CAT_IF_USB);                  /* the program keys again */
    now_ms = 20001;
    ft817_cmd(CAT_IF_USB, 0xF7);            /* Hamlib's status read right after it */
    now_ms = 200000;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    now_ms = 200001;                        /* a read past its 10 s starts the 120 s */
    ft817_cmd(CAT_IF_USB, 0xF7);
    now_ms = 200001 + PMR171_CAT_IDLE_MS;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1);
    /* 20f. our CAT's key-up on USB (A5 A5 frames, Hamlib's PMR-171 model): the same rule (#328) */
    reset();
    usb_bytes("\xA5\xA5", 2);               /* the key-up frame's bytes, counted before it keys */
    cat_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    now_ms = 600000;                        /* no byte since: the TX timer is its end */
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && tx_off == 0 && idle_notes == 0);
    usb_bytes("\xA5", 1);                   /* a byte after the first 10 s starts the 120 s */
    cat_usb_service();
    ft817_service();
    now_ms = 620000;
    (void)ft817_put(CAT_IF_USB, 0x00, now_ms);       /* any CAT byte on USB restarts it */
    ft817_service();
    now_ms = 739999;
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && tx_off == 0 && idle_notes == 0);
    now_ms = 740000;
    ft817_service();
    CHECK(!cat_ptt_active && tx_off == 1 && idle_notes == 1 && idle_noted == TXR_CAT_IDLE);
    now_ms = 800000;
    ft817_service();
    CHECK(tx_off == 1 && idle_notes == 1);   /* once */
    /* 20g. fix-328-3 (Q109): CAT bytes in the first 10 s of a USB FT-817 key-up never arm it.
     * Hamlib's FT-817 driver reads the TX status (F7) right after each key-up it sends
     * (ft817.c:1679), then fldigi and QSSTV send nothing while keyed: the TX timer ends it */
    reset();
    now_ms = 1000;
    ft817_key(CAT_IF_USB);
    {
        static const uint8_t txstat[5] = { 0, 0, 0, 0, 0xF7 };
        static const uint32_t at[3] = { 1050, 6000, 10999 };    /* the last 9.999 s in */
        for (int j = 0; j < 3; j++) {
            now_ms = at[j];
            for (int b = 0; b < 5; b++)
                (void)ft817_put(CAT_IF_USB, txstat[b], now_ms);
            ft817_service();
        }
    }
    now_ms = 600000;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    /* a byte 10 s in arms it: 120 s quiet after that unkeys once, 69 */
    reset();
    now_ms = 1000;
    ft817_key(CAT_IF_USB);
    now_ms = 1050;
    (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
    ft817_service();
    now_ms = 11000;
    ft817_poll(CAT_IF_USB);
    ft817_service();
    now_ms = 130999;
    ft817_service();
    CHECK(Ft817Cat_CatPttActive() && tx_off == 0 && idle_notes == 0);
    now_ms = 131000;
    ft817_service();
    CHECK(!Ft817Cat_CatPttActive() && tx_off == 1 && idle_notes == 1 && idle_noted == TXR_CAT_IDLE);
    now_ms = 400000;
    ft817_service();
    CHECK(tx_off == 1 && idle_notes == 1);   /* once */
    /* 20h. the same for our CAT's USB key-up: bytes in its first 10 s never arm it, one after does */
    reset();
    now_ms = 1000;
    usb_bytes("\xA5\xA5", 2);
    cat_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    now_ms = 10999;
    usb_bytes("\xA5", 1);
    cat_usb_service();
    ft817_service();
    now_ms = 600000;
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && tx_off == 0 && idle_notes == 0);
    reset();
    now_ms = 1000;
    usb_bytes("\xA5\xA5", 2);
    cat_key(CAT_IF_USB);
    cat_usb_service();
    ft817_service();
    now_ms = 11000;
    usb_bytes("\xA5", 1);
    cat_usb_service();
    ft817_service();
    now_ms = 130999;
    cat_usb_service();
    ft817_service();
    CHECK(cat_ptt_active && tx_off == 0 && idle_notes == 0);
    now_ms = 131000;
    ft817_service();
    CHECK(!cat_ptt_active && tx_off == 1 && idle_notes == 1 && idle_noted == TXR_CAT_IDLE);

    /* 8. txr8-l4: an FT-817 EEPROM write is judged by the grant of the link it came on: the USB port's on
     * USB; the serial port has no control grant (the open protocol's ports are USB and Bluetooth), so a
     * write there is refused, whatever USB's grant */
    reset(); ee_calls = 0; usb_grant = 1;
    ee_put(CAT_IF_USB);
    ft817_service();
    CHECK(ee_calls == 1 && ee_granted);
    reset(); ee_calls = 0;
    ee_put(CAT_IF_RS232);
    ft817_service();
    CHECK(ee_calls == 1 && !ee_granted);
    /* a USB byte queued after the serial write doesn't lend it USB's grant, nor a serial byte take it away */
    reset(); ee_calls = 0;
    ee_put(CAT_IF_RS232);
    (void)ft817_put(CAT_IF_USB, 0x00, now_ms);
    ft817_service();
    CHECK(ee_calls == 1 && !ee_granted);
    reset(); ee_calls = 0;
    ee_put(CAT_IF_USB);
    (void)ft817_put(CAT_IF_RS232, 0x00, now_ms);
    ft817_service();
    CHECK(ee_calls == 1 && ee_granted);
    /* review of #347, point 3: any byte of the five from the serial port, at any place in the ring, and it isn't USB's */
    for (int start = 0; start < CAT_BUFFER_SIZE; start++)
        for (unsigned from = 0; from < 32; from++) {
            static const uint8_t w[5] = { 0x80, 0x10, 0x01, 0x00, 0xBC };
            reset(); ee_calls = 0; usb_grant = 1;
            cat_head = cat_tail = start;
            for (int k = 0; k < 5; k++)
                CHECK(ft817_put((from >> k) & 1u ? CAT_IF_RS232 : CAT_IF_USB, w[k], now_ms) != 0);
            ft817_service();
            CHECK(ee_calls == 1 && ee_granted == (from == 0));
            for (int k = 0; k < 5; k++)     /* the next one, all USB's, right behind it: taken */
                CHECK(ft817_put(CAT_IF_USB, w[k], now_ms) != 0);
            ft817_service();
            CHECK(ee_calls == 2 && ee_granted);
        }
    /* USB without its grant: refused there too */
    reset(); ee_calls = 0; usb_grant = 0;
    ee_put(CAT_IF_USB);
    ft817_service();
    CHECK(ee_calls == 1 && !ee_granted);
    usb_grant = 1;
    /* 8a. txr8-fix-lows L4-a: a byte refused when the ring is full leaves the link tag of the last
     * byte the driver took alone: the driver has taken a USB write (before its switch), the ring
     * fills, a serial byte is refused; the write is still USB's. And the other way round. */
    {
        uint8_t b;
        int took = 0, full = 0;
        reset(); ee_calls = 0; usb_grant = 1;
        ee_put(CAT_IF_USB);
        for (int k = 0; k < 5; k++)
            took += cat_buffer_remove(&b) ? 1 : 0;      /* the driver took the command */
        for (int k = 0; k < CAT_BUFFER_SIZE - 1; k++)
            full += ft817_put(CAT_IF_USB, 0x00, now_ms);        /* a long burst fills the ring */
        CHECK(took == 5 && full == CAT_BUFFER_SIZE - 1);
        CHECK(ft817_put(CAT_IF_RS232, 0x00, now_ms) == 0);      /* refused: no room */
        CHECK(ft817_port == CAT_IF_USB);                /* and the replies stay on USB (review-txr8-fixes) */
        CHECK(Ft817Cat_CmdPort() == CAT_IF_USB);
        (void)Pmr171Cat_EeWrite(0x10, 1, 0);            /* the driver's switch */
        CHECK(ee_calls == 1 && ee_granted);
        took = full = 0;
        reset(); ee_calls = 0;
        ee_put(CAT_IF_RS232);
        for (int k = 0; k < 5; k++)
            took += cat_buffer_remove(&b) ? 1 : 0;
        for (int k = 0; k < CAT_BUFFER_SIZE - 1; k++)
            full += ft817_put(CAT_IF_RS232, 0x00, now_ms) || ft817_put(CAT_IF_USB, 0x00, now_ms);   /* usb-rx-flow: the last 64 bytes are USB's */
        CHECK(took == 5 && full == CAT_BUFFER_SIZE - 1);
        const uint8_t last = ft817_port;
        CHECK(ft817_put(CAT_IF_USB, 0x00, now_ms) == 0 && ft817_port == last);
        ft817_port = CAT_IF_RS232;
        CHECK(ft817_put(CAT_IF_USB, 0x00, now_ms) == 0 && ft817_port == CAT_IF_RS232);
        CHECK(Ft817Cat_CmdPort() == CAT_IF_RS232);
        (void)Pmr171Cat_EeWrite(0x10, 1, 0);
        CHECK(ee_calls == 1 && !ee_granted);
        reset();
    }
    /* 8b. ft817-supply: a refused calibration is said on the screen once until power-off, and refused each time; one
     * before the screen is up is said by the next. Nothing is said for a write taken, a slot with no row or no grant */
    {
        uint8_t b;
        reset(); usb_grant = 1; ee_notes = 0; ui_msg = NULL; ui_ready = 0;
        ee_put(CAT_IF_USB);
        for (int k = 0; k < 5; k++)
            CHECK(cat_buffer_remove(&b));
        CHECK(Ft817Cat_CmdPort() == CAT_IF_USB);
        CHECK(Pmr171Cat_EeWrite(177, 5, 0) == 0 && Pmr171Cat_EeWrite(97, 1, 0) != 0 && ee_notes == 0);
        usb_grant = 0;
        CHECK(Pmr171Cat_EeWrite(178, 1, 0) != 0 && ee_notes == 0);
        usb_grant = 1;
        CHECK(Pmr171Cat_EeWrite(178, 1, 0) != 0 && ee_notes == 1 && ui_msg == NULL);
        ui_ready = 1;
        CHECK(Pmr171Cat_EeWrite(178, 1, 0) != 0 && ee_notes == 2 && ui_msg != NULL);
        for (int k = 0; k < 5; k++)
            CHECK(Pmr171Cat_EeWrite(178, 1, 0) != 0 && ee_notes == 2);
        reset();
    }

    (void)rx_buf;
    printf("catptt glue: %s (%d failed)\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
