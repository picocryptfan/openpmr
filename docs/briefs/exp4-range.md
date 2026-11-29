# exp4-range: expander 4 pins 2-3 from 60 MHz up, as the stock writes them

Agent: pmr171-dev, Opus high. Call budget 35, hard: about 15 for the trace, 12 for the change and its tests, the last 8 for the checks and the report. Written 29 Nov 2026 16:22 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 10 and 1 (`docs/roadmap.md`).

## Why

Two reports say that from 60 MHz up the stock's expander 4 step (`0x0806bc70`) writes a second two-bit code on pins 2-3 where it writes pins 11-12 below 60 MHz (`docs/reports/bk4819.md` § Expander 4, `docs/reports/pin-pointers.md`). Neither recorded the values: the bk4819 table says "not written" for those rows, and exp4-pins (`docs/reports/exp4-pins.md`) found no doc that has them. Treat both as claims until the trace confirms them. pin-pointers found no TX path that moves pins 2-3 or 9-12 apart from the frequency (medium confidence), so the coordinator decided pins 2-3 are driven in receive, exactly as the stock writes them per range.

## Read only

- `docs/reports/exp4-pins.md` (its Next names the step's cases 3-6), `docs/reports/bk4819.md` § Expander 4, `docs/reports/pin-pointers.md`.
- `firmware/rfpath/rfp_exp4.[ch]`, `firmware/test/test_exp4.c`, `firmware/expander/expander.c` (`tx_side`).
- Stock image: `tools/stock-ana.sh` (its header says how); the step is `0x0806bc70`.

## What to change

Worktree `~/Work/pmr171-wt/exp4-range`, branch `exp4-range` here; the fork is not changed (the coordinator makes the worktree and sets the commit identity).

1. From the stock image, with evidence and confidence: for every row of the step from 60 MHz up, the range edges, the pins it writes and their values, for each variant A value. Say whether pins 11-12 are left as they were or written in those rows, and whether pins 2-3 are written in any row below 60 MHz.
2. `rfp_exp4`: pins 2-3 from 60 MHz up as traced, each row's mask only the pins the stock writes in that range, keyed by model as now. Host tests at every range edge found, one step either side, for each variant. If the trace finds pins 2-3 depend on anything but the frequency and the variant, stop the change, commit the trace and report it.
3. `docs/pin-map.md` and `docs/hardware-reference.md`: pins 2-3, in our own words.

## Leave alone

No device, no `openocd`, no flashing. The fork. Expander 4 pins 15 and 8, `tx_side`, and every other TX-side bit; the step's second argument (the next job traces it). `pmr171/`, `tools/panelsim/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included; `tools/pinmap/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 37 warnings, every exception seen; `firmware-pmr171-negtest` fails its pin check on all 5 cases; `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin exp4-range` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/exp4-range.md` at your first commit and keep it current (findings, items done with their commits, a Next line with the exact next step); commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commit. Report at `docs/reports/exp4-range.md` (at most 40 lines): commits, the table for 60 MHz up with confidence, the tests, Next.

## After

The coordinator merges `exp4-range`, then the next item in `STATUS.md` § Pick up here.
