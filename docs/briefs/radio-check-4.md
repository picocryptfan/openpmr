# radio-check-4: master's build on the radio, receive only (after merges 11-13: CAT 0x42/0x44/0x49, the channel import fix, the key-up bits)

Agent: pmr171-dev, Sonnet (a scripted device run). Call budget 35, hard: 6 for reading, 8 for the script, 14 for the device rows, 7 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
Merges 11-13 added CAT 0x42 (VFO or channel mode), 0x44's stock reply, 0x49 (Hop on and off), the fixed stock channel import, and key-up changes (the tuner latch strobe, the PTT source bits) that only a key-up can show. Each was checked on a computer; this is their receive-only check on the radio. The ELF: `/home/user/Work/pmr171-open-source/build/flash/merge13-dd728482.elf` (master cf050f19, fork dd728482; merge check pass).

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-4`, branch `radio-check-4` (main only). Read by search: `docs/device-runs.md` § Guards; `docs/reports/radio-check-3.md` (its rows; its scripts are in `$CLAUDE_JOB_DIR/tmp/rc3/`: reuse them); `docs/reports/cat-unknown.md`, `cat-hop.md` and `chanimport-off.md` (what each command and the import should do); how "Import channels" is started from a client (the Settings rows over the link; by search in `docs/protocol.md` and the fork's settings glue).

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc4/`
1. **Install**: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `symbol --sym pmr171_calib_imported` reads 1; `diag` no problems.
2. **radio-check-3's rows 2-4** as they ran.
3. **CAT 0x42**: 1 then 0, each echoed, and the radio's VFO/channel state read back after each (by the link's state or `diag`); 2 refused or ignored as cat-unknown says. **0x44** for one channel: the reply's length and its first byte (the channel number) only. **0x49**: on, Hop's state read back on, then off and read back off.
4. **Import channels** (the owner: losing the test radio's settings is fine): start it from a client; then for the imported channels, count how many have a receive frequency inside 0.1-1000 MHz, a mode the radio has, and a printable name, against the same counts taken from sector 14 read by SWD (read only, `tools/capped.sh`) with the stock layout (`docs/stock-firmware.md`). Counts only in anything committed: no frequency, name or channel content.
5. **Receive on 40 m USB and 2 m FM**: tune by CAT, read the S-meter and `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. At the end: Hop off, VFO mode, 3.503 MHz LSB, split, RIT and XIT off, "USB control" Allow, the store valid, the radio left on this build.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc4/`; the sector 14 read is deleted at the end.

## Report
`docs/reports/radio-check-4.md`, at most 30 lines: each row pass or fail with its evidence. Commit and push branch `radio-check-4`. Hand back at most 4 lines: the failures first.
