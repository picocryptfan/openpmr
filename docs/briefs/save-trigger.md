# save-trigger: what makes the stock run its settings save, so its RAM copy of the EEPROM can be read

Agent: pmr171-dev, Opus high (it decides what the owner does to a radio whose calibration is in that chip). Call budget 16, hard: about 11 for reading, the last 5 for the report. Written 30 Nov 2026 01:51 UTC by the coordinator. Trace lane, read only. device-run-1 step 3.

## Why

`eeprom-guard-2` (`docs/reports/eeprom-guard-2.md`) found that the stock fills its RAM copy of the serial EEPROM (`0x49A` bytes at `0x2405D994`) only in its bulk save `0x0804a440` (copy `0x0806e200`, write-back `0x0806e234`), never at boot. So `eeprom-cache` refused again at 01:49 UTC: the copy is empty after a power-up with no save. To save that copy over SWD, the owner has to make the stock run the save with the probe attached, and a runner call reads it straight after.

## Read only

- `docs/reports/eeprom-guard-2.md`; `docs/stock-firmware.md` by section, for the menu names as the radio shows them.
- The stock analysis in `$STOCK_ANA_DIR`: the callers of `0x0804a440`, and theirs, up to what starts each one.

## What to do

1. Every path to `0x0804a440`: what starts it (a key, a menu item by its on-screen name, a CAT or USB command, power-off, a timer), with addresses.
2. For each: does the radio keep running after the save, long enough for an SWD read? A power-off path counts only if the MCU stays up after the copy.
3. What each path writes to the chip: the whole store or only what changed, and whether it changes any value first (a factory reset does). Mark every path that changes a setting or calibration value as not to be used.
4. The one action to ask the owner for: the exact steps on the radio, leaving every setting as it was, and how long the chip write takes (count the write loop's pages and its delay per page).
5. If budget is left: where the boot load puts the calibration values in RAM (config id to address, a few examples), so a read-only row could save them with no save at all. Say how much of the `0x49A` bytes that covers.

## Leave alone

No device calls, no code changes. Your own words with addresses; no byte dumps, no copied text, no values from this unit.

## Done when

`docs/reports/save-trigger.md` (at most 40 lines) is pushed on branch `save-trigger` in worktree `~/Work/pmr171-wt/save-trigger` (the coordinator makes it). Hand back at most 10 lines.

## After

The coordinator weighs the save's chip write against the copy it gives, then puts the steps to the owner (Waiting on me), or drops step 3 for the route in item 5.
