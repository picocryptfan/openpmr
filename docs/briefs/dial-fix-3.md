# dial-fix-3: a jump into general coverage files under the nearest band; the band list recalls the band's last frequency

Agent: pmr171-dev, Opus high (band state and the settings save). Call budget 50, hard: 10 for reading, 22 for the code and host tests, 9 for the builds, 9 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-9 (`git show bd8e356a:docs/reports/radio-check-9.md`): a STATE_SET from 40 m to 14.360 MHz (just above 20 m) left `ts.band` on 40 m and the save wrote 14.360 MHz into 40 m's memory, so 40 m's band would later open far from 40 m. The band list's pick (`firmware/uikeys/uikeys.c:246`, the list's fixed frequencies) went to 14.074 MHz, not 20 m's memory (14.230 MHz). Also open there: what setting id 170 is (read "on") against the CAT sandbox flag, and VFO B's band memories, which STATE_SET doesn't write (they still hold radio-check-8's quarters on the test radio).

## Start
Worktree `/home/user/Work/pmr171-wt/dial-fix-3`, branch `dial-fix-3` in both repositories (based on merge 22). Read by search: `docs/reports/dial-fix.md`, `dial-fix-2.md`, `vfo-keep.md`; the fork's `Pmr171UiKeys_TuneBand` and `band_to` (`pmr171_uikeys_glue.c`), the band list (`uikeys.c` `uk_bands`, the pick), the region's band list, the band memory load and save (`ui_configuration.c`), the menu glue's id 170.

## What to do, in this order
1. A jump into general coverage (STATE_SET, CAT 0x09, keypad entry: whatever goes through `Pmr171UiKeys_TuneBand`) files under the nearest band of the region's list, by distance to the band's edges (14.360 MHz goes to 20 m). The knob tuning out of a band keeps that band, as now. Say what a band move does to the mode and keep that. Host test.
2. The band list's pick recalls that band's memory (frequency and mode) when it holds a frequency inside the band, or general coverage filed under it; otherwise the list's frequency, as now. Host test.
3. Setting id 170: which flag it is (file:line), and the CAT sandbox's default. Change nothing.
4. VFO B: what a band move does to B's memories on the PMR-171, and whether B should follow A there (split uses B?). Change nothing unless it's plainly wrong; say why.
Each test fails with its line taken out. TX range, TX lock and every protection hold as they are.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/df3-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/dial-fix-3.md`, at most 20 lines, with the receive-only radio rows that would confirm each item. Hand back at most 3 lines.
