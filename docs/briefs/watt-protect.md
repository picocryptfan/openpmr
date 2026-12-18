# Brief: watt-protect (Written WHEN; queued 16 Dec 2026 05:00 UTC, waiting for usage to allow a start)
Model Opus, effort high. Budget about 40 calls.

## Goal
One watt protection for every band, always on, its limit set by the user, as `docs/reports/power-watts.md` §2 and §5 job 3 say (branch `origin/power-watts`; its last section has the owner's answers: Q4 yes, Q5 "Its always on. But the user should be able to set the limit. With safe defaults on our firmware.", Q6 yes).

## Start
Branch from `origin/pa-temp-limit` (draft PR #48: the PA temperature limit, which also changes `txprotect`), then `git merge origin/meter-users` (draft PR #30: the watt limit reads 14.12 x the forward reading at scale x1). If either merge conflicts outside files you own, stop and say so.

## What to build
1. ONE setting, 1-50 W in whole watts, default 21 W (Q4: today's HF default), on every band: ids 673-674 become one (the old HF value kept on load). The on/off (id 672) goes: always on (Q5), as the SWR trip is. Record the removed row in `development/hidden-settings.md`.
2. Over the limit for 25 results in a row: PA off and unkey, exactly as the SWR trip, never a cut-back; a latch until PTT is released; the trip's message names the watt protection.
3. It reads the larger of the shown watts (with the meter scale, setting 876) and K x F (F the forward reading at scale x1 with the forward trim; K from the model table keyed by model id and board variant, 14.12 until the meter rows 5-9 measure it, marked not measured). A mis-set meter scale can make it act sooner, never later. NaN counts as over.
4. Q6: VHF/UHF keeps its own 6 W cap in the model table, under the one setting.
5. Not in this job: refusing a power setting above the protection (Q10) needs power in watts: `pwr-watts` does it.

## Tests
Host tests, each failing with its edit taken out: one figure on every band, a low meter scale can't lift it, NaN trips, the old store loads with the old HF value, V/UHF stays at or under 6 W. Then the full host suite and `tools/build-uhsdr.sh` once. Radio for the owner: tx-plan row 10 (protection at 10 W, step 25: it unkeys).

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/watt-protect` on branch `watt-protect`. Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit. Report `docs/reports/watt-protect.md`, at most 80 lines, pushed as it grows.
- At the end: `git merge origin/master`, push, open a DRAFT pull request with `gh pr create --draft`. Never merge, approve or mark it ready.
- No TX, no radio runs. Never commit anything under `vendor/` or `swd/`; the stock image only through `tools/stock-ana.sh`; never read calibration sectors, the EEPROM or TX IF values. Public repository: no personal details.
- Builds only through `tools/build-uhsdr.sh`. While you work, run only the test binaries you change (`make -s -C firmware build/test_txprotect && firmware/build/test_txprotect`). The full host suite once at the end, under the build lock: `flock -w 3000 "${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock" tools/capped.sh make -s -j8 -C firmware check test`, detached (`setsid -w nohup ... > build/watt-protect-tests.log 2>&1 &`), waited on with `timeout 280 tail --pid=<pid> -f /dev/null`; never stop a run waiting for the lock; past your budget, say its pid and log.
- Never guess: what you can't check, write as not known. Reply in at most 15 lines: result, branch, last commit, PR number, tests in one line, what needs the owner.
