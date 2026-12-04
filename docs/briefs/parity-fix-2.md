# parity-fix-2: the rest of the parity reviews' items where ours is slower or worse than the stock

Agent: pmr171-dev, Opus high (the store's saves, flash erase in the main loop, the knob, CAT timing). Call budget 55, hard: about 5 for reading, 10 for item 1, 12 for item 2, 8 for item 3, 6 for item 4, 4 for item 5, the last 10 for the builds, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 17:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-fix-2`, branch `parity-fix-2` in main (local master 8117c3ac, merge check 34's tree, not yet pushed) and the fork (`uhsdr/`, local `pmr171` 8cb84b0c). Read whole: `docs/reports/parity-ui.md` and `docs/reports/parity-radio.md` (40 lines each; this job is parity-ui rows 5-9 and parity-radio row 6), `docs/reports/parity-fix.md` (what is already done). Search, don't read whole files, in the fork and `firmware/`.

## What to do

1. **Settings saved on change (parity-ui 6).** Today the settings reach the store only from the menu's save and at power-off, so a flat or pulled battery or a crash loses them. Save after a change once things are quiet (about 10 s after the last change, nothing while TX is up), only when something changed. Give the flash wear: writes per day at a heavy guess, the store's sector life, and what one save costs. Host test.
2. **Channel store erase without the freeze (parity-ui 8).** A 128 KB bank 2 erase in the main loop stops keys, knob and screen for seconds. Start the erase and let the main loop carry on, checking the flash's busy flag each pass, with the save that needed it finished after; code and data the loop touches must not be in the sector being erased (say how you know). The flash guard and the protected sectors 0, 14 and 15 stay as they are. If it can't be made safe in budget, say why and leave it.
3. **Tuning speed-up (parity-ui 9).** UHSDR's dynamic tune assumes 4000 counts/s where ours gives about 1500 at 2 per detent, so it never steps up at hand speeds (7 to 17 detents/s). Scale it to our counter, find what the stock does (`tools/stock-ana.sh`, read only; our own words), and match it or say what you chose. Keep it off when the store says off. Host test where the glue allows.
4. **CAT replies (parity-radio 6).** Replies wait for a main-loop pass behind panel draws and 45 ms relay waits. Parse and answer pending CAT bytes at more points (after each long step of the pass), or in a short task off the USB interrupt if that's safe; give the worst reply wait before and after.
5. **Report only, no code:**
   - parity-ui 5: the spectrum and waterfall rates against the stock's default (trace it if you can).
   - parity-ui 7: keys with a double press act 0.3 s late. Name each such key on the main screen and two or three ways to cut the delay, with your pick. The double presses are in `docs/keys-plan.md` from the owner's plan; don't remove any.

## Leave alone

The panel draw path and panelsim (`band-check` is in `tools/panelsim/`), the clock tree and `spibus.h`, expander 2's band bits (`rx-bandsel`'s), the protocol's vectors, the store's format (a new field needs the coordinator), sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/p2-*`, never `/tmp`. Stop every run you start, by its session or process group, and check it's gone.

## Checks

- Host tests covering what changed, by name; `make -s -C firmware check`. Skip `make test`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, once each. It waits for the shared lock (a merge check holds it now); never start two. If one gives up on the lock, start it once more.
- `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free.
- Commit and push after each item, in both repositories where both change (`git push -q -u origin parity-fix-2` the first time in each).

## Report

`docs/reports/parity-fix-2.md`, at most 30 lines: each item, fixed or not and how, with before and after; the wear figures; the reply waits; item 5's findings and pick; tests; layout lines and bank 1 free; the SWD reads that would confirm on the radio; Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
