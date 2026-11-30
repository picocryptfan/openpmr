# save-trigger-2: a save that keeps the radio running, the power-off's end, and the calibration in RAM

Agent: pmr171-dev, Opus high (it decides what the owner does to a radio whose calibration is in that chip). Call budget 20, hard: about 14 for reading, the last 6 for the report. Written 30 Nov 2026 02:32 UTC by the coordinator. Trace lane, read only.

## Why

`save-trigger` (`docs/reports/save-trigger.md`) found two owner paths into the stock's bulk save `0x0804a440`: the power key's off action (B1, then `0x0806d21c(2)` and 1000 ms), and A1 at `0x0805959e`, which saves and keeps running but has no on-screen name yet. Separately, at 02:28 UTC 30 Nov the probe saw 3.19 V but could no longer reach the core (`openocd`: "init mode failed (unable to connect to the target)"), after reads that had worked a minute before. One guess: the radio was turned off and the MCU sits in a low-power mode with the rail still up.

## Read only

- `docs/reports/save-trigger.md` (all: 32 lines), `docs/reports/eeprom-guard-2.md`; `docs/stock-firmware.md` by section for menu names as the radio shows them.
- The stock analysis: reuse `~/Work/pmr171-ana-save-trigger` (its image copy, cache and `listing.txt`; save-trigger made it, now yours alone). Use the full listing for callers, not ana.py's callers command, which lists false callers.

## What to do

1. A1: follow the callers of `0x0805959e` up to a key, menu item or screen, and name it as the radio shows it. Say whether doing it changes any setting, and whether anything else runs with it.
2. The power-off's end: what `0x0806d21c(2)` does and what follows the 1000 ms. Does the MCU lose power, or enter Standby or Stop with the 3V3 rail kept? Which `PWR`, `RCC` or `DBGMCU` registers it touches (`DBGMCU_CR` bits keep SWD working in low-power modes). Does any auto power-off, sleep or idle timer reach the same path? Say which of these fits the 02:28 observation, as a guess unless the code settles it.
3. If calls are left: the boot load's map from config id to RAM address for the calibration ids (`docs/stock-firmware.md` § 6 lists them): addresses and ids only, never values.
4. Report `docs/reports/save-trigger-2.md` (at most 50 lines), in your own words with addresses, no byte dumps: the action to ask the owner for (A1 if found, else B1), how long the RAM copy stays readable after the save in each case, and what a polling runner row must catch.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No code changes.

## Done when

The report is pushed on branch `save-trigger-2`. Hand back at most 12 lines.

## After

The coordinator writes the polling runner row's brief from item 4, and tells the owner the one action.
