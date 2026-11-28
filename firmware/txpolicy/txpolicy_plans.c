/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: TX policy tables.  All ranges in Hz, ends inclusive.
 * Copyright (C) 2026  PMR-171 open-firmware project
 */
#include "txpolicy.h"

#define K(x)  ((uint32_t)(x) * 1000u)       /* kHz */
#define M(x)  ((uint32_t)(x) * 1000000u)    /* MHz */
#define N(a)  (sizeof(a) / sizeof((a)[0]))

/* Hardware bound.  PROVISIONAL until the PA limits are read (roadmap 20).
 * Each row is the manual's TX coverage (manual p. 3, docs/stock-firmware.md:
 * "transmit 160 m-70 cm amateur bands", plus the 300-400 MHz band added in
 * 2024) cut to where a filter exists (docs/reports/rf-switch.md, Filter
 * edges).  Compiled in, const, no setter: outside every row TX is refused
 * whatever the settings say. */
const txp_range_t txp_hw_bound[] = {
    /* 160 m to 6 m.  Low-pass relays on expander 3 switch at 2.7, 4.6, 8, 15,
     * 22, 30, 70 MHz (70 on one variant; 30-108 MHz shares a relay on the
     * other); band-pass edges 2.7-45 MHz.  Provisional. */
    { M(1) + K(800), M(54),  "1.8-54 MHz" },
    /* 2 m.  Band-pass entry 108-219 MHz; the low-pass relays stop at 108 MHz.
     * Provisional. */
    { M(144),        M(148), "144-148 MHz" },
    /* 300-400 MHz (stock 2024 addition).  Band-pass entries 230-330 and
     * 330-480 MHz.  Provisional. */
    { M(300),        M(400), "300-400 MHz" },
    /* 70 cm.  Band-pass entry 330-480 MHz.  Provisional. */
    { M(420),        M(450), "420-450 MHz" },
};
const size_t txp_hw_bound_count = N(txp_hw_bound);

/* Occupied width around the TX frequency (defaults chosen for this module). */
const txp_span_t txp_mode_span[TXP_MODE_COUNT] = {
    [TXP_MODE_CW]   = {  200,  200 },
    [TXP_MODE_LSB]  = { 3000,    0 },
    [TXP_MODE_USB]  = {    0, 3000 },
    [TXP_MODE_AM]   = { 5000, 5000 },
    [TXP_MODE_FM]   = { 8000, 8000 },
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

/* 60 m, five 2.8 kHz channels centred on 5332, 5348, 5358.5, 5373 and
 * 5405 kHz (US: 47 CFR 97.303(h); Canada: ISED RBR-4). */
#define SIXTY_CHANNELS \
    { 5330600u, 5333400u, "60 m ch 1" }, \
    { 5346600u, 5349400u, "60 m ch 2" }, \
    { 5357100u, 5359900u, "60 m ch 3" }, \
    { 5371600u, 5374400u, "60 m ch 4" }, \
    { 5403600u, 5406400u, "60 m ch 5" }

/* ITU Region 1: ITU Radio Regulations, Article 5 (edition 2024), with the
 * band edges of the IARU Region 1 band plans for 160 m. */
static const txp_range_t itu1[] = {
    { K(1810),  K(2000),  "160 m" },
    { K(3500),  K(3800),  "80 m" },
    SIXTY_ITU,
    { K(7000),  K(7200),  "40 m" },
    HF_30_10,
    { M(50),    M(52),    "6 m" },      /* WRC-19 allocation, 50-52 MHz */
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
    { K(7000),  K(7300),  "40 m" },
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
    SIXTY_CHANNELS,
    { K(7000),  K(7300),  "40 m" },
    HF_30_10,
    { M(50),    M(54),    "6 m" },
    { M(144),   M(148),   "2 m" },
    { M(220),   M(225),   "1.25 m" },
    { M(430),   M(450),   "70 cm" },
};

/* United States: 47 CFR 97.301 (bands) and 97.303 (60 m channels; 219-220
 * MHz).  Whole bands, no licence-class sub-bands. */
static const txp_range_t us[] = {
    { K(1800),  K(2000),  "160 m" },
    { K(3500),  K(4000),  "80 m" },
    SIXTY_CHANNELS,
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
