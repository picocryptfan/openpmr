/* SPDX-License-Identifier: GPL-3.0-or-later
 * The SCT3258 call state machine (docs/dmr-design.md, job 1): reset, boot block load,
 * configure, idle, receive, transmit request, transmit, hang. Portable C11: the glue supplies
 * reset, write, read and a millisecond clock. The boot block is passed in by the caller when
 * the machine asks for it, written at once and never kept.
 *
 * The machine is not the TX gate: the glue calls dmr_call_ptt(on) only after firmware/txpolicy
 * and every protection have passed, and dmr_call_abort() on any trip. One request is out at a
 * time; each waits for its reply or its time-out. */
#ifndef DMR_CALL_H
#define DMR_CALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "dmr_pkt.h"

#define DMR_BOOT_LEN 2048u  /* 1024 16-bit words, exactly */
#define DMR_RXBUF 512u
#define DMR_PKT_MAX 64u     /* our requests; the longest is 7 bytes of fields */
#define DMR_MAX_LEN 400u    /* the longest length field we accept from the chip */
#define DMR_STEPS_MAX 32u
#define DMR_Q_STEPS 4u       /* the version queries lead the configure steps */
#define DMR_VER_LEN 24u

typedef struct
{
    void (*reset)(void *ctx, bool asserted);                     /* RSTN low while asserted */
    int (*write)(void *ctx, const uint8_t *buf, size_t n);       /* 0 when all n bytes went */
    size_t (*read)(void *ctx, uint8_t *buf, size_t cap);         /* bytes waiting (HOBIB low), 0 if none */
    uint32_t (*now_ms)(void *ctx);
    void *ctx;
} dmr_io_t;

/* One channel's DMR settings, frequency-free: the radio's side sets the frequency. */
typedef struct
{
    uint32_t own_id;         /* 24-bit */
    uint32_t dest_id;        /* talk group or private call id, 24-bit */
    bool private_call;       /* false: group call */
    uint8_t cc;              /* colour code 0-15 */
    uint8_t slot;            /* 1 or 2 */
    uint8_t call_option[5];  /* DMR_CALL_OPTION data, as the caller wants it */
    uint8_t carrier_ready;   /* CARRIER_READY's data byte (the stock sends 00) */
    uint8_t rx_groups;       /* how many of rx_group[] to load, 0-15 */
    uint32_t rx_group[15];   /* talk groups to receive, 8 BCD digits each */
    bool set_vocoder;        /* send VOCODER_SEL with vocoder[0] */
    uint8_t vocoder;
    bool set_gains;          /* send mic and speaker gains */
    uint8_t mic_gain[2];
    uint8_t spk_gain[2];
    uint8_t call_start[3];   /* DMR_CALL_START data when call_start_n is 3 (not known if needed) */
    uint8_t call_start_n;    /* 0 or 3 */
} dmr_chan_t;

/* Times the documents don't give: the caller sets each from measurement (none may be 0). */
typedef struct
{
    uint16_t reset_hold_ms;  /* RSTN low */
    uint16_t reset_wait_ms;  /* after RSTN high, before the boot block */
    uint16_t boot_ms;        /* boot block written to the 17 01 reply */
    uint16_t rx_idle_ms;     /* in a call, no report from the chip for this long: the call is over */
    uint16_t hang_ms;        /* after a call, before idle */
    uint32_t tx_max_ms;      /* transmit time-out timer */
} dmr_times_t;

typedef enum
{
    DMR_S_OFF = 0,
    DMR_S_RESET,     /* RSTN held low */
    DMR_S_WAIT,      /* RSTN high, waiting reset_wait_ms */
    DMR_S_NEED_BOOT, /* the caller hands in the boot block (dmr_call_boot) */
    DMR_S_BOOT,      /* boot block written, waiting for 17 01 */
    DMR_S_CONFIG,    /* version queries and channel set-up, one request at a time */
    DMR_S_IDLE,
    DMR_S_RX,        /* a call is coming in */
    DMR_S_TX_REQ,    /* call start sent, waiting for its reply */
    DMR_S_TX,
    DMR_S_TX_STOP,   /* call stop sent, waiting for its reply */
    DMR_S_HANG,
    DMR_S_FAULT      /* RSTN held low: the chip can't send; dmr_call_start() again to retry */
} dmr_state_t;

typedef enum
{
    DMR_X_NONE = 0,
    DMR_X_BOOT_TIMEOUT,
    DMR_X_NO_FIRMWARE,   /* 17 00 after the boot block: reset done, no firmware running */
    DMR_X_CFG_TIMEOUT,
    DMR_X_CFG_REFUSED,
    DMR_X_STOP_TIMEOUT,  /* call stop got no reply: the chip may still be sending */
    DMR_X_STOP_REFUSED,
    DMR_X_WRITE,
    DMR_X_BUILD
} dmr_fault_t;

/* Why the last transmit request ended without a call. */
typedef enum
{
    DMR_TXE_NONE = 0,
    DMR_TXE_BUSY,      /* not idle or hanging (a call coming in, or not configured) */
    DMR_TXE_TIMEOUT,   /* call start got no reply */
    DMR_TXE_REFUSED,   /* call start refused or an ACK error */
    DMR_TXE_TOT        /* the transmit time-out timer ended the call */
} dmr_txerr_t;

typedef struct
{
    uint8_t ptype;
    uint8_t id;
    uint8_t n;
    uint8_t data[8];
} dmr_step_t;

typedef struct
{
    bool group;          /* CALL_MATCH: a group call */
    uint8_t match;       /* CALL_MATCH byte as received */
    uint32_t src_id;     /* the caller's id (far end own id), 0 if not reported */
    uint32_t dst_id;     /* the called id, 0 if not reported */
    uint8_t slot_found;  /* DMR_SLOT_FOUND byte */
    uint8_t sq[12];      /* SQ_LEVEL data as received (layout not decoded) */
    uint8_t last_event;  /* NEW_EVENT code */
} dmr_rxinfo_t;

typedef struct
{
    dmr_io_t io;
    dmr_times_t t;
    dmr_chan_t ch;
    dmr_state_t st;
    dmr_fault_t fault;
    dmr_txerr_t txerr;
    uint32_t since;       /* when the state's timer started */
    bool pend;            /* a request is out */
    uint8_t pend_id;
    uint32_t pend_at;
    uint16_t pend_ms;
    dmr_step_t steps[DMR_STEPS_MAX];
    uint8_t nsteps;
    uint8_t step;
    bool ptt;             /* the glue wants TX */
    dmr_rxinfo_t rx;
    uint8_t ver[4][DMR_VER_LEN]; /* product, hardware, software, customer: as answered */
    uint8_t ver_n[4];
    uint16_t bad_pkts;    /* packets dropped: bad start, length, parity or fields */
    size_t rn;
    uint8_t rbuf[DMR_RXBUF];
} dmr_call_t;

/* The configure steps for a channel, in the order we send them: the four version queries,
 * call option, colour code, slot, own id, called id, full LC, the receive groups, the vocoder
 * and gains when asked, carrier ready. The stock's order is not known (dmr-static-2). Returns
 * the count, or 0 when a value is out of range (cc > 15, slot not 1 or 2, an id over 24 bits,
 * a group over 8 digits, more than 15 groups, call_start_n not 0 or 3) or there is no room. */
unsigned dmr_call_steps(const dmr_chan_t *ch, dmr_step_t *out, unsigned max);

/* false when a time is 0, an io hook is missing or the channel is out of range. */
bool dmr_call_init(dmr_call_t *c, const dmr_io_t *io, const dmr_times_t *t, const dmr_chan_t *ch);

/* Reset the chip and start over: RSTN low, then the machine runs to NEED_BOOT. */
void dmr_call_start(dmr_call_t *c);

/* Write the boot block (exactly DMR_BOOT_LEN bytes) in NEED_BOOT. false otherwise. */
bool dmr_call_boot(dmr_call_t *c, const uint8_t *block, size_t n);

/* Run the machine: read and handle the chip's packets, step the timers. Call often. */
void dmr_call_poll(dmr_call_t *c);

/* The glue's key-up (after the TX gate passed) and unkey. false when refused (txerr says why). */
bool dmr_call_ptt(dmr_call_t *c, bool on);

/* Any trip: call stop goes out in this call, whatever was waiting. */
void dmr_call_abort(dmr_call_t *c);

/* Settings changed: configure again from IDLE or HANG. false otherwise or out of range. */
bool dmr_call_set_chan(dmr_call_t *c, const dmr_chan_t *ch);

/* Off: RSTN low, the chip held in reset. */
void dmr_call_off(dmr_call_t *c);

/* The slot byte for DMR_CALL_SLOT: slot number in bits 1-0 and nothing else. The document's
 * other bits (receive or transmit call, timing update, direct TDMA) overlap in its table, so
 * they are left 0 until the stock's bytes settle them. */
uint8_t dmr_slot_byte(uint8_t slot);

#endif
