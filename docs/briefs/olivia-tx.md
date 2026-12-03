# olivia-tx: Olivia and Contestia sent from the app (a TEXT_SEND target), which keys TX

Agent: pmr171-dev, Opus high (fork glue that keys the transmitter). Call budget 46, hard: about 6 for reading, 20 for item 1, 6 for item 2, 5 for item 3, 3 for builds, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 15:01 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/olivia-tx`, branch `olivia-tx` in main (from local master c96f35a, which holds olivia-glue-2 and review-fix-kbd, with `review-fix-kbd-2` merged: ade56dd) and the fork (`uhsdr/`, from local `pmr171` 4f130707, which holds olivia-glue and review-fix-kbd, with `review-fix-kbd-2` merged: 597ad845). Why: the receive side is on the radio (olivia-glue); the owner's goal is every ham mode sent and received from the radio and a phone or laptop with no other software. Read `docs/reports/olivia-glue.md` line 13 (what the send needs), `docs/reports/review-kbd.md` and `review-kbd-2.md` (the send glue's stop rules and both "Fixed" sections: these rules now hold for every TEXT_SEND target), and `docs/protocol.md` 56-57 (TEXT_SEND, TEXT_STATE). Search, don't read whole files: how the FT8 glue sends (`pmr171_ft8_glue.c` near 287: the arena, the TX check, its audio into the TX path, its stops), how the RTTY and PSK targets enter the send glue (`pmr171_cwtext_glue.c`: `dt_send`, `dt_q`, the BUSY refusal), `firmware/olivia/olivia.h` (`ol_tx_prepare`, `ol_tx_fill`), and the resampler olivia-glue added.

## What to do

1. **The sender on the radio:** TEXT_SEND target 4 (Olivia, with the pair and centre set as for receive; Contestia by the pair setting) sends the text with `ol_tx_prepare/fill` under the same ARENA_OLIVIA claim, its 8 kHz samples taken to the TX path's rate, keyed through the TX check as the FT8 send is. The same rules as RTTY and PSK: queue and send, BUSY while TX is up for another reason or a PTT has asked for it, the EOT and the end of TX when the text and Olivia's tail are out, and every stop (the app's Stop under every TOT setting, PTT, session end, control taken back, a mode or pair change, a protection trip, the TOT, TX refused) ends TX and drops the rest with the drop push. Receive and send never at once in the arena; say where `ol_tx_fill` runs (main loop or the audio interrupt) and its time per block, from the host figure. A host test for the glue's new paths (in `test_cwtext_glue.c` or a new glue test), each seen failing first.
2. **The protocol:** target 4 in TEXT_SEND's row, the Python codec and the vectors if targets are listed there; TEXT_STATE as for the other targets. The receive-only image answers target 4 as it answers 2 and 3 today.
3. **The web app:** a send box on the Olivia section in `web/olivia-ui.js` with the send box's rules (`web/kbdtx*`: echo only what the radio says went out, "Not sent" for drops, BUSY's text), and `web/ft8-ui.js`'s label for FT8_STATE modes 7 and 8 (it shows "undefined"). Node tests.

No TX code in the receive-only image (`PMR171_RX_ONLY`). Nothing the audio interrupt reads in `.bank2_ro`. Bank 1 free stays above the 64 KiB floor (say the bytes the sender costs in each image). Update the owner's radio test in `docs/reports/kbd-tx.md` with one Olivia test (dummy load, the lowest power, their OK for the key-up, received by fldigi).

## Leave alone

`firmware/olivia/` except a bug you find (say so), `firmware/cwtext/`, the CW keyer's and RTTY and PSK's send paths (reuse, don't change their behaviour; their tests must still pass), `firmware/datac/`, `firmware/arq/`, `web/spots*`, `web/decoders.js`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ot-*`, never `/tmp`. Stop every run you start before you hand back; a build still waiting for the lock near the end of your budget is stopped, and you say so.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at 37 in each image. Host: the glue tests by name, `run-olivia`, the protocol vectors, `node --test web/test/`, `make -s -C firmware check`. Skip `make test`. If panelsim's build needs new stubs, add them (`tools/panelsim/main/stubs.c`) and say so; don't run panelsim (the merge check does). Commit and push after each item, in both repositories (`git push -q -u origin olivia-tx` the first time in each).

## Report

`docs/reports/olivia-tx.md`, at most 24 lines: where the sender runs and its time, the rate change, the stop rules and their tests, the protocol rows, the web files and tests, the sender's bytes and bank 1 free in both images, warnings, the layout line, the check counts before and after, the owner's test added, Next. Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
