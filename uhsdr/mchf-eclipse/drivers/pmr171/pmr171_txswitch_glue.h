/* SPDX-License-Identifier: GPL-3.0-or-later
 * The TX switching (firmware/txswitch) at key-up and unkey, in the stock's order.
 * The pin steps (PB1, PA9) run inline in RadioManagement_SwitchTxRx, the one place
 * tools/check-pmr171-pins.py lets a TX-side pin be set up or written; the tuner,
 * expander and DAC steps go through Pmr171TxSwitch_Other. */
#ifndef PMR171_TXSWITCH_GLUE_H
#define PMR171_TXSWITCH_GLUE_H
#include <stdint.h>
#include "txswitch.h"
#include "pmr171_full_pins.h"

/* After every other TX check: 1 (refused, the reason shown, nothing switched) while a
 * value the band of hz needs is not known or DAC1 isn't started. */
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH /* the bench-only V/UHF image (firmware/vubench) */
#include "vubench.h"
extern volatile vub_knobs_t pmr171_vub_knobs;
extern volatile vub_if_t pmr171_vub_if;
int      Pmr171VuBench_Open(uint32_t hz);    /* 1: may open: the board, the band, the unit's own DAC values */
int      Pmr171VuBench_Known(uint32_t hz);   /* 1: the V/UHF meter's numbers are in */
int      Pmr171VuBench_Wait(uint32_t hz);    /* 1 on a V/UHF path in the 30 s after a key-up or the start */
int      Pmr171VuBench_Cut(void);            /* 1: SysTick has cut the key-up: the main loop unkeys */
int      Pmr171VuBench_Keyed(uint32_t hz);   /* step 8: 1 the switch keyed a V/UHF path at hz; -1 one, but not at hz, cut or
                                                no longer open: no carrier, unkey; 0 none */
void     Pmr171VuBench_Tick(void);           /* SysTick */
void     Pmr171VuBench_Start(void);          /* main, before HAL_Init: the start values of the words in VUB_RAM */
void     Pmr171VuBench_UsedCarrier(uint8_t pa_level, uint8_t gain, uint8_t path, uint8_t bias);   /* step 8: what 0x36 went out by, and the path */
int      Pmr171VuBench_If(uint32_t hz, vub_ifset_t *s);  /* 1: the IF path; 0: the BK4819's own FM; -1: refused. Keyed: as its start took them */
void     Pmr171VuBench_UsedIq(uint16_t iq);  /* the I/Q factor's number the drive was set by, while keyed */
uint32_t Pmr171VuBench_UsedIf(void);         /* path, bias << 8, iq << 16 as the last key-up used them */
uint32_t Pmr171VuBench_UsedWord(void);       /* the four bytes the last key-up read, pa_level lowest (VUB_UNUSED: not read) */
#endif
int      Pmr171TxSwitch_VuRefused(uint32_t hz);      /* tx-vu: 1 on VHF/UHF while its drive is not confirmed */
int      Pmr171TxSwitch_VuModeSpanRefused(uint32_t lo, uint32_t hi, uint8_t dmod);   /* fix-333-11: over lo-hi */
int      Pmr171TxSwitch_VuModeRefused(uint32_t hz, uint8_t dmod);   /* fix-333-2: 1 on VHF/UHF in a mode other than FM */
int      Pmr171TxSwitch_VuPath(uint32_t hz);         /* relay-rest-hf: 1 when hz keys the V/UHF path */
int      Pmr171TxSwitch_KeyUpRefused(uint32_t hz);   /* 0: may key; else the txpr_reason_t shown */
unsigned Pmr171TxSwitch_KeyOps(txsw_op_t *ops, int by); /* steps 4-6; by (txsw_by_t): LINE the mic's PTT (or the
                                                   shared PTT/dah line), CAT and VOX the stock's source 2 (exp 1 bits
                                                   8-10 not written), OTHER a link or an app, PADDLE and TUNE the last
                                                   key-up's source (vu-exp2) */
unsigned Pmr171TxSwitch_DriveOps(txsw_op_t *ops);  /* step 10 */
unsigned Pmr171TxSwitch_UnkeyOps(txsw_op_t *ops);  /* the unkey's steps; none unless keyed */
int Pmr171TxSwitch_SpkMayOn(void);                 /* spkamp-tx: 0 while a key-up holds the speaker amp off */
int      Pmr171TxSwitch_Keyed(void);           /* 1: from the key-up's steps until the unkey's have run: the stall guard's keyed */
void     Pmr171TxSwitch_Ran(void);             /* Run's end: after the unkey's steps, the guard and the keyed IWDG stand down */
int      Pmr171TxSwitch_HfKeyed(uint32_t hz);     /* 1: steps 4-6 ran and hz is on an HF path the switch allows */
int      Pmr171TxSwitch_Other(const txsw_op_t *o); /* a tuner, expander, wait or DAC step: 0 done, 1 failed */
extern uint8_t pmr171_txsw_pins_up;
extern volatile uint16_t pmr171_txsw_unkey_fails;  /* the unkey's and step 10's failed steps, for the diagnostics (SWD) */
void     Pmr171TxSwitch_PinsInit(void);        /* only from RadioManagement_SwitchTxRx, first RF key-up */
void     Pmr171TxSwitch_PinsLow(void);         /* PB1 and PA9 low once set up: the trip and the fault */
/* Keyed, a move to hz: 1 when it leaves the key-up's band (PB1 or PA9) or lands where the path
 * or a value is not known: the caller unkeys fully first.  0 when not keyed or the same band. */
int      Pmr171TxSwitch_MoveRefused(uint32_t hz);

#ifndef PMR171_RX_ONLY
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH && defined(__arm__)
/* The bench image: HAL_GPIO_WritePin's own store (BSRRL sets, BSRRH clears), with the port and the pin loaded right before
 * it. With the cut's check in the loop the compiler kept PA9's mask in a register from far above, and
 * tools/check-pmr171-pins.py, which reads line by line, could not say which pin went high (build of fb5c5e0d6). */
#define PMR171_TXSW_STORE(half) \
    __asm__ volatile ("movw %0, %2\n\tmovt %0, %3\n\tmovw %1, %4\n\tstrh %1, [%0, %5]" : "=&r" (p), "=&r" (v) \
                      : "i" ((uint32_t)port & 0xFFFFu), "i" ((uint32_t)port >> 16), "i" (pin), "i" (half) : "memory")
static inline __attribute__((always_inline)) void Pmr171TxSwitch_Out(GPIO_TypeDef *port, uint32_t pin, uint16_t level)
{
    uint32_t p, v;
    if (level)
    {
        PMR171_TXSW_STORE(0x18);
    }
    else
    {
        PMR171_TXSW_STORE(0x1A);
    }
}
#else
#define Pmr171TxSwitch_Out(port, pin, level) HAL_GPIO_WritePin(port, pin, (level) ? GPIO_PIN_SET : GPIO_PIN_RESET)
#endif
static inline __attribute__((always_inline)) void Pmr171TxSwitch_Pin(GPIO_TypeDef *port, uint32_t pin, uint16_t level)
{
    if (!pmr171_txsw_pins_up)
    {
        if (!level)
        {
            return;                              /* never set up: nothing to drop */
        }
        Pmr171TxSwitch_PinsInit();               /* PB1 and PA9 as outputs, low */
    }
    Pmr171TxSwitch_Out(port, pin, level);
}
#endif

/* Runs the steps in order; called only from RadioManagement_SwitchTxRx.  Returns the first failed
 * step's index, n when none failed (tx-review-3 finding 3).  stop: no step runs after a failed one (the
 * key path: txsw_key_failed); else every step runs and the failures are counted (pmr171_txsw_unkey_fails). */
static inline __attribute__((always_inline)) unsigned Pmr171TxSwitch_Run(const txsw_op_t *ops, unsigned n, int stop)
{
    unsigned first = n;
#ifdef PMR171_RX_ONLY
    (void)ops;
    (void)stop;                                  /* no TX-side pin in this image */
#else
    unsigned fails = 0;
    for (unsigned i = 0; i < n && i < TXSW_MAX_OPS; i++)
    {
        const txsw_op_t *o = &ops[i];
#if defined(PMR171_VU_BENCH) && PMR171_VU_BENCH
        if (Pmr171VuBench_Cut() && (stop || ((o->kind == TXSW_OP_PIN || o->kind == TXSW_OP_DAC) && o->v != 0u)))
        {                                        /* SysTick has cut this key-up: its next step fails, and nothing goes up */
            fails++;
            first = first == n ? i : first;
            if (stop)
            {
                break;
            }
            continue;
        }
#endif
        if (o->kind != TXSW_OP_PIN)
        {
            if (Pmr171TxSwitch_Other(o) != 0)
            {
                fails++;
                first = first == n ? i : first;
                if (stop)
                {
                    break;
                }
            }
        }
        else if (o->a == 1u && o->b == 1u)
        {
            Pmr171TxSwitch_Pin(PMR171_FULL_TX_HF_PORT, PMR171_FULL_TX_HF_PIN, o->v);
        }
        else if (o->a == 0u && o->b == 9u)
        {
            Pmr171TxSwitch_Pin(PMR171_FULL_TX_VU_PORT, PMR171_FULL_TX_VU_PIN, o->v);
        }
        /* another pin: none in the table; add it here with its allow-list entry */
    }
    if (!stop && fails != 0u)
    {
        pmr171_txsw_unkey_fails = txsw_count_add(pmr171_txsw_unkey_fails, fails);
    }
#endif
    Pmr171TxSwitch_Ran();                        /* the unkey's steps have run: the stall guard stands down */
    return first;
}

#endif
