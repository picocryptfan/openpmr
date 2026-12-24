# tuner-app: the tuner in the apps: its state, on/off, tune and its result

Agent: pmr171-dev, Opus high. Call budget 60, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 04:03 UTC by the coordinator.

## Why
The owner wants to control the radio 100% from a phone or laptop, with an app "world class, to compete with $1000's of dollar professional software". The tuner has no panel in the apps yet.

## Read only
- `docs/reports/tuner-plan.md` if merged, else `~/Work/pmr171-wt/tuner-plan/docs/reports/tuner-plan.md` (draft PR #16, read-only for you): § 1 and § 3 job 5.
- The link protocol doc and the firmware's tuner messages (0xA8 and any tune request; find them from `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_oproto_glue.c` and the protocol doc it names).
- The apps' existing panels in `web/` and `app/` (follow their look and structure exactly; read `STYLE.md` in `~/claude-guides/claude-style-guide` § the parts on interfaces before designing).

## What to do
1. Check the protocol carries the tuner's state (the T: off, on, tuning, matched, failed), on/off, a tune request and the end reason. If the tune request is missing, say so in the report and build only the read side (no new firmware message in this job).
2. A tuner panel in the web app and the desktop/phone app: the T state live, an on/off switch, a TUNE button (sent only through the radio's own TX checks, which hold as now: the app never bypasses them), the end reason, and VSWR-TUNER if the protocol has it.
3. Tests in the apps' suites for each state and for the button refused when the radio refuses.
4. Report `docs/reports/tuner-app.md`, with what needs the owner at the radio (one tune from the app at the lowest step).

## Checks (from `tools/merge-check.sh`)
- `flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test` if firmware changes.
- `tools/capped.sh timeout 300 node --test web/test/`, `tools/capped.sh timeout 120 node tools/page-load.js`, `tools/capped.sh timeout 240 node tools/layout-check.js` for `web/`.
- `(cd app && ../tools/capped.sh 8G timeout 2400 cargo test -q)` for `app/`, under the build lock as above (it is heavy).
- `(cd pmr171 && ../tools/capped.sh python3 -m pytest -q)` if the protocol library changes.
- Search each file you change across the build files and check scripts, and run any harness that includes it.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-app` on branch `tuner-app` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/tuner-app.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/tuner-app.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
