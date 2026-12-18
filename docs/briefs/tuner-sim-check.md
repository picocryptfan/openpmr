# tuner-sim-check: the panel simulator's tuner T scenes on master, including the failed-tune grey T

Agent: pmr171-dev, Sonnet. Call budget 20, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 03:50 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". The tuner's screen icon must show its states right (the owner asked for an on/off icon). tuner-switch part 4 never saw the failed-tune grey T pass in the simulator.

## Read only
- `~/Work/pmr171-wt/tuner-plan/docs/reports/tuner-plan.md` (draft PR #16, read-only for you): § 3 job 7.
- `tools/panelsim/` (its scenes and `check.py`), the tuner scenes it lists.

## What to do
1. Run the panel simulator's tuner scenes on this branch (made from master) and check each T state: off, on, tuning, matched, failed (grey T). 2. If a scene is missing or fails, add or fix the scene (not the firmware), or say what the firmware does wrong with file:line. 3. Report `docs/reports/tuner-sim-check.md` with each state seen.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh python3 -I tools/panelsim/check.py` (see `tools/merge-check.sh` line 32 for the exact form).

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-sim-check` on branch `tuner-sim-check` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-sim-check.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-sim-check.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
