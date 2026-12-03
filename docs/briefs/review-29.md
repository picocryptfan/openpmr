# review-29: review of our ARQ (`firmware/arq`) and cryptdata version 3

Agent: pmr171-dev, Opus xhigh (a review of a protocol the radio will key TX for, with encryption). Call budget 34, hard: about 6 for reading the design, 20 for the review, 4 for checks, the last 4 for the report. Written 3 Dec 2026 10:49 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-29`, branch `review-29` in main (from `arq-lean`, 6117c5f) and the fork (`uhsdr/`, not changed). The code under review is `git diff 1b2c0f9..6117c5f -- firmware/` (about 1,300 lines of code and 1,000 of tests): `firmware/arq/arq.c`, `arq.h`, `arq_crypt.c`, `arq_crypt.h`, and the version 3 additions in `firmware/cryptdata/cryptdata.c` and `.h`. The design it follows: `docs/arq-design.md` §2 (lines 34-77, including "Choices made in job 4"). Read `docs/reports/arq-host.md` (the two jobs' reports) and `docs/hop-crypt-design.md` §2 for the key and nonce rules. Read the code under review in full; search, don't read, everything else.

## What to look for, worst first

1. **Encryption:** a nonce or counter that can repeat under one key (a resumed message, a retry, a chunk sealed twice, two sessions with the same id, a reboot), a frame accepted before its tag is checked, a tag check that isn't constant time, plain bytes left in caller memory, a wrong key that changes state, version 2's format or behaviour changed.
2. **Memory safety:** every length and offset from a received frame checked before use (a frame of each type cut at each byte, a unit index past the maps, a message length past the caller's memory), integer overflow in sizes, the held-message store's eviction.
3. **The protocol:** a state that can hang (no timer leaves it), a lost ACK that duplicates or drops data, a resumed message stitched wrong, a turn that lets both stations key at once, the 500 ms reply gap against the radio's TX to RX switching, the ID timer never missed during a long over.
4. **Fit for the radio:** stack use per call, anything that would be slow on the M7 at 400 MHz per frame, anything not safe to call from the main loop only.

For each finding, try to prove it with a host test in scratch (`$CLAUDE_JOB_DIR/tmp/r29-*`, built by hand with `cc`, never in `firmware/test/`): a finding with a failing test is CONFIRMED, one without is PLAUSIBLE. No fixes in the code: a later job fixes them from your report.

## Leave alone

Every source file: this job reads and reports. The fork, `firmware/datac/`, `firmware/third_party/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch only under `$CLAUDE_JOB_DIR/tmp/r29-*`, never `/tmp`.

## Checks

`make -C firmware test_arq test_arqsim test_arqx test_cryptdata` (by name; skip `make test`). The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim.

## Report

`docs/reports/review-29.md`, at most 40 lines: each finding with its severity (high: data loss, a key or plain text exposed, a crash or a hang; medium: wrong behaviour a user would notice; low: the rest), CONFIRMED or PLAUSIBLE, file and line, the failure in one sentence, and the fix in one sentence. Then what you checked and found sound, in a few lines. Commit it alone, push (`git push -q -u origin review-29`). Hand back at most 4 lines.
