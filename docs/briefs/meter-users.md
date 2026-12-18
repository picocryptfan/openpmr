# meter-users: which readers take the scaled forward watts

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:32 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". The meter's forward reading is being scaled to real watts (the stock's formula tops out near 11.9 W). Every reader of it must take the right one: the watt limit must take scaled watts; others may expect the raw value.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 1 (the open items this job touches) and § 3, job A. Its paths: `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `fw/` is `firmware/`.
- `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_meters_glue.c:80-110`, `firmware/meters/meters.c:196-210`, and the readers the plan names.

## What to do
1. List every reader of the forward and reflected readings, raw or scaled, with file:line, and decide for each which it must take. 2. Fix the ones that take the wrong one, with host tests on both sides. 3. Leave out the FM loop from 28 MHz (`firmware/txcarrier/`): the `fm-10m` job fixes it; and the tuner's and sweep's 0.25 W floors (`TUN_MIN_CALC_W`, `SWR_MIN_CALC_POWER`): list them for the tuner jobs, change nothing there. 4. Report `docs/reports/meter-users.md`.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh make -s -C firmware check test` (host tests).
- If code under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/meter-users-build.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls) and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts, and run any harness that includes it. If you change many files under `uhsdr/`, the report says "full check needed".

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/meter-users` on branch `meter-users` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/meter-users.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/meter-users.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

