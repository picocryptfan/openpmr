# review-kbd: review of RTTY and PSK sends from the app (kbd-tx), which key TX

Agent: pmr171-dev, Opus xhigh (a review of fork code that keys the transmitter, before the owner's first TX test of it). Call budget 28, hard: about 5 for reading, 15 for the review, 4 for checks, the last 4 for the report. Written 3 Dec 2026 13:55 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-kbd`, branch `review-kbd` in main (from `kbd-tx`, 777b74d) and the fork (`uhsdr/`, from `kbd-tx`, f37539f1; not changed). The code under review is the fork's `git diff 6f4a8b4a..f37539f1` (3 files, about 190 lines, mostly `drivers/pmr171/pmr171_cwtext_glue.c`) and main's `git diff c39c9f7..777b74d -- firmware web` (the glue's host test and stubs, the web send box). Read `docs/reports/kbd-tx.md` (26 lines, the owner's radio test at line 23) and `docs/reports/review-cw.md` (the CW glue's last review and its fixes: the same stop rules now cover RTTY and PSK). Read the code under review in full; search, don't read, everything else (UHSDR's `DigiModes_TxBufferPutChar` in `uhsdr_digi_buffer.c`, how `rtty.c` and `psk.c` read the buffer in the audio interrupt and call `RadioManagement_Request_TxOff`, the end-of-text mark the glue adds, `Pmr171TxPolicy_Check`, the TX timeout).

## What to look for, worst first

1. **TX that doesn't stop:** a send whose TX outlives what should end it (the operator's PTT, session end, control taken back, a mode change, a protection trip, the TOT, TX refused, the buffer emptied); the end-of-text mark lost, doubled or never reached (a full buffer, a cancel between characters, text the radio's own keyboard left in the buffer); TX starting with no operator action; a send in the moment TX ends (the report's BUSY).
2. **Concurrency:** the digital buffer shared between the main loop and the audio interrupt, each access checked (a cancel racing the modulator's read, the mark written while the modulator runs, a torn index); nothing the audio interrupt reads in `.bank2_ro`.
3. **The TX policy:** TX lock and the TX range checked for every RTTY and PSK send, as for a hand key, at the mode's real transmitted frequency (RTTY's mark and space, PSK's offset).
4. **The rest:** the receive-only image (TEXT_SEND's UNKNOWN_TYPE answer against the protocol's words, nothing that keys TX built in), the web send box (what it sends on a lost link, its echo against what really went out), memory and time in the interrupt.

For each finding, try to prove it with a host test in scratch (`$CLAUDE_JOB_DIR/tmp/rk-*`, a copy of `test_cwtext_glue` with a case added, built by hand), never in `firmware/test/`: a finding with a failing test is CONFIRMED, one without is PLAUSIBLE. No fixes in the code: a later job fixes them from your report. Say whether the owner's radio test in `docs/reports/kbd-tx.md` is safe to run as written, and what to add to it.

## Leave alone

Every source file: this job reads and reports. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rk-*`, never `/tmp`.

## Checks

`make -C firmware build/test_cwtext_glue` and run it, the web tests (`node --test web/test/`), and `make -s -C firmware check`. Skip `make test`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim (the coordinator's merge check holds the build lock).

## Report

`docs/reports/review-kbd.md`, at most 30 lines: each finding with its severity (high: TX that doesn't stop or starts unasked, a crash or a hang; medium: wrong behaviour a user would notice; low: the rest), CONFIRMED or PLAUSIBLE, file and line, the failure in one sentence, and the fix in one sentence. Then what you checked and found sound, in a few lines, and the verdict on the owner's radio test. Commit it alone, push (`git push -q -u origin review-kbd`). Hand back at most 4 lines.
