# review-fix-cw: fix review-cw's seven findings in the CW glue that keys TX

Agent: pmr171-dev, Opus high (fork glue that keys the transmitter). Call budget 46, hard: about 4 for reading, 14 for finding 1, 8 for finding 2, 6 for finding 3, 7 for findings 4 to 7, 3 for builds, the last 4 for checks and the report. Findings in this order; stop one that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 12:27 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-fix-cw`, branch `review-fix-cw` in main (from `review-cw`, 29f5c12) and the fork (`uhsdr/`, from `cw-glue-2`, 1e1fea05). Read `docs/reports/review-cw.md` (26 lines: seven findings, each with file, line, the failure and a fix, then what was found sound). The reviewer's test is `$CLAUDE_JOB_DIR/tmp/rc-cw/test_rc.c` (16 checks, 5 fail; it copies `cw_gen.c`'s break-timer logic rather than building `cw_gen.c`). Read the code each finding names; search, don't read whole files, for the rest. The glue's host tests are `firmware/test/test_cwtext_glue.c` and `test_send_glue.c` in main.

## What to do

For each finding: a test in `test_cwtext_glue.c` (or the test the glue's other host tests use) seen failing, then the fix, then the test passing; one commit a finding, in both repositories where both change. Where the reviewer's test copies `cw_gen.c`'s logic, make the host test reach the real code path if the glue's test harness allows it, and say which it does.
1. A send that keys no element (only spaces, only characters with no code, the stop or a take-back before the first key-down) ends TX itself: whatever asked for TX lets it go when the send ends with nothing keyed, under every TOT setting.
2. A TX drop between two beacon passes (a protection trip, the TOT, a take-back) is seen, and the beacon ends instead of keying the next pass.
3. A beacon can't outlive the app that started it: either its Start/Stop row joins the rows the app may not set over the link (`tx_ids`), or a beacon started over the link has that port as its owner and stops with it. Take the reviewer's fix unless it breaks the menu glue; say which.
4. The PTT press from the EXTI interrupt can't race the main loop's beacon start or its TX request (the press only sets a flag the main loop takes, or the two sections run with IRQs off: the smaller change).
5. With DFCW the TX policy checks the shifted frequency too (CW-U and CW-L both, the shift's sign checked).
6. Koch Spacing offers only values that work (OFF, or 5 up to Char Speed less 1), or shows OFF where it adds nothing.
7. The seven new menu ids move to the enum's end if nothing needs them in order; if something does, say what and leave them.

None of the fixes may build TX code into the receive-only image (`PMR171_RX_ONLY`); the oproto glue still builds there. Nothing the audio interrupt reads may sit in `.bank2_ro`.

## Leave alone

`firmware/cwtext/` except a bug you find (say so), the protocol and its vectors, `web/`, `firmware/datac/` and `firmware/arq/` (another job's), the store's format beyond settings 662-666, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/fc-*`, never `/tmp`.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock while the coordinator's merge check builds; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at master's 37. Host: the glue tests by name and `make -s -C firmware check`. Skip `make test` (test_flash_store is slow). Commit and push after each finding, in both repositories (`git push -q -u origin review-fix-cw` the first time in each).

## Report

Add a "Fixed" section to `docs/reports/review-cw.md`, at most 14 lines, keeping the file at most 42: each finding a line (fixed with its commits and test name, or left with the reason), the reviewer's test against the fixes, both images' sizes and warnings, the layout line, the check counts before and after, Next. Commit the report alone. Branch pushed in both repositories. Hand back at most 4 lines.
