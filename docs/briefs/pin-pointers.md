# pin-pointers: the pin check follows calls through pointers, and expander 4 pins 2-3 driven

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 8 for the checks and the report. Written 29 Nov 2026 15:55 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 10 and 1 (`docs/roadmap.md`).

## Why

bk4819 (`docs/reports/bk4819.md`) found two things. The full pin check never reaches `Pmr171Bk_Send`, which the BK4819 module calls through its send pointer: with the PB13 exception removed, the check still reports nothing. So the check can't see any pin access in code reached only through a pointer (UHSDR's menu and display callbacks too), and a stray write there would pass. And from 60 MHz up the stock's expander 4 step writes pins 9, 10 and 3, 2, not 9-12; our table writes only 9-12 and 7. The coordinator's decision: pins 2-3 may be driven in receive through `expander_set`, exactly as the stock's step writes them per range, unless item 2 finds the PTT handler or another TX path moves them.

## Read only

- `docs/reports/bk4819.md` § Checks, § Expander 4, § Left; `tools/check-pmr171-pins.py` (its header); `tools/pinmap/` (how it picks the functions it walks; open by function); the negtest target in `tools/build-uhsdr.sh`.
- `firmware/rfpath/rfp_exp4.[ch]`, `firmware/test/test_exp4.c`, `firmware/expander/expander.c` (`tx_side`).
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_bk4819_glue.c`, `pmr171_rfpath_glue.c`.
- Stock image: `tools/stock-ana.sh` (its header says how); the expander 4 step is `0x0806bc70`.

## What to change

Worktree `~/Work/pmr171-wt/pin-pointers`, branch `pin-pointers` here, the fork at its `uhsdr/` on branch `pin-pointers` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. `tools/pinmap/` and the pin check: every function whose address the image takes (in a literal pool, a data table or a vector) is walked as well as those reached by direct calls. Each pin exception tied to a function (the PB13 low write, the encoder, the SAI2 and expander bus pins, the TX switch) must be seen at least once, or the check fails, so every rule is shown both ways. Any new finding in UHSDR code: fix the cause in the fork under `PMR171_BOARD`, or, if the access is harmless and the stock does the same, allow it narrowly with a reason; a TX-side pin reached this way: stop, commit what you have and report it. The negtest gains a case: a PB13 low write in a function reached only through a pointer.
2. From the stock image, with evidence and confidence: the 14 other callers of the expander 4 step, and whether any TX path moves pins 2-3 or 9-12. Then, unless one does, `rfp_exp4` writes pins 2-3 from 60 MHz up as the stock does (the mask per row: only the pins the stock writes in that range), keyed by model as now. Host tests at every range edge. If a TX path moves them, they join `tx_side` and stay undriven.
3. `docs/pin-map.md`, `docs/hardware-reference.md`: the facts, in our own words.

## Leave alone

No device, no `openocd`, no flashing. Expander 4 pins 15 and 8 and every other TX-side bit; the BK4819's writes. `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`; `tools/pinmap/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 37 warnings; `firmware-pmr171-negtest` fails its pin check on every old case and the new one; `firmware-pmr171-boot` passes with 4, its own pin check included. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin pin-pointers` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/pin-pointers.md` at your first commit and keep it current (findings, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/pin-pointers.md` (at most 50 lines): commits in both repositories, how many more functions the check now walks, what it found and what was done, the pins 2-3 answer, Next.

## After

The coordinator merges `pin-pointers`, then the next item in `STATUS.md` § Pick up here.
