# link-keyed: why no TX_STATE or STATE goes out on the link while keyed

Agent: pmr171-dev, Opus high. Call budget 40, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 03:32 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". The app must show TX state live (the owner: control the radio 100% from a phone or laptop). While keyed, no TX_STATE or STATE message goes out.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 1 (the open items this job touches) and § 3, job E. Its paths: `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `fw/` is `firmware/`.
- `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_oproto_glue.c:1356-1390`, the poll in `pmr171_cat_glue.c`, `docs/protocol` or the protocol doc the glue names.

## What to do
1. Find why (a full CDC buffer, the poll skipped in TX, or other), with a host test that reproduces it with a full buffer. 2. Fix it so TX_STATE and STATE go out while keyed, without delaying the TX path or the protections (the txtick guard). 3. Report `docs/reports/link-keyed.md`.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh make -s -C firmware check test` (host tests).
- If code under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/link-keyed-build.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls) and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts, and run any harness that includes it. If you change many files under `uhsdr/`, the report says "full check needed".
- `(cd pmr171 && ../tools/capped.sh python3 -m pytest -q)` (the app protocol tests) and `tools/capped.sh timeout 300 node --test web/test/` if the protocol changes.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/link-keyed` on branch `link-keyed` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/link-keyed.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/link-keyed.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

