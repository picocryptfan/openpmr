# cw-glue-2: the radio's PTT stops every automatic send, the QRSS and DFCW beacon, and the Koch sender on the radio (coverage rows 8, 9 and 11)

Agent: pmr171-dev, Opus high (fork glue that keys TX). Call budget 48, hard: about 5 for reading, 10 for item 1, 14 for item 2, 9 for item 3, 5 for builds, the last 5 for the report. Items in this order, item 1 first because it is a safety stop; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 11:45 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/cw-glue-2`, branch `cw-glue-2` in main (from master 67586eb) and the fork (`uhsdr/`, from `pmr171` e4b9136c, which holds cw-glue). The owner's goal: every ham need met by the radio and a phone or laptop with no other software. Read `docs/reports/cw-glue.md` (32 lines: how typed CW reaches the keyer, what stops it, the "Found" line, Next). Search, don't read whole files: in the fork `drivers/pmr171/pmr171_cwtext_glue.c`, `drivers/pmr171/pmr171_bt_glue.c` (`ptt()` at line 166: the mic PTT, which on the PMR-171 arrives through the BT module; `Pmr171Bt_PttActive`), where else the radio reads a PTT or key input, `drivers/audio/cw/cw_gen.c` (`softdds_configRunIQ`), the MENU_CW rows in `ui_menu_structure.c`, `ui_menu_internal.h`, `ui_menu.c`, and `ui_configuration.c`; in main `firmware/cwtext/cwtext.h` (QRSS, DFCW, the Koch generator) and `docs/reports/cw-text.md` line 24.

## What to do

1. **The operator's PTT stops automatic sends:** one hook, called from the BT mic PTT's press and from any other PTT or key input the radio reads, that every automatic sender listens to (typed CW now, the beacon of item 2, the ARQ later): the press cancels the send and its TX request within one audio block, and what the press itself then does is as before. A host test in the glue's tests (`test_send_glue` reads the glue) that a press mid-send stops it. Say in the report which inputs reach the hook and which can't be known without the radio (the hand key's lines: `docs/hardware-reference.md` line 160).
2. **QRSS and DFCW beacon:** as `docs/reports/cw-glue.md` Next says: rows under MENU_CW for beacon mode (off, QRSS, DFCW), dot length (1-120 s) and Start/Stop (not stored: a stored "on" would key up at boot), the stored ones as new settings rows with `EEPROM_FIRST_UNUSED` moved, the text the station call (`Pmr171Ft8_StationText`), sent through the same sender with no owning port, DFCW's dash a few Hz up on the CW tone. It stops on item 1's hook, a mode change, any TX protection, and the TX policy refuses it as it does a hand key. Say what limits a beacon left on for hours (any TX time limit the radio has, the PA's heat). The protocol has no beacon target: no protocol change; say so in Next.
3. **Koch sender on the radio:** a CW menu row that plays Koch groups (lesson, character speed and spacing as the host module takes them) through the sidetone only: it never asks for TX, in any state. The sent text shows on screen after each group. It may build in the receive-only image if nothing it needs is TX-only; say which. Grading by the decoder is Next.

Typed CW and the beacon key TX: none of that is built in the receive-only image (`PMR171_RX_ONLY`), and the oproto glue still builds there (merge check 28 failed on a call left unguarded). The keyer path runs in the audio interrupt: nothing it reads may sit in `.bank2_ro` (layout check 5).

## Leave alone

`firmware/cwtext/` except a bug you find (say so), the protocol and its vectors (no new message or field), `web/`, `firmware/datac/` and `firmware/arq/` (another job's), the store's format beyond the new settings rows, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/c2-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each after item 1 and again at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf`. Compare the warning count with master's (the latest merge check prints it: `grep -i warn build/merge-check.txt` in the main checkout, read only). Host: `make -s -C firmware check` and the by-name glue tests. Skip `make test` (test_flash_store is slow). Commit and push after each item, in both repositories (`git push -q -u origin cw-glue-2` the first time in each).

## Report

`docs/reports/cw-glue.md`: a "cw-glue-2" section, at most 20 lines, keeping the file at most 52: the hook and the inputs that reach it, the beacon's rows and what stops it, the Koch sender, both images' sizes and warnings against master's, the layout check, what the owner would test on the radio (the PTT stop and the beacon into a dummy load, their OK for each key-up; the Koch sender needs no key-up), Next (grading by the decoder, the USB keyboard, a protocol beacon target). Branch pushed in both repositories. Hand back at most 4 lines.
