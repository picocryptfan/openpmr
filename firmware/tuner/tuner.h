/* tuner: the built-in antenna tuner's core (roadmap 25).  Host-tested, no
 * hardware access: the glue moves the relays, keys the radio and feeds the
 * forward and reflected readings each tick.
 *
 * Layout: a table keyed by model id and board variant.  A model with no row has
 * no tuner, and every call answers TUN_RES_NO_TUNER.  The PMR-171's row is the
 * stock's (docs/hardware-reference.md, Tuner relays): 8 inductor relays, 8
 * capacitor relays, 4 configuration relays.  Which configuration pattern puts
 * the capacitors on which side, and each relay's polarity, are guesses until
 * confirmed by SWD.
 *
 * Two searches, chosen by tun_cfg_t.search.  The stock's (TUN_SEARCH_STOCK,
 * the default; docs/stock-firmware.md, tuner): on each side, each inductor
 * alone, keeping the lowest; then each capacitor from the largest value down
 * added in turn, kept when it lowers the SWR.  Bypass is read first, as the
 * stock measures before it searches, and kept unless a set reads lower.
 * It stops at the first reading
 * at or under the accept limit plus the stock's 5 % margin, at most
 * 1 + n_sides x (n_l + n_c) readings.  The stock searches one side only, the
 * layout's last (docs/reports/stock-cmp-c.md): that one first here, then the
 * others.  In which order it reads its capacitor table is not known: by the
 * layout's values here.
 *
 * Ours (TUN_SEARCH_LONG): coarse then fine.  Coarse: a grid of TUN_COARSE_N inductance levels by
 * TUN_COARSE_N capacitance levels (none, then geometric) on each side.  Fine: a
 * pattern search (8 directions, diagonals included) from the best point over
 * the combinations sorted by value,
 * steps 32, 16, ... 1, then single relay flips from the best until none
 * helps.  It compares reflected over forward power, not the SWR, so a load far
 * off still has a slope.  It stops early at TUN_GOOD_X100.  Matched: the best
 * SWR at or under the accept limit (VSWR-TUNER), with no margin.  Otherwise
 * either search bypasses; neither writes the stock's failed-tune trim.
 *
 * TX safety: the frequency goes through the TX policy (the port) at the start
 * and again just before each key-up; a refusal tunes nothing.  The carrier is the
 * band's tune step (tun_tune_step: the lowest measured to read TUN_MIN_CALC_W;
 * no row in the band table: step 1, fix-133-10), keyed through the radio's normal key-up (txprotect
 * included); the SWR trip acts only over the board's tune limit (tun_swr_trip_held).  Relays move only unkeyed
 * (tune-power): each new set drops the key, moves, settles, keys again and reads.
 * Any trip, a refused key-up (never asked again), the stop key, PTT, power not the tune's step, the radio leaving TX in
 * a reading, the step limit, the time limit (the tune's whole time, relay busy
 * time included) or TOT (its keyed time) ends the tune; it then bypasses unless the best so far is within
 * the accept limit and the end was a limit (steps or time). */
#ifndef TUNER_H
#define TUNER_H
#include <stdint.h>
#include "txpolicy.h"
#include "txprotect.h"

#define TUN_PMR171          6u      /* the stock's model id (txprotect, eepromcal) */
#define TUN_BANK_MAX        8u      /* relays per bank (inductors, capacitors) */
#define TUN_SIDES_MAX       3u
#define TUN_AIM_X100        200u    /* own-tuner: the stock search goes on until a set reads this or the user's limit, the lower */
#define TUN_BETTER_PCT      90u     /* over the user's limit, the best set stays when its SWR is this share of the bypass's or less:
                                     * the stock's 10 % (0x0805d736) */
#define TUN_BANDS           12u     /* 160, 80, 60, 40, 30, 20, 17, 15, 12, 10, 6, 4 m */
#define TUN_NO_BAND         0xFFu
#ifndef TUN_COARSE_N
#define TUN_COARSE_N        5u
#endif
#define TUN_GOOD_X100       120u    /* stop searching at or under 1.20 */
#define TUN_ACCEPT_MIN      150u    /* VSWR-TUNER: 1.5-8.0 in 0.1 steps, x100 */
#define TUN_ACCEPT_MAX      800u
#define TUN_ACCEPT_DEFAULT  300u    /* the stock's code default */
#define TUN_AUTO_OFF        0u      /* auto trigger: off, or an SWR 1.5-8.0 x100 */
#define TUN_STEPS_DEFAULT   160u    /* readings */
#define TUN_STEPS_MIN       20u
#define TUN_STEPS_MAX       1000u
#define TUN_TIME_DEFAULT_MS 20000u
#define TUN_TIME_MIN_MS     2000u
#define TUN_TIME_MAX_MS     40000u  /* under TOT-TIMER's lowest, 40 s */
#define TUN_SETTLE_DEFAULT_MS 30u   /* the stock's wait after the relays move */
#define TUN_DWELL_DEFAULT_MS  20u
#define TUN_READ_WAIT_MS    250u    /* past the dwell: the longest wait for a reading (TXPR_SWR_STALL_MS) */
#define TUN_PREP_MAX_MS     1000u   /* the lowest power step and the key-up must come by then */
#define TUN_MIN_CALC_W      0.25f   /* UHSDR's SWR_MIN_CALC_POWER: under it, unread */
#define TUN_LOW_DWELLS      10u     /* tune-range-3: dwells in a row under it that end a tune at a measured step, while none has been read yet:
                                     * the forward power moves with the load, so a set that reads low says nothing after one that read */
#define TUN_RANGES          2u      /* the stock's power ranges a tune's steps were read on */
/* tune-wire: a tune on tunestage.c's stages searches at about 1 W, where a good match shows no reflected power, and reads
 * the sets that tied that way again at the finishing power */
#define TUN_STAGE_MIN_W     0.2f    /* its least forward for a reading, from the raw counts (tunestage.c, fwd_least_w) */
#define TUN_TIES            4u      /* sets kept for the finish (chosen): the finish starts when there are this many */
#define TUN_FIN_SWR         300u    /* the finish reads only a set at or under this (tunestage.c, ok_x100) */
#define TUN_FIN_ROOM        10u     /* the long search: a finish that shows no reflected power is a match when what the meter can show there, x100,
                                     * is this far over the limit at most: 1.51 to 1.53 at D's highest step, for a limit of 1.5 */
#define TUN_FIN_MS          1200u   /* one set's finish at most: 3 results, then 4 steps up of 2 each, take 0.6 s */
/* own-tuner-2: a coil that reads open. Sets without a capacitor are the antenna with a reactance before it, so from what comes
 * back of one of them follows the most that can come back of another (open_most() in tuner.c). All of it back where that says it
 * can't be: a relay of that set is open. Left out of the rest of this tune; the next tune finds out again */
#define TUN_OPEN_RHO        0.97f   /* reflected over forward from here up: all of it came back */
#define TUN_OPEN_LEAST      0.85f   /* and no more than this could have */
#define TUN_OPEN_ROOM       1.5f    /* a coil may be half as much again as its marked value */
#define TUN_OPEN_SETS       24u     /* sets without a capacitor kept to compare */
#define TUN_OPEN_ASKS       2u      /* the long search's sets hold several coils: single ones read to tell which, at most, in a tune */
#define TUN_SIDE_BYP        0xFFu   /* tun_t.tie[].side: bypass */
#define TUN_SWR_INF         0xFFFFu /* reflected at or above forward, or unread */
#define TUN_SWR_FAILED      0u      /* the auto trigger: a failed reading (NaN or infinite watts) */
/* The auto trigger: meter results in a row over the setting before it fires.  A
 * result comes every 5 reads of the 10 ms loop (METERS_PWR_SAMPLES), 50 ms: 200 ms. */
#define TUN_AUTO_RUN        4u
#define TUN_SEARCH_STOCK    0u      /* the stock's short search (the default) */
#define TUN_SEARCH_LONG     1u      /* ours: grid, lines and polish, aiming at TUN_GOOD_X100 */
#define TUN_STOCK_MARGIN_PCT 105u   /* the stock keeps a match up to 5 % over VSWR-TUNER */
#define TUN_TRIP_CAP_PCT      95u   /* a match at most 95 % of the SWR trip: the trip takes the larger of two readings */

enum { TUN_BYPASSED = 0, TUN_MATCHED = 1, TUN_TUNING = 2 };   /* the state byte */

typedef struct tun_rlymap tun_rlymap_t;   /* fix-26-5: a model's relay coils (the relay planner, below) */
typedef struct {
    uint8_t  model, variant;        /* variant 0: any */
    uint8_t  known;                 /* 1: traced in that model's stock image */
    uint32_t lo_hz, hi_hz;          /* the tuner is in the TX path here */
    uint8_t  n_l, n_c;
    uint8_t  l_relay[TUN_BANK_MAX]; /* relay numbers, in the stock's table order */
    uint8_t  c_relay[TUN_BANK_MAX];
    uint16_t l_nh[TUN_BANK_MAX];    /* values: units a guess (nH, pF) */
    uint16_t c_pf[TUN_BANK_MAX];
    uint32_t bypass;                /* configuration relays' pattern for bypass */
    uint8_t  n_sides;
    uint32_t side[TUN_SIDES_MAX];   /* configuration patterns with the network in */
    uint32_t config_mask;           /* the configuration relays */
    uint32_t invert;                /* relays whose 1 means the element is out */
    uint16_t reach_ppm;             /* a stored match holds within this of its frequency (tuner-memory: radio row 1 sets it) */
    uint8_t  floor_step[TUN_BANDS]; /* tuner-floor: per band (tun_band), the lowest power step read to give our meter's
                                     * TUN_MIN_CALC_W in FM; 0 no floor. A tune has its own rows, below */
    uint8_t  floor_variant, floor_range;   /* fix-364: the board variant and the stock's power range floor_step was
                                     * read on: the floor is there only (tun_floor_step); the tune's rows are this variant's */
    uint8_t  floor_dw[TUN_BANDS];   /* fix-364: the owner's watt meter at floor_step, in FM, 0.1 W */
    uint16_t out_bands;             /* tune-outside-2: the bands (bit, tun_band) where the carrier for an outside tuner may use
                                     * floor_range's steps (tun_out_known) */
    uint8_t  out_step[TUN_BANDS], out_dw[TUN_BANDS];   /* tune-seven: that carrier's step and its watts in CW, 0.1 W, rounded
                                     * up, on those bands; 0 none from TUN_OUT_LOW_DW to TUN_OUT_MAX_DW: the tune's own step */
    struct { uint8_t range, step[TUN_BANDS], dw[TUN_BANDS]; } tune[TUN_RANGES];   /* tune-range: a tune's step and its watts,
                                     * 0.1 W, rounded up, by the stock's power range, both in CW, the mode a tune keys in
                                     * (tune-range-2); 0 no row: a tune there keys at step 1 (fix-133-10) */
    const tun_rlymap_t *rly;        /* fix-26-5: the relays' coil codes, groups and start; NULL: none driven */
    uint8_t  first;                 /* own-tuner: the searches use side[first] and up; the ones under it are for stored matches only */
} tun_layout_t;

typedef struct {
    uint16_t accept_x100;           /* VSWR-TUNER */
    uint16_t auto_x100;             /* TUN_AUTO_OFF or 150-800 */
    uint16_t step_limit;
    uint16_t time_limit_ms;
    uint16_t settle_ms, dwell_ms;
    uint8_t  search;                /* TUN_SEARCH_STOCK (default) or TUN_SEARCH_LONG */
    uint16_t trip_x100;             /* the SWR trip (VSWR-THRESHOLD) x100: no match kept over it; 0 none */
} tun_cfg_t;

/* The tuner memory (tuner-memory): TUN_MEM_N matches, each for a part of a band, a pool not a grid.
 * A match holds within the layout's reach_ppm of its frequency; outside every reach the nearest
 * on the band is switched in anyway (a miss).  A carried-over match (pos TUN_POS_ANY, today's one
 * match per band) is its band's fallback until a tune there stores a part.  Each match keeps the SWR
 * it was stored at and a check over the slot's number, its words and that SWR (review of #83, after
 * #68): a match whose check fails is no match, and one over the SWR trip's cap
 * (tun_trip_cap_x100) is never switched in, tried or recalled.  Both are checked before any relay moves. */
#define TUN_MEM_N           24u
#define TUN_MEM_IDS         (3u * TUN_MEM_N)   /* the config ids the store uses */
#define TUN_MEM_SWR_MIN     100u    /* a stored SWR x100 below this is not valid (a word never written reads 0) */
#define TUN_MEM_SWR_MAX     1023u   /* stored SWR x100, 10 bits: higher is stored as this, over any cap */
#define TUN_POS_ANY         1023u
#define TUN_TRY_SET         1u      /* tun_t.trying: the tried match's reading is under way */
#define TUN_TRY_BYP         2u      /* tun_t.trying: bypass's reading, before the tried match's */
typedef struct {
    uint8_t  stored;                /* 1: a match is stored */
    uint8_t  band;                  /* tun_band() */
    uint8_t  side;                  /* index into the layout's side[] */
    uint8_t  l_mask, c_mask;        /* bit i: bank relay i in */
    uint16_t pos;                   /* above the band's low edge, in the band's unit; TUN_POS_ANY carried over */
    uint16_t swr_x100;              /* the SWR it was stored at, TUN_MEM_SWR_MIN-TUN_MEM_SWR_MAX */
    uint8_t  chk;                   /* tun_mem_check() for its slot, set when stored or loaded */
} tun_match_t;

typedef enum {
    TUN_RES_NONE = 0,     /* running, or never started */
    TUN_RES_MATCHED,      /* stored for the band, switched in */
    TUN_RES_RECALLED,     /* a stored match switched in, no search */
    TUN_RES_NO_MATCH,     /* the search ended above the accept limit: bypassed */
    TUN_RES_STEPS,        /* the step limit, above the accept limit: bypassed */
    TUN_RES_TIME,         /* the time limit or TOT, above the accept limit: bypassed */
    TUN_RES_POLICY,       /* the TX policy refused the frequency (tun_t.refused) */
    TUN_RES_PROTECT,      /* a txprotect trip or key-up refusal (tun_t.tripped) */
    TUN_RES_STOP,         /* the stop key */
    TUN_RES_PTT,
    TUN_RES_POWER,        /* not the tune's power step */
    TUN_RES_UNKEYED,      /* the radio left TX, or never keyed */
    TUN_RES_NO_READING,   /* forward power never reached TUN_MIN_CALC_W */
    TUN_RES_NO_TUNER,     /* no layout row for this model and variant */
    TUN_RES_RANGE,        /* the frequency is outside the tuner's range */
    TUN_RES_BUSY,         /* a tune is running */
    TUN_RES_BAD_CFG,
    TUN_RES_BYPASS_OK,    /* the stock's search: bypass read within the accept limit, no set better: bypassed */
    TUN_RES_NO_STEP,      /* not returned since fix-133-10 (no row tunes at step 1); kept so TUNER_STATE's end codes stay */
    TUN_RES_LOW_POWER,    /* fix-133-11: the band table has no row and a dwell read forward under TUN_MIN_CALC_W; or it has
                           * one and TUN_LOW_DWELLS in a row did (tune-range-2) */
    TUN_RES_FM_HI,        /* fix-133-12: FM from the direct-FM edge (txsw_fm_hi_hz; tun_port_t.fm_hi, #191's test): refused at the start, nothing moved */
    TUN_RES_COUNT
} tun_result_t;

typedef struct {
    /* The TX policy's key-up answer for hz (the glue: txp_check_tx with the
     * switch's selection, in the mode the tune keys). */
    txp_result_t (*check)(void *ctx, uint32_t hz);
    void *ctx;
    /* fix-133-12: 1 when a tune at hz would key FM from the direct-FM edge (txsw_fm_hi_hz; the glue: Pmr171TxCarrier_FmHiRefused with the
     * tune flag set, #191's test); NULL: never.  Asked at the start, before any relay moves or key-up. */
    int (*fm_hi)(void *ctx, uint32_t hz);
} tun_port_t;

typedef struct {
    uint32_t      dt_ms;
    uint32_t      busy_ms;          /* tune-timestop: time passed with relays moving (dt_ms 0 then): the tune's time and keyed time only */
    _Bool         stop_key, ptt;    /* pressed since the last tick */
    _Bool         keyed;            /* the radio is in TX now */
    _Bool         key_refused;      /* refusal-ends-tune: the glue asked for the key-up and TX didn't come up: ends (TUN_RES_UNKEYED) */
    _Bool         power_is_lowest;  /* the power is the tune's step (tun_tune_step; the lowest without data) */
    _Bool         step_known;       /* tune-range: that step is a measured one. 0, the lowest: a dwell read under
                                     * TUN_MIN_CALC_W ends the tune (TUN_RES_LOW_POWER), nothing is searched blind; 1: TUN_LOW_DWELLS in a row do */
    txpr_reason_t tripped;          /* txprotect: a trip, its latch, or its key-up refusal */
    uint8_t       tot_s;            /* TOT-TIMER as stored (txpr_tot_short_s) */
    _Bool         reading;
    float         fwd_w, rev_w;
    /* tune-wire: the power by stages. fwd_w and rev_w are then from the raw counts, rev_w 0 when none shows */
    _Bool         staged;
    _Bool         low_only;         /* the band never gets the finishing power */
    _Bool         power_moving;     /* the power is on its way to this stage's: nothing is read for a set */
    _Bool         final;            /* this reading is at the finishing power */
    uint16_t      swr_x100;         /* the reading's SWR, or the most it can be where no reflected power shows */
    uint8_t       stage_end;        /* the stages ended the carrier: the tun_result_t it ends with, 0 not */
    uint32_t      hz;               /* fix-133-13: the frequency a key-up now would use (the glue's tx_hz in receive); 0: not given */
    uint32_t      keyed_hz;         /* tune-keyed-band: the frequency the tune's carrier is on (the glue's tx_hz while keyed); 0: not given */
} tun_in_t;

typedef struct {
    _Bool    key;                   /* ask for the carrier now */
    _Bool    power_lowest;          /* hold the tune's power step (tun_tune_step) */
    uint32_t relays;                /* wanted relay positions, bit = relay number */
    _Bool    relays_changed;        /* move them this tick */
    uint8_t  state;                 /* the state byte */
    _Bool    finishing;             /* tune-wire: a set at or under TUN_FIN_SWR waits for the finishing power */
    _Bool    restart;               /* tune-wire: start the meter's average again now */
    _Bool    changed;               /* redraw */
} tun_out_t;

typedef struct {
    const tun_layout_t *lay;
    tun_cfg_t     cfg;
    tun_port_t    port;
    tun_match_t   mem[TUN_MEM_N];
    int8_t        slot;             /* the match switched in, -1 none */
    uint8_t       trying;           /* a miss's nearest match (try_m) is tried: TUN_TRY_BYP bypass read first, then TUN_TRY_SET */
    uint8_t       kept;             /* the last tune kept the tried match, no search */
    tun_match_t   try_m;
    uint32_t      nb_hz[TUN_BANDS]; /* per band, 0 none: a miss rejected, or a tune ended bypassed, here; within its reach no
                                     * miss is recalled. Cleared only by a good tune on that band (review of #83, round 3); RAM only */
    uint8_t       try_open;         /* the tried match has no reading of its own yet: not rejected, no note */
    uint8_t       l_sort[1u << TUN_BANK_MAX], c_sort[1u << TUN_BANK_MAX];
    uint8_t       state, phase, band;
    uint32_t      hz, relays;
    _Bool         relays_dirty, was_keyed;
    uint32_t      phase_ms, keyed_ms, run_ms;   /* run_ms: the tune's time, keyed or not (tune-power) */
    float         fwd_sum, rev_sum;
    uint16_t      n_read, reads;
    uint8_t       dropped;          /* this dwell's first reading came (and was dropped) */
    _Bool         over;             /* own-tuner: the set kept is over the user's limit, but better than bypass */
    uint8_t       low_n;            /* dwells in a row read under TUN_MIN_CALC_W */
    /* the search */
    uint8_t       stage, side, li, ci, grid, step, dir, got_reading;
    uint8_t       best_side, best_li, best_ci, base_li, base_ci;
    uint16_t      best_swr, base_swr;
    float         best_rho, base_rho;   /* reflected over forward: the search compares these */
    uint8_t       base_side, run_side, run_li, run_ci, started, ridge; /* this start's best; sides started from */
    float         run_rho, ridge_rho;
    uint8_t       cs_li[TUN_SIDES_MAX], cs_ci[TUN_SIDES_MAX];   /* each side's coarse best */
    float         cs_rho[TUN_SIDES_MAX];
    /* line searches (golden section over one bank's sorted index) */
    uint8_t       line, g_bank, g_side, g_fixed, g_lo, g_hi, g_x1, g_x2, g_pend, lb_idx, l0;
    uint8_t       sc_ci[TUN_SIDES_MAX], sc_li, coarse_side;
    float         g_f1, g_f2, lb_rho, last_rho, sc_rho[TUN_SIDES_MAX], m_rho, coarse_rho;
    /* the stock's search: pass 0 inductors, 1 capacitors; the side's kept set and its reading */
    uint8_t       sk_pass, sk_i, sk_lm, sk_cm, sk_try;
    float         sk_rho;
    /* bypass, read first (sk_byp: the reading under way is bypass's) */
    uint8_t       sk_byp, byp_read;
    uint16_t      byp_swr;
    float         byp_rho;
    /* tune-wire: the finish */
    _Bool         best_fin, byp_fin;   /* best_*, byp_*: read at the finishing power */
    uint8_t       fin, fin_try, n_tie, tie_i, sv_side, sv_li, sv_ci, d_side, d_li, d_ci;
    uint16_t      s_swr, d_swr;     /* the dwell's reading; the best at the finishing power */
    float         d_rho;
    struct { uint8_t side, li, ci; } tie[TUN_TIES];
    /* own-tuner-2: coils that read open */
    uint8_t       l_out, l_good;    /* inductor bits left out of this tune (kept until the next, for the screen and the recall); read well in it */
    uint16_t      nl;               /* the sets in l_sort: those without a bit of l_out */
    uint8_t       n_oc, oc_ask, oc_asks, oc_net, oc_line;   /* sets in oc; the coil being asked after; asked; a set with the network in read well; line 0 again */
    struct { uint8_t lm; uint16_t swr; float rho; } oc[TUN_OPEN_SETS];
    tun_match_t   was;              /* the stored match in reach that this tune took out (tun_start), and its slot */
    int8_t        was_at;
    tun_result_t  result;
    txp_result_t  refused;
    txpr_reason_t tripped;
    uint8_t       auto_band;        /* the band and frequency the auto trigger last fired at: once per part */
    uint32_t      auto_hz;
    uint8_t       auto_run;         /* results in a row over the auto setting, this key-up */
    uint8_t       auto_run_band;    /* the band of that run */
    uint8_t       auto_held;        /* tune-arms-auto: this key-up never starts an auto tune */
    uint8_t       failed;           /* the last tune ended with no match (the stock's grey T) */
} tun_t;

const tun_layout_t *tun_layout(uint8_t model, uint8_t variant);
void         tun_cfg_default(tun_cfg_t *c);
tun_result_t tun_cfg_check(const tun_cfg_t *c);
uint16_t     tun_trip_cap_x100(const tun_cfg_t *c);
uint16_t     tun_accept_x100(const tun_cfg_t *c);   /* the highest SWR x100 kept as a match */
/* own-tuner-2: the coils the last tune left out, for the Tuner page: NULL none */
const char  *tun_coils_text(const tun_t *t, char *buf, unsigned n);
const char  *tun_said_text(const tun_t *t, char *buf, unsigned n);   /* own-tuner: how the last tune ended, for the screen's line */
/* lay NULL: no tuner. */
void         tun_init(tun_t *t, const tun_layout_t *lay, const tun_cfg_t *c, const tun_port_t *port);
uint8_t      tun_band(uint32_t hz);                 /* TUN_NO_BAND outside the bands */
/* tune-power: the tune's power step; tune-range: from the row read on this board variant and power range, 1 (the lowest)
 * with no row there, no step on the band, or a range not read (0xFF) */
uint8_t      tun_tune_step(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz);
/* tune-outside: the carrier an outside tuner matches on (the owner, 24 Dec 2026, Q148). dw[s] is step s's power, 0.1 W,
 * by the radio's own table (0 not measured), s 1 to top. The step nearest TUN_OUT_DW, at most the first measured one over
 * the last one that is not over it, never one over watt_w or TUN_OUT_MAX_DW; 0: none measured fits. tune-seven (the owner, 25
 * Dec 2026, question 170): about 7 W, 5 before: an outside tuner needs 5 W at the least. The radio's own tune stays at about 5 */
#define TUN_OUT_DW      70u
#define TUN_OUT_LOW_DW  55u      /* a carrier known to be under this says its watts as it starts */
#define TUN_OUT_MAX_DW  80u      /* no step whose figure is over 8 W is keyed, whatever the user's own table offers */
#define TUN_OUT_MS      3000u    /* the carrier, at most (TXPR_OUT_HOLD_MS) */
#define TUN_OUT_GAP_MS  2000u    /* before another */
/* tune-outside-3: forward from here up gives this carrier an SWR: the meter's own floor (METERS_SWR_FWD_MIN_W), not
 * TUN_MIN_CALC_W: about 5 W reads as little as 0.27 W on the stock's scale (40 m, 24 Dec 2026). Safe: this SWR only judges
 * the match, the count of tries and the words. The trips take the meters' own SWR, and the radio's own tune its own floor */
#define TUN_OUT_MIN_W   0.08f
#define TUN_OUT_TRIES   3u       /* tune-outside-2: this many in a row without a match, whoever asked for them, */
#define TUN_OUT_REST_MS 30000u   /* and the next waits this long; a match clears the count, and so does this long without one */
/* the step measured for this carrier on hz's band, and its power, 0.1 W: only on the board variant and power range it was read
 * on, and only while that reading holds (out_bands); out_step, or the tune's own where that has none or is over watt_w (the
 * caller checks that one). 0: none known, and *dw as it was */
uint8_t      tun_out_known(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint8_t watt_w, uint32_t hz, uint16_t *dw);
/* what holds the carrier under 7 W: nothing (or the band's own most), the power set, Watt protection, the PA's heat */
enum { TUN_OUT_FULL, TUN_OUT_BY_POWER, TUN_OUT_BY_WATT, TUN_OUT_BY_HEAT };
/* the line as it starts: with its watts, and what holds it there, when they are known to be under TUN_OUT_LOW_DW, its step when
 * they aren't known */
const char  *tun_out_start_text(char *buf, size_t n, uint8_t step, uint16_t dw, uint8_t held);
const char  *tun_out_none_text(char *buf, size_t n, uint32_t hz);   /* why nothing is sent there, and what to do: two lines */
uint8_t      tun_out_step(const uint16_t *dw, uint8_t top, uint8_t watt_w);
/* the end's line: the watts the radio's meter read, 0.1 W (0: none, the step is said), the last SWR x 100 (0 none read),
 * the highest SWR taken as a match, and 1 when the next one waits TUN_OUT_REST_MS */
const char  *tun_out_text(char *buf, size_t n, uint16_t dw, uint8_t step, uint16_t swr_x100, uint16_t good_x100, _Bool rest);
_Bool        tun_tune_step_known(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz);   /* fix-133-tune: a
                                     * measured step for hz's band, by tun_tune_step's rows */
/* that step's watts in CW, 0.1 W; 0 none measured */
uint8_t      tun_tune_dw(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint32_t hz);
/* tuner-floor: the lowest power step the radio's meter reads an SWR at, in FM: floor_step (a band's reading goes
 * there, with floor_dw's). 0, no floor: not measured, another board variant or power range than the one read, or (fix-364)
 * a step that gives more than the user's Watt protection, watt_w. */
uint8_t      tun_floor_step(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint8_t watt_w, uint32_t hz);
/* fix-364c: the Watt protection (whole watts) the band's tune step needs when the limit, watt_w, is under what that step
 * gave (tun_tune_step's rows); 0: it fits, or no measured step there (the lowest is keyed). */
uint8_t      tun_tune_needs_w(const tun_layout_t *lay, uint8_t variant, uint8_t range, uint8_t watt_w, uint32_t hz);
/* The step in use for a kept step set (0 not in steps): raised to the floor, then held to a protection's cap (0 none),
 * which always wins. */
uint8_t      tun_floor_use(uint8_t floor, uint8_t set, uint8_t cap);
/* What a step under the floor costs, for the screen; NULL at the floor or over it, or with no floor. */
const char  *tun_floor_note(uint8_t floor, uint8_t step);
/* watts-screen: the power our meter reads an SWR from on hz's band (floor_dw: watts, the same in any mode), or on one not measured the highest of those that
 * are; 0: no tuner here */
uint16_t     tun_read_dw(const tun_layout_t *lay, uint32_t hz);
/* One line when the power set, dw at its peak and dw / part as the meters see it (AM's carrier: 4), is under what the
 * SWR trip (trip_dw) or an auto tune (read_dw) needs; 0 in any: not known, nothing said of it. NULL: nothing to say. */
const char  *tun_power_note(uint16_t dw, uint8_t part, uint16_t trip_dw, uint16_t read_dw, char *buf, unsigned n);
tun_result_t tun_start(tun_t *t, uint32_t hz);      /* TUN_RES_NONE: started */
tun_result_t tun_start_check(tun_t *t, uint32_t hz);   /* fix-133-3: tun_start's refusals, nothing started or moved
                                                          (only tun_t.refused set): TUN_RES_NONE, it would start */
void         tun_tick(tun_t *t, const tun_in_t *in, tun_out_t *out);
/* A band change, a dial move, or the tuner switched on: the match in reach (the one in use while
 * still in its reach), else the nearest on the band, else bypass. */
tun_result_t tun_recall(tun_t *t, uint32_t hz, tun_out_t *out);
void         tun_bypass(tun_t *t, tun_out_t *out);
/* The meter's trim gate: the band's trim applies only matched, in TX. */
_Bool        tun_trim_applies(const tun_t *t, _Bool keyed);
/* The auto trigger: true once per band when it is on, no tune is running and a
 * normal TX's SWR went over it in TUN_AUTO_RUN results in a row, each read with
 * at least TUN_MIN_CALC_W forward; a result under either, or TUN_SWR_FAILED,
 * starts the run again.  The glue starts the tune after the unkey. */
_Bool        tun_auto_want(tun_t *t, uint32_t hz, float fwd_w, uint16_t swr_x100);
/* A key-up (the glue calls it in RX): the auto trigger's run starts again, and a hold ends. */
void         tun_auto_restart(tun_t *t);
/* tune-arms-auto: this key-up came from CAT, the app, a digital mode or the beacon: tun_auto_want
 * says no until tun_auto_restart. */
void         tun_auto_hold(tun_t *t);
uint32_t     tun_pattern(const tun_layout_t *lay, uint8_t side, uint8_t l_mask, uint8_t c_mask);
_Bool        tun_decode(const tun_layout_t *lay, uint32_t relays, uint8_t *side,
                        uint8_t *l_mask, uint8_t *c_mask);   /* 0: bypassed */
uint16_t     tun_swr_x100(float fwd_w, float rev_w);
uint16_t     tun_out_swr_x100(float fwd_w, float rev_w);   /* the same from TUN_OUT_MIN_W up; 0 not read */
const char  *tun_result_text(tun_result_t r);
/* fix-133-12: a tune's end in words: "Bypassed: <reason>" when it ended with the relays at bypass (the
 * reason's own ": bypassed" dropped), else the reason's text.  Writes buf (n bytes) and returns it. */
const char  *tun_end_text(tun_result_t r, int bypassed, char *buf, unsigned n);
/* The tuner memory.  pick: the slot tun_recall switches in at hz (-1 none); in_reach: within its reach. */
int          tun_mem_pick(const tun_t *t, uint32_t hz, _Bool *in_reach);
uint32_t     tun_mem_hz(const tun_match_t *m);       /* 0: carried over (anywhere on its band) */
uint32_t     tun_reach_hz(const tun_t *t, uint32_t hz);
/* Store a match for hz: replaces the band's carried-over one or one within reach, else an empty
 * slot, else one of the two closest matches on one band (in reaches).  The slot, or -1. */
int          tun_mem_store(tun_t *t, uint32_t hz, uint8_t side, uint8_t l_mask, uint8_t c_mask, uint16_t swr_x100);
/* Clear one slot, or every one (slot -1).  0: refused (a tune is running, or no tuner). */
_Bool        tun_mem_clear(tun_t *t, int slot);
/* The link's list and clear (tuner-link-mem).  A slot's row: 0 empty (the row zeroed); hz 0 and
 * TUN_ROW_CARRIED for a carried-over match (anywhere on its band). */
#define TUN_ROW_STORED      0x01u
#define TUN_ROW_CARRIED     0x02u
typedef struct { uint8_t flags, band, side, l_mask, c_mask; uint32_t hz; uint16_t swr_x100; } tun_mem_row_t;
_Bool        tun_mem_row(const tun_t *t, unsigned k, tun_mem_row_t *r);
/* A clear of one slot or all (-1), with the reason when refused: keyed (TX on) first, then a tune
 * running (tuning: the glue's tune running or about to start, or the core's), then no tuner. */
enum { TUN_CLR_OK = 0, TUN_CLR_TX = 1, TUN_CLR_TUNING = 2, TUN_CLR_NO_TUNER = 3 };
int          tun_mem_clear_why(tun_t *t, int slot, _Bool keyed, _Bool tuning);
/* The store: 3 ids a slot, slot k's A and B at 2k, 2k+1 and its C at 2 x TUN_MEM_N + k.  A: bits
 * 15-12 the band + 1 (0 empty), 11-10 the side, 9-0 the position; B: inductor bits 7-0, capacitor
 * bits 15-8; C: bits 9-0 the SWR x100, 15-10 the check.  The check: 6 bits of a CRC-16 (CCITT) over
 * k, A, B and the SWR, so a changed word or one written for another slot passes about 1 time in 64. */
uint8_t      tun_mem_check(unsigned k, uint16_t a, uint16_t b, uint16_t swr_x100);
void         tun_mem_encode(const tun_match_t *m, uint16_t v[3]);   /* A, B, C */
_Bool        tun_mem_decode(uint16_t a, uint16_t b, uint16_t c, unsigned k, tun_match_t *m);   /* 0: empty or not valid */
/* Load the ids.  mark 0: today's 12 band records (4 ids a band: stored | side << 8, l | c << 8, the
 * SWR, 0) are carried over in place, band b to slot 2b with that SWR, slot 2b+1 emptied; a band already carried
 * (a power cut half-way) is read as it is.  v is rewritten to the new form: the glue writes the
 * ids that changed, the highest first, then the mark. */
void         tun_mem_load(tun_t *t, uint16_t v[TUN_MEM_IDS], _Bool mark);
void         tun_mem_save(const tun_t *t, uint16_t v[TUN_MEM_IDS]);

/* The TUNE key as the stock's handlers (setup-trace-5, tuner-3): short turns the tuner on and off
 * (off: bypassed; on: the band's stored match); long recalls the band's stored match, or starts a
 * tune when none is stored or it is already in use.  Any press during a tune stops it.  allowed: 0
 * while tunes are held off (the glue's relay hold). */
typedef enum { TUN_KEY_NO_TUNER, TUN_KEY_STOP, TUN_KEY_ON, TUN_KEY_OFF, TUN_KEY_SWEEP, TUN_KEY_SENDING,
               TUN_KEY_RECALL, TUN_KEY_HELD, TUN_KEY_START, TUN_KEY_COUNT } tun_key_t;
typedef struct { uint8_t busy, on, tx, sweep, allowed; } tun_key_in_t;
tun_key_t    tun_key(const tun_t *t, const tun_key_in_t *k, int is_long, uint32_t hz);
const char  *tun_key_text(tun_key_t k);
/* The main view's T, as the stock's: off dim grey, on white, matched (state 1) green, a failed
 * tune grey; none with no tuner. */
typedef enum { TUN_ICON_NONE, TUN_ICON_OFF, TUN_ICON_ON, TUN_ICON_MATCHED, TUN_ICON_FAILED, TUN_ICON_KEYED } tun_icon_t;
tun_icon_t   tun_icon(const tun_t *t, int on);
/* As tun_icon, and keyed 1 while a tune or SWR sweep carrier is keyed (the stock's ts+0x142, UHSDR's
 * ts.tune, in TX): TUN_ICON_KEYED whatever on is, as the stock's 0x08050d00 (tune-ui); none with no tuner. */
tun_icon_t   tun_icon_tx(const tun_t *t, int on, int keyed);
/* 1 while a tune runs: txprotect's swr_tune.  The stock skips its SWR trip for the whole tune; ours
 * trips only over the board's tune limit (txpr_board_t.swr_tune_max, fix-133-tune), its count kept
 * across the tune's key-ups.  The TX timer and every other protection still hold. */
_Bool        tun_swr_trip_held(const tun_t *t);

/* ---- the tune carrier's mode (the stock's key helper, docs/stock-firmware.md tuner bullet) ----
 * The stock saves the mode, sets CW for the tune carrier and puts the mode back after it.  The glue
 * takes the radio's mode here before the tune's TX check (so the check is CW's), sets what take
 * returns, and gives it back at every end: done, failed, refused, stopped, a protection trip, and
 * the power-off save (so the next start-up has the user's mode).  mode and digital are the glue's
 * own numbers; filter 0 is the mode's own (last used) filter. */
typedef struct { uint8_t mode, cw_lsb, digi_lsb, digital; uint16_t filter; uint32_t dial_hz; } tun_radio_t;
typedef struct { tun_radio_t saved; uint8_t held, cw; } tun_modekeep_t;
/* At the tune's start: saves *now; the mode is left as it is until the key-up (no gap in CW while in
 * receive, for PTT or FT8's restore to act in). */
void         tun_mode_arm(tun_modekeep_t *k, const tun_radio_t *now);
/* In the key-up's own tick, the relays settled: 1, *set is cw_mode at the same dial, the sidebands and
 * digital mode as they are, the CW mode's own filter (set it, then key).  0: CW is set already, *set
 * untouched.  -1: not armed, or the dial, band, mode, sides or filter moved since the arm: no key-up,
 * the keeper is empty and nothing needs putting back. */
int          tun_mode_take(tun_modekeep_t *k, const tun_radio_t *now, uint8_t cw_mode, tun_radio_t *set);
/* 1 once per take: *back is the saved radio.  0 when CW was never set.  The keeper is empty after. */
int          tun_mode_give(tun_modekeep_t *k, tun_radio_t *back);
/* 1 while the tune's CW is set: PTT is refused, FT8's restore waits. */
int          tun_mode_cw_held(const tun_modekeep_t *k);
/* 1 when a tune's end must drop the PTT request: the PTT or paddle press that stopped it keys nothing after. */
int          tun_end_drops_ptt(tun_result_t r);

/* ---- the relay planner (the glue drives the expanders) ----------------------
 * A model's latching relays, from its layout's row (tun_rlymap_t; fix-26-5).  The PMR-171's: 20, two coil codes
 * each in one of three 4-bit groups: relays 0-3 in group 0, 4-11 in group 1, 12-19 in group 2.  The stock's codes
 * (docs/hardware-unknowns.md row 45; its table at 0x080e9d44, byte 12i+8): a base
 * per relay, 0 10 8 14 for relays 0-3, 0 2 4 6 12 14 8 10 for relays 4-11 and the
 * same for 12-19; +1 for position 1 in groups 0 and 2, +1 for position 0 in
 * group 1.  A position is the stock's "wanted" value; which one puts an element
 * in is not known (the layout's invert).  The stock's start-up sequence
 * (expander_start_ms) leaves relays 0, 1 and 3 at 1, the rest at 0: the row's start.
 * One coil at a time: a pulse is the stock's whole pulse (the glue's expander_relay_pulse: the code on the
 * group's lines, its strobe low 10 ms, back at rest); the next tick is its end, which writes nothing and puts
 * no code back (fix-104-2: the stock never does, and after start-up the groups' codes 0xB and 0xA are the
 * codes that set relays 11 and 19 to 0).  Only relays whose position
 * differs from the wanted one, or is not known, are pulsed. */
#define TUN_RLY_MAX     32u   /* fix-26-5: a row's relays, at most (one bit each) */
#define TUN_RLY_HOLD_MS 10u
#define TUN_RLY_NO_CODE 0xFFu      /* fix-104-2: a pulse's end (TUN_RLY_RELEASE) writes no code */
struct tun_rlymap {   /* fix-26-5 (#26 review, M3): keyed by model and variant through the layout's row */
    uint8_t  n;                     /* relays, at most TUN_RLY_MAX */
    uint8_t  group[TUN_RLY_MAX];    /* each relay's expander group (expander_relay_wiring) */
    uint8_t  base[TUN_RLY_MAX];     /* its coil code for one position; +1 for the other */
    uint8_t  up0_groups;            /* bit g: in group g the +1 code sets position 0, else position 1 */
    uint32_t start;                 /* positions the start-up sequence leaves, bit = relay */
};
typedef enum { TUN_RLY_NONE, TUN_RLY_PULSE, TUN_RLY_RELEASE } tun_rly_kind_t;
typedef struct { uint8_t kind, group, code, relay, on; } tun_rly_act_t;
typedef struct {
    uint32_t want, latched, known;   /* bit = relay number */
    uint8_t  hold, g;                /* hold: a pulse in group g went out this tick; its end is the next */
    uint32_t pulses, fails;
    uint16_t quiet_ms;               /* fix-83-6: ms since the last coil change (pulse or release), held at 0xFFFF */
    uint32_t safe;                   /* fix-104-1: where every relay goes when a write keeps failing (the bypass) */
    uint8_t  tries, failed;          /* fix-104-1: failed writes in a row; TUN_RLY_OK, _FALLBACK or _DEAD */
    const tun_rlymap_t *map;         /* fix-26-5: the model's relays (tun_layout()->rly); NULL: none driven */
} tun_rly_t;
uint32_t tun_rly_all(const tun_rlymap_t *m);   /* a bit for each of the row's relays; 0 for none */
unsigned tun_rly_group(const tun_rlymap_t *m, unsigned relay);
uint8_t  tun_rly_code(const tun_rlymap_t *m, unsigned relay, unsigned on);   /* the coil code that sets relay to on */
/* The state the start-up sequence leaves: every relay known, at the row's start, so
 * the first move pulses only the relays that differ. */
void     tun_rly_startup(tun_rly_t *r, const tun_rlymap_t *m);
_Bool    tun_rly_busy(const tun_rly_t *r);
/* fix-83-6 (PR #83 review): no key-up of any kind while a relay moves or settles.  tun_rly_age adds dt_ms
 * to the time since the last coil change; tun_rly_quiet is 1 with nothing to move, no coil held and
 * settle_ms since the last change (the tune's own settle, the stock's wait after the relays move). */
void     tun_rly_age(tun_rly_t *r, uint32_t dt_ms);
_Bool    tun_rly_quiet(const tun_rly_t *r, uint16_t settle_ms);
/* fix-83-6 (PR #83 review): the frequency the match is picked by, the one the radio transmits on: the TX dial
 * (in split the TX VFO's), plus XIT unless keyed (keyed, the dial has it already), plus the CW carrier's offset
 * from the dial (0 outside CW).  Clamped to 0..UINT32_MAX. */
uint32_t tun_tx_hz(uint32_t tx_dial_hz, _Bool keyed, int32_t xit_hz, int32_t cw_hz);
/* fix-104-1 (#104 review, points 4 and 6): a write that fails is made again, TUN_RLY_TRIES in a row at most.
 * A release that fails keeps the coil counted as held (released again on the next step; the settle starts
 * only from a release that went out).  After TUN_RLY_TRIES failures the planner gives up: first every relay
 * goes to `safe` (the bypass, TUN_RLY_FALLBACK); when that fails too it stops for good (TUN_RLY_DEAD): no
 * coil is driven again, and nothing is left to move, so no key-up waits on it.  tun_rly_dead stops at once. */
#define TUN_RLY_TRIES 3u
enum { TUN_RLY_OK, TUN_RLY_FALLBACK, TUN_RLY_DEAD };
void     tun_rly_dead(tun_rly_t *r);
/* relay-gate (#227 review; the owner, 21 Dec 2026): the relays' state can't be confirmed: the planner stopped
 * (TUN_RLY_DEAD) with a relay not known, or a relay row's rest write still due (the expander's rest_due).  Every
 * key-up is refused while it holds.  tun_rly_retry sends a stopped planner with a relay not known back to the
 * bypass (TUN_RLY_FALLBACK, TUN_RLY_TRIES tries anew; failing, it stops again); 1 when it did.  The glue calls
 * it at a refused key-up, at most once per TUN_RLY_RETRY_MS.  Every relay: the row's, tun_rly_all(r->map). */
#define TUN_RLY_RETRY_MS 1000u
_Bool    tun_rly_unknown(const tun_rly_t *r, _Bool rest_due);
_Bool    tun_rly_retry(tun_rly_t *r);
/* relay-gate-2 (review-255): the relay part of the glue's key-up gate, ahead of tun_key_gate.  A rest write due
 * refuses on every model, a tuner set up or not (1.1); no tuner: GO; relays not known: UNKNOWN, and a retry
 * round (tun_rly_retry) runs only out of TX, when probe says rows 5 and 6 answer, the first at once and each
 * next one gap ms after the last (TUN_RLY_RETRY_MS, doubled each round up to TUN_RLY_RETRY_MAX_MS: at most
 * TUN_RLY_TRIES failed pulses a round, 2.2); the clock starts only when a round ran (4.1) and is reset once
 * every relay is known.  ON: carry on to the tune's own wait.  relay-rest-hf (the owner, 21 Dec 2026): only on
 * the HF path: vu, the key-up's TX frequency on the V/UHF path (the TX switch's txsw_band, TXSW_VU), keys from its
 * own port, outside the tuner's relays: ON (GO with no tuner set up), a rest due or not, and no retry round. */
#define TUN_RLY_RETRY_MAX_MS 60000u
typedef struct { uint32_t at, gap; uint8_t set; } tun_rly_clk_t;
typedef struct {
    _Bool inited, rest_due, keyed, vu;
    uint32_t now_ms;
    _Bool (*probe)(void *ctx);   /* NULL: no probe */
    void *ctx;
} tun_rly_gate_in_t;
/* ON: on to the key-up wait (tun_key_gate); GO: key now, the tuner holds nothing (V/UHF, no tuner); UNKNOWN: refuse */
enum { TUN_RGATE_ON, TUN_RGATE_GO, TUN_RGATE_UNKNOWN };
unsigned tun_rly_gate(tun_rly_t *r, tun_rly_clk_t *c, const tun_rly_gate_in_t *in);
/* fix-104-1 (#104 review, point 2): the key-up's wait.  GO: key now; WAIT: not yet, the request stays set;
 * LATE: waited limit_ms since the first WAIT: refuse it.  quiet: no relay to move, no coil held, settled;
 * due: the match for the TX frequency is still to be switched in (tun_recall_due).  A wait not asked about
 * for TUN_KEY_GAP_MS ended without a key-up (the request let go): the next ask starts a new one. */
typedef enum { TUN_GATE_GO, TUN_GATE_WAIT, TUN_GATE_LATE } tun_gate_t;
typedef struct { uint32_t t0, last; uint8_t on; } tun_kwait_t;
#define TUN_KEY_GAP_MS   200u
#define TUN_KEY_SPARE_MS 200u
tun_gate_t tun_key_gate(tun_kwait_t *w, uint32_t now_ms, _Bool quiet, _Bool due, uint32_t limit_ms);
/* the wait's limit: every relay moved once (a pulse and its end, one 10 ms tick each), the settle, a spare */
uint32_t tun_key_wait_ms(const tun_rlymap_t *m, uint16_t settle_ms);
/* fix-104-1 (#104 review, points 3 and 5): 1 when the next tick switches in another match: the tuner turned
 * on or off, a new band, a recall asked for, or a dial move to another stored match.  The key-up waits for it
 * (point 3: CAT sets a band and PTT in one pass).  Never during an SWR sweep (point 5): the sweep's dial
 * moves recall nothing, so its key-ups aren't held back. */
typedef struct { uint32_t hz, last_hz; uint8_t on, last_on, band, last_band, recall_req, sweep; } tun_due_in_t;
_Bool    tun_recall_due(const tun_t *t, const tun_due_in_t *d);
/* The next step, at most one per tick: the end of the pulse sent last tick, or the next relay's pulse
 * (allowed 0: only the end).  The glue sends a pulse of act->code in act->group (an end sends nothing:
 * act->code is TUN_RLY_NO_CODE), then reports with tun_rly_done. */
void     tun_rly_step(tun_rly_t *r, _Bool allowed, tun_rly_act_t *act);
void     tun_rly_done(tun_rly_t *r, const tun_rly_act_t *act, _Bool ok);
#endif
