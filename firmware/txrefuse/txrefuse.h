/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: why a key-up was refused, one table for every path
 * (tx-indicator).  Each refusal of a TX request (the TX policy, the TX
 * protection, broadcast FM open, Hop, Crypt, the TX switch itself) names one
 * reason here; the reason has a short text for the screen and a code for
 * PTT_STATE's third byte (docs/protocol.md, "the TX check's own reason").
 * Portable C11, no hardware: built into the firmware and the host tests.
 */
#ifndef TXREFUSE_H
#define TXREFUSE_H
#include <stdint.h>
#include "txpolicy.h"
#include "txprotect.h"

/* fix-328: from 63 on, each reason names its PTT_STATE code itself, TXR_AT(code), so the
 * branches that add reasons here give the same codes in any merge order.  A code held by a
 * branch not merged yet is a gap: no text, txr_wire 0.  A new reason takes the next free
 * code, and docs/protocol.md and the web app (web/oproto.js TX_CHECKS_MORE) name it:
 * test_txrefuse checks the codes are unique and match the docs, web/test/oproto.test.js
 * that the web list matches the docs. */
#define TXR_AT(code) (TXR_FM_OPEN + (code) - 48)
typedef enum {
    TXR_NONE = 0,
    /* the TX policy (txp_result_t), the same numbers */
    TXR_HW_BOUND, TXR_TX_LOCK, TXR_NO_REGION, TXR_REGION_BAND, TXR_BAD_MODE, TXR_BAD_REGION,
    TXR_WIDE, TXR_BAD_RANGE, TXR_FILTER_UNKNOWN, TXR_FILTER_UNTIED, TXR_FILTER_MISMATCH,
    TXR_LPF_MISMATCH, TXR_DMR_PATH, TXR_RX_ONLY, TXR_BOARD_UNKNOWN, TXR_NO_CALIB,
    TXR_STORE,          /* store-v2-fix-3: TX lock not known, no settings loaded: 17 on the wire */
    /* the TX protection (txpr_reason_t), in its order */
    TXR_VSWR_HIGH, TXR_TOT, TXR_HIGH_TEMP, TXR_LOW_VOLTAGE, TXR_HIGH_VOLTAGE, TXR_NO_MODEL,
    TXR_NO_BAND, TXR_NO_TEMP, TXR_NO_VOLTAGE, TXR_BAD_SETTING, TXR_NO_CLOCK, TXR_NO_SWR,
    TXR_TX_NOT_KNOWN,   /* a TX switching value this band needs is not known (txswitch) */
    TXR_TX_PATH_UNKNOWN, /* no TX path known at this frequency (txswitch) */
    TXR_WATT_HIGH,      /* forward power over the band's watt limit (power-limit): 47 on the wire */
    /* the rest */
    TXR_FM_OPEN,        /* broadcast FM is open */
    TXR_FREQ,           /* the oscillator can't tune the TX frequency */
    TXR_TX_DISABLED,    /* UHSDR's TX disable, by something other than TX lock */
    TXR_BUSY,           /* asked from an interrupt: the switch can't run there */
    TXR_HOP,            /* Hop on: no TX hops yet */
    TXR_CRYPT,          /* Crypt on: this mode isn't sealed */
    TXR_SWITCH_FAILED,  /* a TX switching step (an expander write) failed at key-up: 54 on the wire */
    TXR_UNKEY_FAILED,   /* a BK4819 write at an unkey never went out: no key-up until a restart, 55 */
    TXR_TX_IF_UNKNOWN,  /* txif-import: a key-up that uses the IF with the unit's TX IF not loaded or out of range, 56 */
    TXR_VU_UNKNOWN,     /* tx-vu: VHF/UHF's drive values not confirmed (txsw_vu_unknown), 57 */
    TXR_FM_HI_UNKNOWN,  /* tx-vu: FM from the direct-FM edge (txsw_fm_hi_hz), a BK4819 direct value not known (txc_fm_hi_unknown), 58 */
    TXR_PWR_CAL_UNKNOWN,/* tx-vu-2: the band's coupling factor not from the unit's chip, or above 60 MHz (eepromcal_cpl_held), 59 */
    TXR_PRACTICE,       /* dead-settings: CW practice on (the stock's TRAINING): no TX at all, 60 */
    TXR_PATH_MISMATCH,  /* bandpath-fix: the band path is not the TX frequency's (bandfollow): nothing keys, 61 */
    TXR_TUNER_WAIT,     /* fix-104-1: a tuner relay still moving or settling, or the TX frequency's match not yet in, past the key-up's wait: 62 */
    TXR_TUNER_RELAYS = TXR_AT(63), /* relay-gate: the tuner relays' state not known (tun_rly_unknown): no HF key-up, 63 */
    TXR_CHAN_TX_OFF = TXR_AT(64), /* chan-txoff: the channel in use has its TX row off (the channel programmer): 64 */
    TXR_TUNER_PINS,     /* relay-follow-2: as 63, and the relay rows keep reading back wrong (expander_relay_mismatch), 65 */
    TXR_PA_DUTY,        /* pa-derate: the duty budget spent (TXPR_PA_DUTY): the next key-up refused, 66 */
    TXR_FM_PATH_MOVE = TXR_AT(67), /* fix-318-3: keyed, a move across the direct-FM edge (txsw_fm_hi_hz): FM takes the other path there, so TX stops, 67 */
    TXR_FM_IQ_UNKNOWN = TXR_AT(68), /* fix-318-4: FM below the direct-FM edge (the IF path) with the board's I/Q row not known (txc_fm_iq_unknown), 68 */
    TXR_CAT_IDLE = TXR_AT(69), /* cat-tx-idle: a USB CAT key-up (FT-817 or ours) unkeyed 120 s after the PC's last CAT byte, once one came 10 s or more into it: 69 */
    TXR_VU_MODE = TXR_AT(70), /* fix-333-2: VHF/UHF in a mode its band isn't open in (txsw_vu_mode_refused): 70 cm but FM, and 2 m's others until they are opened: 70, as TXP_REFUSED_VU_MODE */
    TXR_SWEEP_SPLIT = TXR_AT(71), /* sweep-split: split on at the SWR sweep's start or during it (the sweep tunes the
                                   * RX dial, a split key-up sends on the TX VFO): the sweep refuses or ends, 71 */
    TXR_RESCUE_START = TXR_AT(72), /* boot-rescue: the rescue started the radio by itself, no TX until that start has finished: 72 */
    TXR_PTT_LATE = TXR_AT(73), /* fix-376: a CAT PTT on that waited over 1 s, or whose port closed meanwhile: 73 */
    TXR_FDV_SHUT = TXR_AT(75), /* 75: reserved, sent by no image since freedv-out; was FreeDV 700D shut */
    TXR_SPUR = TXR_AT(76), /* spur-guard: 10 m or 6 m, with the "10 m and 6 m TX" row off, and 2 m whatever the row says (txr_spur, txr_spur_shut): 76 */
    TXR_NO_POWER = TXR_AT(77), /* tx-guards: a steady carrier unkeyed, no power read at the output (TXPR_NO_POWER): 77 */
    TXR_IMAGE_CUT = TXR_AT(78), /* join-6: the firmware's last word isn't there (PMR171_HELD_IMAGE): its write stopped part-way, 78 */
    TXR_VU_LOW = TXR_AT(79), /* vu-join: V/UHF unkeyed, no drive level gives the least watts at which SWR 2 shows (TXPR_VU_LOW): 79 */
    TXR_VU_MIC = TXR_AT(80), /* vu-2m-numbers: 70 cm, FM from another sound than the microphone (TXC_NK_VU_MIC): 80 */
    TXR_VU_NARROW = TXR_AT(81), /* vu-2m-numbers: 70 cm, FM with the 5 kHz deviation (TXC_NK_VU_NARROW): 81 */
    TXR_VU_WATT = TXR_AT(83), /* vu-watts-3: 2 m or 70 cm, the user's Watt protection under the least that goes out there (txr_vu_watt): 83 */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
    TXR_VUB_LEVEL = TXR_AT(84), /* vu-bench-11, the bench-only image: a 0x36 level over the unit's own, where that isn't open (vub_level): 84 */
#endif
    TXR_COUNT
} txr_reason_t;

#define TXR_WIRE_PROTECT 32u   /* PTT_STATE code of a protection reason: 32 + txpr_reason_t */
#define TXR_WIRE_OTHER   48u   /* the rest: 48 + (reason - TXR_FM_OPEN) */

txr_reason_t txr_from_txp(txp_result_t r);      /* TXR_NONE for TXP_OK or a value out of range */
txr_reason_t txr_from_txpr(txpr_reason_t r);    /* TXR_NONE for TXPR_OK or a value out of range */
const char  *txr_text(txr_reason_t r);          /* the screen's text; "" for TXR_NONE or out of range */
uint8_t      txr_wire(txr_reason_t r);          /* PTT_STATE's third byte; 0 for TXR_NONE or out of range */
/* 1: the refusal's own glue shows the text; 0: another part already shows one (the TX
 * protection's message, Hop's and Crypt's words in the strip), so the link gets the
 * reason and the screen isn't told twice. */
int          txr_screen(txr_reason_t r);
#define TXR_TEXT_MAX 32u       /* the longest text, so it fits the message line */
/* vu-watts-3: the two figures TXR_VU_WATT's text says, set as it is refused (main loop): the limit, and the watts needed there, said as the lowest limit that is enough */
void         txr_vu_watt(uint8_t limit_w, float need_w);
/* spur-guard: 1 where TX sends stray signals far from the carrier (docs/known-issues.md, item 4): tx_hz, the frequency
 * that would go out, from 28.0 to 29.7 MHz or from 50.0 to 54.0 MHz, the ends included, in every mode: 6 m's narrow
 * FM takes the path without the IF, but nobody has measured it. The glue asks only with the "10 m and 6 m TX" row off. */
#define TXR_SPUR_10M_LO_HZ 28000000u
#define TXR_SPUR_10M_HI_HZ 29700000u
#define TXR_SPUR_6M_LO_HZ  50000000u
#define TXR_SPUR_6M_HI_HZ  54000000u
/* vu-2m-drive: and 2 m by the IF path, 144 to 148 MHz.  On the bench (26 Dec 2026, FM by the IF path) the oscillator's line and
 * the dial less twice the TX IF were 13 to 20 dB over what is wanted, and the second harmonic just over.  The row is not for 2 m:
 * nothing in the radio opens it (txr_spur_shut), until the bench shows the lines down; then PMR171_VU_OPEN opens it (vu_open.h) and the band is out of txr_spur */
#define TXR_SPUR_2M_LO_HZ  144000000u
#define TXR_SPUR_2M_HI_HZ  148000000u
int txr_spur(uint32_t tx_hz);
int txr_spur_shut(uint32_t tx_hz);     /* 1: refused with the row on too */
/* ft8-stall-3: "keyed or tuning", the one test of every "not while sending" refusal or deferral.
 * Once switched every TX source is tx (mic PTT, CAT, the keyer, FT8's send, the beacon); before the
 * switch a key-up is asked by ptt_req or held by CAT's, the link's or Bluetooth's PTT or by VOX. */
typedef struct {
    uint8_t tx;        /* ts.txrx_mode == TRX_MODE_TX */
    uint8_t ptt_req;   /* a key-up asked, not yet switched */
    uint8_t cat_ptt, link_ptt, bt_ptt, vox, keyer;   /* PTT held by CAT, the link, Bluetooth; VOX or the voice keyer holding */
    uint8_t tune;      /* ts.tune */
} txr_keyed_t;
int txr_keyed(const txr_keyed_t *k);
/* a decoder or mode screen start (want: not 0 and not the mode open) while keyed: 1, refused; 0, a stop, goes through */
int txr_mode_busy(int keyed, unsigned want, unsigned now);
/* a key's move to another band while keyed: 1, refused; inside the band it goes on */
int txr_band_busy(int keyed, int same_band);
#endif
