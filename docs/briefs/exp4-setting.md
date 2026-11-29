# exp4-setting: the setting that picks expander 4 pins 15, 7, 8, and the stray reads the pin check found

Agent: pmr171-dev, Opus high. Call budget 45, hard: about 15 for item 1, 8 each for items 2 and 3, 5 for item 4, the last 8 for the checks and the report. Written 29 Nov 2026 16:22 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 10 and 1 (`docs/roadmap.md`).

## Why

- pin-pointers (`docs/reports/pin-pointers.md`) reports that the expander 4 step's second argument is a setting byte, not the TX state as spi4-pll and bk4819 read it: `+0x1f` of a state struct, stepped with wrap-around at `0x0804e194` and restored from `+0x51a`. It picks pins 15, 7, 8. Our image holds 15 and 8 low (refused in `tx_side`) and 7 high, which matches the stock only when that setting is 0. What it is (an antenna port, an attenuator, a preamp) is not known, and the docs still say pins 15 and 8 go high in transmit.
- exp4-pins (`docs/reports/exp4-pins.md`) made the pin check record more input reads. UHSDR's touch panel code reads PG4, the OVI40 touch IRQ, in `UiLcdHy28_TouchscreenDetectPress`; on this board PG4 is one of the stock's inputs (`docs/reports/full-pins.md`). `Keypad_Scan` reads PG9 and PB2, not yet compared with the board. And the check still misses case 5 of `km_read` (PE4).

## Read only

- `docs/reports/pin-pointers.md`, `docs/reports/exp4-pins.md`, `docs/reports/full-pins.md` (the input rows), `docs/reports/keys.md`.
- `tools/pinmap/` (the read rules, open by function), `tools/pinmap/check.py`.
- Fork, branch `pmr171`: `drivers/ui/lcd/ui_lcd_hy28.c` (or wherever `UiLcdHy28_TouchscreenDetectPress` lives) and its callers, `Keypad_Scan`, `drivers/pmr171/` (the key glue).
- Stock image: `tools/stock-ana.sh` (its header says how); the step `0x0806bc70`, the wrap-around step `0x0804e194`.

## What to change

Worktree `~/Work/pmr171-wt/exp4-setting`, branch `exp4-setting` here, the fork at its `uhsdr/` on branch `exp4-setting` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image, with evidence and confidence: what the setting at `+0x1f` is (the menu item, key or string that steps it, its values and their names), what pins 15, 7, 8 do for each value, and whether TX or the PTT handler ever changes it. Report only: pins 15 and 8 stay refused and pin 7 stays high; the coordinator decides after.
2. Fork: whether UHSDR's touch panel code runs on this board and what a level change on PG4 makes it do (a touch read, a bus transfer, a select pin). If it can run, compile it out under `PMR171_BOARD`, unless the board has a touch controller (board-chips found none). The same for `Keypad_Scan`'s PG9 and PB2: what they are on this board, and the fix if UHSDR's reading of them does anything.
3. `tools/pinmap/`: record the `km_read` case 5 read (PE4), with a `tools/pinmap/check.py` case that fails before the fix.
4. `docs/pin-map.md` and `docs/hardware-reference.md`: every place that says pins 15 and 8 go high in transmit corrected to the setting, in our own words; PG4's read named correctly wherever a doc gives it to the BK4819 bus check; the SWD read list gains the setting's value on this unit.

## Leave alone

No device, no `openocd`, no flashing. Expander 4 pins 15 and 8, `tx_side`, every TX-side bit, pins 2-3 (job `exp4-range`); the BK4819's writes. `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`; `tools/pinmap/check.py`, the new case included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than its base, every exception seen; `firmware-pmr171-negtest` fails its pin check on all 5 cases; `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin exp4-setting` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/exp4-setting.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/exp4-setting.md` (at most 50 lines): commits in both repositories, the setting with confidence and its pins per value, the touch and keypad reads and what was done, the PE4 fix, Next.

## After

The coordinator merges `exp4-setting`, then the next item in `STATUS.md` § Pick up here.
