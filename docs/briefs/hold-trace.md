# hold-trace: what the stock did when keys were held 2 s on 30 Nov 2026

Agent: pmr171-dev, Opus high (reading the stock's code). Call budget 24, hard: about 16 for reading, the last 8 for the report. Written 30 Nov 2026 04:35 UTC by the coordinator. Read only.

## Why

From 03:56 to 04:02 UTC on 30 Nov 2026 the owner held each key about 2 s, as the coordinator asked: the stock's long press. In the owner's words the radio "kept clicking off and on like it was txing . there was no power output", "on all screens", starting with "the first long press of band. Opened cw settings". They turned it off at 04:02. Afterwards sector 14 differed from the 02:26 copy in 4 bytes: offset 0x1C660 (`docs/reports/calib-format.md`: the first of three FHSS settings) and 3 bytes in 0x1C692-0x1C69D, past the 0x1C690-byte block. The stock app (sectors 1-9) was unchanged. `docs/stock-firmware.md`'s key table lists long presses that transmit: digits 1-4 send auto-call text, "." sends a 5 W CW carrier, and the app list's VSWR scan.

## Read only

- The key records `~/Work/pmr171-re/swd/runs/20261130T035626Z-watch-keys.txt`, `20261130T035837Z-watch-keys.txt`, `20261130T040139Z-watch-keys.txt` (their events give the order of the holds; key names in `tools/swd/run.py` `KEY_NAMES`).
- `docs/stock-firmware.md` (the key table and the CW settings rows: search `BAND long`), `docs/reports/calib-format.md` (the block's layout).
- The stock analysis copy `~/Work/pmr171-ana-save-trigger` (image, cache, `listing.txt`); yours alone for this job.

## What to do

1. The order of the holds and the screen each one landed on, as far as the records and the stock's key handlers show.
2. For each hold: what the stock does on that screen with a long press (and a 2 s hold where it repeats), marked high, medium or guess. Above all: which of them keys TX or switches the T/R relay (auto-call text, the CW keyer, a carrier, a scan, hopping), on which frequency and mode, and whether it keeps going on every screen until stopped.
3. What writes offset 0x1C660, which setting it is on screen, and which hold most likely changed it; what the bytes past 0x1C690 are. Say how the owner would set it back, by its on-screen name. Never print this unit's values: offsets and names only.
4. Why there was clicking with no power out, as high, medium or guess.
5. The list of single-key actions in the stock that transmit (short and long presses), for `docs/stock-firmware.md` and the key test rules.
6. Report `docs/reports/hold-trace.md` (at most 50 lines), in your own words with addresses, no byte dumps; and the list from item 5 added to `docs/stock-firmware.md` by the key table, in its own commit.

## Leave alone

No device calls: no `openocd`, no runner commands against the probe. No code changes.

## Done when

Pushed on branch `hold-trace` (worktree `~/Work/pmr171-wt/hold-trace`). Hand back at most 10 lines.
