# drive-gate: does the closed drive-steps gate explain HF's low power? (static)

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 50, hard: 35 for reading and tracing, 8 for writing, 7 for the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source; inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
HF power on ours is about 12 dB under the stock at full on 40 m (about 1.2-1.3 W against about 21 W; `docs/reports/tx-selftest-9dec.md`), and a tester saw 0 W with 2.9 A. `firmware/txswitch/txswitch.c:41-42`: `PMR171_DRIVE_STEPS` is 0, "the gate: 1 once keyed reads at two power steps match txsw_stock_drive()"; `docs/reports/tx-power.md` line 14: with the gate clear "every step uses the row's filled (lowest step's) value"; `docs/reports/tx-review-3.md` item 4: `power()` returns NULL and `txsw_drive_cal` ignores the step. Sitting 1 (`docs/reports/tx-power-s1.md` § Results) found the two chains equal at 0.1 W and under, where the lowest step's value may be the stock's too.

## Start
Worktree `/home/user/Work/pmr171-wt/drive-gate`, branch `drive-gate` (main only; fork read only). Read by search: `firmware/txswitch/txswitch.c` (`txsw_stock_drive`, `txsw_drive_step`, `txsw_drive_cal`, `txsw_hf_cal`, the gate), the fork's `pmr171_txswitch_glue.c` (`power()`), `docs/reports/tx-power.md`, `tx-power-b.md`, `tx-power-s1.md`, `tx-selftest-9dec.md`, `tx-current.md`, `pa-study.md`, `docs/tx-power-plan.md`. Sitting 1's raw evidence (local, never committed): `/home/user/.claude/jobs/8d7d82b5/tmp/s1/logs/` (the R, Q and L files of both firmwares: DAC1 outputs keyed at each rung).

## What to answer
1. With the gate closed, what does each HF key-up write to DAC1 ch1 and ch2 at steps 1, 5, 12, 25, and what would `txsw_stock_drive` write with it open (fractions of full scale or ratios only)? What does the stock write at its settings 1, 4, 10, 20 (its rule, `0x08045590`/`0x08045978`/`0x08045f54`)?
2. Sitting 1's logs: did the stock's keyed DAC1 outputs change between its settings 5 and 9, and ours' between steps 5 and 11? Does that settle "two power steps match `txsw_stock_drive()`"?
3. How much of the 12 dB the closed gate can account for (inference, with its basis), and whether it can explain 0 W at 2.9 A.
4. What lifts the gate safely: on existing evidence, or a new keyed read at two steps under 0.3 W (which steps, which reads; the coordinator's own key-ups are at the lowest power).

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no build. No unit calibration, DAC, EEPROM or TX IF values in anything committed: fractions and ratios only. Scratch under `$CLAUDE_JOB_DIR/tmp/dg-*`.

## Report
`docs/reports/drive-gate.md`, at most 40 lines: items 1-4 with sources, the change and the test that would settle it. Commit and push branch `drive-gate`. Hand back at most 4 lines: item 3 first.
