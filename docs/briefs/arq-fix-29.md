# arq-fix-29: fix review-29's twelve findings in the ARQ and cryptdata version 3

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for, with encryption). Call budget 48, hard: about 4 for reading, 12 for findings 1 and 2, 16 for findings 3 to 6, 10 for findings 7 to 12, the last 6 for checks and the report. Findings in this order; stop one that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 11:04 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-fix-29`, branch `arq-fix-29` in main (from `review-29`, 4d1db2b) and the fork (`uhsdr/`; not changed). Read `docs/reports/review-29.md` (27 lines: twelve findings, each with file, line, the failure and a fix). The reviewer's tests are in `build/r29-tests/` (`r29_crypt.c`, `r29_fuzz.c`, `r29_sim.c`, `r29_unit.c`, 324 lines, gitignored: built by hand with `cc` against `firmware/arq` and `firmware/cryptdata`). Read the code each finding names; search, don't read whole files, for the rest. `docs/arq-design.md` §2 is the design, `docs/hop-crypt-design.md` §2 the key and nonce rules.

## What to do

For each finding: the reviewer's test (or a new one for a PLAUSIBLE finding) moved into the right `firmware/test/test_arq*.c` or `test_cryptdata.c` and seen failing, then the fix, then the test passing. One commit a finding (fix and its test together). Where the report's fix is a design choice (finding 1's session rule, 3's margin, 5's turn rule, 11's ACK naming a message), take the report's fix unless it breaks §2, and write the rule into §2 in a sentence. Finding 1: a message's nonce space must never repeat under one key, across retries, resumes, re-seals and a reboot: say in the report how that now holds. Version 2's format and behaviour stay as they are. A PLAUSIBLE finding you can't show with a test: say so in the report and leave the code.

## Leave alone

The fork (`uhsdr/`), `firmware/datac/` and `firmware/third_party/` (another job, datac-rx, changes `firmware/datac`), the TX path, `firmware/oproto/`, `web/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/af-*`, never `/tmp`.

## Checks

The targets are `make -C firmware run-arq run-arqsim run-arqx run-cryptdata` (by name, any time) and `make -C firmware arqmodem` (11 s, once at the end). Skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each finding (`git push -q -u origin arq-fix-29` the first time).

## Report

Add a "Fixed" section to `docs/reports/review-29.md`, at most 16 lines, keeping the file at most 44: each finding a line (fixed with its commit and test name, or left with the reason), how finding 1's nonce rule holds now, the rules written into §2, the check counts before and after, Next. Commit the report alone. Branch pushed. Hand back at most 4 lines.
