# cw-drive-2: the stock's CW path: exp 0 bit 3, the HF strobe, the I/Q level and sideband in CW

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 10 for the checks, the report and the PR. Written 16 Dec 2026 03:32 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "Go full steam on tx, tx meter, tuner". CW gave 10 W where FM gave 23-25 W on the radio. The lead: the stock holds exp 0 bit 3 in receive during CW (Aram's reading). Row 13 of the TX plan tries it.

## Read only
- `~/Work/pmr171-wt/tx-plan/docs/reports/tx-plan.md` (draft PR #17, read-only for you): § 1 (the open items this job touches) and § 3, job C. Its paths: `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `fw/` is `firmware/`.
- `docs/reports/cw-drive.md` items a-c. `firmware/txswitch/txswitch.c:200-215`, `uhsdr/mchf-eclipse/audio/tx_processor.c:900-1030` (check the path), `cw_gen.c`.

## What to do
1. From the stock's code: exp 0 bit 3 in CW (when it is set and cleared), the HF strobe, the I/Q level and the sideband in CW, against ours. 2. Propose a setting or build flag that clears bit 3 for row 13 without SWD writes; build it only if the stock's behaviour is clear, with host tests. 3. Report `docs/reports/cw-drive-2.md`; the stock findings into `docs/stock-firmware.md`.

## Checks (from `tools/merge-check.sh`)
- Static work: the stock analysis tools outside this repository (`tools/stock-ana.sh`, `~/Work/pmr171-re`); never copy stock bytes, listings or passages into this repository: describe in our own words, with addresses, in `docs/stock-firmware.md` and the report. Each answer says how sure it is (read in code / inferred / not found). No builds needed.
- `tools/capped.sh make -s -C firmware check test` (host tests).
- If code under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; run detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/cw-drive-2-build.log 2>&1 &`, wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls) and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts, and run any harness that includes it. If you change many files under `uhsdr/`, the report says "full check needed".

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/cw-drive-2` on branch `cw-drive-2` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/cw-drive-2.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/cw-drive-2.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.

