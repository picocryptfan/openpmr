# kbd-tx: RTTY and PSK text sent from the app (TEXT_SEND targets 2 and 3), with typed CW's stop rules

Agent: pmr171-dev, Opus high (fork glue that keys the transmitter). Call budget 46, hard: about 6 for reading, 20 for item 1, 8 for item 2, 6 for item 3, 2 for builds, the last 4 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:24 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner's goal is to run the radio 100% from a phone or laptop. kbd-rx sent the radio's RTTY and BPSK decoders' text to the app; the app still can't send RTTY or PSK: TEXT_SEND targets 2 and 3 have no queue (`pmr171_cwtext_glue.c` line 118). Typed CW (target 1) already works, with the stop rules review-cw asked for.

## Start

Worktree `/home/user/Work/pmr171-wt/kbd-tx`, branch `kbd-tx` in main and the fork (`uhsdr/`), both from `kbd-rx` (main 2c9d1f9, fork 6f4a8b4a). Read `docs/reports/kbd-rx.md` § "For kbd-tx" (lines 15-21), `docs/reports/review-cw.md` (findings 1-5 and the Fixed section: the rules a send that keys TX must keep), and `docs/protocol.md` lines 25-30 and 55-58. Search, don't read whole files: `pmr171_cwtext_glue.c` (how a typed-CW send asks for TX, its owner port, its stops, the release when nothing keyed), `uhsdr_digi_buffer.c` (`DigiModes_TxBufferPutChar` and the reader), `rtty.c` 825-836 and the matching lines in `psk.c` (TX off when the buffer runs dry), `Pmr171TxPolicy_Check`, `Pmr171Ptt_Press`, and `firmware/test/test_cwtext_glue.c` (the harness and its stubs).

## What to do

1. **The send:** TEXT_SEND target 2 in RTTY mode and target 3 in PSK mode puts the text in UHSDR's digital buffer and asks for TX through the same path as typed CW, with every rule typed CW keeps: control needed; the TX policy (TX lock, the TX range) checked before keying; the radio's PTT press, the session's end, control taken back, a mode change, a protection trip, the TX timer and TX refused each stop it and empty the queue, with no later re-key; the clear flag alone cancels within a tick; a send that keyed nothing lets TX go; another port's send is BUSY. The wrong mode for the target is refused (say with what). The buffer is read in the audio interrupt: say how the main loop's writes stay safe (single producer and consumer with the right barriers, or IRQs off for the smallest section). TEXT_STATE for targets 2 and 3 (queued, room; speed 0) as for CW, and cap bits 5 and 12 cover them. Host tests in the glue's harness, each rule seen failing first.
2. **The web app:** a send box for RTTY and PSK in kbd-rx's fold, as typed CW has (send, send now, clear, the queue from TEXT_STATE), disabled with the reason when the radio's mode isn't RTTY or PSK or the link has no control. Node tests.
3. **Echo:** the sent characters show in the app as they go out (from TEXT_STATE's queue count, or TEXT with a sent flag if the protocol has one; no new message or field: if it needs one, say so and leave it for Next).

None of this in the receive-only image (`PMR171_RX_ONLY`): the stubs answer TEXT_SEND 2 and 3 as refused there. Nothing the audio interrupt reads in `.bank2_ro`.

## Leave alone

The protocol's messages and fields (no new ones), `firmware/datac/`, `firmware/arq/`, `firmware/cwtext/` except a bug you find (say so), the CW beacon and Koch glue, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. Another job (tidy-1) edits `pmr171_oproto_glue.c` near line 570 and the CW menu ids in `ui_menu_internal.h`: keep away from both. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/kt-*`, never `/tmp`. Stop every run you start before you hand back, builds included: wait for them in the foreground with the Bash tool's timeout above their length (a build waits for the shared lock; give it up to 600 s and rerun the wait if needed).

## Checks

Builds only through `tools/build-uhsdr.sh` (never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at master's 37. Host: the glue tests by name, the web's node tests, and `make -s -C firmware check`. Skip `make test`. Commit and push after each item, in both repositories (`git push -q -u origin kbd-tx` the first time in each).

## Report

`docs/reports/kbd-tx.md`, at most 26 lines: each rule with its test and commit, the wrong-mode answer, the buffer's safety, the web box, the echo, both images' warnings and bank 1 free, the layout line, the check counts before and after, and the owner's radio test for it (RTTY and PSK into a dummy load, each key-up with the owner's OK). Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
