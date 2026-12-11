# linked-off-2: the main screen put back over several passes, none over 20 ms

Agent: pmr171-dev, Opus high (UI code with a receive-only radio check). Call budget 45, hard: 8 for reading, 15 for the code and host tests, 8 for the builds, 10 for radio rows, 4 for the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/linked-off.md` (this branch's base): the first link turn now answers in 6-11 ms, but `Pmr171UiKeys_Uncover` (`DrawFrame`, `Refresh`, `UiDriver_FrequencyUpdateLOandDisplay`, `UiSpectrum_Init`) still runs as one 95 ms main-loop pass when a screen closes; which of its four calls takes the time is not known. A 95 ms block delays keys, CAT replies and link frames behind it.

## Start
Worktrees `/home/user/Work/pmr171-wt/linked-off-2` and its `uhsdr/`, branch `linked-off-2` in both (based on `linked-off`). Read by search: `docs/reports/linked-off.md`, `Pmr171UiKeys_Uncover` and its callers (every screen that closes through it, not only the linked view), `ua_stage_start`/`ua_stage_step` in `firmware/uiapps/uiapps.c`, the `pmr171_linkdiag` words 26-29; the radio helpers named in `docs/briefs/linked-off.md` § Start.

## What to do
1. A counter per part of the uncover (`pmr171_linkdiag`, permanent), then split it so each part runs in its own main-loop pass, and any part over 20 ms is itself split or shortened (say how). A key, turn, CAT or link frame arriving mid-way is handled between passes; a new screen opening mid-way cancels the rest cleanly (no half-drawn main screen left). Host tests of the staging; each fails with its line taken out.
2. Radio, receive only, as `docs/briefs/linked-off.md` item 4 (install your rx image; the linked view on, then off; turns 4 4 1 1; KEY_DONE times; the per-part counters and `max_pass_ms`), plus closing the Settings app and the band list once each with `max_pass_ms` read after. Pass: no pass over 20 ms, the main screen whole after each close (read the panel and STATE; say what can't be shown without a picture). End state as that item, and also Hop off and "USB control" Allow read back; the speaker volume read 0 at `ts`+8 (else `mute.py`).

## Flash
The full image's bank 1 is under the 64 KB floor on `linked-off` (488 B); `bank1-room` is making room. A full build failing only that floor is not a stop: say by how many bytes. Measure on the rx image.

## Leave alone
The TX path, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found; a new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`; run panelsim. Scratch under `$CLAUDE_JOB_DIR/tmp/lo2-*`.

## Checks and report
`tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build at a time, the host tests you touched with their mutants (under `tools/capped.sh`), panelsim. Commit and push after each item, in both repositories. Report `docs/reports/linked-off-2.md`, at most 20 lines. Hand back at most 3 lines.
