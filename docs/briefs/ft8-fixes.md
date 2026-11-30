# ft8-fixes: FT8 decoding never stalls the radio or runs during TX, a clean fork build, the Python codec

Agent: pmr171-dev, Opus high (main-loop timing on a radio that transmits). Call budget 50, hard: about 8 for reading, 24 for code and tests, 8 for builds, the last 10 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 10:32 UTC by the coordinator. Building lane, both repositories.

## Why

`ft8-rx` (`docs/reports/ft8-rx.md`) decodes FT8 and FT4 from the main loop in slices, but its first slice, the candidate search, is not split: 14.8 ms on the host, guessed at 150-300 ms on the radio. A main-loop pass that long can delay keys, PTT release and anything else the loop polls. It also left 14 new warnings in ft8_lib, object files written into the ft8_lib submodule tree, and the `pmr171/` codec without types 0x90-0x93.

## Read only

- `docs/reports/ft8-rx.md` (all, about 50 lines), `docs/briefs/ft8-rx.md` § What to change.
- `firmware/ft8/` (the slice API, `fx_ring.c`), `firmware/oproto/` (types 0x90-0x93), `pmr171/` (the codec and its test vectors; open by type).
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_ft8_glue.[ch]`, the main loop's call into it, the fork `Makefile`'s ft8_lib rules; where the SWR trip, the TOT and PTT release run (interrupt, timer or main loop), open by function.

## What to change

Worktree `~/Work/pmr171-wt/ft8-fixes`, branch `ft8-fixes` here from local `master` (the `ft8-rx` merge or later), the fork at its `uhsdr/` on branch `ft8-fixes` from local `pmr171` (the `ft8-rx` merge or later). The coordinator makes both and sets the commit identity. The `ft8-rx` merge's check may still be running when you start: work on, and say in the report if it failed.

1. **No decode work during TX:** while TX is on or a key-up is pending, the glue runs no decode slice and feeds nothing (it already drops samples); a slot that TX cut is dropped, not decoded late. Say in the report where the SWR trip, the TOT and PTT release run, and whether a long main-loop pass could delay any of them. Host test for any pure part.
2. **Split the candidate search** so no slice does more than a bounded share of work (your choice of bound; aim for each slice under 20 ms on the M7, from host times scaled by the factor you state). The whole and sliced decode lists still match (`test_sliced`). Count the longest slice in DWT cycles on the radio and add it to FT8_STATE as a trailing u32 (0 until measured; `docs/protocol.md` row and the codec tests updated): a device run reads it. `ft8-web` decodes FT8_STATE with that field, so keep exactly this layout.
3. **Warnings back to 37:** ft8_lib's sources build with their warnings off in the fork `Makefile` only (per-file flags), with no change inside the submodule.
4. **No build files in the submodule tree:** the fork build puts ft8_lib's objects under its own build folder. After a build, `git -C <fork>/... status` of the submodule is clean.
5. **`pmr171/` codec and test vectors** for 0x90-0x93, matching `firmware/oproto` byte for byte (the same vectors on both sides, as the other types have).
6. **Report** `docs/reports/ft8-fixes.md`, at most 50 lines: each item with its tests and commits, the slice bound and how it was measured, the warnings, what a device run would confirm, Next.

## Leave alone

- No device calls. No sending: `fx_tx_` stays out of every image, and nothing here reaches the TX check. No new config ids.
- The web app (`web/`): `ft8-web` runs meanwhile there. Keep out of `firmware/navtex`, `firmware/dsc`, `firmware/hell` and `firmware/fsk`.
- The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`; the web tests (`web/test`). Give each a timeout of 900 s or more: it covers the wait while another job's build holds the machine.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings 37, or the report names each new one; the layout, EEPROM and pin checks pass.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin ft8-fixes` the first time).
- Running record: write `docs/reports/ft8-fixes.md` at your first commit and keep it current (items done with commits, a Next line with the exact next step), committed and pushed inside a command you run anyway. A usage limit can stop you without warning.
- Past about 150k tokens of context with work left: commit, push, list what's left in the report and stop.

## Done when

Branch `ft8-fixes` is pushed in both repositories with the checks passing. Hand back at most 10 lines.

## After

The coordinator merges (with `ft8-web`), then `ft8-tx` with an Opus xhigh review before any image that sends.
