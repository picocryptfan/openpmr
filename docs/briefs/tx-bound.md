# tx-bound: the TX bound rows from the board's filter labels and the stock's filter switching

Agent: pmr171-dev, Opus xhigh (a safety table). Call budget 50, hard: about 25 for the trace, 12 for the code and tests, the rest for the report. Written 30 Nov 2026 01:02 UTC by the coordinator. Trace lane (`STOCK_ANA_DIR`). Owner's rules: TX is unlocked by default, with no region lock and no out-of-band restriction; TX always stays inside what the filters and PA cover, and that bound is not a setting (`CLAUDE.md`). Roadmap 20.

## Why

The bound rows in `firmware/txpolicy/txpolicy_plans.c` (1.8-54, 144-148, 300-400, 420-450 MHz) are provisional. The owner's board photos show 13 TX filters with printed ranges (`docs/hardware-reference.md`, "TX filter bank"). The 1.8-54 MHz row runs over stretches no filter is labelled for, and the VHF and UHF rows are narrower than the 131-200 and 400-480 MHz labels.

## Do

1. From the stock image (`docs/reports/rf-switch.md`, `tools/rfswitch/`), tie each TX frequency range to the filter selection the stock makes in TX, and each selection to a label (coil numbers, bank bits, the order on the board). Mark each tie with its evidence level.
2. For each filter, its clean range under the low-pass guess: a frequency f is clean where f is at most the label's top and 2f is above the filter's cut-off. Say what changes if a filter is band-pass.
3. Show where each Canadian amateur band falls: 1.8-2.0, 3.5-4.0, 5.3305-5.4065, 7.0-7.3, 10.1-10.15, 14.0-14.35, 18.068-18.168, 21.0-21.45, 24.89-24.99, 28.0-29.7, 50-54, 144-148, 220-225 and 430-450 MHz.
4. Rows: one per clean range, each with its evidence. Rows that only narrow the current ones go in `txpolicy_plans.c` with a test at each new edge (inside, on, outside). Rows that widen (for example 131-200 or 400-480 MHz) go in the report as a proposal for the owner, not in code.
5. The DMR module's TX output (`P3`, "DMR TX"): which band and filter path the stock sets when DMR transmits, and whether DMR TX can leave the rows.
6. The PA: anything in the stock that limits its range (power tables per band, bias, the ALL_BAND_TX strap).

## Out

`docs/reports/tx-bound.md`, at most 80 lines: the table of filter, label, stock switch points and clean range; the bands; the rows proposed, each marked "narrows: in code" or "widens: for the owner". Host checks: `make -C firmware check test`.

## Rules

Worktree `~/Work/pmr171-wt/tx-bound`, branch `tx-bound` from `origin/master`. No device, no fork changes. Push each commit. Hand back at most 12 lines.
