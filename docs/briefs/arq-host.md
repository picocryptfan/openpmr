# arq-host: our ARQ on the host, first part (ARQ design job 4)

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for, later). Call budget 46, hard: about 5 for reading, 14 for item 1, 14 for item 2, 9 for item 3, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:10 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-host`, branch `arq-host` in main (from `datac-fit`, 1b2c0f9: it has `firmware/datac`). The fork is not changed. The owner's goal: every ham need met by the radio and a phone or laptop with no other software; data with our own ARQ is part of it. Read `docs/arq-design.md` §2 "The ARQ" (lines 34-61: frames, turns, acks and retries, speed steps, ID and the busy check, Crypt and Hop) and §4's row 4. Search, don't read whole files: `firmware/datac/datac.h` (the API: open, payload bytes, send, receive), `firmware/cryptdata/cryptdata.h` (the sealed frame format and its version), how a module and its host test are added to `firmware/Makefile` (search `test_datac`), and `docs/reports/datac-fit.md` §2's one line on LDPC time (the ARQ's timers must allow for it).

## What to do

1. **`firmware/arq/`, frames and the session:** pure C, no malloc, no clock of its own (the caller passes time in ms and gets back what to send and when). Our header as §2 "Frames" lays it out, every frame type it lists, encode and decode with every length and field checked; the session: call, accept, data, ACK (selective, as §2 says), end, and the idle timeout. Host tests: every frame type round trip, every bad frame refused, a session opened and closed.
2. **Two stations on a simulated channel:** a host test harness with two `arq` instances and a channel between them that drops, delays and corrupts frames by a seeded random generator (no modem: frames as bytes, each frame's air time from `datac` mode's frame length and bit rate in a table). Retries, lost ACKs, a message cut mid-way and resumed, turns (who sends next), the speed steps up and down on loss as §2 "Speed steps" says. Tests: a 4 KB message gets through whole at 0, 10 and 30 % frame loss, each with its count of frames and air time; at 60 % loss it ends with a clear failure, never a hang; no test runs longer than 2 s of PC time.
3. **Crypt, the ID timer and the busy hook:** frames sealed with cryptdata (the version §2 "Crypt and Hop" asks for, as a new version beside the old one, never changing the old one's format), a wrong key refused and counted; the ID timer (the station's call sent in clear at the interval §2 gives); the busy hook (the caller says the channel is busy; the ARQ waits as §2 says). Host tests of each.

## Leave alone

The fork (`uhsdr/`), `firmware/datac/` (use its API; if it lacks something, say so in Next), the TX path, `firmware/oproto/` (no protocol messages yet: that is job 5), the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Where §2 is silent or contradicts itself, pick, write the choice into §2 in a sentence, and say so in the report. Scratch files under `$CLAUDE_JOB_DIR/tmp/ah-*`.

## Checks

By-name host tests any time (`test_arq` and any you add, `test_cryptdata` if you touch its callers); skip `make test` (test_flash_store is slow), but run `make -s -C firmware check` once at the end. The coordinator's merge checks hold the build lock: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-host` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/arq-host.md`, at most 30 lines: the API in a few lines, the frame types, the tests by name with counts, the simulated results (loss, frames, air time, a line each), the choices written into §2, Next (the rest of job 4: turns and resume if not done, the radio's memory for the ARQ's state). Branch pushed. Hand back at most 4 lines.
