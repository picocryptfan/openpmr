# hc-fix: close the review's open findings on crypt-data and hop-sync

Agent: pmr171-dev, Opus xhigh (hop timing and encryption design in code). Call budget 45, hard: about 5 for reading, 10 for item 1, 8 for item 2, 6 for item 3, 6 for item 4, 4 for item 5, the last 6 for the docs and the report. Items in priority order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 04:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/hc-review`, branch `hc-review` (main only), at d1e0000. Read `docs/reports/hc-review.md` (all: findings 1-7 are this job) and `docs/hop-crypt-design.md` lines 46-60 and 78-84. Then the code by file: `firmware/hop/hopsync.c,h`, `firmware/cryptdata/`, `firmware/rng/rng.c`, their tests.

## Decided by the coordinator (nothing is on air or released yet, so the formats can change)

1. **Who rules the clock, and a radio with no fix** (findings 3 and 4): the transmitting radio's clock rules its over, as the design says. A burst whose tag passes, heard during an over, outranks app and GPS time for that over; after the over the receiver goes back to its own best source. A transmitter with no fix keys on its own clock (the RTC if set, else the epoch plus its run time) as a source of its own; HOP_STATE's time source gets a value for it (additive; both decoders' bounds and `docs/protocol.md` follow).
2. **Bursts both ends can hear** (finding 2): after the key-up burst, repeat bursts start at the transmitter's slots with s mod (5 x rate) = 0; `hs_channel` gives both ends the rendezvous channel for every dwell a burst spans (ceil(burst ms / dwell ms)), so the over pauses there. Hold and parking count missed scheduled bursts (hold after two missed, then Hop hold as now), not time since joining. The burst carries the rate and the sender's time source (nit 7), and a receiver with another rate ignores it.
3. **Old bursts** (finding 1): a replayed burst must not move a receiver whose clock is valid. Refuse, in every state, a burst from a GPS- or app-timed sender whose slot edge is more than a bound behind the own clock (50 ppm of the time since the last fix plus 2 s), and keep the last accepted burst across states. An own-clock sender's bursts are still taken (it rules its over); say that residual risk in the design.
4. **Sealed frame version 2** (finding 5): a coarse send time, u32 minutes since the hop epoch, in the sealed plaintext beside OWN ID, Target ID and the chunk count. A receiver with a valid clock drops a frame more than 10 minutes old or 2 minutes ahead (constants named, a design line each); without a valid clock only the 64-session window applies. Version 1 frames are refused. The AX.25 control and PID bytes join the associated data (nit 7).
5. **Small ones:** TIME_SET with half the round trip above the guard at the current rate sets the clock but doesn't count as synced at that rate (finding 6); `rng_session_new` refuses a session equal to any of the last 8 (nit 7).

Each with a test that fails before the change. Update `docs/hop-crypt-design.md` (formats, the time base) and `docs/protocol.md` where a field or value changed, in our own words; `web/oproto.js` and its test where HOP_STATE's values change.

## Leave alone

The fork, `firmware/crypt/`, `firmware/txpolicy/`, `firmware/txprotect/`, `tools/swd/`, `hop.c`'s pattern and TX check (its tests keep passing). No device, no USB serial port. Another job, tuner-glue, works in the fork and `firmware/oproto/`'s TUNER_STATE sending: change only HOP_STATE's lines there. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/hf-*`.

## Checks

The build lock may be held: no build that takes it, no `make check test`, no panelsim. By-name host tests only (`make -s -C firmware run-cryptdata run-hopsync run-hop run-crypt`, `make -s -C firmware build/test_oproto && firmware/build/test_oproto`, any you touch, a rng test if there is one) and `node --test web/test/`, each in the foreground with a `timeout` above its length; all pass at the end. Commit and push after each item (`git push -q origin hc-review`).

## Report

Add a section "hc-fix" to `docs/reports/hc-review.md` (the file stays at most 45 lines; shorten the open findings it closes to one line each): each item with its commit and test names, the frame's overhead now, the burst's bytes and its schedule, the residual risks, tests by name with counts, Next. Branch pushed. Hand back at most 4 lines.
