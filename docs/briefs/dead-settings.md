# dead-settings: the settings that store a value and change nothing, made to work as the stock's do

Agent: pmr171-dev, Opus high (code on settings, audio and the RTS key line). Call budget 80, hard: 12 for reading, 40 for the code and host tests, 18 for checks and the build, 10 for the report. Run times: a build 3-6 min, panelsim 15-25 min, `make -C firmware check test` 30-45 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s; builds through `tools/build-uhsdr.sh` (it waits for the machine's build lock). Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
The owner, 10 Dec 2026: "make sure we didn't remove something crutial"; and 29 Nov: full control of the radio and its settings. `keep-audit` (branch `keep-audit`, `docs/reports/keep-audit.md` § Dead controls and finding 7; read both) and `purge-map-2` (branch `purge-map-2`, `docs/reports/purge-map-2.md`) found settings that store a value and drive nothing.

## Start
Worktree `/home/user/Work/pmr171-wt/dead-settings`, branch `dead-settings` in both repositories, based on `usb-control` (main 6e6cee47, fork 3929cc77; merge order: usb-control first). Read by search: `firmware/settings/settings.c` (ST_F_STORED rows), the fork glue that applies settings, and for each item what the stock does (`docs/stock-firmware.md`, the addresses keep-audit gives).

## What to do
Make each of these do what the stock's does, through the same path a link or menu change takes, saved like any setting:
1. **Handset volume** (`settings.c:144`): the stock's HVOL, the handset's volume (keep-audit's range); also read by the speaker-amp rule (HWR expander row 0 bit 3: HVOL 65 or less).
2. **CW practice** (`settings.c:280`): the stock's TRAINING, CW practice with the keyer and sidetone and no TX at all; it must never reach a key-up (a host test shows the TX path is never called).
3. **dBm display**: the S-meter shows dBm as the stock's DBM_EN does.
4. **Frequency font**: the main frequency's font, or remove the row if ours has one font (say which).
5. **PTT on RTS**: keying by the USB port's RTS line as UHSDR's and the stock's do, off by default, through every TX rule and protection (the TX lock, the watt limit, the SWR trip, the refusals), RTS dropping or the port closing unkeys at once. A host test of each. No key-up on the radio in this job.
6. **Apps shown** (`settings.c:106`): what it should drive, or remove it (say which).
7. **The 20 UHSDR rows that load and drive nothing** (purge-map-2's R1) and `ts.pa_cw_bias` (R2): list them; leave them unless one is a duplicate of a working row, then say so.
Each with a host test that fails with its line taken out.

## On the radio
Install your build (`tools/swd/run.py flash-boot-test <elf> --write`, the owner's standing OK; never sectors 0, 14, 15 or the serial EEPROM; the store stays) only when `fuser /dev/ttyACM0` and `pgrep -f openocd` show the radio free (other jobs use it; wait in calls of at most 280 s, at most 30 minutes, else skip and say so); then read back each setting over the link. Receive only, no key-up of any kind, PTT on RTS left off.

## Leave alone
`firmware/uikeys/` (pa-panel is changing it), `firmware/txswitch/`, `firmware/txcarrier/`, `firmware/txprotect/` (read only), `firmware/opctl/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dset-*`.

## Checks and report
`tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout, pins and legacy guard ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/dead-settings-<fork hash>.elf`), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, both repositories. Report `docs/reports/dead-settings.md`, at most 30 lines. Hand back at most 4 lines.
