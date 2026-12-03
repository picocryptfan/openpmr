# kbd-rx: the radio's CW, RTTY and BPSK31 decoders' text to the app, shown in the web app, and PSK63

Agent: pmr171-dev, Opus high (fork glue between the audio interrupt's decoders and the link). Call budget 44, hard: about 6 for reading, 18 for item 1, 8 for item 2, 6 for item 3, 2 for builds, the last 4 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner's goal is to run the radio 100% from a phone or laptop. The protocol has TEXT (0x50, decoder text, stream 4, cap bit 4) and TEXT_SEND targets 2 RTTY and 3 PSK (`docs/protocol.md` lines 55-58), but no fork code sends TEXT: the app can't see what UHSDR's CW, RTTY and BPSK31 decoders print on the radio's screen. This job does the receive side; the RTTY and PSK send queue is the next job.

## Start

Worktree `/home/user/Work/pmr171-wt/kbd-rx`, branch `kbd-rx` in main (from master ce98838) and the fork (`uhsdr/`, from `pmr171` 4119e9c0). Read `docs/protocol.md` lines 25-30, 55-58 and 116 (streams). Search, don't read whole files: in the fork, where UHSDR's CW decoder, RTTY and BPSK decoders put each character for the screen (`cw_decoder.c`, `rtty.c`, `psk.c` or similar, and the UI call they make), which context that runs in (the audio interrupt or the main loop), and how another glue sends a stream message to each session (`pmr171_dec_glue.c`'s NAVTEX text, the stream checks in `pmr171_oproto_glue.c`). In main: `firmware/oproto/` (TEXT's encoder), `web/oproto.js`, `web/decoders.js` and `web/cw.js` (where text from the radio could show).

## What to do

1. **TEXT from the radio:** each character the CW, RTTY or BPSK31 decoder prints also goes to every session that takes stream 4, as TEXT with the source byte (if `docs/protocol.md` doesn't define the values, define them to match TEXT_SEND's targets: 1 CW, 2 RTTY, 3 PSK, in the protocol doc and the C, Python and JS codecs with a vector each), end of line where the decoder ends one, a few characters a message at most every 100 ms or so (not one message a character). Where a decoder runs in the audio interrupt, the characters go through a small ring the main loop drains; nothing the interrupt reads in `.bank2_ro`; a full ring drops and counts. Set cap bit 4. Host tests: the ring and the batching in a glue test, seen failing first.
2. **The web app:** the text shows by source where the decoders' text shows today (or a "Keyboard" section beside typed CW if that fits better: say which), with the stream turned on when that view is open and off when it closes. Node tests for the parsing.
3. **PSK63:** if UHSDR's BPSK has a rate setting or table, add 62.5 baud (receive, and send if UHSDR's PSK send shares it), a menu choice beside BPSK31; if it needs more than a table row and a filter, say what and leave it for Next.

Nothing that keys TX in this job. The receive-only image keeps every part of this (it is receive).

## Leave alone

TEXT_SEND and any TX (the next job's), `firmware/datac/`, `firmware/arq/`, `firmware/cwtext/`, the CW send glue, the store's format beyond one setting if PSK63 needs it (say its id), sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. Another job (tidy-1) edits `pmr171_oproto_glue.c` near line 570 and `pmr171_dec_glue.c`'s WEFAX_STATE: keep your edits in those two files small and away from there. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/kr-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while another job or the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at master's 37. Host: the tests by name, the protocol vectors (C, Python, JS), the web's node tests, and `make -s -C firmware check`. Skip `make test`. Commit and push after each item, in both repositories (`git push -q -u origin kbd-rx` the first time in each). Docs in commits of their own.

## Report

`docs/reports/kbd-rx.md`, at most 26 lines: where each decoder's text was taken and in which context, the ring and batching, the source values, the web view, PSK63 or why not, both images' warnings and bank 1 free, the layout line, the check counts, and what the send job (kbd-tx) must know (where UHSDR's RTTY and PSK send take text, how they key TX). Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
