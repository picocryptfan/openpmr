/* PMR-171: typed CW (firmware/cwtext) keyed on UHSDR's straight-key path, the way CAT keys CW:
 * TEXT_SEND target 1 from the open protocol. TX only: nothing here is in the receive-only image. */
#ifndef PMR171_CWTEXT_GLUE_H
#define PMR171_CWTEXT_GLUE_H
#include <stdint.h>              /* no stdbool.h: UHSDR has its own bool */

struct oproto_msg;
/* The operator's PTT or key was pressed (the Bluetooth mic, the PTT and paddle lines, a link's or
 * CAT's PTT): every automatic sender stops, its key up at the next audio block and its TX request
 * dropped. Called before the press does its own work, which is then as before. Both images: the
 * receive-only one has no automatic sender, so there it only counts. */
void     Pmr171Ptt_Press(void);
void     Pmr171Ptt_LinkPress(void);   /* CAT's, the FT-817 driver's and RTS's, a link's: a keyer button's text ends too, and TX is theirs */
uint32_t Pmr171Ptt_Presses(void);   /* a sender that polls (the ARQ later) watches this count */
/* cat-cwtext: the port Pmr171CwText_Send takes for CAT 0x08's text: no link's, and not -1, A-CALL's and the beacon's. Crypt
 * stops it as an app's, nothing is added to it, and it is added to nothing */
#define PMR171_CWT_CAT (-2)
/* EEPROM_PMR171_CW_BEACON_MODE: 0 off (default), 1 QRSS, 2 DFCW; EEPROM_PMR171_CW_BEACON_DOT: the dot,
 * 1-120 s, 3 by default. Whether it runs is not stored: a stored "on" would key up at boot. */
extern uint8_t pmr171_cw_beacon_mode, pmr171_cw_beacon_dot;
#define PMR171_CW_BEACON_DOT_DEFAULT 3u
#define PMR171_DFCW_SHIFT_HZ         5.0f  /* DFCW's dash tone, this far up on the CW tone */
#ifndef PMR171_RX_ONLY
/* The audio interrupt, once a block from CwGen_Process: -1 not sending, 0 key up, 1 key down,
 * 2 key down on DFCW's dash tone. */
int  Pmr171CwText_Tick(void);
/* TEXT_SEND: 0, or the OPE_ code to answer with (the link has let it through: control, or a stop).
 * Targets 2 and 3 in another mode: OPE_TX_REFUSED. */
int  Pmr171CwText_Send(int port, uint8_t target, uint8_t flags, const uint8_t *text, uint16_t len);
/* TEXT_STATE for a target (1 to 3; 2 RTTY and 3 PSK: speed 0, room 0 out of that mode). */
void Pmr171CwText_State(uint8_t target, struct oproto_msg *a);
/* The main loop: the TX request and the stop rules. >= 0: push *a (TEXT_STATE) to that port. */
int  Pmr171CwText_Poll(uint32_t now, struct oproto_msg *a);
/* Key up within one keyer tick, the queue emptied. */
void Pmr171CwText_Cancel(void);
/* cat-cwtext: 1: CAT's text is in the sender, waiting for TX or going out. Its stop, by any program's PTT off: pmr171_pttstop_glue.h */
int  Pmr171CwText_Cat(void);
/* acall: a send's text still going out (any target); and whether TX dropped under a send since the last call */
int  Pmr171CwText_Busy(void);
void Pmr171CwText_LinkGone(int port);   /* TX image: port's session or control ended */
/* RTTY or PSK: a send's text is in UHSDR's own queue; held for its send, or not yet started, it waits in one of its own */
int  Pmr171CwText_InQueue(void);
int  Pmr171CwText_TakeDrop(void);
/* The QRSS or DFCW beacon: the station call, over and over, through the same sender with no owning
 * port. Start: NULL, or why it can't (shown on the menu row). It stops on the operator's PTT, a mode
 * change, TX dropping under it (any protection) and the TX policy, checked before each pass. */
const char *Pmr171CwBeacon_Start(void);
void Pmr171CwBeacon_Stop(void);
int  Pmr171CwBeacon_Running(void);
#else
/* The receive-only image has no sender: the beacon row reads off and refuses on. */
static inline int  Pmr171CwText_Cat(void) { return 0; }
static inline const char *Pmr171CwBeacon_Start(void) { return "Receive-only image"; }
static inline void Pmr171CwBeacon_Stop(void) { }
static inline int  Pmr171CwBeacon_Running(void) { return 0; }
#endif
#endif
