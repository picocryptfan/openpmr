/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware — CAT command dispatch.
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Radio-side dispatch of parsed CAT frames, rebuilt from the stock's handler in
 * the radio's own image (SWD backup, linked at 0x08020000): the remap by data
 * byte 0x080945e0, the 0x00-0x67 `tbh` table 0x08057b28, its reply epilogue
 * 0x08058b02 and the send-by-port 0x0803b948 (docs/reports/cat-trace.md,
 * docs/reports/cat-fix.md).
 *
 * The radio backend (frequency synth, audio chain, PA, UI) is abstracted behind
 * `struct cat_radio_ops`; this layer is pure protocol.
 */
#ifndef PMR171_CAT_DISPATCH_H
#define PMR171_CAT_DISPATCH_H

#include <stdint.h>
#include <stdbool.h>
#include "cat_proto.h"

/* The interfaces a reply can go out on.  Every reply goes out on the interface
 * of the cat_rx() call that completed its frame.  The stock numbers its ports
 * differently (0x0803b948: 0 USB, 1 USART1 Bluetooth, 2 UART7, 3 TCP,
 * 4 USART3; docs/reports/uart-trace.md); these are ours. */
enum cat_iface { CAT_IF_USB = 0, CAT_IF_BT, CAT_IF_BLE, CAT_IF_RS232, CAT_IF_NET,
                  CAT_IF_COUNT };

/* --- what the protocol layer needs from the radio ------------------------- */
enum cat_broadcast { CAT_BC_OPEN = 0, CAT_BC_UP, CAT_BC_DOWN, CAT_BC_CLOSE };   /* the broadcast FM radio */
#define CAT_CW_TEXT_MAX 101u   /* the longest frame's data (CAT_MAX_LEN) less the speed */
struct cat_radio_ops {
    /* tuning */
    void (*set_freq)(uint32_t vfo_a_hz, uint32_t vfo_b_hz);
    void (*set_mode)(uint8_t vfo_a_mode, uint8_t vfo_b_mode);
    void (*set_ptt)(bool tx);
    void (*select_vfo)(bool vfo_b);
    void (*set_split)(bool on);
    /* stock band index (0 160 m ... 13 70 cm, docs/reports/cat-trace.md),
     * after the per-model table; never called while in TX                  */
    void (*set_band)(uint8_t band_index);
    /* levels: the receive panel ones (0x0D, 0x0E, 0x11-0x17, 0x1E-0x20) as the
     * wire byte, for firmware/rxpanel; the others range-checked by the handler */
    void (*set_level)(uint8_t cmd, int32_t value);
    /* memory channels (see channel_manager) */
    int  (*chan_read)(uint16_t idx, uint8_t out24[24]);
    int  (*chan_write)(uint16_t idx, const uint8_t rec[32]);
    /* status / params: fill the reply payload, return its length */
    uint8_t (*fill_status)(uint8_t out[27]);      /* 0x0B  */
    uint8_t (*fill_params)(uint8_t out[30]);      /* 0x2E: enum cat_param_pos */
    uint8_t (*fill_meter)(uint8_t out[2]);        /* 0x2D  */
    /* spectrum (0x39): copy the current 512-point display spectrum, one byte a
     * point, low frequency first, without waiting for a new one; false: none
     * yet, no reply.  NULL: no reply.                                       */
    bool (*spectrum_read)(uint8_t out[512]);
    /* 0x44: channel idx's 26-byte summary (chan_summary_wire); 0 on success */
    int  (*chan_summary)(uint16_t idx, uint8_t out26[26]);
    /* power */
    void (*sleep)(int on);       /* 0x0C: d0 0 sleeps, anything else wakes; after the echo */
    /* true while transmitting; NULL: the dispatcher's own CAT key state     */
    bool (*in_tx)(void);
    /* the 32-bit value 0x66 reports. The stock appears to send the STM32 unique
     * ID word 0 (0x1FF1E800, the chip serial; read in the code, stock 0x0806d88c,
     * docs/reports/cat-0x66-uid.md). Ours deliberately sends a tick, never the
     * raw ID: it identifies one radio and would end up in logs.               */
    uint32_t (*tick)(void);
    /* a millisecond clock for the parsers' idle drop (CAT_IDLE_MS); NULL: none */
    uint32_t (*now_ms)(void);
    /* 0x55-0x59, 0x60-0x64: the stock's calibration value `id` (cat_cal_id) for
     * the current band. Get, and set in RAM only, clamped to the radio's own
     * range: never a flash or EEPROM write. NULL cal_get: no reply.          */
    int32_t (*cal_get)(uint8_t id);
    void    (*cal_set)(uint8_t id, int32_t v);
    void    (*vfo_copy)(void);   /* 0x1B d0 2: A=B (stock 0x080512d4); never in TX */
    int     (*vfo_ab_busy)(uint8_t d0);   /* recall-keyed-17: 1: 0x1B d0 refused now, no reply; NULL: never */
    /* 0x52: the RTC set to 20yy-mm-dd hh:mm:ss, t = yy, mm, dd, hh, mm, ss as the stock clamps them */
    void    (*set_clock)(const uint8_t t[6]);
    int     (*region)(int set);           /* 0x54: sets the region setting (-1 reads it), returns it; NULL: kept here only */
    /* 0x49: hopping on (1) or off (0) (stock: FHSS on or off, 0x080560f8); never turned on in TX */
    void    (*hop_set)(uint8_t on);
    /* 0x25: the display to both (0), the spectrum only (1) or the waterfall only (2), the stock's Spectrum Type */
    void    (*spec_type)(uint8_t type);
    /* bt-cat-ask: 1: the owner allowed this Bluetooth connection on the radio; 0: not (yet), and the radio
     * asks unless it asks already or was just refused. NULL: never allowed. Only for what changes something. */
    int     (*bt_allowed)(void);
    int     (*tune_busy)(void);           /* 1: a tune runs, so any TUNE press only stops it; NULL: none runs */
    /* cat-cwtext: 0x08's text after its speed byte, 1 to CAT_CW_TEXT_MAX bytes: sent whole or not at all; NULL: none sent */
    void    (*cw_text)(const uint8_t *text, uint8_t n);
    void    (*broadcast)(uint8_t what);   /* 0x02-0x04, enum cat_broadcast: a seek's reply is the glue's, once it has ended */
    void    (*chan_mode)(uint8_t chan);   /* 0x42: 0 VFO mode, 1 channel mode (stock: the AF key's long press); never in TX */
};

/* 0x2E's 30 data bytes, in the stock's order (docs/reports/bw-cat-trace.md § 4:
 * high for the order, medium for the bytes marked untraced). Each is the byte the
 * matching level command takes, so a set reads back as sent, except where noted.
 * cat_params_encode (cat_status.h) writes the same positions. */
enum cat_param_pos {
    CAT_P_SVOL = 0,   /*  0 speaker volume (0x0D)                          */
    CAT_P_HVOL,       /*  1 HVOL - 50 (0x0E)                               */
    CAT_P_MIC,        /*  2 mic gain (0x0F)                                */
    CAT_P_CMP,        /*  3 compression + 1 (0x10)                         */
    CAT_P_BASS,       /*  4 bass + 20 (0x11)                               */
    CAT_P_TREBLE,     /*  5 treble + 20 (0x12)                             */
    CAT_P_RFG,        /*  6 RF gain (0x13)                                 */
    CAT_P_IFG,        /*  7 AGC threshold + 20 (0x14)                      */
    CAT_P_SQL,        /*  8 squelch (0x15)                                 */
    CAT_P_AGC,        /*  9 AGC mode + 1, OFF reports 0 (0x16)             */
    CAT_P_AB,         /* 10 A/B (0x17)                                     */
    CAT_P_NR,         /* 11 NR strength (0x1E)                             */
    CAT_P_NB,         /* 12 NB (0x1F)                                      */
    CAT_P_PEAK,       /* 13 peak Hz / 50, / 100 with the 10 kHz flag (0x20)*/
    CAT_P_14,         /* 14 spectrum span (0x22): 5 - span (inferred), 0-5  */
    CAT_P_REF,        /* 15 21 - reference level (0x23)                    */
    CAT_P_SPEC_SPEED, /* 16 31 - spectrum speed (0x24)                     */
    CAT_P_17,         /* 17 TX subaudible-tone index 0-56 (0x26 d0)        */
    CAT_P_18,         /* 18 RX subaudible-tone index 0-56 (0x26 d1)        */
    CAT_P_19,         /* 19 FM tone burst 0-2 (0x26 d2, stock +0x230, L-Voice) */
    CAT_P_20,         /* 20 untraced u16, GET-only (no set opcode)          */
    CAT_P_KEY_MODE,   /* 21 AUTO-L 1, AUTO-R 2, KEY 0 (0x2F sets 0, 1, 2)  */
    CAT_P_DELAY,      /* 22 TX-to-RX delay (0x32)                          */
    CAT_P_TRAINING,   /* 23 practice (0x34)                                */
    CAT_P_STF,        /* 24 sidetone Hz / 10 (0x31)                        */
    CAT_P_STG,        /* 25 sidetone gain (0x30)                           */
    CAT_P_SPEED,      /* 26 keyer speed (0x35)                             */
    CAT_P_DECODE,     /* 27 decoder on (0x36)                              */
    CAT_P_THRESH,     /* 28 decoder threshold / 1000 (0x37)                */
    CAT_P_33,         /* 29 0x33's value - 1                               */
    CAT_P_COUNT       /* 30                                                */
};

/* 0x28's power value for the stock's power range (bw-cat-trace § 3): range 1
 * d0 / 10 in 0-10, range 0 d0 / 5 in 0-20. */
uint8_t cat_power_scale(uint8_t range, uint8_t d0);
/* That value as a percent of full power (0-100). */
uint8_t cat_power_percent(uint8_t range, uint8_t v);
/* 0x2C (spectrum-trace § 5): d0 equal to the current range steps it to the next
 * of count, wrapping; any other d0 leaves it. */
/* power-steps-3: 0x28's value as our step 1-25 (step / 25 of the row), rounded down, never more
 * drive: range 0 the stock's S0 = d0 / 5 (0-20) as S0 x 25 / 20; range 1 its S1 = d0 / 10 of /10
 * as S1 x 25 / 10, to 25 at the stock's S1 10 (range-1-hold); the stock's 0 (no drive) is step 1. */
uint8_t cat_power_step(uint8_t range, uint8_t d0);
uint8_t cat_power_range_step(uint8_t range, uint8_t d0, uint8_t count);
/* cat-fill-2: 0x0B d22 in TX, the stock's power bar (0x0804f1a4-0x0804f1ba): forward W x 16 in
 * power range 0, x 70 in range 1 (the literal at 0x0804f378), truncated. The stock keeps the
 * low byte, so it wraps past 255 W-units and runs into d22's TX bit past 127; ours stops at 127. */
uint8_t cat_po_bar(uint8_t range, float w);
/* meter-fit-2: the bar from the shown watts (the counts curve): as the stock's for the same shown watts, W x 16 / 14.12
 * in range 0, W x 70 / 10.29 in range 1 (the stock shows 14.12 x F and 10.29 x F; docs/stock-firmware.md:193) */
uint8_t cat_po_bar_w(uint8_t range, float shown_w);
/* cat-fill: a level command's value as one or two of the radio's own controls, in ours' units.
 * 0x10 compression - 1 (UHSDR's -1 off .. 13; 0x2E byte 3 reads level + 1); 0x18 the filter path;
 * 0x19, 0x1A NR, NB on or off; 0x24 the spectrum speed by cat_spec_speed (0x2E byte 16 reads d0);
 * 0x26 d0 the TX tone, d1 the RX tone, d2 the FM tone burst, the stock's +0x230 (0 off, 1 1750 Hz,
 * 2 2135 Hz: L-Voice, settings-trace-2); 0x2A the XIT steps;
 * 0x21 the TUNE key, short for d0 0-1, long (a tune that keys TX) for 2 (stock 0x0805d29c, 0x08057618).
 * Returns how many were written to out. */
enum cat_ctl { CAT_CTL_COMP, CAT_CTL_FILTER, CAT_CTL_NR, CAT_CTL_NB, CAT_CTL_SPEC_SPEED,
               CAT_CTL_TONE_TX, CAT_CTL_TONE_RX, CAT_CTL_XIT, CAT_CTL_TUNE, CAT_CTL_TONE_BURST,
               CAT_CTL_COUNT };
struct cat_ctl_set { uint8_t ctl; int32_t v; };
uint8_t cat_ctl_map(uint8_t cmd, int32_t v, struct cat_ctl_set out[3]);
/* 0x24 d0 as the spectrum speed, and the speed as 0x2E byte 16: the stock's 31 - clamp(d0, 1, 30)
 * (0x0805829c) and 31 - speed (bw-cat-trace.md:32), so a set reads back clamped to 1-30; ours adds
 * d0 31 as off (speed 0), which reads back 31. */
int32_t cat_spec_speed(int32_t d);
uint8_t cat_p_spec_speed(uint8_t speed);
/* 0x23 d0 as the reference level, and the level as 0x2E byte 15: the stock stores 21 - clamp(d0, 1, 20)
 * (0x08058258-0x0805826c) and reports 21 - stored (bw-cat-trace.md:32), so a set reads back clamped
 * to 1-20. Ours keeps the level itself (1 = the lowest floor) and reports it. */
uint8_t cat_ref_level(int32_t d);
uint8_t cat_p_ref(uint8_t level);
/* 0x52's six bytes clamped as the stock (0x08058880): year 0-99, month 1-12, day 1-31, hour 0-23,
 * minute and second 0-59. */
void    cat_clock_clamp(const uint8_t d[6], uint8_t t[6]);

/* 0x55-0x59, 0x60-0x64 to the stock's calibration id (bw-cat-trace § 4), else -1.
 * 0x60, 0x61 and 0x62 carry the value + 100 on the wire (cat_cal_offset; 0x62:
 * docs/reports/cat-cal-fields.md). */
int     cat_cal_id(uint8_t cmd);
int32_t cat_cal_offset(uint8_t cmd);

/* 0x39's reply (spectrum-trace § 3, hamlib-check): one frame per request.
 * USB, RS-232 and every port but Bluetooth: A5 A5 A5 A5, 00, 39, the 512
 * points, then a CRC-16/CCITT-FALSE over the 514 bytes from the 00, high byte
 * first (the stock leaves these two bytes stale; PanCAT checks them): 520
 * bytes.  Bluetooth (the stock's USART1): 7E 7E 7E 7E, then 80 points,
 * point i = v[i x 512 / 80], no CRC: 84 bytes.  Returns the length. */
#define CAT_SPEC_POINTS     512u
#define CAT_SPEC_USB_FRAME  520u
#define CAT_SPEC_BT_POINTS  80u
#define CAT_SPEC_BT_FRAME   84u
size_t cat_spectrum_frame(enum cat_iface iface, const uint8_t v[CAT_SPEC_POINTS],
                          uint8_t out[CAT_SPEC_USB_FRAME]);
/* Rotate the 512 points so carrier_bin lands on point 256, then fill the
 * DC bin (dc_bin before the rotation) and its two neighbours with the mean of
 * the points two away on either side: the full span centred, no DC spike. */
void cat_spectrum_centre(uint8_t v[CAT_SPEC_POINTS], int32_t carrier_bin,
                         int32_t dc_bin);
/* 0x22 (span): the stock's code order, which reverses the manual's (PanCAT's
 * author, hamlib-check): code 0 48 kHz, 1 24, 2 12, 3 6, 4 3, 5 1.5 kHz, so
 * the span is 48 kHz >> code (UHSDR's magnify).  Past 5: 0 Hz. */
#define CAT_SPAN_CODES 6u
uint32_t cat_span_hz(uint8_t code);
/* 0x44: the channel number is clamped to 0-999 (0x0804e0d4). */
#define CAT_CHAN_SUMMARY_MAX 999u

/* Board models, for the tables keyed by model (CLAUDE.md).  These come from
 * the board, never from CAT. */
enum cat_model { CAT_MODEL_PMR171 = 0, CAT_MODEL_TBR119, CAT_MODEL_Q900,
                 CAT_MODEL_COUNT };

/* The stock's model identity byte (+0x5a2, "variant B"): 0x53 and 0x66 report
 * it, 0x67 sets it (clamped to 0-7).  6 is likely the PMR-171 (guess, from
 * the brand-name order, docs/hardware-reference.md). */
#define CAT_MODEL_ID_DEFAULT  6u
/* 0xF0 (ours): the reply's data, "OPMR" then the layout version.  1: 0x0B
 * d21 bit 6 is the tuner setting.  The stock has no handler above 0x67, so a
 * host tells the two apart by the reply: this one, or an echo or nothing. */
#define CAT_IDENT_VERSION     1u
#define CAT_IDENT_LEN         5u
#define CAT_BAND_NONE         0xFFu

/* 0x1D data byte -> stock band index for a board model, CAT_BAND_NONE when the
 * model has no such band. */
uint8_t cat_band_from_wire(enum cat_model m, uint8_t n, uint8_t region);   /* region: 0x54's */

/* bt-cat-ask: what each handler (0x00-0x67, after the stock's remap) does, so a frame from Bluetooth that
 * changes, stores, keys, tunes or switches off waits for the owner's allow. A handler with no kind (0) counts
 * as one that changes; test_btcat fails on it, and on a kind that says less than its handler does. */
enum cat_kind {
    CAT_K_NONE = 0,   /* not listed: a mistake, held as CAT_K_SET */
    CAT_K_READ,       /* answers, changes nothing */
    CAT_K_ECHO,       /* no handler here: the echo, or nothing */
    CAT_K_GETSET,     /* d0 0 or no data reads, else sets */
    CAT_K_SET,        /* changes, stores, keys or switches off */
    CAT_K_TUNE,       /* the TUNE key: as SET, but a press that stops a tune always passes */
    CAT_K_UNKEY       /* TX off: always passes */
};
enum cat_kind cat_kind_of(uint8_t handler);

struct cat_ctx {
    const struct cat_radio_ops *ops;
    cat_parser_t                parser[CAT_IF_COUNT]; /* one per interface: bytes on
                                       * one never break a frame on another */
    enum cat_iface              active;
    enum cat_model              board_model;  /* from the board, not CAT       */
    uint8_t                     model_id;     /* reported by 0x53/0x66, set by 0x67 */
    uint8_t                     region;       /* reported and set by 0x54 only  */
    bool                        cat_tx;       /* last CAT key request          */
    void (*send)(enum cat_iface iface, const uint8_t *frame, size_t len);
};

void cat_ctx_init(struct cat_ctx *c, const struct cat_radio_ops *ops,
                  void (*send)(enum cat_iface, const uint8_t *, size_t));

/* The board's model and the identity byte 0x53/0x66 start from.  0x67 changes
 * only the reported byte: filter tables, TX bound and tune limits stay keyed by
 * the board's model. */
void cat_ctx_set_model(struct cat_ctx *c, enum cat_model board, uint8_t id);
/* tx-vu: whether a CAT mode set (0x0A) applies its mode: LSB and USB on any frequency (the operator's
 * choice; UHSDR's LSB/USB auto-select only steers the Mode key); AM always, as the Mode key, the channel screen's
 * MODE step and channel recall set it (am-fm-always: UHSDR's AM enable is hidden and read by none of them); NFM wherever the radio has an FM path
 * (fm_path 1: always on the PMR-171, whose mode set turns UHSDR's I/Q shift on for FM and AM, am-fm-translation), whatever
 * "FM on Mode" says (hidden since fm-recall; read by nothing since am-fm-always) (tx-vu-2); CW and DIGI always (mode-hidden-cat, the owner, 22 Dec 2026: "CW on Mode" and
 * "Digital on Mode" steer only the Mode key's list).  1 applies, 0 doesn't.
 * A 0x0A while keyed never reaches set_mode (tx-vu-2: the mode is not changed in TX, as the link's
 * SET and the Mode key do). */
int cat_mode_applies(uint8_t cat_mode, int fm_path);

/* cat-modes: the radio's modes as CAT 0x0A and the link's STATE_SET set them and CAT 0x0B and the
 * link's STATE read them back, one rule for both routes.  The glue maps UHSDR's demod modes to
 * these (SAM reads as AM; a mode none of these is CAT_RM_COUNT, read back as USB). */
enum cat_rmode { CAT_RM_LSB, CAT_RM_USB, CAT_RM_CW, CAT_RM_AM, CAT_RM_FM, CAT_RM_DIGI, CAT_RM_COUNT };
struct cat_rsel { uint8_t mode, cw_lsb, digi_lsb; };   /* cw_lsb: always 0, CW has no side (sideband-free round 5):
                                                         * CAT's CW-L and the link's CW-R set CW (read back: cat_cw_answer) */
/* A wire mode into s, the sides it doesn't name kept: 1, or 0 for no radio mode (CAT's WFM, PKT, DMR,
 * anything past DMR; the link's past 7), s untouched.  CAT's DIGI keeps DIGI's side. */
int     cat_rsel_from_cat(uint8_t cat_mode, struct cat_rsel *s);
int     cat_rsel_from_link(uint8_t link_mode, struct cat_rsel *s);
uint8_t cat_rsel_to_cat(const struct cat_rsel *s);
uint8_t cat_rsel_to_link(const struct cat_rsel *s);   /* docs/protocol.md: 0 LSB ... 6 DIGI-L, 7 DIGI-U */
/* cat-b9: CW, one mode with no side, has two codes on each wire (CAT's CW-R 2 and CW-L 3, Hamlib's CWR and CW; the
 * link's CW 2 and CW reverse 3).  A program reads back the one it was told: code (either wire's, from the two above),
 * or 3 when that is CW and told is 3 (Pmr171Cat_CwCode: what stands for told when no program named CW). */
uint8_t cat_cw_answer(uint8_t told, uint8_t code);
/* *want into *now when cat_mode_applies lets it and it differs: 1 when *now changed. */
int     cat_rsel_set(struct cat_rsel *now, const struct cat_rsel *want, int fm_path);

/* Feed received bytes from one interface, into that interface's own parser; a
 * frame's reply goes out on the interface that completed it.  An iface outside
 * enum cat_iface is dropped. */
void cat_rx(struct cat_ctx *c, enum cat_iface iface,
            const uint8_t *bytes, size_t n);

/* Push an unsolicited status frame (the app polls ~every 42 ms; a firmware may
 * also stream it). */
void cat_push_status(struct cat_ctx *c);

#endif /* PMR171_CAT_DISPATCH_H */
