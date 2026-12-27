/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX policy tables.  All ranges in Hz, ends inclusive.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "txpolicy.h"

#define K(x)  ((uint32_t)(x) * 1000u)       /* kHz */
#define M(x)  ((uint32_t)(x) * 1000000u)    /* MHz */
#define N(a)  (sizeof(a) / sizeof((a)[0]))

/* Hardware bound (roadmap 20, docs/reports/tx-bound.md).  The stock picks
 * the TX filter (expander 7 bank: 13 entries, one per filter on the board's
 * TX_FILTER section) and the low-pass relays (expander 3) by frequency alone.
 * Each row is a stretch where the filter picked is clean under the low-pass
 * reading of its label: the frequency is at most the label's top and its
 * second harmonic is above it.  Rows end at a switch point or a label's top.
 * tx-bound narrowed the provisional rows; the owner widened 2 m to 118-174
 * and 330-480 MHz to one row (30 Nov 2026, tx-bound-2).  Compiled in, const,
 * no setter: in the Filters and Regional TX ranges, outside every row TX is
 * refused whatever the other settings say.  txp_hw_path below gives each
 * row's band-pass entries, low-pass settings and PA. */
const txp_range_t txp_hw_bound[] = {
    /* Entry below 2.7 MHz: filter 1.8-2.0 (clean 1.0-2.0). */
    { K(1800),       K(2000),       "1.8-2.0 MHz" },
    /* Entries 2.7-4 and 4-6 MHz: filters 3.5-4.0 and 4.8-5.2. */
    { K(2700),       K(5200),       "2.7-5.2 MHz" },
    /* 60 m channels, above the 4.8-5.2 label: kept because the stock has a
     * 5.332-5.405 MHz band slot (power, bias) sent through that filter, and
     * the second harmonic is far above it.  Report: deviation. */
    { 5330500u,      5406500u,      "60 m" },
    /* Entry 6-9 MHz: filter 7-7.3. */
    { M(6),          K(7300),       "6.0-7.3 MHz" },
    /* Entry 9-16 MHz: filter 13.5-15.3 (30 m and 20 m). */
    { M(9),          K(15300),      "9.0-15.3 MHz" },
    /* Entries 16-24 and 24-45 MHz: filters 17-24 and 24.5-31.7.  Ends below
     * 30 MHz, where the relays move to the filter they use up to 70 MHz, so
     * a 30-35 MHz second harmonic would sit under its cut-off. */
    { M(16),         M(30) - 1u,    "16-30 MHz" },
    /* Entry 45-108 MHz: filter 50-70 (clean 35-70); relays 30-70. */
    { M(45),         M(54),         "45-54 MHz" },
#if TXP_4M_TX
    /* Entry 45-108 MHz again: filter 50-70, its label's top at this row's
     * start (docs/reports/band-4m.md).  From 70 MHz the relays are on setting
     * 7 (table A above 1) or still on 6 (A 1), both with their next switch
     * point at 108 MHz, so the second harmonic (140 MHz) is above it.  The
     * stock's own 70 MHz slots: 70-74 MHz (ITU 2 list), 50-74 (ALL, AIR). */
    { M(70),         K(70500),      "70-70.5 MHz" },
#endif
    /* Entry 108-219 MHz: filter 131-200 (clean 108-200); the stock's VHF/UHF
     * PA band slot starts at 118 MHz, expander 2 selects the VHF side up to
     * 174 MHz.  The owner's widening from 144-148 (30 Nov 2026). */
    { M(118),        M(174),        "118-174 MHz" },
    /* Entry 330-480 MHz: filter 400-480 (clean 330-480); the stock's VHF/UHF
     * PA slot 300-520 MHz.  One row, the owner's widening (30 Nov 2026).  Ends
     * below 480 MHz, where the switch moves to entry 480-700 (no label tied).
     * 300-330 MHz is entry 230-330, which no label is tied to yet. */
    { M(330),        M(480) - 1u,   "330-480 MHz" },
};
const size_t txp_hw_bound_count = N(txp_hw_bound);

/* Bit e: band-pass entry e (rfpath's 13, edges 2.7, 4, 6, 9, 16, 24, 45, 108,
 * 219, 230, 330, 480, 700 MHz); bit k: low-pass setting k (switch points 2.7,
 * 4.6, 8, 15, 22, 30, 70, 108 MHz; table A 1 has no 70).  Same order as the
 * bound.  The PA from tx-bound's PA section: every row below 74 MHz on the HF
 * PA, 118-174 and 330-480 MHz on the VHF/UHF one. */
#define E(e)  (1u << (e))
const txp_path_t txp_hw_path[] = {
    { E(0),          E(0),          TXP_PA_HF },   /* 1.8-2.0   */
    { E(1) | E(2),   E(1) | E(2),   TXP_PA_HF },   /* 2.7-5.2   */
    { E(2),          E(2),          TXP_PA_HF },   /* 60 m      */
    { E(3),          E(2),          TXP_PA_HF },   /* 6.0-7.3   */
    { E(4),          E(3) | E(4),   TXP_PA_HF },   /* 9.0-15.3  */
    { E(5) | E(6),   E(4) | E(5),   TXP_PA_HF },   /* 16-30     */
    { E(7),          E(6),          TXP_PA_HF },   /* 45-54     */
#if TXP_4M_TX
    { E(7),          E(6) | E(7),   TXP_PA_HF },   /* 70-70.5   */
#endif
    { E(8),          0,             TXP_PA_VU },   /* 118-174   */
    { E(11),         0,             TXP_PA_VU },   /* 330-480   */
};
_Static_assert(N(txp_hw_path) == N(txp_hw_bound), "one path per bound row");

/* DMR module TX: the rows of the bound on the module's output path, which
 * isn't traced (tx-bound, DMR TX), so none yet: txp_check_dmr() refuses
 * every frequency.  The DMR job fills them in after a device step. */
const txp_range_t *const txp_dmr_bound = NULL;
const size_t txp_dmr_bound_count = 0;

#define FM_HALF 8000u   /* FM's span either side; the service rows below use it */

/* Occupied width around the TX frequency (defaults chosen for this module). */
const txp_span_t txp_mode_span[TXP_MODE_COUNT] = {
    [TXP_MODE_CW]   = {  200,  200 },
    [TXP_MODE_LSB]  = { 3000,    0 },
    [TXP_MODE_USB]  = {    0, 3000 },
    [TXP_MODE_AM]   = { 5000, 5000 },
    [TXP_MODE_FM]   = { FM_HALF, FM_HALF },
    [TXP_MODE_DIGI] = { 3000, 3000 },
};

/* HF bands common to every plan below (ITU Radio Regulations, Article 5). */
#define HF_30_10 \
    { K(10100), K(10150), "30 m" }, \
    { K(14000), K(14350), "20 m" }, \
    { K(18068), K(18168), "17 m" }, \
    { K(21000), K(21450), "15 m" }, \
    { K(24890), K(24990), "12 m" }, \
    { K(28000), K(29700), "10 m" }

/* 60 m, WRC-15: 5351.5-5366.5 kHz (ITU Radio Regulations, Article 5). */
#define SIXTY_ITU { 5351500u, 5366500u, "60 m" }

/* 60 m in the US and Canada: the band 5351.5-5366.5 kHz, and four channels
 * the sources centre on 5332, 5348, 5373 and 5405 kHz, 2.8 kHz wide (US:
 * 47 CFR 97.303(h), 91 FR 1430; Canada: ISED RBR-4, C21).  Each channel's row
 * runs from its USB carrier, 1.5 kHz below the centre, to 3.0 kHz above the
 * carrier: the width USB has in txp_mode_span. */
#define SIXTY_US_CANADA \
    { 5330500u, 5333500u, "60 m ch 1" }, \
    { 5346500u, 5349500u, "60 m ch 2" }, \
    SIXTY_ITU, \
    { 5371500u, 5374500u, "60 m ch 4" }, \
    { 5403500u, 5406500u, "60 m ch 5" }

/* 60 m, the band and the channels alike: 2.8 kHz at most in the US and Canada (the
 * sources above), which AM with its two sidebands doesn't fit.  FM fits no 60 m row. */
#define R(r)  (1u << (r))
const txp_narrow_t txp_narrow[] = {
    { 5330500u, 5406500u, R(TXP_REGION_CANADA) | R(TXP_REGION_US), R(TXP_MODE_AM) },
};
const size_t txp_narrow_count = N(txp_narrow);

/* The ITU plans hold what the table gives a whole region.  Bands and edges the
 * Regulations give named countries only (6 m up to 54 MHz in Region 1, 70 cm
 * 420-450 MHz) are left out of them; a country's own plan has its own.
 *
 * ITU Region 1: ITU Radio Regulations, Article 5 (edition 2024).  160 m above
 * 1850 kHz is from the IARU Region 1 band plan. */
static const txp_range_t itu1[] = {
    { K(1810),  K(2000),  "160 m" },
    { K(3500),  K(3800),  "80 m" },
    SIXTY_ITU,
    { K(7000),  K(7200),  "40 m" },
    HF_30_10,
    { M(50),    M(52),    "6 m" },      /* WRC-19 allocation, 50-52 MHz */
    { M(70),    K(70500), "4 m" },      /* IARU Region 1 VHF Handbook 10.03, 70.0-70.5 MHz band plan */
    { M(144),   M(146),   "2 m" },
    { M(430),   M(440),   "70 cm" },
};

/* ITU Region 2: ITU Radio Regulations, Article 5 (edition 2024). */
static const txp_range_t itu2[] = {
    { K(1800),  K(2000),  "160 m" },
    { K(3500),  K(4000),  "80 m" },
    SIXTY_ITU,
    { K(7000),  K(7300),  "40 m" },
    HF_30_10,
    { M(50),    M(54),    "6 m" },
    { M(144),   M(148),   "2 m" },
    { M(220),   M(225),   "1.25 m" },
    { M(430),   M(440),   "70 cm" },
};

/* ITU Region 3: ITU Radio Regulations, Article 5 (edition 2024). */
static const txp_range_t itu3[] = {
    { K(1800),  K(2000),  "160 m" },
    { K(3500),  K(3900),  "80 m" },
    SIXTY_ITU,
    { K(7000),  K(7200),  "40 m" },
    HF_30_10,
    { M(50),    M(54),    "6 m" },
    { M(144),   M(148),   "2 m" },
    { M(430),   M(440),   "70 cm" },
};

/* Canada: ISED RBR-4, Standards for the Operation of Radio Stations in the
 * Amateur Radio Service (bands table).  Whole bands, no qualification
 * sub-bands. */
static const txp_range_t canada[] = {
    { K(1800),  K(2000),  "160 m" },
    { K(3500),  K(4000),  "80 m" },
    SIXTY_US_CANADA,
    { K(7000),  K(7300),  "40 m" },
    HF_30_10,
    { M(50),    M(54),    "6 m" },
    { M(144),   M(148),   "2 m" },
    { M(219),   M(220),   "1.25 m low" },
    { M(222),   M(225),   "1.25 m" },
    { M(430),   M(450),   "70 cm" },
};

/* United States: 47 CFR 97.301 (bands) and 97.303 (60 m; 219-220 MHz).  Whole bands, no licence-class sub-bands. */
static const txp_range_t us[] = {
    { K(1800),  K(2000),  "160 m" },
    { K(3500),  K(4000),  "80 m" },
    SIXTY_US_CANADA,
    { K(7000),  K(7300),  "40 m" },
    HF_30_10,
    { M(50),    M(54),    "6 m" },
    { M(144),   M(148),   "2 m" },
    { M(219),   M(220),   "1.25 m low" },
    { M(222),   M(225),   "1.25 m" },
    { M(420),   M(450),   "70 cm" },
};

const txp_plan_t txp_plans[TXP_REGION_COUNT] = {
    [TXP_REGION_NONE]   = { "None",         NULL,   0 },
    [TXP_REGION_ITU1]   = { "ITU Region 1", itu1,   N(itu1) },
    [TXP_REGION_ITU2]   = { "ITU Region 2", itu2,   N(itu2) },
    [TXP_REGION_ITU3]   = { "ITU Region 3", itu3,   N(itu3) },
    [TXP_REGION_CANADA] = { "Canada",       canada, N(canada) },
    [TXP_REGION_US]     = { "United States", us,    N(us) },
};

/* Services Regional allows besides the ham bands.  Each row runs from a
 * service's first channel to its last, in Hz, as firmware/chansets/chansets.c
 * gives them for the region, with FM's span either side, so every channel of
 * the set fits in FM or AM (test_chansets checks the two agree).  Two have no
 * channel set: PMR446, 16 channels, 446.00625-446.19375 MHz (ECC/DEC/(15)05),
 * and UHF CB, 476.425-477.4125 MHz (Australia's CB class licence 2025, New
 * Zealand's CB notice of 2 June 2011).  Marine starts at channel 60, 156.025
 * MHz (ITU Appendix 18), in the US at channel 01A, 156.050 (47 CFR 80.371,
 * 80.373).  FRS/GMRS at 467 MHz: in Canada channels 8-14 (RSS-210, Annex E).
 * Every row sits inside a row of the hardware bound, which is checked first. */
#define CH(first, last, name) { (first) - FM_HALF, (last) + FM_HALF, name }
#define SVC_CB     CH(26965000u, 27405000u, "CB")              /* channels 1-40 */
#define SVC_MURS   CH(151820000u, 151940000u, "MURS 1-3"), \
                   CH(154570000u, 154600000u, "MURS 4-5")
#define SVC_MARINE CH(156025000u, 157425000u, "Marine ship")   /* 60-88, 01-28 ship TX */
#define SVC_FRS_462 CH(462550000u, 462725000u, "FRS/GMRS 462")
#define SVC_FRS_467 CH(467550000u, 467725000u, "FRS/GMRS 467")  /* FRS 8-14, GMRS inputs */

static const txp_range_t svc_itu1[]  = { SVC_CB, SVC_MARINE,
                                         CH(446006250u, 446193750u, "PMR446") };
static const txp_range_t svc_itu2[]  = { SVC_CB, SVC_MURS, SVC_MARINE, SVC_FRS_462, SVC_FRS_467 };
static const txp_range_t svc_itu3[]  = { SVC_CB, SVC_MARINE, CH(476425000u, 477412500u, "UHF CB") };
static const txp_range_t svc_us[]    = { SVC_CB, SVC_MURS, CH(156050000u, 157425000u, "Marine ship"),
                                         SVC_FRS_462, SVC_FRS_467 };
static const txp_range_t svc_canada[] = { SVC_CB, SVC_MARINE, SVC_FRS_462,
                                          CH(467562500u, 467712500u, "FRS/GMRS 467") };

const txp_plan_t txp_services[TXP_REGION_COUNT] = {
    [TXP_REGION_NONE]   = { "None",          NULL,       0 },
    [TXP_REGION_ITU1]   = { "ITU Region 1",  svc_itu1,   N(svc_itu1) },
    [TXP_REGION_ITU2]   = { "ITU Region 2",  svc_itu2,   N(svc_itu2) },
    [TXP_REGION_ITU3]   = { "ITU Region 3",  svc_itu3,   N(svc_itu3) },
    [TXP_REGION_CANADA] = { "Canada",        svc_canada, N(svc_canada) },
    [TXP_REGION_US]     = { "United States", svc_us,     N(svc_us) },
};
