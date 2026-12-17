# cap-80m: 80 m held to about 20 W at the top step, from a per-band drive table

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 04:10 UTC by the coordinator.

## Why
At power step 25 the owner measured 27 W on 80 m FM, above the stock's 20 W top range; if this radio's HF output is a single RD06HHF1 (not confirmed), that is about 3.6 A against its 3 A maximum (`docs/reports/pa-safety.md` or draft PR #28). The owner (16 Dec 2026) said yes to holding 80 m to about 20 W until photos show the transistors.

## Read only
- `docs/reports/pa-safety.md` if merged, else `~/Work/pmr171-wt/pa-safety/docs/reports/pa-safety.md` (draft PR #28, read-only for you): the 80 m and current lines.
- `docs/reports/power-run-16dec.md`.
- The HF drive path per band: `firmware/txcarrier/`, `firmware/txswitch/`, the drive factor and DAC1 values in the glue under `uhsdr/mchf-eclipse/drivers/pmr171/` (find where the band and the step meet).

## What to do
1. A per-band drive cap table, keyed by the model id and board variant as `CLAUDE.md` requires (the receive filters' tables show the pattern), every band at "no cap" except 80 m on this model: a drive scale so step 25 gives about 20 W, from the measured 27 W on FM, taking power as the square of drive (an assumption the radio row checks: say so). It applies on every mode and step on 80 m, and every protection and TX check holds as now.
2. Host tests on both sides: 80 m drive at each step is the scaled value; every other band is exactly as before; the cap can only lower drive, never raise it.
3. The radio row for the owner: 80 m FM at step 25, the owner's meter, expect about 20 W; then CW at step 25 on 80 m.
4. Report `docs/reports/cap-80m.md`; a line in `README.md`'s known limits is the coordinator's, not yours.

## Checks (from `tools/merge-check.sh`)
- `flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test` (host tests).
- If code under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/cap-80m-build.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls) and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts, and run any harness that includes it.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/cap-80m` on branch `cap-80m` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/cap-80m.md` (fill in Written 2026-12-16 04:10 UTC with `date -u`). Your report is `docs/reports/cap-80m.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
