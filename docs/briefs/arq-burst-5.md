# arq-burst-5: test_datac's reading check, bursts and bound per mode

Agent: pmr171-dev, Opus high (a test that guards the burst receiver's SNR reading, which ARQ's speed steps use). Call budget 20, hard: about 3 for reading, 11 for the item, the last 6 for checks and the report. Written 3 Dec 2026 15:14 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-burst-5`, branch `arq-burst-5` in main (from `arq-burst-4`, 1cb5886) and the fork (`uhsdr/`; not changed). Read `docs/reports/arq-burst-3.md` § 1 and `docs/reports/arq-burst-4.md` (its Next). arq-burst-4's uncommitted draft of this item is `$CLAUDE_JOB_DIR/tmp/b5-item2-draft.patch` (it applies on 1cb5886): read it before writing anything. Search, don't read whole files: `firmware/test/test_datac.c` (the plain run's reading check, `--spread`).

## What to do

The plain run's reading check (3 bursts a level, ±1 dB today) fails on 9 of 24 DATAC0 seeds, and arq-burst-3's 8-burst try failed the plain seed on DATAC13. Apply the draft (or your own change), run `test_datac --spread 24 F` for each mode it checks, and set each mode's bursts and bound from the measured worst error, with DATAC13's single-burst tail counted. Check the plain run's seed passes, then commit. Never widen a bound only to pass: say each mode's bursts, bound and the worst error it covers. If a mode's spread is too wide for any sensible bound (say what "sensible" was), leave that mode's check as it is and say why.

## Leave alone

`firmware/datac/` (the receiver; a bug you find goes in the report, not a fix), the fork, `firmware/third_party/codec2` (nothing edited in the submodule), `firmware/arq/`, `firmware/oproto/`, `web/`, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No codec2 code copied into our files. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/b5-*`, never `/tmp`. Stop every run you start before you hand back. The machine is shared with builds: one `--spread` run at a time, each in the foreground with the Bash tool's timeout above its length (at most 600 s; split a longer run by mode).

## Checks

`test_datac` (plain) and `test_busy` by name; `make -s -C firmware check` once at the end. Skip `make test`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after the change (`git push -q -u origin arq-burst-5` the first time). Never a test file in the report's commit.

## Report

Add a section "arq-burst-5" to the end of `docs/reports/arq-burst-4.md`, at most 10 lines: each mode's spread (seeds, worst error), its bursts and bound and why, the plain run's result, PC time of the spread runs, the check counts, Next. Commit it alone. Branch pushed. Hand back at most 4 lines.
