# Brief: pa-temp-limit (Written 2026-12-16 04:31 UTC)
Model Opus, effort high. Budget about 45 calls.

## Goal
The PA temperature limit becomes a setting beside the SWR and watt protections, as `docs/reports/power-watts.md` §3 and §5 job 2 (on branch `origin/power-watts`, read with `git show`; its last section has the owner's answers) and `docs/reports/thermal-review.md` §4 (on `origin/thermal-review`) say. The owner (16 Dec): "a temp shutoff setting that like the swr and watt limit setting"; Q7 answered yes.

## What to build
1. Setting PA TEMP LIMIT, 40-70 °C, default 70 (thermal-review §4; nothing above 70 until the measurements in its §5). Never past the model row (keyed by model id and board variant, as the receive filters are). Store id 878 (`EEPROM_FIRST_UNUSED` 879); id 877 is taken by branch `tuner-stock-search`, ids 880 up by `pwr-table`. If master has taken 878 by the time you merge, stop and say so.
2. At the limit while keyed: PA off and unkey, as the SWR trip, latched until PTT is released.
3. Key-up refused from the limit until 6 °C under it (the stock's 70/64).
4. Q7: at 5 °C under the limit while keyed, drop to the lowest step for the rest of the key-up (today's drop to step 1, now set from the limit).
5. An unknown or out-of-range reading refuses key-up (as now) and, while keyed, trips (the gap at `firmware/txprotect/txprotect.c:94`, `:162-164`).
6. One source: 70/64 is set in `firmware/meters/meters.c:12` and `txprotect.c:19`; the setting replaces both. Branch `fm-10m` also changes meters.c: keep your meters.c edit small.
7. The setting in the radio's menu, the link and the apps, wherever the SWR limit's setting is (follow it exactly). Update any doc that lists the TX protections' settings.

## Tests
Host tests in `firmware/test/test_txprotect.c`, each failing with its edit taken out: refuse at the limit, clear at the clear point, unknown refuses, unknown while keyed trips, the setting never past the model row, keyed at the limit unkeys and latches, the drop at 5 under, an old store loads with 70. Then the full host suite and `tools/build-uhsdr.sh` once.

## Not in this job
Derating, the fan, anything above 70 °C, the watt protection (`watt-protect` follows on your branch).

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/pa-temp-limit` on branch `pa-temp-limit` (made from `origin/master` by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit.
- Commit this brief first as `docs/briefs/pa-temp-limit.md` (fill in Written WHEN with `date -u`). Your report is `docs/reports/pa-temp-limit.md`, at most 80 lines, pushed as it grows so a cut-off loses nothing.
- At the end: `git merge origin/master` (resolve nothing you do not own; if it conflicts outside your files, stop and say so), push, and open a DRAFT pull request with `gh pr create --draft` (title in plain words, body: what it does, how it was checked, what needs the owner at the radio). Never merge, approve or mark it ready.
- No TX: never key the radio, never run anything that writes the radio. No radio runs at all in this job. Never commit anything under `vendor/` or `swd/`. The stock image may be read only through `tools/stock-ana.sh`; never read the calibration sectors, the EEPROM or TX IF values, and never commit calibration values. Public repository: no personal details.
- Heavy builds only through `tools/build-uhsdr.sh` (one at a time on this machine; it waits its turn). While you work, build and run only the test binaries you change (for example `make -s -C firmware build/test_txprotect && firmware/build/test_txprotect`): one small test needs no lock. The full host suite runs once at the end, under the build lock: `flock -w 3000 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -C firmware check test`, never beside a build in the same worktree, run detached (`setsid -w nohup ... > build/pa-temp-limit-tests.log 2>&1 &`) and waited on with `timeout 280 tail --pid=<pid> -f /dev/null` calls; the lock queue can be long, so never stop a run that is waiting for the lock. If you run out of budget while it waits, say so with its pid and log.
- Stock means Guohetec's firmware. What we take from the stock is checked against measurement and guarded by our own protections. Never guess: what you can't check, write as not known.
- Reply to the coordinator in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
