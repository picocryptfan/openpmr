# olivia-tx-2: Olivia's send box in the web app, the builds and checks olivia-tx didn't reach

Agent: pmr171-dev, Opus high (web code that hands text to a sender that keys TX, and the images that carry it). Call budget 36, hard: about 4 for reading, 14 for item 1, 8 for item 2, 4 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 15:19 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/olivia-tx-2`, branch `olivia-tx-2` in main (from `olivia-tx`, 0deb70d9, where the coordinator fixed the web test's vector count: node 152 of 152) and the fork (`uhsdr/`, from `olivia-tx`, 83d676fe). Read `docs/reports/olivia-tx.md` whole (15 lines) and `docs/briefs/olivia-tx.md` items 1 and 3 (the rules). Search, don't read whole files: the RTTY and PSK send box in `web/decoders.js` from 239 and its UI in `web/decoders-ui.js` (BUSY's text, the echo of what went out, "Not sent"), `web/olivia-ui.js`, `web/ft8-ui.js` (the FT8_STATE mode labels), `docs/reports/kbd-tx.md` (the owner's radio test).

## What to do

1. **Olivia's send box** (`web/olivia-ui.js`, reusing the send box's code rather than copying it): text, Send and Stop on the Olivia section with the box's rules (echo only what the radio says went out, "Not sent" for drops, BUSY's text). Olivia takes a burst whole, so text typed while a burst is on air is refused as BUSY: say so beside the box, and show the burst's air time for the pair and the text before Send, with a warning when it runs past the TX timer's setting (a 255-character burst at 32/1000 runs about 3.5 minutes). `web/ft8-ui.js`: FT8_STATE modes 7 and 8 named (it shows "undefined"). Node tests for each, with made-up text.
2. **The images:** `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` once each (it waits for the shared lock; never start two), then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at 37 in each image (say any new one and fix it if it's ours). The sender's bytes (`arm-none-eabi-nm --size-sort` for the Olivia send symbols) and bank 1 free in both images. No TX code in the receive-only image (`PMR171_RX_ONLY`: show the symbol check). If panelsim's build needs new stubs, add them (`tools/panelsim/main/stubs.c`) and say so; don't run panelsim (the merge check does).
3. **The owner's test:** one Olivia test in `docs/reports/kbd-tx.md` (dummy load, the lowest power, the owner's OK for the key-up, a short text at 8/250 received by fldigi on another receiver, then Stop mid-burst and a Send while the mic's PTT is held: refused). Docs in a commit of their own.

## Leave alone

`firmware/olivia/`, `firmware/cwtext/`, the glue's send rules (olivia-tx's; a bug you find goes in the report and Next, not a fix, unless a build fails on it), `web/decoders.js` and `web/decoders-ui.js` beyond exporting what the Olivia box reuses, `web/spots*`, `web/log*`, `web/nbems*` (other jobs'), the protocol and its vectors, `firmware/datac/`, `firmware/arq/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/o3-*`, never `/tmp`. Stop every run you start before you hand back; a build still waiting for the lock near the end of your budget is stopped, and you say so.

## Checks

Host: `test_olivia_glue` and `test_cwtext_glue` by name, `run-olivia`, `node --test web/test/`, `make -s -C firmware check`. Skip `make test`. Commit and push after each item, in both repositories where both change (`git push -q -u origin olivia-tx-2` the first time in each).

## Report

Add a section "olivia-tx-2" to the end of `docs/reports/olivia-tx.md`, at most 12 lines: the box and its tests, the labels, both images' bank 1 free, warnings and the sender's bytes, the layout line, the receive-only symbol check, the check counts, the owner's test added, Next. Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
