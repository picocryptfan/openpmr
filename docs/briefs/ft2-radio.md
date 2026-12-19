# ft2-radio: FT2 on the radio (the owner, 15 Dec 2026: "We need ft2 in the software as well")

Agent: pmr171-dev, Opus high (fork glue and the send path). Call budget 50, hard: 12 for reading, 22 for the glue and tests, 12 for checks (the build lock may make you wait: start and wait in calls of at most 280 s), 4 for the report. Never guess (a hard rule since 8 Dec 2026): every claim with its source; what you can't settle is "not known" with what would settle it. No device in this job: you write the radio rows and the coordinator runs them. Written 15 Dec 2026 by the coordinator.

## Why
`ft2-core` (branch `ft2-core`, 3e8c769a, your base; `docs/reports/ft2-core.md`) put FT2's encode and decode in `firmware/ft2/` with host tests: FT4's frame at twice the rate, 288 samples a symbol, 105 symbols, a 3.8 s cycle. Not known: the decode time on the M7 against that cycle.

## Start
Worktrees `/home/user/Work/pmr171-wt/ft2-radio` and its `uhsdr/` (branch `ft2-radio` in both; main from `ft2-core`, fork from bdbb13ef). Read `docs/reports/ft2-core.md`, then by search the fork's FT8 glue (`uhsdr/mchf-eclipse/drivers/pmr171/pmr171_ft8_glue.c`), how FT4 is chosen and run beside FT8 (arena open, feed, poll, `fx_decode_step` slicing, the TX check, the cycle clock and its GPS or link time), the mode or app list that offers FT8 and FT4 on the screen and over the link (`docs/protocol.md`, search FT4), and `docs/app-sizes.md` (flash per app).

## What to do
1. FT2 beside FT4 in the glue, the same way in: arena, audio feed, cycle clock at 3.8 s, decode sliced so no main-loop pass runs longer than FT4's does today (measure with the cycle counter the way the existing counters do), send through the same TX check and refusal reasons, an idle cycle between sends as FT4 has.
2. FT2 on the radio's FT mode list and over the link as a new id, appended (nothing renumbered), in `docs/protocol.md` and the link's tables; the app's own panel is a later job (`ft2-app`), so the app only needs to not break on the new id (`node --test web/test/`).
3. The sideband (CLAUDE.md, 15 Dec 2026): USB the default, LSB the user's choice; on LSB the encoder and decoder follow it so the on-air signal stays standard, as FT8 does after `sideband-free` (if it isn't merged when you start, match what FT8 does today and say so).
4. A decode-time counter for FT2 (worst and last, in cycles and ms) where `run.py diag` reads it, with its host test; FT2's flash and RAM in the report the way `docs/app-sizes.md` counts them.
5. Host tests for the glue's pure parts (cycle timing, slicing, the id), each failing with its line taken out.
6. Checks: the host tests you add or change, `node --test web/test/`, then one `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, bank 1 free). The coordinator's merge check runs the full set: don't run `make test check` or panelsim. Never run a script of the main checkout (`~/Work/pmr171-open-source`).

## Leave alone
`firmware/third_party/ft8_lib/` (`ft8-text` is fixing its message code), the band path, TX power and the protections, calibration and the serial EEPROM, `web/` beyond what step 2 needs (`nav-merge` is waiting to merge), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/ft2r-*`.

## Report
`docs/reports/ft2-radio.md`, at most 25 lines: what was added, FT2's flash and RAM, tests and checks, and the radio rows for the coordinator (receive only, muted: install, FT2 on a dial frequency where FT2 is in use, from POTACAT's or Decodium's published band list (cite it; if none is published, say so and the row listens on noise for timing only), `diag` for the decode-time counter over at least 20 cycles, the screen's list). Commit identity trashphyer <trashphyer@pm.me>; plain one-line commit messages, no trailers; commit and push after each item in both repositories (`git push -u origin ft2-radio` the first time in each). No process of yours left running. Hand back at most 3 lines, naming every check not run.
