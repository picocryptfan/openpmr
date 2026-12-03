# review-fix-kbd: fix review-kbd's six findings in the RTTY and PSK send glue, which keys TX

Agent: pmr171-dev, Opus high (fork glue that keys the transmitter). Call budget 44, hard: about 4 for reading, 16 for findings 1 and 2 (one change), 6 for finding 3, 8 for findings 4 to 6, 3 for builds, the last 7 for checks and the report. Findings in this order; stop one that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:59 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-fix-kbd`, branch `review-fix-kbd` in main (from `review-kbd`, 2b01549) and the fork (`uhsdr/`, from `kbd-tx`, f37539f1). Read `docs/reports/review-kbd.md` (six findings, each with file, line, the failure and a fix; then what was found sound and the verdict on the owner's radio test). The reviewer's failing scratch tests are in `$CLAUDE_JOB_DIR/tmp/rk-kbd/` (`test_rk.c` with `rk.c`, 6 host checks; `rk.test.js`, 2 web): finding 1 was proved against a model of `psk.c`'s postamble, not the real code. Read the code each finding names; search, don't read whole files, for the rest (`psk.c` and `rtty.c`'s buffer reads and `RadioManagement_Request_TxOff` calls, `uhsdr_digi_buffer.c`). The glue's host test is `firmware/test/test_cwtext_glue.c`; the web's is `web/test/kbdtx.test.js`.

## What to do

For each finding: a test in `test_cwtext_glue.c` or `kbdtx.test.js` seen failing, then the fix, then the test passing; one commit a finding (or one for 1 and 2 together), in both repositories where both change. Where the reviewer's test models UHSDR code, make the host test reach the real path if the glue's test stubs allow it, and say which it does.
1. and 2. **Held text keys TX:** text queued just after a stop (PSK's postamble) must not go out and leave TX up until the TOT; text held in the buffer must not go out when TX comes up for another reason (the mic's PTT, CAT, the radio's macro). The app's Stop ends any send it started, under every TOT setting.
3. **The echo:** the web app shows as sent only what the radio says went out; text the radio dropped is shown as dropped.
4. **A send while the radio records a keyer macro:** refused (BUSY), or held out of the macro: the smaller change that can't key TX into a macro.
5. **The send box:** stays usable at the end of each send.
6. **The EXTI press between the EOT check and its IRQs-off section:** no `dt_eot` left set with no send.

None of the fixes may build TX code into the receive-only image (`PMR171_RX_ONLY`); the oproto glue still builds there. Nothing the audio interrupt reads may sit in `.bank2_ro`. Then update the owner's radio test in `docs/reports/kbd-tx.md` (the reviewer's notes and tests 5 and 6 from review-kbd's last section) so it is safe as written after the fixes.

## Leave alone

`firmware/cwtext/` except a bug you find (say so), the protocol and its vectors, `web/` outside the send box's files and its test, `firmware/datac/`, `firmware/arq/`, `firmware/olivia/` (other jobs'), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/fk-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at 37 in each image. Host: the glue test by name, the web tests (`node --test web/test/`), the reviewer's scratch tests against the fixes, and `make -s -C firmware check`. Skip `make test`. Commit and push after each finding, in both repositories (`git push -q -u origin review-fix-kbd` the first time in each).

## Report

Add a "Fixed" section to `docs/reports/review-kbd.md`, at most 14 lines, keeping the file at most 46: each finding a line (fixed with its commits and test name, or left with the reason), the reviewer's tests against the fixes, both images' bank 1 free and warnings, the layout line, the check counts before and after, Next. Commit the report alone. Branch pushed in both repositories. Hand back at most 4 lines.
