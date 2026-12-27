# settings-trace-2: SPLIT long, A-CALL, the VSWR scan, HAM_AERA and settings-trace's leftovers

Static reading of the SWD backup's app (`0x08020000`), no device, no build, no fork change. Confidence: high (read in the code), medium (one anchor or a guess at an API), low (guess). Defaults are the code's; no values from this unit.

## Commits

- (running) this report.

## 1. SPLIT long: the FM_SET dialog (high unless marked)

Dialog array `0x080ecea4` (9 widgets, all text), created at `0x08093244` with callback `0x08090ad0`, handle in `0x24060030`; widget handles at `0x24060010`. Open while `ts+0x60` bit 10 is set; the step handler `0x0804e4f8` reads the encoder deltas at `0x24034014`: the first moves the row (`ts+0x5c4`, 0-3), the second steps the row's value, one unit per detent. Refresh: `0x0804c88c(row, highlight)`.

| Row | Field | Range, step | Default | Shown | Saved (id, def, min, max) | UHSDR match |
|---|---|---|---|---|---|---|
| T-CTSS | `ts+0x22c` = UHSDR's `fm_subaudible_tone_gen_select` | 0-56, 1, clamps at the ends | 0 (off) | `<%d.%01dHz>` from the tone table, `< OFF >` at 0 | 302, 0, 0-56 | same field, id, table (`NUM_SUBAUDIBLE_TONES` 56) |
| R-CTSS | `ts+0x23c` = `fm_subaudible_tone_det_select` | 0-56, 1, clamps | 0 | as T-CTSS | 307, 0, 0-56 | same |
| L-Voice | `ts+0x230` = `fm_tone_burst_mode` | 0-2, 1, wraps | 0 | `<%lu Hz>` from {0, 1750, 2135}, `< OFF >` at 0 | 303, 0, 0-2 | same field, id, table |
| L-Time | `ts+0x238` (u16, the stock's own; UHSDR has `fm_sql_threshold` u8 there) | 50-300, 1, wraps | 100 | `< %d ms>` | 483, 100, 50-200 | none: UHSDR's fixed `FM_TONE_BURST_DURATION` (100) |

- T-CTSS and R-CTSS call the stock's copies of UHSDR's tone set-up (`0x08034b44`, `0x08034b64`); the shown value is the computed frequency in `ads.fm_conf` (`0x240051a0+0x28`, `+0x40`). Index 56 reads one past the 56-entry table (a 0.0 entry), so the top step shows 0.0 Hz (medium).
- L-Time is the burst's length: on a burst, `0x08051b02` sets `fm_tone_burst_timing` (`ts+0x234`) = `ts.sysclock` + L-Time, where UHSDR adds its constant 100. `sysclock` counts 10 ms (settings-trace's AUTO-SLEEP: 1000 ticks per 10 s), so the label "ms" is wrong by ten: the default 100 is 1 s, as UHSDR's (medium; a device run would confirm).
- The menu allows up to 300 but the saved entry clamps at 200: a value over 200 does not survive a restart as set (medium: the load's handling of an out-of-range value not read).
- The four values are also copied into a per-VFO or channel record (`0x08050f48`: +0x58, +0x5c, +0x60, +0x62) and into an outside packet's bytes 0x17-0x1a (`0x0804a968`, L-Time cut to one byte) (medium).
- Fork change: T-CTSS, R-CTSS and L-Voice are UHSDR's own; add L-Time as a new id (not 483 unless it is free upstream) and use it in place of `FM_TONE_BURST_DURATION`, in 10 ms units, with a correct label.

## 2. A-CALL (medium unless marked)

- Dialog `0x080eca60` (13 widgets, title "AutoCall"), callback `0x08092154`: four edit fields 0x8b2-0x8b5 (shown "INPUT" when empty), checkboxes KEY1-KEY4 0x8b6-0x8b9, spinboxes COUNT 0x8ba (1, 1-1000) and DELAY 0x8bb (5, 1-100) (high). Row cursor `0x24033dd0`, 0-5; the encoder steps COUNT 1-999 and DELAY 1-60, both wrapping.
- Texts: slots of 100 bytes from `ts+0x29a` (slot i at +100 i; a first byte 0 or 0xff means empty). They are written by an outside command (a 256-byte buffer at `0x24033eee` with the slot number after it, `0x0804ba12`), not typed on the radio; the dialog only shows them. No config entry points at the slots: if they persist, it is by another path (not traced).
- Saved: COUNT `0x24033ff2` id 492 (1, 0-99), DELAY `0x24033ff0` id 493 (3, 1-60) (high). The saved ranges disagree with the dialog's (COUNT 1000 does not survive a restart).
- Send (`0x08050352`): active slot `ts+0x299`; in CW (mode 2) the text goes to the stock's character buffer (`0x08037b38`) and the keyer sends it; in DIGI with RTTY or BPSK selected (`ts+0x1a6` 1 or 2) the same buffer feeds the digital encoder; any other mode gives an error message (`0x8050244`, code 0x3e). The repeat engine at `0x0803760e` counts COUNT down with DELAY between sends (low: units read as seconds from the label, not from the code). No voice message path found.
- UHSDR match: none for stored messages; the CW and RTTY transmit buffers are UHSDR's. Fork change: 4 text slots with new ids, COUNT and DELAY with new ids and one range each, a send path into the CW and RTTY buffers.

## 3. VSWR scan (partly; TX side, described only)

- Dialog `0x080ec5f0` (callback `0x080900f4`): an emWin graph titled "VSWR / FREQ", text fields for the band ends, F: (MHz, 3 decimals) and VSWR: (1 decimal), buttons BAND, Marker, START (high).
- The scan runs in the main loop (`0x08057306`): while `ts+0x5be` is set and the calibration-screen selector `0x24017014` byte 0 is 1 (the VSWR/FREQ sweep is itself a cal page; this is not a keyed flag — V3.7.6 read, `stock-unknowns-2026-12.md`, medium) it shows the frequency and the float SWR, plots a point, then steps. BAND walks the region's band table (`0x240003e4`, the one HAM_AERA picks). Power, step size, dwell and the stop condition: not traced. Nothing saved found.

## 4. HAM_AERA (TX side, described only; medium)

`ts+0x5bd` indexes a 5-entry table at `0x080e619c` (pointer to a 72-byte band table in RAM, likely 9 bands of start and end, plus a name pointer) and the pick goes to `0x240003e4`, which the band keys and the VSWR scan read. Whether it also limits TX, and how it works with OUT-BAND-EN and TX-EN: not traced. UHSDR match: ours, Configuration › Region (`docs/reports/tx-policy.md`); compare the five tables with our region rule.

## Commits and checks

- `d0f9c18` FM_SET; `8a0405b` § 3 cells; the next report commit: A-CALL, VSWR scan, HAM_AERA, checks. § 3 cells: SPLIT long (2 rows), A-CALL (3), VSWR scan (1). Gap 3 is not settled and is unchanged.
- Checks on `bc2e725`: `make -C firmware check test` exit 0, every suite passing, 0 failures; si5351 and flash store skipped (no `uhsdr/` in this worktree), as on the base.

## What a device run would confirm

1. L-Time's unit (a 100 setting gives a 1 s burst). 2. L-Time above 200 and COUNT above 99 after a restart. 3. A-CALL sends in CW and RTTY, the repeat and DELAY's unit. 4. The VSWR scan's power, step and dwell (on a dummy load, with the owner's OK).

## Fork change list (these items, whole)

L-Time as a new id, in 10 ms units, replacing `FM_TONE_BURST_DURATION`, labelled right; T-CTSS, R-CTSS and L-Voice need no change (UHSDR's fields, ids and tables; keep index 56 off the end of the table); A-CALL: 4 text slots, COUNT, DELAY (new ids), an outside command to set the texts, a send path into the CW and RTTY buffers with the repeat; VSWR scan: described only, nothing to carry until traced.

## Next

Not done (out of calls): the VSWR scan's power, step, dwell and stop; HAM_AERA's band tables (find their flash init) and any TX check on `ts+0x5bd` (readers at `0x08043ade`, `0x08045ae4`); TX-EN's date stamp; VOX source and hang; PA steps (gap 3); the PWM tick rate; GPS_TRANS's port (`0x0803a768`); CAT 0x0B byte 11 (`0x0804ec90`); Factory Reset (`0x080499a0`: whether it erases sector 14, 15 or the EEPROM). Next step: a settings-trace-3 job of about 45 calls on that list, starting at `0x080499a0`.
