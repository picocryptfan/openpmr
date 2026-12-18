# fm-10m: why FM on 10 m gives about 10 W at a low power step (issue #15), and the fix

Agent: pmr171-dev, Opus high. Call budget 90, hard: keep the last 12 for the checks, the report and the PR. Written 2026-12-16 03:21 UTC by the coordinator.

## Why
A tester on test.11 (v1.0-beta1-test.11) keyed FM at power step 1 (maybe 5) and read no watts on every band but 10 m, where the radio gave about 10 W (issue #15). A low step must give low power on every band. The fix decides what users get on the next test release.

## What the code does now (from the coordinator's reading; check each)
- On 10 m from 28 MHz, FM sets power by the stock's own loop: `Pmr171TxCarrier_Reading` in `uhsdr/mchf-eclipse/drivers/ui/pmr171/pmr171_txcarrier_glue.c:236-258` calls `txc_fmpl_step` (`firmware/txcarrier/txcarrier.h:114`, `txcarrier.c`), steered by the forward reading.
- That loop holds P when the measured value is at or below 0.1, and its target is step x 20/25 W.
- Our forward meter reads far low (STATUS "Found today": the stock's forward formula tops out near 11.9 W, so 23-25 W read as about 1 W; `docs/reports/tx-meter.md`). So the loop may never see its target reached and climb, or hold at the start value. Not confirmed: that is this job.

## Read only
- The files above; `docs/reports/tx-meter.md`, `docs/reports/txc-fm-digi-3.md`, `docs/reports/power-steps-3.md` (summary and Next); `docs/stock-firmware.md` on the stock's FM power loop (search "fmpl", "FM power", "loop"); `gh issue view 15`.

## What to do
1. Find the cause from the code and the stock's documented behaviour: which bands use the loop, its start value at step 1, what the forward reading is at each power, and whether the loop can climb past the step's target when the meter reads low. Write it as a host test that reproduces the climb (or shows it can't) with the meter's real formula.
2. If the cause is clear: fix it so no step can exceed its target on any band, whatever the meter reads (for example: the loop's output capped by the step's open-loop table value, and a reading under the meter's floor never treated as "below target"). Keep the stock's behaviour where the meter reads right. Host tests on both sides: steps that must move and steps that must hold, every band the loop covers.
3. If the cause needs the radio: say exactly which readings settle it, as numbered rows for the owner (lowest power, 28 MHz FM, one key-up each), and build nothing speculative.
4. Report `docs/reports/fm-10m.md`; add a short comment on issue #15 with the cause and the PR number (no tester's name).

## Checks (from `tools/merge-check.sh`)
- `tools/capped.sh make -s -C firmware check test` (the host tests).
- If glue under `uhsdr/` changes: `tools/build-uhsdr.sh firmware-pmr171` (heavy, one at a time; its run time is not known to the coordinator: run it detached, `setsid -w nohup tools/build-uhsdr.sh firmware-pmr171 > build/fm-10m-build.log 2>&1 &`, and wait with `timeout 280 tail --pid=<pid> -f /dev/null` calls), the flash size check it prints, and `tools/capped.sh python3 -I -m pytest -q -p no:cacheprovider tools/txtick`.
- Search each file you change across the build files and check scripts, and run any harness that includes it.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/fm-10m` on branch `fm-10m` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/fm-10m.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/fm-10m.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never read or commit anything under `vendor/` or `swd/` dumps, calibration values, EEPROM or TX IF numbers. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh`.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
