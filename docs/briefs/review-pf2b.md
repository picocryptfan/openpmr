# review-pf2b: review the settings store's new read table, the inline erase's retry cap and the autosave skip; the protocol poll's per-call work

Agent: pmr171-dev, Opus xhigh (the settings store's read and write paths on the owner's radio). Call budget 35, hard: about 5 for reading, 16 for the review, 7 for fixes and their tests, the last 7 for the checks and report. Written 3 Dec 2026 18:40 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-fix-2`, branch `parity-fix-2` in main (2067343e) and the fork (`uhsdr/`, 045ad7a3). Read `docs/reports/pf2-fix.md` and `docs/reports/pf2-fix-2.md` whole. Then the diffs since review-pf2: `git diff cb1305b7..HEAD -- firmware` in main and `git -C uhsdr diff 1d1d0a80..HEAD`. Search, don't read whole files, for what they call.

**Restarted 4 Dec 2026 00:17 UTC.** The session crashed twice: a runaway test in another job filled memory, and the system's out-of-memory killer stopped everything. The last job's runner is gone, and its `sum.txt` in `$CLAUDE_JOB_DIR/tmp/p4-run/` holds only `test rc=0`: the three builds never ran. Your first run committed a first record (5bc83b65), and its unfinished edit (a pass-start call in `pmr171_oproto`) was lost. Read the record and carry on from it. Run the checks below yourself. The call budget for this run is 30.

## What to check, each with a verdict (sound, bug or risk) and how known

1. **Flash safety, the hard rule.** No path, new or changed, erases or programs sectors 0, 14 or 15, the serial EEPROM, or anything with the banks swapped. Trace the inline channel erase, its 3-try cap and `pmr171_chan_erase_stuck`, a page transfer, and the power-off save.
2. **The read table** (`pmr171_tab_get`). It must give the value the old full scan gave, every time. Check:
   - every program, erase and page transfer, on every path, drops or updates the table; the last bug found was a page erase that didn't;
   - boot with two valid pages, and power lost mid-transfer;
   - a torn slot, and a slot that reads differently later;
   - virtual addresses past 1023, if any exist;
   - any reader outside the main loop (an interrupt, or the CAT or protocol paths mid-pass) that could see the table half built.
   A wrong value here could quietly change a setting, so say how sure you are.
3. **The autosave skip.** When it skips, does the power-off save always get to run its transfer on battery? Say what is lost if it doesn't, and whether the count in `pmr171_autosave[2]` can grow without bound.
4. **`Pmr171Oproto_Poll` now runs 3 times a pass** (`Pmr171Cat_ServiceMid`). List everything it does per call that should happen per ms or per pass: timeouts, counters, retries, rate limits. Give each a verdict, and fix what's wrong, with a `test_oproto` case where it reaches.
5. **Your call:** is parity-fix-2 safe to flash, receive only, as image AC?

## Leave alone

The store's format, its virtual addresses and `Flash_UpdateVariable`'s writes. `firmware/uiapps/`, the panel draw path, `tools/panelsim/`, the expander's band select, the protocol's vectors, `web/`, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/r2-*`, never `/tmp`. Stop every run you start, by its session or process group, and check it's gone; never leave a runner going when you hand back.

## Checks

Every test runs through that memory cap, a run it kills being a failure to report. The builds run only if code changed. These are the merge check's checks this branch reaches:
- `/home/user/Work/pmr171-open-source/tools/capped.sh make -s -C firmware check test`: rc 0, with the names of any failing. It takes about 15 minutes (the store test's power-loss cases), so run it detached and wait in steps of at most 280 s;
- the flash guard's checks;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each. Warnings 37, 37 and 38. It waits for the shared lock; never start two;
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free.

Commit and push after each fix, in both repositories where both change.

## Report

`docs/reports/review-pf2b.md`, at most 25 lines:
- a table: item, verdict, how known, fix or none;
- the runner's results;
- tests, layout lines, bank 1 free and warnings, if built;
- the SWD reads that will confirm each item on the radio (no halt, no write);
- Next, with your call on image AC.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
