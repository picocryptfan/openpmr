# review-fix-kbd-2: a Send while TX is up for another reason refused (BUSY), and review-kbd-2's other findings

Agent: pmr171-dev, Opus high (fork glue that keys the transmitter). Call budget 34, hard: about 4 for reading, 14 for findings 1 and 2 (one change), 4 for finding 3, 2 for finding 4, 3 for builds, the last 7 for checks and the report. Findings in this order; stop one that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 14:49 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-fix-kbd-2`, branch `review-fix-kbd-2` in main (from `review-kbd-2`, b1a4865) and the fork (`uhsdr/`, from `review-fix-kbd`, bde1671e). Read `docs/reports/review-kbd-2.md` (four findings, then "The held Send", which sets the refusal's conditions). The reviewer's failing scratch tests are in `$CLAUDE_JOB_DIR/tmp/r2-kbd/` (`test_r2.c` with `r2_cases2.c`: r2a, r2b, r2g fail). Read the glue's send path (`pmr171_cwtext_glue.c` around 370-470: `dt_send`, the move from `dt_q`, `dt_poll`); search, don't read whole files, for the rest. The glue's host test is `firmware/test/test_cwtext_glue.c` (its fk_tests case 2 asserts today's wait-then-key); the web's is `web/test/kbdtx.test.js`.

## What to do

For each finding: a test in `test_cwtext_glue.c` or `kbdtx.test.js` seen failing (bring in r2a, r2b, r2g), then the fix, then the test passing; one commit a finding (one for 1 and 2 together), in both repositories where both change.
1. and 2. **The refusal (the coordinator's decision):** in CT_IDLE, a Send (with text, or with none that would start held text) while TX is up for another reason or a TX request is pending (`ts.ptt_req` or what stands for it) answers BUSY and keys nothing, then or later. Held text stays held (nothing moves it until a Send from receive); the refused text is not added. In CT_WAIT and CT_RUN the send's own TX takes type-ahead as now. A tripped TX timer or protection never leads to a key-up from the glue. fk_tests case 2 changes to the refusal. The web's BUSY text says "TX is up: wait for receive".
3. **The move's room:** checked inside the move's IRQs-off section; when short, the text is dropped with the drop push, never cut silently.
4. **`docs/protocol.md` 57:** one sentence in TEXT_STATE's row on what the pushes mean (queued 0, room 0 at once: the end mark went in; queued 0 with room and no such push before it: dropped; room 0 otherwise: out of the mode). The message format doesn't change; no new vectors unless a value changes.

None of the fixes may build TX code into the receive-only image (`PMR171_RX_ONLY`). Nothing the audio interrupt reads may sit in `.bank2_ro`. Then update the owner's radio test in `docs/reports/kbd-tx.md`: test 7's Send only once TX is down, and the new test from review-kbd-2's last section (hold the mic's PTT, press Send: refused; release: nothing keys).

## Leave alone

`firmware/cwtext/` except a bug you find (say so), the protocol's format and vectors, `web/` outside the send box's files and its test, `firmware/datac/`, `firmware/arq/`, `firmware/olivia/` (other jobs'), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/f2-*`, never `/tmp`. Stop every run you start before you hand back; if a build is still waiting for the lock near the end of your budget, hand back with its log path rather than leave it running unsaid.

## Checks

Builds only through `tools/build-uhsdr.sh` (it waits for the shared lock; never start two): `firmware-pmr171` and `firmware-pmr171-rx` once each at the end, then `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171.elf` and quote its result line. Warnings at 37 in each image. Host: the glue test by name, the reviewer's scratch tests against the fixes, `node --test web/test/`, and `make -s -C firmware check`. Skip `make test`. Commit and push after each finding, in both repositories (`git push -q -u origin review-fix-kbd-2` the first time in each).

## Report

Add a "Fixed" section to `docs/reports/review-kbd-2.md`, at most 10 lines: each finding a line (fixed with its commits and test name, or left with the reason), the reviewer's tests against the fixes, both images' bank 1 free and warnings, the layout line, the check counts before and after, Next. Commit the report alone. Branch pushed in both repositories. Hand back at most 4 lines.
