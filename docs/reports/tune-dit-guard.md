# Report: tune-dit-guard

Answers the follow-up in @aramder's approving review of PR #27 at 1167ed03 (a dit between a tune's start and its key-up). Stacked on `tuner-cw-carrier` (PR #27): it holds #27 until #27 merges.

## Finding (checked in the code, right)
- The glue's tuner input `.ptt` reads `ts.ptt_req`, CAT PTT and `Board_PttDahLinePressed()`; a dit taken by `RadioManagement_HandlePttOnOff` clears `ptt_req` and starts TX, so the tune never saw it.
- With TX on and `ts.tune` false, the glue's `keyed` is 0 and `.power_is_lowest` reads `ts.tune_power_level` (the lowest step), so the core went on to the key-up. `RadioManagement_Tune(true)` then sets `ts.power_level` to the lowest step with the radio already in TX. That `SwitchTxRx` skips the switch and the power setting in that case is from the review, not checked here: not known on a radio.

## Fix (e9284ace)
- `firmware/tuner`: `tun_in_t` gains `tx_other` (in TX, not keyed by the tune); `tun_tick` ends the tune with `TUN_RES_PTT` on it, as for PTT, ahead of every other step, so no key-up comes out of that tick. `TUN_RES_PTT` also drops `ptt_req` in the glue's `end_tune`.
- Glue: `.tx_other = tx && !ts.tune`. The tune keys from P_KEY to its end without unkeying, so its own TX never sets it.
- Covers any TX the tune didn't key (dit, CAT, VOX), at any point of the tune.

## Tests (e9284ace)
- New in `test_tuner`: a dit after 0 to 3 ticks of a started tune (unkeyed, dt 0 as while relays move) stops it with PTT's result, bypassed, and that tick asks for no key-up. With the abort line taken out: 4 failed of 1162; with it: 1162 checks, 0 failed.
- `test_txp_glue`: all passed. `test_txchain`: 15 checks, 102 pairs, 0 failed. `test_txpolicy`: all passed.
- Full host suite not run (the merge-check queue runs it).

## Firmware builds
- `firmware-pmr171` and `firmware-pmr171-tunerrelays` on e9284ace, then the same two with the three source files at 1167ed03 for the bytes added: started detached at 09:2x UTC, pid 2294532, script `~/Work/logs/tune-dit-guard/run.sh`, results in `run.log` there. Not finished at hand-back (the first build was still running or waiting on the build lock): results not known.
- While the base builds run, the script puts the three files at 1167ed03 in the worktree, then `git checkout HEAD --` them back; `git status` is clean only after it ends.
- Bytes added to flash bank 1: not known until the run ends (compare the `arm-none-eabi-size` lines of `fix-*` and `base-*` in `run.log`).

## Next
- Read `~/Work/logs/tune-dit-guard/run.log` when pid 2294532 has ended: both build exits, the size lines, and that the worktree is clean; add them here.
