# dsp-fix: noise reduction and the other DSP have no effect on the radio

Agent: pmr171-dev, Opus high. Call budget 50, hard: 10 for reading, 25 for the cause, fix and tests, 15 for the build, checks and the report. Written 7 Dec 2026 14:59 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner, 7 Dec 2026: "We have to bring the radios functionality back first." On 6 Dec they tried noise reduction and the other DSP on the radio (test.6) and heard no effect at all. Which functions and modes exactly is not recorded: treat every one as suspect (NR spectral and LMS, the noise blanker, the auto notch, the manual notch, the DSP key's panel and the Settings rows: NR strength, NR type, LMS gain, NB level and time).

## Start

Worktree `/home/user/Work/pmr171-wt/dsp-fix`, branch `dsp-fix` in both repositories (main and fork from origin: master, pmr171 at test.6). Grep, read ranges, never whole long files: the DSP key and panel (`firmware/uikeys/uikeys.c` UK_DSP, UK_NR rows), the Settings rows for NR and NB, the flags they set (`ts.dsp.active`, `ts.dsp.mode`, NR and NB fields), and where `audio_driver.c` reads those flags in the receive path the PMR-171 build actually runs (our own IQ and demod glue may bypass UHSDR's DSP stage).

## What to do

1. Find why each function has no effect: the flag never set, set but never read on our path, the stage compiled out, or working but too weak at its defaults. Say which, per function, with the line.
2. Fix each, keeping UHSDR's own DSP code where it works. Defaults that do something audible when turned on.
3. A host test per cause that fails before the fix (the flags reaching the audio path; where a DSP stage can run on the host, a test signal plus noise showing the stage changes the output).

## Rules

Three other jobs run tonight: `settings-move-9` (Settings rows, store ids up to 670: start any new id at 671), `ui-fixes` (main view, Apps grid, `uikeys.c`'s power key), and the merges after. Keep out of their files where you can; if you must change `uikeys.c` or a Settings row, keep it small and say so. Builds only through `tools/build-uhsdr.sh` (it waits for the lock). No `openocd`, no radio, no USB serial port: the coordinator does every device run. Tests through `tools/capped.sh`. Scratch under `$CLAUDE_JOB_DIR/tmp/dsp-*`. Not `STATUS.md`, `README.md`, `CHANGELOG.md`. Bank 1 at or above its floor (`docs/working.md`).

## Checks

`make -C firmware check test` (give it 15 min), `tools/build-uhsdr.sh firmware-pmr171` with no new warnings, flash guard and layout. ELF `build/flash/dsp-fix-<fork hash>.elf`.

## Report

`docs/reports/dsp-fix.md`, at most 20 lines: per function the cause with its line and the fix, the tests and whether each failed before, bank 1 free, the checks, the ELF, and what the owner should listen for on the radio. Commit it alone, push both branches. Hand back at most 3 lines.
