# tune-timestop: a tune's time stop keeps its best set

Branch `tune-timestop`, from `tune-power` (PR #133, which holds #113). No radio, no key-up.

## Finding
- `docs/reports/tune-power.md`: the glue's wall stop (`time_limit_ms + 3000`, `pmr171_tuner_glue.c`) counts relay busy time; the engine (`tun_tick`, `firmware/tuner/tuner.c`) got `dt_ms` 0 while relays moved, so its `run_ms` ran behind.
- Reproduced in `test_timestop` (`firmware/test/test_tuner.c`), a glue model: 10 ms ticks, 2 ticks per relay moved, the wall stop, keying only with no relay moving. Our search, 2 s limit, three loads at 7.1 MHz: before the fix all three ended by the wall stop at 5010 ms, result STOP (bypass, best set lost): 6 checks failed.

## Fix (a0d3f92f)
- `tun_in_t.busy_ms` (new): the time passed with relays moving, when the glue gives `dt_ms` 0. `tun_tick` adds `dt_ms + busy_ms` to `run_ms` (the tune's whole time) and, while keyed, to `keyed_ms`; `phase_ms` (settle, dwell, the prep and key waits) still gets `dt_ms` only. The glue passes `busy ? dt : 0`.
- The clock that bounds the tune is now the glue's wall time: `run_ms` gains exactly the `dt` the glue adds to `wall_ms` each tick, so the engine's time limit (`time_limit_ms`, 20 s default) ends the tune at the limit, through `end_search`: the best set within the accept limit is kept (MATCHED), else bypass with the time-limit result (TIME, or BYPASS_OK). Keying off, then the relays moving on the next unkeyed tick, is the path every other end takes.
- The glue's wall stop (`time_limit_ms + 3000`, "Tune: time limit") stays as a backstop; it can no longer come first while the engine ticks.
- Only tighter: `run_ms` and `keyed_ms` now count more time, never less, so the time keyed can't grow past the limit or TOT's cap. Busy time while keyed (the glue keys only with no relay moving, so none is expected) now counts as keyed time too. SWR trip, txprotect trips, PTT, stop key, TX policy, TOT and the power check are unchanged.
- Default chosen: none new; the field is 0 for callers that don't set it, which is the old behaviour.

## Tests (on a0d3f92f)
- `make run-tuner`: before the fix (cc80b740) 1257 checks, 6 failed (`test_timestop`: three loads stopped by the wall at 5010 ms, result STOP); after it, 1257 checks, 0 failed.
- `test_timestop` checks per load: relays moved and none asked while keyed; ended with the key off; not STOP and ended by 2010 ms of wall time; keyed time within the limit; MATCHED with the best set switched in, or bypass with TIME or BYPASS_OK.

## Notes
- cc80b740 put this report's first version in the same commit as the test; later report changes are docs-only commits.

## Next
- Owed: `tools/build-uhsdr.sh firmware-pmr171` on 04301724 or later. Started at call 25; it waited on a running merge check (`waiting: a merge check is running`) until the call budget ran out, and was stopped by its process group at 22:25 UTC (checked: nothing left). Not built, so not known to compile in the firmware.
- Owed: panelsim tuner scenes, `timeout 1500 python3 -I ~/.cache/openpmr-jobs/relays-on-2/run-scenes.py ~/Work/pmr171-wt/tune-timestop`, while no merge check runs.
- Then the radio: a tune on a load that moves many relays ends at the time limit with its best set (no key-up done here).
