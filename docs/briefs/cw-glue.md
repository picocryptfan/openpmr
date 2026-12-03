# cw-glue: typed CW from the app sent by the radio's keyer, and the QRSS beacon (coverage rows 9 and 11)

Agent: pmr171-dev, Opus high (fork glue that keys TX). Call budget 46, hard: about 5 for reading, 18 for item 1, 10 for item 2, 7 for builds, the last 6 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 11:18 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/cw-glue`, branch `cw-glue` in main (from master, c0a64ef) and in the fork (`uhsdr/`, from `pmr171`, 67b5be95). The owner's goal: every ham need met by the radio and a phone or laptop with no other software. Read `docs/reports/cw-text.md` § "What the fork glue needs" (lines 31-36) and `docs/protocol.md`'s TEXT, TEXT_SEND, TEXT_STATE and TEXT_STATE_GET rows (0x50-0x53). Search, don't read whole files: `firmware/cwtext/cwtext.h` (`cwt_init`, `cwt_append`, `cwt_step`, `cwt_cancel`, QRSS and DFCW), in the fork `drivers/audio/cw/cw_gen.c` (`CwGen_Process` at line 640, `CwGen_ProcessStraightKey`, how CAT keys CW: `CatDriver_CWKeyPressed`), `drivers/pmr171/pmr171_oproto_glue.c` (how a C message is handled, `OP_CAPS` and its receive-only value, how a session end clears state: `Pmr171Sstv_SessionEnd` is one), and how another firmware module is added to the fork's build (search the fork's Makefile for `cryptdata` or `ft8`).

## What to do

1. **TEXT_SEND to the keyer:** target 1 appends to a `cwt_sender` (`cwt_append`; a full queue answers ERROR busy); `cwt_step` is called once per audio block from `CwGen_Process` and drives the straight-key path the way CAT keying does, so shaping, break-in and every TX protection apply as they do for a hand key. Flags bit 0 and bit 1 as the protocol says, bit 1 with no text cancelling within one keyer tick. TEXT_STATE answers TEXT_STATE_GET and is pushed as the row says. The queue clears and keying stops when the session ends, control is taken back, the mode leaves CW, or the radio's own PTT or key is pressed. The TX policy (TX lock, TX range) refuses as it does for a hand key. The keyer's speed comes from the radio's keyer setting. The cap bit the protocol gives TEXT_SEND, set in the full image only.
2. **QRSS and DFCW beacon:** a menu row under CW for beacon mode (off, QRSS, DFCW), dot length and the beacon text (its own text setting, or the call from the station settings), started and stopped from the menu and by TEXT_SEND with the beacon target if the protocol has one (if not, say so in Next: no protocol change here). It sends through the same `cwt_step` path.

Every piece of this is TX-only: none of it is built in the receive-only image (`PMR171_RX_ONLY`), and the oproto glue still builds there (this is how merge check 28 failed: a call left unguarded). The keyer path runs in the audio interrupt: nothing it reads may sit in `.bank2_ro` (layout check 5).

## Leave alone

`firmware/cwtext/` except a bug you find (say so), the protocol and its vectors (no new message or field), `web/`, the store's format beyond the new settings rows (use the existing settings mechanism), sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/cg-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while a merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each after item 1 and again at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf`. Warnings must stay at the count the build prints as "want". Host: `make -s -C firmware check` and the by-name tests for `cwtext`. Skip `make test` (test_flash_store is slow). Commit and push after each item, in both repositories (`git push -q -u origin cw-glue` the first time in each).

## Report

`docs/reports/cw-glue.md`, at most 30 lines: how TEXT_SEND reaches the keyer, what stops it, the menu rows, both images' sizes and warnings, the layout check, what the owner would test on the radio (with no key-up into an antenna: a dummy load, their OK for each), Next (the Koch sender on the radio, coverage row 8; the USB keyboard). Branch pushed in both repositories. Hand back at most 4 lines.
