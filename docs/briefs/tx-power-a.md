# tx-power-a: avenue 1 of the TX power plan, from the 9 Dec logs

Agent: pmr171-dev, Sonnet (log decoding and a short record). Call budget 30, hard: 12 for reading, 12 for decoding, 6 for the report. Static: no device, no `openocd`, no serial port, no build. Never guess (a hard rule since 8 Dec 2026): each figure with the log and line it came from; what a log can't give is said to be not known. Written 9 Dec 2026 by the coordinator.

## Why
`docs/tx-power-plan.md` (this branch; read § 1 and § 2 row 1) ranks avenue 1 first: is the gap between ours at full and the stock in the RF or in the readings? The logs of 9 Dec hold both firmwares' raw forward detector readings and the supply voltage while keyed.

## Start
Worktree `/home/user/Work/pmr171-wt/tx-power-a`, branch `tx-power-a` (main only). The logs are local scratch, read only:
- Ours: `/home/user/.claude/jobs/8d7d82b5/tmp/txself/` — `run-*.log` (the link's TX path lines: factor, fwd, swr, mV), `swd-*.log` (SWD samples; `dec_pa9.py` decodes them, `ssbtest.sh` shows how), `full1.log` and `swd-full1.log` (FULL at 7.240 MHz FM). Which log is which key-up: its own start line, and `docs/reports/tx-selftest-9dec.md`.
- The stock: `/home/user/.claude/jobs/8d7d82b5/tmp/sit/logs/sit-key-*.log` (settings 1, 5 and 10 at 19:40-19:43 UTC; `stocksit.py`'s `decode` and `raw_avg` read them; `summ.py` there is an example).

## What to do
For each key-up on 40 m (ours at a quarter, half, 0.6 and FULL; the stock at settings 1, 5 and 10): the drive as a fraction of FULL's, the raw forward reading over receive (mean and spread while keyed), the reflected likewise, the supply drop from receive to keyed, and the radio's own watts. Then the plan's question: at the same drive, do the two firmwares' raw readings agree, and does ours' raw at half and FULL sit where the stock's curve would put 1 W and 21 W, or well under? Say what the logs can't settle (the stock's setting 10 has only one keyed poll per try).

No DAC values, TX IF values, coupling factors, trims or other unit calibration values in the report: raw counts over receive, ratios, fractions and voltages only.

## Leave alone
Everything outside `docs/reports/tx-power-a.md` and this brief. The scratch logs are read only. Scratch of your own under `$CLAUDE_JOB_DIR/tmp/txpa-*`.

## Report
`docs/reports/tx-power-a.md`, at most 25 lines: a table per key-up (log, drive, raw fwd over receive, raw refl, supply drop, radio watts), then the answer and what's left. Commit and push branch `tx-power-a`. Hand back at most 4 lines: the answer first.
