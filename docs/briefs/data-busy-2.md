# data-busy-2: the rising-SNR case's collisions and bad frames, the harness under 60 s, and a refused message's repeated DATA

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for). Call budget 44, hard: about 4 for reading, 18 for item 1, 12 for item 2, 4 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 12:24 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/data-busy-2`, branch `data-busy-2` in main (from `data-busy`, 9413ce4) and the fork (`uhsdr/`; not changed). Read the data-busy section of `docs/reports/arq-host.md` (lines 44-54: the busy detector, the finder, the harness's results, F9, F12, Next) and `docs/arq-design.md` §2 "Turns, acks and retries" and "ID and the busy check". Search, don't read whole files: `firmware/test/test_arqmodem.c` (the rising case and its step check), `firmware/datac/busy.c`, the finder in `firmware/datac/datac.c` (`datac_find_*`), and in `firmware/arq/arq.c` where a frame from the modem is taken and where a station decides to key.

## What to do

1. **The rising case:** from 0 to 15 dB the steps stop at DATAC3 (DATAC1 expected), with 3 CRC-bad frames and 2 collisions. A collision is both stations keying at once: on air that is as bad as review-29's finding 5, so find each one's cause first (the busy detector clear while the other station keys, the turnaround against the reply gap, a frame heard in the wrong mode starting a reply, or the harness itself), then the bad frames' (a decode in another mode taken as a frame, a frame CRC passed to the ARQ), then why the steps stop. A test that fails on each cause before its fix, the fix, the rising case's checks passing. Where the fix is a rule, write it into §2 in a sentence. If the harness is what's wrong, not the ARQ, say so and fix the harness.
2. **The harness under 60 s of PC time:** the finder's searches are nearly all of it (0.64 s of PC a second of audio). Keep it honest (no mode known in advance): for example search only the modes the session can be in at that moment (the signalling mode, the current step and the steps either side), or find out why pausing the other modes during a trial lost a burst and fix that. Say the PC time before and after, and what the radio's finder (job 3) should take from it.
3. **A refused message's repeated DATA:** an idle receiver answers a refused message's repeated CLOSE again but not its repeated DATA (the report's "Left"); make it answer the DATA too, as §2's refusal says, with a two-station test.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (nothing edited in the submodule), the TX path, `firmware/oproto/`, `firmware/cwtext/`, `web/`, the radio's flash store and its format, cryptdata version 2, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. No codec2 code copied into our files. Scratch files under `$CLAUDE_JOB_DIR/tmp/d2-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`run-arq run-arqsim run-arqx run-cryptdata`, `test_busy`, `test_datac`); `make -C firmware arqmodem` after each item (it takes over a minute now: run it in the foreground with the Bash tool's timeout above its length). Host builds of codec2 at `-j2` (the machine is shared). Skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. Another job and the coordinator build the radio's images: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin data-busy-2` the first time). One commit per change: never a test file in the report's commit.

## Report

Add a "data-busy-2" section to `docs/reports/arq-host.md`, at most 12 lines, keeping the file at most 66: each collision's and bad frame's cause and fix with its commit and test, why the steps stopped, the rising case's results after (frames, retries, air time, top step, PC time), the harness's PC before and after, item 3, the rules written into §2, the check counts before and after, Next. Branch pushed. Hand back at most 4 lines.
