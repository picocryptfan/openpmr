# sweep-settle: each sweep point read on its own frequency, reads counted

Brief: `sweep-settle` (19 Dec 2026). Branch `sweep-settle`, from `meter-reads` at 7ea70c92 (#163), stacked on it. Points 1 and 2 of Aram's review of #163, "Before the sweep is used on a radio".

## Done

Code commit 9f056e6c.

1. A point's settle starts only once the radio is on the point. The glue passes `tuned_hz`: `df.tune_old` when it equals `df.tune_new`, else 0. `RadioManagement_ChangeFrequency` (radio_management.c) sets `df.tune_old` to the dial frequency once the oscillator change went through, and `STATE_UPDATE_FREQUENCY` (ui_driver.c) calls it while the two differ. The engine compares `tuned_hz` with the point's own frequency, not just old with new. So a clamped dial, a move refused in TX (which puts `tune_new` back to `tune_old`) and a retune that fails on I2C all count as not landed. New phase `PH_LAND` (keyed) between points. Point 0 is also keyed only once the radio is on it, so the key-up is never on the frequency the sweep started from. A point that moves off during its settle or dwell drops its reads and waits to land again.
2. Cap: `SWS_TUNE_TICKS_MAX` 32 ticks off the point, then `SWS_STOP_RETUNE` ("Retune failed"), unkeyed through the normal `stop()` and glue release. The UI retunes in one state of eight, at most one state a pass, and the sweep ticks at most once a pass, so a round is at most about 9 ticks. 32 ticks is more than three rounds.
3. Reads counted, not timed. A point ends after `SWS_POINT_RESULTS` (1) fresh meter results following its restart, each a full 5-read average of this point. `dwell_ms` stays as the minimum time, so the config and its checks are unchanged. If no result comes within `SWS_READ_TICKS_MAX` (40) dwell ticks, the sweep ends with `SWS_STOP_NO_READ` ("No meter reading"), unkeyed. A result comes every 5 reads, one read a pass, so about 5 ticks at any pass length. `SWS_READ_WAIT_MS` is gone. Neither new stop reason marks a point unread and goes on.
4. The `restart` comment in `swrsweep.h` now says what holds: the radio is on the point and settled, and a move off the point drops the dwell.
5. Nothing else in #163 changed: power step, TX checks, TOT and cap, and the scan flag are as they were. Panelsim's sweep scene passes `tuned_hz` (it retunes at once). Not built or run here, see Owed.

## Defaults chosen

- `SWS_TUNE_TICKS_MAX` 32, `SWS_READ_TICKS_MAX` 40, `SWS_POINT_RESULTS` 1, all counted in sweep ticks (about one per main-loop pass), never milliseconds.
- `dwell_ms` kept as a lower bound. At 10 ms or longer passes a result takes longer than the default 20 ms, so the bound rarely matters.

## Keyed time (from the test's model, not measured on a radio)

`test_retune` models the radio: the retune lands every 8th tick, one read a tick, a result every 5 reads, settle 10 ms.
- 10 ms passes: 36 points keyed 2850 ms, 79 ms a point. The default 59 points come to about 4.7 s by the same rate.
- 55 ms passes: 36 points keyed 15675 ms, 435 ms a point. 59 points come to about 25.7 s. TOT (40 s minimum) and `SWS_KEY_CAP_S` still bound it, so a 256-point sweep at slow passes stops at TOT.
- A point that never lands keeps the radio keyed at most 32 ticks (0.32 s at 10 ms passes, 1.8 s at 55 ms). A point with no result keeps it keyed at most 40 dwell ticks (0.4 s, 2.2 s). Then the sweep unkeys.

## Tests (on 9f056e6c)

- test_swrsweep: 303 checks, 0 failed. New in `test_retune`: a retune that lands every 8th tick (meter cadence and rig, curve symmetric about the resonance), 55 ms passes, point 0 never landing (never keyed), a mid-sweep retune that never lands (unkeyed, nothing read past it), and no meter result.
- With the change undone: I built the new test against `swrsweep.c` from 7ea70c92 (new header, old engine). All 6 new checks failed and every other check passed: 26 and 36 points off, 36 unread at 55 ms, sweeps "done" with 26 points read on the wrong frequency, 1656 keyed ticks with no result.
- No full suite (brief).

## Builds (on 9f056e6c)

`tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` both exited 0, with no merge check running. The rx build's flash guard: 59 checks, 0 failed. The worktree's submodules were not initialised, so I stopped a first attempt while it waited on the build lock, before it compiled anything, ran the submodule init and built again.

## Review-166 follow-up (88df2c8c)

1. The settle counts from the landing (finding 1). Before, `PH_LAND` fell through into `PH_SETTLE` and added the landing tick's whole time, so the 10 ms settle was spent before the retune. Now landing sets `phase_ms` 0 and returns. A point is one tick longer. Model figures (the same `test_retune` model): 10 ms passes, 36 points keyed 2860 ms, 79 ms a point (about 4.7 s for 59 points). 55 ms passes, 15730 ms, 436 ms a point (about 25.7 s for 59). A point still fits the 8-tick retune round.
2. New `test_leave` (finding 2): the settle waits after landing (restart 6 ticks after the tune at settle 50, 10 ms ticks), a move off mid-settle starts the settle again (9 ticks), and a radio moved off for one tick in every 11 keeps each point's own value. Each fails with its fix undone, checked by building the test against three copies of `swrsweep.c`: fall-through back (3 failures: 216 keyed ticks, restart at 5 and 8), dwell drop removed (12 points off), settle drop removed (restart at 6).
3. Two test changes the fix made necessary, for review. In `test_sweep`, the keyed-tick expectation went from 36 x 6 to 36 x 7, minus one for the last tick, which unkeys. The landing tick is now its own tick. #163's cadence control (`bad > 0` without the restart) found 0 off with the fix, at 1, 2 and 3 reads a tick, because with a retune that lands at once the extra tick fills the window with this point's reads. It now runs with the retune landing every 8th tick, as the UI does, at 1 read a tick, and shows the effect again. Its assertion is unchanged.
4. test_swrsweep on 88df2c8c: 306 checks, 0 failed. Finding 2b (the glue line has no host test) stays open: only a radio run covers it.

## meter-reads merged in, with master (meter-sync, 21 Dec 2026)
- de890c89 merges origin/meter-reads f5ec228e, which holds master a299ea5f: no conflicts.
- test_swrsweep on de890c89: 306 checks, 0 failed. No firmware build, no panelsim (`sim_main.c` is changed here; the coordinator's merge check covers it).

## Docs made out of date

None found. The `restart` comment is fixed in the code commit.

## Next

- Draft pull request with base `meter-reads`, then review. Panelsim's sweep scene was not run (one-line change). Not tried on a radio.
- Points 3 to 5 of the same review (glue tests, start-up fifth read, first read after the switch to TX) are not in this job.
