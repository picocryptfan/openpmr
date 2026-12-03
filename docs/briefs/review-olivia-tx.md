# review-olivia-tx: review of olivia-tx, the Olivia and Contestia sender on the radio, which keys TX

Agent: pmr171-dev, Opus xhigh (a review of fork code that keys the transmitter, before the owner's first TX test of it). Call budget 28, hard: about 5 for reading, 15 for the review, 4 for checks, the last 4 for the report. Written 3 Dec 2026 15:20 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-olivia-tx`, branch `review-olivia-tx` in main (from `olivia-tx`, 0deb70d9) and the fork (`uhsdr/`, from `olivia-tx`, 83d676fe; not changed). The code under review is the fork's `git diff 597ad845..83d676fe` (4 files, about 290 lines: `pmr171_olivia_glue.c` and its hooks in `pmr171_cwtext_glue.c` and `pmr171_ft8_glue.c`) and main's `git diff ade56dde..34335dfb -- firmware web` (the glue's host test `test_olivia_glue`, stubs, the protocol rows and codecs). Read `docs/reports/olivia-tx.md` (15 lines), the "Fixed" sections of `docs/reports/review-kbd.md` and `review-kbd-2.md` (the stop and BUSY rules every TEXT_SEND target must keep), and the diffs in full. Search, don't read, the rest: `firmware/olivia/olivia.h` (`ol_tx_prepare`, `ol_tx_fill`, the arena), `Pmr171Ft8_TxAudio` and how FT8's send keys and ends TX, `RadioManagement_Request_TxOff`, `Pmr171TxPolicy_Check`, the TX timer.

## What to look for, worst first

1. **TX that doesn't stop or starts unasked:** every stop the report lists, against the real code (the app's Stop under every TOT setting, PTT, the EXTI press, session end, control taken back, mode, pair, centre or TX source changed, TUNE, a protection trip, the TX timer, Olivia closed, TX refused); a Send while TX is up for another reason or `ts.ptt_req` is set (BUSY, nothing keyed then or later); the burst's end (the EOT push once, TX let go once, the receiver back only once TX is down); a stuck key-up if the arena claim or `ol_tx_prepare` fails after the TX request.
2. **The audio interrupt:** `ol_tx_fill` and the resampler run there. Their worst time per block on the M7 (scale the host's 5.4 us mean, and find the worst block, such as a symbol's start), anything they read in `.bank2_ro` or flash bank 2, and the hand-over between the main loop and the interrupt (who frees the arena, when, and whether the interrupt can still read it).
3. **The arena:** receive and send never at once; the receiver's resampler reused for send (state left from receive); a Send while FT8, JS8 or SSTV holds the arena.
4. **The rest:** the receive-only image (no TX code built in: show how you checked), the protocol rows against the code (target 4's room 0 for a whole burst), the two new vectors, and the host test's coverage of each stop.

For each finding, try to prove it with a host test in scratch (`$CLAUDE_JOB_DIR/tmp/ro-*`, a copy of `test_olivia_glue` with a case added, built by hand), never in `firmware/test/`: a finding with a failing test is CONFIRMED, one without is PLAUSIBLE. No fixes in the code: a later job fixes them from your report. Say whether an Olivia key-up on the radio (dummy load, lowest power, the owner present) is safe to try with this code, and what to change first if not.

## Leave alone

Every source file: this job reads and reports. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch only under `$CLAUDE_JOB_DIR/tmp/ro-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

`make -C firmware build/test_olivia_glue` and `build/test_cwtext_glue` and run them, and `make -s -C firmware check`. Skip `make test`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim (another job builds the images).

## Report

`docs/reports/review-olivia-tx.md`, at most 30 lines: each finding with its severity (high: TX that doesn't stop or starts unasked, a crash or a hang; medium: wrong behaviour a user would notice; low: the rest), CONFIRMED or PLAUSIBLE, file and line, the failure in one sentence, and the fix in one sentence. Then the interrupt's worst time, what you checked and found sound, and the verdict on a first key-up. Commit it alone, push (`git push -q -u origin review-olivia-tx`). Hand back at most 4 lines.
