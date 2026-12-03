# review-pf2: review parity-fix-2 (flash saves and erases, CAT mid-pass) before it goes on the radio, fix what is certain

Agent: pmr171-dev, Opus xhigh (flash writes and erases on the owner's radio, and a path that may run CAT work during TX/RX switching). Call budget 40, hard: about 6 for reading, 20 for the review, 8 for fixes and their tests, the last 6 for the builds, checks and report. Written 3 Dec 2026 17:35 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-fix-2`, branch `parity-fix-2` in main (58cbbf38) and the fork (`uhsdr/`, 071bef6d); you carry on from that job. Read `docs/reports/parity-fix-2.md` whole (30 lines). Then the diffs only: `git diff master...HEAD` in main and `git -C uhsdr diff pmr171...HEAD` (219 lines in the fork). Search, don't read whole files, for what the diffs call.

## What to check, each with a verdict (sound, bug, or risk) and how known

1. **Flash safety, the hard rule.** No path, new or changed, may erase or program sectors 0, 14 or 15, the serial EEPROM, or anything with the banks swapped. Trace every erase and program the diff adds or reaches: `Pmr171Flash_ChanEraseStart` and `_Poll`, the autosave's `UiConfiguration_SaveEepromValues`, a page transfer. Check:
   - a save or program started while an erase runs;
   - power-off mid-erase (the 6 s cap: what is left, and does the store recover on the next boot);
   - an erase error;
   - the SER/SNB clearing;
   - the D-cache drop.
2. **What stalls during an erase.** List what is linked in sectors 8-9 (bank 2, 0x08100000 up; use the map file or `arm-none-eabi-objdump -t` sorted by address, counts only). Say whether the main loop, the audio interrupt, the SWR and TX-timer trips or the PTT path read any of it. If the trips or the audio interrupt can stall, that is a bug: fix it if small (move the data to bank 1 or RAM), else take the erase out and say so.
3. **The autosave.**
   - The cost of one save, bounded from the code (look-ups times the page scan): a number, labelled.
   - A page transfer's erase can now come during use instead of at power-off. How long does it freeze the loop, and what does the owner notice?
   - Saving during TX is excluded; check also during a CAT band sandbox, a tuner run, an FT8 or JS8 cycle, a channel erase, and power-off.
   - The hash's cost every 500 ms.
   - If a save can freeze the loop for more than about 100 ms, find a design that stays under it (fewer look-ups; skip when only the frequency changed while still tuning), and fix it if small.
4. **CAT mid-pass (`cat_usb_service`).** It runs after the 10 ms block (a retune's relay waits) and after the panel draws.
   - Can a CAT command keyed there start TX, change band or filter, or move a relay while a relay sequence is part done? That would be hot switching and a bug.
   - Check the re-entry guard and what "switching held" means in code.
   - Every TX request must still go through the same protections as a key-up.
5. **The knob speed-up and the timers.** Correct across SysTick wrap (49 days), and with no overflow at high detent rates. Off by default, as the report says.

## Leave alone

`set-hang`'s, `rx-bandsel`'s and `band-check`'s areas (`firmware/uiapps/`, the panel draw path, `tools/panelsim/`, the expander's band select). The protocol's vectors and `web/`, the store's format, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/rp-*`, never `/tmp`. Stop every run you start, by its session or process group, and check it's gone.

## Checks

Only if code changed:
- the host tests covering it, by name;
- `make -s -C firmware check`;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, once each. It waits for the shared lock (a merge check may hold it); never start two;
- `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free.

Commit and push after each fix, in both repositories where both change.

## Report

`docs/reports/review-pf2.md`, at most 30 lines:
- a table: item, verdict, how known, fix or none;
- the sectors 8-9 contents and who reads them;
- the save's cost;
- tests, layout lines and bank 1 free if built;
- the SWD reads that will confirm each item on the radio (no halt, no write);
- Next, with your call on whether parity-fix-2 is safe to flash.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
