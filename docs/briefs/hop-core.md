# hop-core: the hop pattern, cells, channel set and TX check, on the host (hop-crypt job 3)

Agent: pmr171-dev, Opus high (TX checks and key use). Call budget 36, hard: about 6 for reading, 22 for the code and tests, 3 for the checks, the last 5 for the report. Items in priority order; stop an item that grows past 12 calls and put it in Next. Written 3 Dec 2026 01:12 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/hop-core`, branch `hop-core` in main only (the fork is read, never changed), from master 44226fb (local commits not yet on origin's master; your branch push carries them). Read `docs/hop-crypt-design.md` §3 (lines 67-108), the hop rows of §4 (lines 118-125), HOP_STATE in line 128, and tests 6 and 7 (lines 136-137). Read the API part of `docs/reports/crypt-core.md` (item 2) and `firmware/crypt/crypt.h`. Then search, don't read whole files: the receive and TX filter tables keyed by model id and board variant (search `firmware/` for the band-pass and low-pass tables, e.g. `rfpath`, `bandpull`), how `firmware/txpolicy/` answers a TX request for a frequency, how `firmware/oproto/` defines a push message and its test, and how `firmware/Makefile` builds a module and its host test.

## What to do

1. **`firmware/hop/`** (C11) with `test/test_hop.c`. The pattern exactly as §3 "The pattern" says, from the `hop` sub-key through `firmware/crypt/` (no new cipher code); the slot number from a time in ms and the rate; the channel set as a range (start, end, step) or memories (first, last), at most 1000 channels. Hop cells from the filter tables, keyed by model id and board variant, never hard-coded to the PMR-171: a set whose channels don't all share one band-pass and low-pass setting is refused at the start ("Crosses a filter edge"), never split. Settings as a struct with the §4 ranges and defaults and a validate call (the menu rows come in a later fork job). No allocation; keys wiped after use.
2. **TX per hop:** before each TX dwell the channel goes through the TX policy's check for that frequency (the TX range setting in all three choices, TX lock, region); a refused channel sends nothing for that dwell and counts in "refused hops"; any protection trip (SWR, temperature, battery, TOT) ends the over. Use the policy's rules, don't change them; if one needs a change, say why in Next.
3. **HOP_STATE** in `firmware/oproto/` as line 128 says (additive, protocol 1.3's hop capability bit), with its encode and decode test; `docs/protocol.md` gets the message in the same words the other pushes use.
4. **Tests 6 and 7** in `test_hop`: two instances with one key agree over a million slots; each channel once per cycle; another key differs; a chi-square test on channel use with its threshold named; a set across a filter edge refused; a stubbed TX check failing one channel sends nothing for that dwell; an SWR trip ends the over. Add the PBKDF2-free path: tests take a fixed 32-byte master so they run fast.

## Leave alone

The fork, the screens, the store's format, the radio's flash, sectors 0, 14, 15, the serial EEPROM, `tools/swd/`, the TX path in the fork, PTT. No device. `firmware/crypt/` is used, not changed (if it needs a change, say why in Next). Another job, swr-ui, works at the same time in the fork's screens and panelsim: if you add your test to `firmware/Makefile`'s lists, add it so a merge keeps theirs too. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/hp-*`.

## Checks

`test_hop`, `test_oproto` and `test_txpolicy` by name any time. `make -s -C firmware check test` once at the end, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command; if that wait times out, don't wait again: commit, push and hand back with it listed as not run. Each in the foreground with a `timeout` above its length. Commit and push after each item.

## Report

`docs/reports/hop-core.md`, at most 25 lines: each item with commits and tests (by name, with counts); the API in a few lines; the chi-square figure; the filter-edge rule as built and which tables it reads; anything in the design that turned out wrong or unsaid (say what you chose); Next. Branch pushed. Hand back at most 4 lines.
