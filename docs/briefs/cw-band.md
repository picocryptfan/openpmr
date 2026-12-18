# cw-band: why CW power falls so far below FM on some bands, from the code

Agent: pmr171-dev, Opus high. Call budget 50, hard: keep the last 10 for the checks, the report and the PR. Written 2026-12-16 04:03 UTC by the coordinator.

## Why
At power step 25 the owner measured CW well under FM on every band, worst on 40 m (9.3 against 23 W), 12 m (7.6 against 19 W), 30 m and 15 m (`docs/reports/power-run-16dec.md`). The stock's CW path does not explain a per-band difference (`cw-drive-2`, draft PR #23: exp 0 bit 3, the strobe and the sideband match the stock; the stock's CW gain is 1.133 where ours is 1.0, the same on every band).

## Read only
- `docs/reports/power-run-16dec.md`.
- `~/Work/pmr171-wt/cw-drive-2/docs/reports/cw-drive-2.md` (draft PR #23, read-only for you).
- Our TX paths per mode and band: `uhsdr/mchf-eclipse/audio/tx_processor.c` (CW at zero IF, FM at the translate offset), the I/Q balance and gain trims per band, the band's drive tables (`firmware/txcarrier/`, `firmware/txswitch/`), the TX filters per band.

## What to do
1. List every value in the CW and FM drive paths that changes with the band or the frequency (I/Q trims, drive tables, the IF offset, TX filters, the TX IF), with file:line, and how each differs between CW and FM.
2. A prediction table: for each band, which of them could make CW give 0.4 of FM (40 m, 12 m) and 0.8 (80 m, 17 m), and how sure (read in code / inferred).
3. The radio rows that settle it, each one key-up at step 5 or lower: CW and FM on the same frequency on 40 m and 12 m, with the SWD reads of each candidate value. No fix unless the code alone proves the cause; then a fix with host tests on both sides.
4. Report `docs/reports/cw-band.md`.

## Checks (from `tools/merge-check.sh`)
- None for a report; if you change code: `flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`, and for `uhsdr/` code `tools/build-uhsdr.sh firmware-pmr171` and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/cw-band` on branch `cw-band` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/cw-band.md` (fill in Written 2026-12-16 04:03 UTC with `date -u`). Your report is `docs/reports/cw-band.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
