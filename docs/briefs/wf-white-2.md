# wf-white-2: the spectrum's auto-level takes its floor from the columns shown, not the band edges

Agent: pmr171-dev, Opus high (the receive display on the owner's radio). Call budget 28, hard: 3 for reading, 10 for the fix and its test, 11 for the checks and their waits, 4 for the report. Run times: a build takes 3-6 min (longer while another job holds the lock), panelsim about 5 min, and `make check test` 5-15 min. Run each one detached and wait in calls of at most 280 s; those waits count in the budget. Written 4 Dec 2026 00:24 UTC by the coordinator. If you pass about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/wf-white`, branch `wf-white` (566c32e2), fork `uhsdr/` at f049ff69: make a fork branch `wf-white` and push it with `-u` the first time. Read `docs/reports/wf-white.md` whole: it is your starting point. The owner is waiting on this.

## What to do

1. **The fix from the report**, PMR-171 builds only. Take `sd.display_offset`'s floor from the columns shown after `Pmr171MaxBins`, not from every raw bin (`ui_spectrum.c` 1736 and 1752). Other boards keep UHSDR's code as it is.
   - Under any input level, the waterfall must keep its palette's range. Strong signals go to the top colours and the noise floor stays in the lower third.
   - With a quiet band (antenna off), it must not go to all one colour either.
   - Say what the fix does when one strong carrier fills a few columns.
2. **A host test** where one fits (`test_rxpanel`, or a new one with `Pmr171MaxBins`), feeding three inputs: edges 55 dB down, a flat band, and one strong carrier. Check the floor and the colour indices.
3. **The ADC clip suspect** (20%): name the reads that tell it apart from this one, as in the report.

## Leave alone

The panel draw path and panel-speed's RAM band, the clocks, the expander's band select, the store's format, `web/`, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB, no key-up. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/w2-*`, never `/tmp`. Before you hand back, check by process list that nothing you started is still running.

## Checks

Run every test and simulator through the memory cap. A run the cap kills is a failure to report; don't raise the cap.
- `/home/user/Work/pmr171-open-source/tools/capped.sh make -s -C firmware check test`: rc 0, with the names of any failing;
- `/home/user/Work/pmr171-open-source/tools/capped.sh ~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, with the count, and any waterfall scene that changed;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each: warnings 37, 37 and 38. Never start two;
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free.

Commit and push after each item, in both repositories where both change.

## Report

Add a section "wf-white-2" to `docs/reports/wf-white.md`, at most 12 lines:
- the fix and its test;
- the strong-carrier case;
- the checks;
- the SWD reads that confirm it on the radio;
- Next.

Commit the report alone. Push the branch in both repositories. Hand back at most 4 lines.
