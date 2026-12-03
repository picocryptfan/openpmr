# olivia-glue: Olivia and Contestia received on the radio, the text in the app (coverage row 34)

Agent: pmr171-dev, Opus high (fork code in the audio path and the mode arena). Call budget 46, hard: about 5 for reading, 18 for item 1, 8 for item 2, 8 for item 3, 3 for builds, the last 4 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 14:07 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/olivia-glue`, branch `olivia-glue` in main (from master 4e4f2a5 with `olivia-host` merged, 4d0b4f8) and the fork (`uhsdr/`, from `pmr171` 7a9a0cf7). Why: `firmware/olivia/` (Olivia and Contestia, host-tested, interop with fldigi's classes both ways) has no glue; the owner's goal is every ham mode on the radio and a phone or laptop with no other software. Read `docs/reports/olivia-host.md` (16 lines; line 14 is what the glue needs) and `firmware/olivia/olivia.h`. Search, don't read whole files: how the FT8 glue claims the arena and takes the decoders' audio tap (`drivers/pmr171/pmr171_ft8_glue.c`, `firmware/arena/arena.h`), how the decoders' text reaches the app over TEXT (0x50, stream 4; `docs/protocol.md` line 55, the ring kbd-rx added, `pmr171_dec_glue.c`), and the DECODER setting's values.

## What to do

1. **The receiver on the radio:** an `ARENA_OLIVIA` owner; the decoder fed from the decoders' audio tap, resampled to 8 kHz if the tap's rate differs (say the rate and the filter); the pair (Olivia and Contestia, fldigi's standard tones/bandwidth pairs) and the audio centre as stored settings in the next free ids, with ranges and defaults, and menu rows; started and stopped the way the other decoders are (a DECODER value, or the digital mode's own choice: take what fits the existing pattern and say which). The arena held only while it runs; FT8 and Olivia never at once (the claim refuses, the user sees why). Main-loop work kept off the audio interrupt: say where the decode runs and its time a second of audio, from the host figure.
2. **The text to the app:** Olivia and Contestia text on TEXT with a new source id, the protocol row updated (`docs/protocol.md`, the Python codec and the vectors if TEXT's sources are listed there), and a command or settings path for the pair and centre the app can use. Receive only: no TX, no TEXT_SEND target in this job.
3. **The web app:** the Olivia text shown, and the pair and centre set from the page, in new files (`web/olivia.js`, `web/olivia-ui.js`) with only small hooks in `index.html` and `app.js` (another job is changing `decoders.js` and `decoders-ui.js`: don't edit them). A node test in `web/test/`.

The receive-only image builds the receiver (it keys nothing); nothing the audio interrupt reads in `.bank2_ro`; bank 1 free stays above the 64 KiB floor (say the bytes Olivia costs in each image).

## Leave alone

`firmware/olivia/` except a bug you find (say so), `pmr171_cwtext_glue.c`, `web/decoders.js` and `web/decoders-ui.js` (another job's), `firmware/datac/` and `firmware/arq/`, the TX path, the store's format beyond the new rows, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/og-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at 37 in each image. Host: `run-olivia`, the glue's host test if you add one, the protocol vectors, `node --test web/test/`, `make -s -C firmware check`. Skip `make test`. If panelsim's build needs stubs for new settings rows, add them (`tools/panelsim/main/stubs.c`; the last merge check failed on exactly that) and run `python3 tools/panelsim/check.py` once at the end (about 10 minutes: in the background, checked every 4 to 5 minutes). Commit and push after each item, in both repositories (`git push -q -u origin olivia-glue` the first time in the fork).

## Report

`docs/reports/olivia-glue.md`, at most 26 lines: where the receiver runs and its time, the tap and resampler, the settings ids and menu rows, the TEXT source id and protocol rows, the web files and test, Olivia's bytes and bank 1 free in both images, warnings, the layout line, panelsim, the check counts, what the send job will need, Next. Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
