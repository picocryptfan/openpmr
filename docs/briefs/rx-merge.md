# rx-merge: panelsim fails on the merge of rx-sound and ui-panels

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard (room for the checks run): about 6 for reading, 14 for finding and fixing, 6 for the checks, the last 4 for the report. Written 1 Dec 2026 15:50 UTC by the coordinator. Building lane, both repositories. Worktrees: `~/Work/pmr171-wt/rx-merge` from `master` af99e5c (the merges are 7ef7df8 and 89831fa) and its `uhsdr/` from fork `pmr171` d388ab53, neither pushed yet: the push waits on this job.

## Why

The merge check on that result passed every build (warnings 38, 37, 4, 37, 37) and the pin checks, but `tools/panelsim/check.py` gives 6/9 scenes. Three of `DIFFER`'s comparisons fail, all on the `volt` region (the VFO line's right, x 236, y 40, 80 by 12):

- `lsb`: it reads S4 where `main` reads S8; the table wants no change there.
- `strong`: it reads S9+10; the table wants no change there.
- `fm`: it reads S8, the same as `main`; the table wants a change there.

`ui-panels` alone passed 9/9 (main 6bf848d, fork 8e75ed5a). `rx-sound` alone (main 3b3908a, fork 3856ec60) never ran panelsim after the coordinator's bool fix. The suspect is its loader change in `ui_configuration.c`: in panelsim's store, a missing record of ours now loads every default, so a setting behind that reading (the meter's source or mode, AGC, or the FM view) may have changed. That is a guess; check it.

## What to do

1. **Find the cause:** which branch, and which setting or change, makes the `volt` region differ this way. Panelsim's pictures are in `build/panelsim/` (view a PNG with Read). `DIFFER`'s comment and history are in `tools/panelsim/check.py` (`git log -L`); the mockup's `vfoLine` in `docs/screen-mockup.html` shows what that place should read.
2. **Fix the right side:**
   - If the firmware is wrong, fix it in the fork, with a host test where one fits.
   - If the table is out of date (for example, the reading now follows the signal, as the mockup's does), change `DIFFER` and its comment so the check still catches a real fault without depending on the simulated signal's level. Say why.
   - Either way, FM's expected difference must match what the mockup shows in FM.
3. **Checks:** one `tools/job-checks.sh` run on the final commits, as `docs/briefs/rx-sound.md` § Checks says. Panelsim 9/9, builds within `tools/warnings-baseline`.
4. **Report** `docs/reports/rx-merge.md`, at most 20 lines: the cause, the fix, the commits, the checks.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`. Don't push `master` or `pmr171`: push your own `rx-merge` branches only.

## Done when

Branch `rx-merge` is pushed in both repositories with the checks passing. Hand back at most 6 lines.
