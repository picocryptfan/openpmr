# review-kbd-2: review of review-fix-kbd, the fixes to the RTTY and PSK send glue, which keys TX

Agent: pmr171-dev, Opus xhigh (a review of fork code that keys the transmitter, before the owner's first TX test of it). Call budget 28, hard: about 5 for reading, 15 for the review, 4 for checks, the last 4 for the report. Written 3 Dec 2026 14:38 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-kbd-2`, branch `review-kbd-2` in main (from `review-fix-kbd`, 979ae37) and the fork (`uhsdr/`, from `review-fix-kbd`, bde1671e; not changed). The code under review is the fork's `git diff f37539f1..bde1671e` (3 files, about 70 lines: `drivers/pmr171/pmr171_cwtext_glue.c` and UHSDR's `uhsdr_digi_buffer.c`/`.h`) and main's `git diff 2b01549..979ae37 -- firmware web` (the glue's host test, its stubs, the web send box and its test). Read `docs/reports/review-kbd.md` (the six findings, then the "Fixed" section), and the owner's radio test in `docs/reports/kbd-tx.md` (rewritten in 1b931a7). Read the glue's send path in full (`dt_q` and everything that moves text from it into UHSDR's buffer, the EOT, the stop rules); search, don't read, the rest (`psk.c` and `rtty.c`'s buffer reads and `RadioManagement_Request_TxOff`, `Pmr171TxPolicy_Check`, the TX timeout).

## What to look for, worst first

1. **TX that doesn't stop or starts unasked:** each of review-kbd's six failures re-tried against the real code; text moved from `dt_q` into UHSDR's buffer while TX is up or in the moment it drops; the EOT lost, doubled or never reached; the app's Stop under every TOT setting; session end and control taken back while text waits in `dt_q`.
2. **The held Send:** a Send made while TX is up for another reason (the mic's PTT, CAT, the radio's macro) now waits for TX to drop, then keys. The coordinator means to change that to a refusal (BUSY, the text dropped and shown as not sent), since a key-up that follows the operator's own PTT release is TX the operator didn't just ask for. Say whether that change has any hazard of its own, and what else a later Send meets in that state (a second Send, a Stop, a mode change, a session end).
3. **Concurrency:** `dt_q`, `dt_qn`, `dt_eot` and UHSDR's buffer between the main loop, EXTI and the audio interrupt; finding 6's fix (`dt_on` rechecked in the IRQs-off section); UHSDR's consumer getter now built outside unit tests (what reads it, from which context). Nothing the audio interrupt reads in `.bank2_ro`.
4. **The rest:** the drop push (queued 0, room 126 with no end-mark push before it) against `docs/protocol.md`'s TEXT_SEND words, and whether the app can tell it from an empty, finished send; the box's on and off; the receive-only image (no TX code built in); `rk.test.js`'s second case, which the fix job says feeds a reply the glue never sends.

For each finding, try to prove it with a host test in scratch (`$CLAUDE_JOB_DIR/tmp/r2-*`, a copy of `test_cwtext_glue` with a case added, built by hand), never in `firmware/test/`: a finding with a failing test is CONFIRMED, one without is PLAUSIBLE. No fixes in the code: a later job fixes them from your report. Say whether the owner's radio test in `docs/reports/kbd-tx.md` is safe to run as written, and what to change in it.

## Leave alone

Every source file: this job reads and reports. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch only under `$CLAUDE_JOB_DIR/tmp/r2-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

`make -C firmware build/test_cwtext_glue` and run it, the web tests (`node --test web/test/`), and `make -s -C firmware check`. Skip `make test`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim (the machine is busy with builds).

## Report

`docs/reports/review-kbd-2.md`, at most 30 lines: each finding with its severity (high: TX that doesn't stop or starts unasked, a crash or a hang; medium: wrong behaviour a user would notice; low: the rest), CONFIRMED or PLAUSIBLE, file and line, the failure in one sentence, and the fix in one sentence. Then the held Send (item 2) in a few lines, what you checked and found sound, and the verdict on the owner's radio test. Commit it alone, push (`git push -q -u origin review-kbd-2`). Hand back at most 4 lines.
