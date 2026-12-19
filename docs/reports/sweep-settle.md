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

## Docs made out of date

None found. The `restart` comment is fixed in the code commit.

## Next

- Draft pull request with base `meter-reads`, then review. Panelsim's sweep scene was not run (one-line change). Not tried on a radio.
- Points 3 to 5 of the same review (glue tests, start-up fifth read, first read after the switch to TX) are not in this job.
