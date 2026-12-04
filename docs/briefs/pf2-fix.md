# pf2-fix: back to the inline channel erase; saves under 100 ms; the autosave never starts a page transfer

Agent: pmr171-dev, Opus high (the settings store's save path and flash erases on the owner's radio). Call budget 40, hard: about 5 for reading, 8 for item 1, 14 for item 2, 5 for items 3-4, the last 8 for the builds, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 17:58 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-fix-2`, branch `parity-fix-2` in main (cb1305b7) and the fork (`uhsdr/`, 1d1d0a80). Read `docs/reports/parity-fix-2.md` items 1-2 and `docs/reports/review-pf2.md` whole (30 lines). Search, don't read whole files: `Pmr171Flash_ChanEraseStart`, `chanstore_service`, `Flash_UpdateVariable`, `Flash_ReadVariable`, `UiDriver_AutoSave`, `Pmr171Oproto_Poll` in the fork and `firmware/`.

## What to do

1. **Back to the inline erase.** The coordinator's call on review-pf2's question. The background erase gains little, because the loop still waits on the fonts and menus in sectors 8-9, and it brought two bugs. Go back to the inline channel erase as before parity-fix-2.
   - Keep: review-pf2's corrected comments, the guard checks, `pmr171_flash_ready` clearing SER/SNB, and the interrupts-on waits if they still apply.
   - Remove what only the background erase needed: the TX wait, queued saves, refusals and power-off wait. Say each.
   - Add a retry cap for a sector whose erase keeps failing: after N tries, stop and set a word the `symbol` row can read. Say N and the word.
   - Host test where `test_chanstore` reaches it.
2. **A save under 100 ms.** Today each of about 670 look-ups scans the page back, so a save can take 125-250 ms near a full page (review-pf2's bound).
   - Make a save read the page once: the latest value per virtual address into a RAM table, then write only the changed values. Same store format, same results.
   - Host test: the same page images give the same values read, and the same words written, as the old way. Count slot reads per save, empty, mid and near full; give the counts and a bound in ms, labelled.
   - If the store's code can't run on the host, say why and give the bound from the code.
3. **The autosave never starts a page transfer** (about 2 s of erase during use). When the next save would need one, leave it for the power-off save or a menu save, and count the skips in `pmr171_autosave`.
   - Say what is lost if the battery is pulled while skipping: the values changed since the last save, as before parity-fix-2.
4. **`Pmr171Oproto_Poll` now runs 3 times a pass** (review-pf2). List anything it does per call that should be per ms or per pass (timeouts, counters, retries), and fix what's wrong.

## Leave alone

The store's format and its virtual addresses; sectors 0, 14 and 15 and the serial EEPROM (never erased or written; the flash guard's checks must still pass). Items 3 and 4 of parity-fix-2 (knob and CAT) beyond item 4 here. `firmware/uiapps/`, the panel draw path and `tools/panelsim/`, the expander's band select. The protocol's vectors and `web/`, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/p3-*`, never `/tmp`. Stop every run you start, by its session or process group, and check it's gone.

## Checks

- Host tests by name, the flash guard's checks, and `make -s -C firmware check`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, once each. It waits for the shared lock, and a merge check holds it until about 18:30 UTC. Never start two.
- `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free.
- Commit and push after each item, in both repositories where both change.

## Report

`docs/reports/pf2-fix.md`, at most 25 lines:
- each item, done or not and how;
- the retry cap and its word;
- the slot-read counts and the bound;
- what is lost on a battery pull;
- tests, layout lines and bank 1 free;
- the SWD reads that will confirm each on the radio (no halt, no write);
- Next.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
