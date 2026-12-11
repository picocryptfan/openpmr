# dial-fix-2: CAT's frequency set moves the band, V/UHF power by frequency, the link's knob press and BAND key

Agent: pmr171-dev, Opus high (band state behind TX choices, the link's keys). Call budget 45, hard: 8 for reading, 20 for the code and host tests, 9 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/dial-fix.md` (read it whole) left: CAT's frequency set (fork `pmr171_cat_glue.c:238`-`:251`) has the gap STATE_SET had (the band memory stays on the old band; the CAT sandbox is off by default); a VHF/UHF power change while keyed goes by `ts.band` (`radio_management.c:595`), latent while V/UHF TX is refused; the link has no key id for the knob press (ERROR 3), and why a BAND press by the link didn't open the band list isn't known.

## Start
Worktree `/home/user/Work/pmr171-wt/dial-fix-2`, branch `dial-fix-2` in both repositories (based on dial-fix). Read by search: dial-fix's STATE_SET change and `test_setstate_glue`, the CAT glue's frequency set, `radio_management.c:595` and where V/UHF key-up is refused (`PMR171_VU_CONFIRM`), the link's key ids in `firmware/oproto/` and `pmr171/pmr171/oproto.py`, and the band list's key handling (`st.panel`, the BAND key in the fork's keys glue).

## What to do, in this order
1. CAT's frequency set moves the band memory with the frequency as STATE_SET now does (the same call). Host test.
2. The V/UHF power while keyed follows the frequency, not `ts.band`; say where V/UHF key-up is refused today (file:line). Host test.
3. `OPKEY_KNOB` (the knob press) in the link, firmware and client, as the other key ids; then why the link's BAND press didn't open the band list (by reading the code; if only the radio can show it, write the receive-only row). Fix if small.
Each test fails with its line taken out. TX range, TX lock and every protection hold as they are.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/df2-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `tools/capped.sh python3 -I -m pytest -q pmr171` if the client changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/dial-fix-2.md`, at most 20 lines, with the receive-only radio rows that would confirm each item. Hand back at most 3 lines.
