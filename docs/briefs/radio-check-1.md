# radio-check-1: the merged build on the radio, receive only (modes, power step, settings, USB control)

Agent: pmr171-dev, Sonnet (a scripted device run). Call budget 35, hard: 6 for reading, 8 for the script, 14 for the device rows, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
Merges 1 and 2 put usb-control, pa-panel, cat-modes, ptt-pa9 and dead-settings on `master` and `pmr171`. Each was checked on a computer; this is their one check on the radio before test.10. The owner's standing OK covers installing our firmware.

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-1`, branch `radio-check-1` (main only). The ELF: /home/user/Work/pmr171-open-source/build/flash/merge2-d4c573b9.elf (the merge check's build of master 8bbf6258 and fork d4c573b9). Read by search: `docs/device-runs.md` § Guards; `docs/reports/cat-modes.md` § Frames for the radio check; `docs/reports/pa-panel.md` (the link's power step); `docs/reports/dead-settings.md` (settings 359, 488, 489, 409, 551, 819-825); `docs/reports/usb-control.md` (the restart row); `pmr171/pmr171/oproto.py`, `transport.py` and `tools/rx-trial.py` (link code to reuse). The link is `/dev/ttyACM0`.

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc1/`
1. **Install**: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test /home/user/Work/pmr171-open-source/build/flash/merge2-d4c573b9.elf --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); the store valid and the calibration imported after the start (a restart if not, as device-runs says).
2. **Modes**: cat-modes' frames, CAT and link, each mode from every other, read back both ways; the expected results are in that section.
3. **Power step**: STATE_SET the step 5 to 8 and back, read back by STATE and by CAT 0x28's read if there is one.
4. **Settings**: read 359, 488 (handset: 64 expected on a store from before), 489, 409, 551 and 819-825 over the link; 406 (Frequency font) must be gone.
5. **USB control**: the restart row of usb-control (control back without a prompt after a reset, "USB control" Allow before and after).

Receive only: no key-up of any kind, no CAT 0x07, no tune or carrier, PTT on RTS left off, frequencies inside the ham bands. At the end: 3.503 MHz LSB, "USB control" Allow, the store valid, the radio left on this build.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc1/`.

## Report
`docs/reports/radio-check-1.md`, at most 30 lines: each row pass or fail with its evidence, anything not known. Commit and push branch `radio-check-1`. Hand back at most 4 lines: the failures first.
