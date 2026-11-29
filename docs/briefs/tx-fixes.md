# tx-fixes: tx-review's fixes to our TX protection, before any image that drives the PA

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 10 for item 1, 10 for item 2, 4 each for items 3 and 4, 6 for item 5, 4 each for items 6 and 7, 4 for items 8 and 9, the last 14 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 21:00 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/tx-review.md` (all of it, 37 lines: the item numbers below are its findings').

## Why

tx-review found tx-protect and bus-fixes safe to flash as merged only because this image drives no PA line. Before the job that drives TX, five of its findings must be fixed: after a trip the CW sender keys again; the protection stops if the audio DMA stops; a TOT trip leaves the PA path on; the bias goes through a DAC handle never set up; the step-down while hot can be undone. Four more are cheap hardening. TX is the owner's core goal, and these sit on its one safety path.

## Read only

- `docs/reports/tx-review.md`, `docs/reports/tx-protect.md`, `docs/reports/bus-fixes.md`, `docs/reports/adc-meters.md` (the SWR rules).
- `firmware/txprotect/` and `firmware/meters/` with their tests.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_txprotect_glue.c`, `pmr171_meters_glue.c`, `uhsdr_board.c` (`Board_SetPaBiasValue`, `Board_PttDahLinePressed`), `ui_driver.c` (`UiDriver_Callback_AudioISR`, `UiDriver_TaskHandler_MainTasks`, `UiDriver_ShowTxProtect`), `radio_management.c` (`RadioManagement_SwitchTxRx`, `RadioManagement_Tune`), `cw_gen.c`, the digital modes' TX buffer, `ui_configuration.[ch]`, `tools/check-pmr171-eeprom.sh`, open by function.

## What to change

Worktree `~/Work/pmr171-wt/tx-fixes`, branch `tx-fixes` here, the fork at its `uhsdr/` on branch `tx-fixes` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. Re-key after a trip (finding 1): at a trip, flush the CW sender and the digital modes' TX buffer; release the latch only after about 500 ms with no key request (`ts.ptt_req`, CAT PTT, the CW sender busy, tune), and this board's PTT input once one is read. Host test in `firmware/txprotect`: trip, a sender asks again within 500 ms, no key-up; a request after 500 ms of quiet keys.
2. The tick off the audio clock (findings 2 and 9): run the protection tick, the TX timer and the PTT-release timer from `HAL_GetTick()` with `dt` from it, in the as-often-as-possible part of the main loop. While keyed, trip (PA off, unkey) when `ts.sysclock` hasn't moved for 100 ms, or, with the threshold on, no SWR result came for 250 ms. Name both timeouts' constants; host tests for each watchdog and for a stall over 1 s counted in full.
3. `pa_off` for every latch reason (finding 3). Host test: a TOT trip sets `pa_off`.
4. The DAC handle (finding 4): under `PMR171_BOARD`, `Board_SetPaBiasValue` returns when `hdac.Instance` is NULL. Don't start DAC1 (the TX-drive job does).
5. The step-down held (finding 6): while hot, set the lowest level again each tick when it differs; keep the user's level from before tune and restore that one. Host test: a power change while hot is undone at the next tick; after a hot tune the user's level comes back.
6. Low-power mismatch (finding 7): reflected at or above forward reads `swr_max`; an invalid result goes on as NaN to `txpr` (clamp only for the bar). Say where this departs from the stock's rule. Host tests for each case.
7. VSWR-THRESHOLD on an old store (finding 5): a one-time step (a new config id at the end, after the last at your base) that sets id 426 from 1 to 3 once, then never again, so a user who sets OFF keeps it. Host-testable logic in `firmware/` where it fits.
8. bus-fixes hardening (finding 10): the EEPROM check runs `nm` and `objdump` with their exit codes checked and fails on an empty name set (with a negative case); `RadioManagement_SwitchTxRx` refuses at its entry when called from an interrupt (IPSR non-zero); the codec's dropped tries counted where UHSDR shows a codec fault; check that DWT's cycle counter runs before the first bus use and say what you found.
9. If calls remain: the status text without `HAL_Delay(1000)` (finding 8): a timed text cleared from the main loop.

## Leave alone

No device, no `openocd`, no flashing. No DAC start, no PB1, PA9 or expander TX-bit writes: the TX-drive job does those. `firmware/txpolicy/`'s rules (the hardware bound, TX lock and region lock) unchanged. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM (both checks and the tail test) and full pin checks with no more warnings than at the merge base (37), each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin tx-fixes` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/tx-fixes.md` at your first commit and keep it current (items done with their commits, the new id, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/tx-fixes.md` (at most 50 lines): commits in both repositories, each finding with its fix and tests (or why not), the watchdog constants, the new id, the warnings, what a device run would confirm (a CW text into a trip stays unkeyed, the SWR trip and the timer still fire, the bias store no longer writes 0x1C), Next.

## After

The coordinator merges `tx-fixes` (fork first). An Opus xhigh review of it goes with the TX-drive job's review, before any image that drives the PA is flashed. Then `tx-cal-import`.
