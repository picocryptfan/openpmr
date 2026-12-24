# tuner-cw-carrier: the tune carrier in CW, the mode put back after, as the stock does

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 03:32 UTC by the coordinator.

## Why
The owner's rule for the tuner: "We do what stock did. For all tuner preferences and settings." The stock keys its tune carrier in CW and puts the mode back after; ours doesn't set CW (tuner plan, table row 7). A tune carrier in another mode can be the wrong signal for a match.

## Read only
- `~/Work/pmr171-wt/tuner-plan/docs/reports/tuner-plan.md` (draft PR #16, read-only for you): § 1 row 7 and § 3 job 4.
- `docs/stock-firmware.md`: the tuner bullet (how the stock sets and restores the mode).
- `firmware/tuner/` and its `test_tuner`, and the tuner glue under `uhsdr/` the plan names.

## What to change
1. The tune keys its carrier in CW and puts the user's mode, sideband and filter back after every way a tune ends (done, failed, cancelled, a protection trip, a power-off in the middle by the next start-up), as the stock does. The TX checks and every protection hold during the tune exactly as now.
2. Host tests in `test_tuner` on both sides: each mode before the tune (USB, LSB, CW, FM, AM, DIGI) comes back the same after each way of ending; a tune never starts outside the user's TX range.
3. If the stock's mode handling is not clear from `docs/stock-firmware.md`, say so in the report and build only what is clear.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh make -s -C firmware check test`.
- If glue under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/tuner-cw-carrier-build.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls) and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts, and run any harness that includes it.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-cw-carrier` on branch `tuner-cw-carrier` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-cw-carrier.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-cw-carrier.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

