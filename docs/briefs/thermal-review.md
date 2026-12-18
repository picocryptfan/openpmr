# thermal-review: the temperature limits of the PA and the TX path, checked for safety and for headroom left unused

Agent: pmr171-dev, Opus xhigh. Call budget 60, hard: keep the last 10 for the report and the PR. Written 2026-12-16 04:18 UTC by the coordinator.

## Why
The owner (16 Dec 2026): "go over the temperature limits of the pa and tx network to make sure our protections are 1. Safe, and 2. Not being underutilized." And their permanent rule: never assume anything. A design job (`power-watts`, running) is adding a PA temperature limit setting beside the SWR and watt protection; this review gives it the figures and their basis.

## Read only
- `docs/reports/pa-safety.md` if merged, else `~/Work/pmr171-wt/pa-safety/docs/reports/pa-safety.md` (draft PR #28, read-only for you): the protections table and the heat run.
- `docs/reports/pa-study.md` (the datasheet limits and which parts are not confirmed), `docs/reports/adc-meters.md` (the NTC on PB0, its curve), `docs/reports/tx-protect.md`, `docs/reports/power-run-16dec.md` (FM and CW watts at step 25).
- `docs/hardware-reference.md` and `docs/hardware-unknowns.md`: the PA, the driver, the low-pass filters and their relays, the tuner's relays and coils, the SWR coupler, the supply path and the fan (rows 49-53, 77-82).
- `docs/stock-firmware.md`: the stock's temperature and fan behaviour (FAN-EN-TEMP, the 70 C cut-back).
- Our code that reads the temperature and acts on it (find it from the reports' file:line).

## What to write
`docs/reports/thermal-review.md`, at most 80 lines:
1. Every part in the TX path that heat can harm (the final transistor(s), the driver, the bias, the output transformer, the low-pass filters and their relays, the tuner's relays and coils, the SWR coupler, the supply input and its fuse), each with: what is known of the part (confirmed / named in our docs but not confirmed / not known), its thermal limit and where that figure comes from (a datasheet with its page, a measurement, or "not known"), and whether our temperature sensor can see it.
2. Our limits today (refuse from 71 C, clear at 64, over 70 while keyed drops to step 1, the fan threshold, the TX timer), and the stock's, each with file:line or the stock-firmware section.
3. For each limit: safe (with the margin and its basis), too tight (headroom left unused, and how much, only where a confirmed figure shows it), or not known. Never fill a gap with a typical value: name what would settle it (a photo, a part marking, the heat run in pa-safety § 3 B).
4. Recommended limits and defaults for the new temperature setting (what it does at the limit: the owner wants protections that stop TX like the SWR one), each marked as backed by a confirmed figure or as a cautious choice until a named measurement.
5. The measurements and photos that would let the limits move up safely, best first.
Docs only, no code. Where our docs disagree with each other, say so with both places.

## Checks (from `tools/merge-check.sh`)
- Docs only: none.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/thermal-review` on branch `thermal-review` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/thermal-review.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/thermal-review.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh` (the stock analysis tool); never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). Host tests through `tools/capped.sh` and under the build lock, one heavy job at a time on this machine (`flock -w 1500 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`), never beside a build in the same worktree, and run detached (`setsid -w nohup ... > build/<job>-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls: their run time is not known and can pass 280 s.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
