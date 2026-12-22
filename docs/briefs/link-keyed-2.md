# link-keyed-2: finish link-keyed: the host tests, a streams_poll harness, TX_STATE in the host library

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 04:03 UTC by the coordinator.

## Why
The app must show TX state live while keyed (the owner: control the radio 100% from a phone or laptop). `link-keyed` (draft PR #25, this branch) fixed one cause (TX_STATE's 200 ms timer shared by the USB and Bluetooth ports, ede6ecc5) and left three steps: its report's Next.

## Read only
- `docs/reports/link-keyed.md` (this branch): all of it, short.
- The files it names: the streams poll, `pmr171/pmr171/oproto.py`, the firmware test harnesses under `firmware/`.

## What to do
1. Run `tools/capped.sh make -s -C firmware check test` alone on the branch head (detached, waited on; nothing else running in this worktree) and record the result.
2. A host harness that compiles `streams_poll` with stand-ins, and tests: a full CDC ring (2048 bytes, the host not reading) blocks STATE and TX_STATE and both resume when it drains; two ports taking METERS both get TX_STATE while keyed (fails on the code before ede6ecc5).
3. TX_STATE (0x34) in the host library `pmr171/pmr171/oproto.py`: decoded, not an error, with a test in its suite; and the web app's decoder if it lacks it (check `web/`).
4. Update `docs/reports/link-keyed.md` (a section for this part), push, and leave PR #25 as a draft with the body updated.

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh make -s -C firmware check test`.
- `(cd pmr171 && ../tools/capped.sh python3 -m pytest -q)`.
- `tools/capped.sh timeout 300 node --test web/test/` if `web/` changes.
- If code under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/link-keyed` on branch `link-keyed` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/link-keyed-2.md` (fill in Written WHEN with `date -u`). Your report is a new section of `docs/reports/link-keyed.md`, the whole file at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and update draft PR #25's body (`gh pr edit 25 --body-file ...`: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
