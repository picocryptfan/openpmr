# usb-entry: the radio restarts into the chip's USB updater from a SET row or the app, after a confirm on the radio

Agent: pmr171-dev, Opus high (a reset path on the owner's radio, ahead of flash writes over USB). Call budget 35, hard: about 5 for reading, 8 for item 1, 8 for item 2, 4 for item 3, the last 10 for the builds, checks and report. Written 3 Dec 2026 18:25 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner wants updates from the phone or laptop with no other software. `docs/reports/usb-cable.md` plan item 2 is this job. `web/dfu.js` (branch `dfu-web`, in review) writes the image once the radio is in the ROM updater; this job gets it there.

## Start

Worktree `/home/user/Work/pmr171-wt/usb-entry`, branch `usb-entry` in main (1a251eb5) and the fork (`uhsdr/`, f049ff69). Read `docs/reports/usb-cable.md` §1-2 (lines 5-21). Search, don't read whole files:
- `Board_Reboot` (`uhsdr/mchf-eclipse/hardware/uhsdr_board.c` 442) and the `0x38000000` word's users;
- how the SET page builds a row that opens a confirm (`firmware/uiapps/`);
- how `Pmr171Oproto` dispatches a command, and one command that answers OK, BUSY or REFUSED;
- the power-off save path;
- `docs/protocol.md`'s command table, for the next free id.

## What to do

1. **The restart, in one function** (`Pmr171Update_EnterRom` or similar), PMR-171 builds only.
   - Refuse while transmitting, and while a TX request is pending. Say how you know.
   - If a battery reading exists, refuse below its low-battery warning level, and say the level.
   - Save settings as the power-off save does, then write `0x99` to `0x38000000`, `__DSB`, `SCB_CleanDCache`, `NVIC_SystemReset`, as `Board_Reboot` does for `0x55`.
   - Never write flash itself: the ROM does the writing, driven by the page.
2. **Two ways in, one confirm.**
   - A SET row "Firmware update (USB)".
   - A protocol command at the next free id. It answers at once, OK (confirm shown) or BUSY or REFUSED with a reason, and adds a line to `docs/protocol.md`.
   - Both open a confirm on the radio that needs a key press, so a page alone can never start it. Any other key, or 30 s, cancels.
   - The confirm says, in plain words: the radio restarts into its USB updater, connect the cable and open the web app's update section. Say what the screen may do (likely it keeps the last image or goes dark: unknown until device test 1), and how to leave without updating: the web app's restart, or power off and on. Mark that last one as unconfirmed until device test 1.
3. **Host tests**, in `test_oproto` or a new test:
   - the command is refused while TX or with TX pending;
   - nothing restarts without the key press;
   - a cancel and the 30 s timeout;
   - the word and the order (save, word, cache clean, reset), through a stubbed reset.

## Leave alone

`web/` (the page's button that sends this command is a later job, after `dfu-web` merges). The store's format, `tools/swd/`, `tools/panelsim/` beyond the scenes this row changes, the expander's band select, the clocks. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written, and the flash guard's checks must still pass. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/ue-*`, never `/tmp`. Stop every run you start.

## Checks

These are the merge check's checks this branch reaches; all must pass before you report:
- `make -s -C firmware check test`: rc 0, with the names of any failing;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, and say which scenes the new row changes;
- `(cd pmr171 && ~/Work/.venv/bin/python -m pytest -q)` if the command needs a line in the Python package;
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `both`, once each. Warnings 37, 37 and 38. It waits for the shared lock; other jobs' builds may hold it for a while. Never start two;
- `tools/check-pmr171-layout.sh` on each pmr171 ELF: quote the result lines and bank 1 free.

Commit and push after each item, in both repositories where both change (`git push -q -u origin usb-entry` the first time in each).

## Report

`docs/reports/usb-entry.md`, at most 25 lines:
- the restart's refusals and order;
- the command's id and answers;
- what the confirm says;
- tests, layout lines, bank 1 free and warnings;
- what device test 1 must check: the stock bootloader takes the word, `0483:df11` appears, PA9 stays low, the rail holds, how to leave;
- Next.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
