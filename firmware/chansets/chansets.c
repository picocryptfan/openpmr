/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171 open firmware: the ready-made channel sets of earlier builds (see chansets.h).
 * Copyright (C) 2026  PMR-171 open-firmware project
 *
 * Plans: CB, the 40-channel 27 MHz plan; marine, ITU-R Appendix 18 with the
 * US and Canadian simplex "A" channels; weather, the NOAA and Environment Canada
 * channels; 2 m and 70 cm, the IARU Region 1 and North American band plans;
 * FRS, GMRS and MURS, the FCC part 95 channels (1-22 also Canada's, RSS-210).
 */
#include "chansets.h"
#include "cat_proto.h"
#include "txpolicy.h"
#include <stdio.h>
#include <string.h>

const struct chansets_block chansets_blocks[CHANSETS_BLOCKS] = {
    { CHANSETS_CB_FIRST, CHANSETS_CB_SLOTS },
    { CHANSETS_MARINE_FIRST, CHANSETS_MARINE_SLOTS },
    { CHANSETS_HAM_FIRST, CHANSETS_HAM_SLOTS },
    { CHANSETS_MURS_FIRST, CHANSETS_MURS_SLOTS },
    { CHANSETS_FRS_FIRST, CHANSETS_FRS_SLOTS },
};

/* CB channels 1-40, kHz: 23 sits above 24 and 25 */
static const uint16_t cb_khz[40] = {
    26965, 26975, 26985, 27005, 27015, 27025, 27035, 27055, 27065, 27075,
    27085, 27105, 27115, 27125, 27135, 27155, 27165, 27175, 27185, 27205,
    27215, 27225, 27255, 27235, 27245, 27265, 27275, 27285, 27295, 27305,
    27315, 27325, 27335, 27345, 27355, 27365, 27375, 27385, 27395, 27405,
};

/* ITU duplex channels (ship TX 4.6 MHz below the coast); the rest are simplex */
static int marine_duplex(unsigned n)
{
    return (n >= 1 && n <= 5) || n == 7 || (n >= 18 && n <= 28)
        || (n >= 60 && n <= 66) || (n >= 78 && n <= 86);
}

/* the US and Canadian "A" channels: simplex on the ship's frequency. Canada's differ in five
 * (the Coast Guard's Radio Aids to Marine Navigation 2026): 04A and 62A, but 01, 03 and 23 duplex */
static int marine_a(unsigned n, uint8_t region)
{
    if (region == TXP_REGION_CANADA && (n == 1 || n == 3 || n == 4 || n == 23 || n == 62))
        return n == 4 || n == 62;
    static const uint8_t a[] = { 1, 3, 5, 7, 18, 19, 21, 22, 23, 61, 63, 64, 65, 66,
                                 78, 79, 80, 81, 82, 83, 88 };
    for (unsigned i = 0; i < sizeof a; i++)
        if (a[i] == n)
            return 1;
    return 0;
}

/* FRS and GMRS 1-22, Hz: 1-7 and 15-22 at 462 MHz, 8-14 at 467 MHz */
static const uint32_t frs_hz[22] = {
    462562500, 462587500, 462612500, 462637500, 462662500, 462687500, 462712500,
    467562500, 467587500, 467612500, 467637500, 467662500, 467687500, 467712500,
    462550000, 462575000, 462600000, 462625000, 462650000, 462675000, 462700000, 462725000,
};

/* MURS 1-5, kHz */
static const uint32_t murs_khz[5] = { 151820, 151880, 151940, 154570, 154600 };

/* WX1-WX7, kHz */
static const uint32_t wx_khz[7] = { 162550, 162400, 162475, 162425, 162450, 162500, 162525 };

/* 2 m and 70 cm: list 1 ITU 2, Canada and US; list 2 ITU 1; 3 both */
static const struct { uint8_t off, list, mode; uint32_t khz; const char *name; } ham[] = {
    {  0, 1, CAT_M_WFM, 146520, "146.520 CALL" },
    {  1, 1, CAT_M_WFM, 146550, "146.550 FM" },
    {  2, 1, CAT_M_WFM, 146580, "146.580 FM" },
    {  3, 1, CAT_M_WFM, 446000, "446.000 CALL" },
    {  4, 1, CAT_M_WFM, 446500, "446.500 FM" },
    {  5, 1, CAT_M_USB, 144200, "144.200 SSB" },
    {  6, 1, CAT_M_USB, 432100, "432.100 SSB" },
    {  7, 1, CAT_M_WFM, 144390, "144.390 APRS" },
    {  8, 2, CAT_M_WFM, 145500, "145.500 CALL" },
    {  9, 2, CAT_M_WFM, 145525, "145.525 FM" },
    { 10, 2, CAT_M_WFM, 145550, "145.550 FM" },
    { 11, 2, CAT_M_WFM, 433500, "433.500 CALL" },
    { 12, 2, CAT_M_WFM, 433450, "433.450 FM" },
    { 13, 2, CAT_M_USB, 144300, "144.300 SSB" },
    { 14, 2, CAT_M_USB, 432200, "432.200 SSB" },
    { 15, 2, CAT_M_WFM, 144800, "144.800 APRS" },
    { 16, 3, CAT_M_WFM, 145800, "145.800 ISS" },
};

static void fill(struct chansets_entry *e, const char *name, uint32_t rx_khz, uint32_t tx_khz,
                 uint8_t mode)
{
    memset(e, 0, sizeof *e);
    snprintf(e->name, sizeof e->name, "%s", name);
    e->rx_hz = rx_khz * 1000u;
    e->tx_hz = tx_khz * 1000u;
    e->mode = mode;
}

static int marine_at(uint8_t region, unsigned off, struct chansets_entry *e)
{
    const int na = region == TXP_REGION_CANADA || region == TXP_REGION_US;
    const int wx = na || region == TXP_REGION_NONE;
    char name[CHAN_NAME_LEN + 1];
    if (off >= 59 && off < 66) {
        if (!wx)
            return 0;
        snprintf(name, sizeof name, "WX%u", off - 58);
        fill(e, name, wx_khz[off - 59], wx_khz[off - 59], CAT_M_WFM);
        return 1;
    }
    if (off == 57 || off == 58) {                /* AIS 1 and 2 */
        const uint32_t k = off == 57 ? 161975u : 162025u;
        fill(e, off == 57 ? "MARINE 87B" : "MARINE 88B", k, k, CAT_M_WFM);
        return 1;
    }
    if (off > 56)
        return 0;
    const unsigned n = off < 28 ? off + 1 : off + 32;   /* 01-28, then 60-88 */
    if (n == 60 && region == TXP_REGION_US)
        return 0;                                /* not on the US lists (47 CFR 80.371, 80.373) */
    const uint32_t ship = n <= 28 ? 156000u + 50u * n : 156025u + 50u * (n - 60);
    const int a = na && marine_a(n, region);
    if ((n == 27 || n == 28) && !na) {           /* one frequency since the ITU's current Appendix 18 */
        snprintf(name, sizeof name, "MARINE 10%u", n);
        fill(e, name, ship, ship, CAT_M_WFM);
        return 1;
    }
    snprintf(name, sizeof name, "MARINE %02u%s", n, a ? "A" : "");
    const uint32_t rx = marine_duplex(n) && !a ? ship + 4600u : ship;
    fill(e, name, rx, ship, CAT_M_WFM);
    return 1;
}

int chansets_entry_at(uint8_t region, uint16_t slot, struct chansets_entry *e)
{
    if (region >= TXP_REGION_COUNT)
        region = TXP_REGION_NONE;
    if (slot >= CHANSETS_CB_FIRST && slot < CHANSETS_CB_FIRST + CHANSETS_CB_SLOTS) {
        const unsigned n = slot - CHANSETS_CB_FIRST + 1u;
        char name[CHAN_NAME_LEN + 1];
        snprintf(name, sizeof name, "CB %02u", n);
        fill(e, name, cb_khz[n - 1], cb_khz[n - 1], region == TXP_REGION_ITU1 ? CAT_M_NFM : CAT_M_AM);
        return 1;
    }
    if (slot >= CHANSETS_MARINE_FIRST && slot < CHANSETS_MARINE_FIRST + CHANSETS_MARINE_SLOTS)
        return marine_at(region, slot - CHANSETS_MARINE_FIRST, e);
    if (slot >= CHANSETS_HAM_FIRST && slot < CHANSETS_HAM_FIRST + CHANSETS_HAM_SLOTS) {
        const uint8_t want = region == TXP_REGION_ITU1 ? 2u
                           : region == TXP_REGION_NONE || region == TXP_REGION_ITU3 ? 3u : 1u;
        for (unsigned i = 0; i < sizeof ham / sizeof ham[0]; i++)
            if (ham[i].off == slot - CHANSETS_HAM_FIRST && (ham[i].list & want)) {
                fill(e, ham[i].name, ham[i].khz, ham[i].khz, ham[i].mode);
                return 1;
            }
        return 0;
    }
    const int us = region == TXP_REGION_US || region == TXP_REGION_ITU2 || region == TXP_REGION_NONE;
    char name[CHAN_NAME_LEN + 1];
    if (slot >= CHANSETS_MURS_FIRST && slot < CHANSETS_MURS_FIRST + 5u && us) {
        const unsigned n = slot - CHANSETS_MURS_FIRST + 1u;   /* 1-3 narrow, 4-5 wide */
        snprintf(name, sizeof name, "MURS %u", n);
        fill(e, name, murs_khz[n - 1], murs_khz[n - 1], n <= 3 ? CAT_M_NFM : CAT_M_WFM);
        return 1;
    }
    if (slot >= CHANSETS_FRS_FIRST && slot < CHANSETS_FRS_FIRST + CHANSETS_FRS_SLOTS
        && (us || region == TXP_REGION_CANADA)) {
        const unsigned off = slot - CHANSETS_FRS_FIRST;
        if (off < 22) {                    /* FRS: narrow, as every FRS radio */
            snprintf(name, sizeof name, "FRS %02u", off + 1u);
            fill(e, name, 0, 0, CAT_M_NFM);
            e->rx_hz = e->tx_hz = frs_hz[off];
        } else {                           /* GMRS repeater: output 15-22, input 5 MHz up; not in Canada */
            if (!us)
                return 0;
            snprintf(name, sizeof name, "GMRS %02uR", off - 7u);
            fill(e, name, 0, 0, CAT_M_WFM);
            e->rx_hz = frs_hz[off - 8u];
            e->tx_hz = e->rx_hz + 5000000u;
        }
        return 1;
    }
    return 0;
}

int chansets_untouched(uint16_t slot)
{
    const chan_record_t *r = chan_get(slot);
    if (!r || r->rx_hz == 0 || r->rx_hz == 0xFFFFFFFFu)
        return 0;
    chan_record_t is = *r;
    is._pre[0x24] = is._pre[0x25] = 0;                         /* its number and band: the store's and the manager's, not the user's */
    is.band = 0;
    uint8_t ext[CHAN_EXT_SIZE];
    if (chan_get_ext(slot, ext) == 0)
        for (unsigned i = 1; i < sizeof ext; i++)              /* byte 0 is the layout; all else 0 is all as the VFO */
            if (ext[i])
                return 0;
    for (uint8_t region = 0; region < TXP_REGION_COUNT; region++) {
        struct chansets_entry e;
        if (!chansets_entry_at(region, slot, &e))
            continue;
        chan_record_t was;
        memset(&was, 0, sizeof was);
        memcpy(was.name, e.name, CHAN_NAME_LEN);               /* NUL padded, no terminator past 12 */
        was.rx_hz = e.rx_hz;
        was.tx_hz = e.tx_hz;
        was.rx_mode = was.tx_mode = e.mode;
        was.flags = e.rx_hz != e.tx_hz ? CHAN_FLAG_SPLIT : 0u;  /* as chan_write_record sets it */
        if (memcmp(&is, &was, sizeof is) == 0)
            return 1;
    }
    return 0;
}

void chansets_clear(int run, const struct chansets_scan *scan, struct chansets_count *c)
{
    static const chan_record_t none;
    c->cleared = c->left = 0;
    c->scan = 0;
    for (unsigned b = 0; b < CHANSETS_BLOCKS; b++)
        for (uint16_t s = chansets_blocks[b].first; s < chansets_blocks[b].first + chansets_blocks[b].slots; s++) {
            if (!chansets_untouched(s))
                continue;
            if (!run || chan_write_record(s, &none) != 0) {
                c->left++;
                continue;
            }
            c->cleared++;
            if (scan && scan->prio == s + 1u)
                c->scan |= CHANSETS_PRIO;
            if (scan && s + 1u < CHAN_COUNT && (scan->from == s + 1u || scan->to == s + 1u))
                c->scan |= CHANSETS_END;
        }
}

void chansets_text(int run, const struct chansets_count *c, char t[CHANSETS_TEXT])
{
    const unsigned n = c->cleared, l = c->left;
    if (run && l)
        snprintf(t, CHANSETS_TEXT, "Cleared %u of %u: try again", n, n + l);
    else if (run && n && c->scan)
        snprintf(t, CHANSETS_TEXT, "Cleared %u, %s too", n, c->scan == CHANSETS_PRIO ? "priority one"
                 : c->scan == CHANSETS_END ? "a Scan end" : "Scan channels");
    else if (run && n)
        snprintf(t, CHANSETS_TEXT, "Cleared %u channel%s", n, n == 1u ? "" : "s");
    else if (l)
        snprintf(t, CHANSETS_TEXT, "Clears %u channel%s, yours stay", l, l == 1u ? "" : "s");
    else
        snprintf(t, CHANSETS_TEXT, "No old set channels to clear");
}
