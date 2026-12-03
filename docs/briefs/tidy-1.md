# tidy-1: WEFAX_STATE at HELLO, one FM discriminator for SSTV and WeFax, and the CW menu ids at the enum's end

Agent: pmr171-dev, Opus high (fork glue on the link and the receive path). Call budget 40, hard: about 4 for reading, 8 for item 1, 14 for item 2, 6 for item 3, 4 for builds, the last 4 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/tidy-1`, branch `tidy-1` in main (from master ce98838) and the fork (`uhsdr/`, from `pmr171` 4119e9c0). Read `docs/reports/wefax.md`'s Next (line 46) and finding 7 of `docs/reports/review-cw.md` (lines 12 and 35). Search, don't read whole files: in the fork's `drivers/pmr171/`, `pmr171_oproto_glue.c` (how CRYPT_STATE and HOP_STATE go to each session past HELLO, near line 570) and `pmr171_dec_glue.c` (the WEFAX_STATE sender, near line 172); in main, `firmware/sstv/sstv_rx.c` (`sstv_rx_feed`, near line 232) and `firmware/wefax/wefax_rx.c` (`wefax_rx_feed`, near line 407); the fork's `Makefile` (line 283, how `firmware/` sources join the image); `ui_menu_internal.h` lines 60-80.

## What to do

1. **WEFAX_STATE at HELLO:** a session that says HELLO while a fax is coming in (or the decoder is on) gets WEFAX_STATE at once, as CRYPT_STATE and HOP_STATE do, kept while the link has no room. A host test in the glue's harness if it has one (say which), seen failing first.
2. **One FM discriminator:** both feeds mix down with an oscillator, low-pass I and Q with a FIR, and take the phase step (SSTV renormalises the oscillator every 1024 samples and clamps the frequency; WeFax renormalises every sample). Make one small module both use (a new `firmware/fmdisc/` or similar, its own host test), keeping each receiver's taps and rates. `test_sstv` and `test_wefax` must pass unchanged; say whether the outputs are bit-identical, and if not, which difference you kept and why. Add the new file to the fork's build where the receivers are. Say the bytes saved in the image and the time a sample before and after on the host.
3. **Finding 7:** check every user of the seven MENU_ ids at `ui_menu_internal.h` 69-75 for order (the `ui_menu_structure.c` rows, any range test on ids, anything in `web/` or `pmr171/` that keeps menu ids). If nothing needs them in order, move them to the enum's end; if something does, leave them and say what.

None of the changes may build TX code into the receive-only image (`PMR171_RX_ONLY`). Nothing the audio interrupt reads may sit in `.bank2_ro`.

## Leave alone

The protocol's messages and vectors (no new message or field), `firmware/datac/`, `firmware/arq/`, `firmware/cwtext/` and the CW glue beyond the menu ids, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md`, `docs/status-archive.md`, `docs/coverage.md` or `docs/next-jobs.md` (another job's). Scratch files under `$CLAUDE_JOB_DIR/tmp/t1-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at master's 37. Host: the tests by name (`test_sstv`, `test_wefax`, the new one, the glue's) and `make -s -C firmware check`. Skip `make test`. Commit and push after each item, in both repositories (`git push -q -u origin tidy-1` the first time in each).

## Report

`docs/reports/tidy-1.md`, at most 24 lines: each item with its commits and test (or left, with the reason), item 2's outputs and bytes and time, both images' warnings, the layout line, the check counts before and after, Next. Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
