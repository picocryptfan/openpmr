# tuner-sim-check: the panel simulator's tuner T scenes on master

Branch `tuner-sim-check` (from master b6d92c1c). Status: NOT FINISHED, stopped at the call budget (20) while the full panelsim run was still going. No firmware or scene change was needed so far.

## What exists (read from the code, not yet seen to pass)
- Scenes `tunoff`, `tunon`, `tunmatch`, `tunfail` (`tools/panelsim/main/sim_main.c` 1243-1410, listed in `check.py` MAIN_SCENES). Each sets the tuner's state, then writes `some tunT` (at least 6 pixels of the state's colour in the T's box) and `only tunT` (every pixel that colour blended on the strip) lines, and fails (`tunicon`) when the box is missing or `Pmr171Tuner_Icon()` is not the scene's state.
- tunoff: dim grey (MV_TUN_OFF 0x55524b), also checks the relay writes (`tunrelays`). tunon: white (MV_FG). tunmatch: green (MV_TUN_MATCHED 0x5fd35f), a recalled match. tunfail: grey (MV_DIM), a failed tune.
- The tuner-switch part 4 fix is in master's fork copy: `Pmr171Tuner_SimState(3)` (`uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c` 418-440) leaves bypassed and `tn.failed = 1` when `tun_start` starts nothing (the sim's stub `Pmr171RfPath_Selection` gives no filter, so the TX policy refuses, TUN_RES_POLICY).
- The "tuning" state has no icon of its own by design: `tun_icon` (`firmware/tuner/tuner.c` 680-686) returns TUN_ICON_ON (white) while a tune runs (`phase != P_IDLE`). There is no tuning scene and no scene could show a different T for it. Whether the owner wants a distinct tuning colour is a design question for them.

## Run
- `tools/capped.sh python3 -I tools/panelsim/check.py`, started 2026-12-16 about 03:55 UTC, log `build/tsc-run1.log` in the worktree (written only at the end), pid 1787342. About 52 of the roughly 92 scene manifests were written after about 15 minutes; the T scenes come later in the list. Result: not known.

## Next
1. When the run ends: `tail -5 build/tsc-run1.log`; read `# tuner start`, `some tunT`, `only tunT` in `build/panelsim/{tunoff,tunon,tunmatch,tunfail}.man`; write the state seen for each here.
2. If a T scene fails, fix the scene (not the firmware) or give the firmware file:line. Then push and mark the PR ready only on the coordinator's word.

## Result (the coordinator, 16 Dec 2026 about 04:30 UTC, from the run's log and manifests)
- `tools/panelsim/check.py`: 130/130 scenes pass, host build 0 warnings, main build 0 new fork warnings.
- The T in each scene (`some tunT` and `only tunT` in `build/panelsim/<scene>.man`): tunoff colour 0x5289 (dim grey), tunon 0xEF5C (white), tunmatch 0x5E8B (green), tunfail 0x9491 (grey; `# tuner start 6`, the failed start). Each scene's T is drawn and is the only T colour in its box.
- So the failed-tune grey T passes. "Tuning" has no colour of its own (white, as "on"); what the stock shows while tuning is asked of `tune-strobe`.
