# tuner-relay-image: a test image that drives the tuner relays, with the tune still refused, and its SWD check

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 12 for the checks, the report and the PR. Written 2026-12-16 03:32 UTC by the coordinator.

## Why
Our firmware moves no tuner relay after start-up: the relay writes are held off (`PMR171_TUNER_RELAYS` is not defined). The tune logic is host-tested but has never run on the radio. Radio row 2 of the tuner plan needs an image with the relays on, so the owner can hear the clicks and SWD can check the relay bytes, before any tune carrier.

## Read only
- `~/Work/pmr171-wt/tuner-plan/docs/reports/tuner-plan.md` (draft PR #16, read-only for you): § 2 rows 1-2 and § 3 job 2.
- Where `PMR171_TUNER_RELAYS` is used (`grep -rn PMR171_TUNER_RELAYS uhsdr firmware tools`), the firmware Makefile targets `tools/build-uhsdr.sh` builds, `tools/run.py` and `docs/device-runs.md`.

## What to change
1. A separate build target (for example `firmware-pmr171-tunerrelays`) with `PMR171_TUNER_RELAYS` defined and the tune itself still refused (no tune carrier can start in this image), built through `tools/build-uhsdr.sh`. The normal images stay exactly as they are: check that `firmware-pmr171`'s output is byte-identical before and after your change.
2. A `tools/run.py` row (read-only SWD reads) that reads exp 5 and 6 and the tuner state after start-up and after a short TUNE on and off, and compares them with the expected bytes, which the report lists with where each comes from.
3. The row in `docs/device-runs.md`, marked as needing the owner there (listening for clicks). No radio run in this job.

## Checks (from `tools/merge-check.sh`)
- `tools/build-uhsdr.sh firmware-pmr171` and your new target (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh <target> > build/tuner-relay-image-<target>.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls).
- `tools/capped.sh python3 -I -m pytest -q -o tmp_path_retention_policy=failed tools/swd` (the run.py tests, with a test for the new row).
- `tools/capped.sh make -s -C firmware check test`.
- The report says "full check needed": the coordinator runs `tools/merge-check.sh`.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-relay-image` on branch `tuner-relay-image` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-relay-image.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-relay-image.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

