/* SPDX-License-Identifier: GPL-3.0-or-later */
/* fwrescue: see fwrescue.h. */
#include <stddef.h>
#include "fwrescue.h"
#include "fwwriter.h"
#include "startcount.h"

static const char *const rows[FWR_ROWS] = {
    "OPENPMR RESCUE",
    "3 STARTS IN A ROW CRASHED",
    "CONNECT USB AND THE APP,",
    "OR RUN PMR171 FW UPDATE",
    "NORMAL START IN 5:00",          /* fwr_count from the first pass */
    "OR HOLD POWER 3 S, THEN ON",
    "TX IS OFF",
};

const char *fwr_row(unsigned row, uint32_t fault_pc, int tx_off, char buf[FWR_COLS + 1u])
{
    static const char at[] = ". FAULT ";
    size_t n = 0;
    if (row >= FWR_ROWS) return "";
    if (row == FWR_ROWS - 1u && !tx_off) return "TX OFF NOT CONFIRMED";
    if (row != FWR_ROWS - 1u || fault_pc == 0) return rows[row];
    for (const char *s = rows[row]; *s; s++) buf[n++] = *s;
    for (const char *s = at; *s; s++) buf[n++] = *s;
    for (int i = 28; i >= 0; i -= 4) buf[n++] = "0123456789ABCDEF"[(fault_pc >> i) & 15u];
    buf[n] = 0;
    return buf;
}

uint32_t fwr_left_s(uint8_t openings, uint32_t quiet_ms)
{
    const uint32_t n = openings == 0 ? 1u : openings > SC_OPENINGS ? SC_OPENINGS : openings, wait = n * FWR_WAIT_MS;
    return quiet_ms >= wait ? 0u : (wait - quiet_ms + 999u) / 1000u;
}

const char *fwr_count(uint32_t left_s, char buf[FWR_COLS + 1u])
{
    const uint32_t m = left_s / 60u, s = left_s % 60u;
    size_t n = 0;
    for (const char *p = "NORMAL START IN "; *p; p++) buf[n++] = *p;
    if (m >= 10u) buf[n++] = (char)('0' + m / 10u % 10u);
    buf[n++] = (char)('0' + m % 10u);
    buf[n++] = ':';
    buf[n++] = (char)('0' + s / 10u);
    buf[n++] = (char)('0' + s % 10u);
    buf[n] = 0;
    return buf;
}

/* The stock's conversion with the unit's battery calibration at its nominal 100: the rescue doesn't read the serial
 * EEPROM that holds it. On a unit with another calibration the true supply is (cal + 900) / 1000 of this reading's:
 * close enough for the 11.0 V floor, the only use here. */
uint16_t fwr_supply_mv(uint32_t count)
{
    return count > 4095u ? 0u : (uint16_t)(count * 52500u / 4096u);
}

int fwr_may_switch_off(uint8_t state) { return state == FW_S_IDLE; }
