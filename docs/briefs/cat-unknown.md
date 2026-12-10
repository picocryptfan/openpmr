# cat-unknown: the eight stock CAT commands whose meaning isn't known (static)

Agent: pmr171-dev, Opus high (stock reading and control code). Call budget 50, hard: 30 for reading and the stock traces, 12 for the code and host tests (only where a meaning is settled), 8 for the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every meaning with its stock address and how it was found; what isn't settled stays unknown and unchanged. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/cat-parity.md` (on master): the stock answers 0x25, 0x42, 0x43, 0x45, 0x49, 0x50, 0x51 and 0x65, and their meanings aren't known. Programs that speak the stock's CAT may send them; full control from a phone or laptop needs them.

## Start
Worktree `/home/user/Work/pmr171-wt/cat-unknown`, branch `cat-unknown` in both repositories. Read by search: `docs/reports/cat-parity.md`, `cat-fill.md`, `cat-trace.md`, `docs/protocol.md`, ours' `firmware/cat/` and the fork's `pmr171_cat_glue.c`. The stock V3.7.2 and V3.7.7 dispatchers through `tools/stock-ana.sh` (listings outside the repository): for each command, what it reads, writes and replies, and which `ts` fields or settings it touches.

## What to do
1. For each of the eight: its meaning (high, medium or not known), the stock's reply bytes, what ours does now.
2. Where the meaning is high and ours has the setting: implement it through the same setter the keys or Settings use, with host tests on the frame bytes, each failing with its line taken out. A command that can key the radio, change TX limits or write calibration is not implemented here: list it with what it does.
3. `docs/protocol.md`: the stock CAT table gains each settled meaning.

## Leave alone
No device. `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/cu-*`.

## Checks and report
If code changed: `tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok), `test_cat`, `firmware hamlib` if a reply it reads changed; a new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push in both repositories where both change. Report `docs/reports/cat-unknown.md`, at most 25 lines. Hand back at most 4 lines.
