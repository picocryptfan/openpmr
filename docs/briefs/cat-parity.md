# cat-parity: every stock CAT command against ours, command by command (static)

Agent: pmr171-dev, Opus high (a review of control code). Call budget 50, hard: 35 for reading and tracing, 8 for writing, 7 for the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
The owner, 29 Nov 2026: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application". The stock's CAT is what existing software (the stock's PC programs, hamlib and the logging and digital-mode programs that use it) speaks to this radio. `docs/reports/keep-audit.md` found gaps by feature; this is the same check by CAT command.

## Start
Worktree `/home/user/Work/pmr171-wt/cat-parity`, branch `cat-parity` (main only; fork read only). Read by search: `docs/stock-firmware.md` and `docs/hardware-reference.md` (the CAT sections), `docs/protocol.md` (stock CAT and ours), `docs/reports/cat-trace.md`, `cat-fix.md`, `cw-cat.md`, `bw-cat-trace.md`, `cat-modes.md`; ours: `firmware/cat/` (`cat_proto`, `cat_dispatch`, `cat_status`, `cat_ports`) and the fork's `pmr171_cat_glue.c`; hamlib's PMR-171 backend if `firmware hamlib` builds one (`firmware/Makefile`, by search). The stock's dispatcher through `tools/stock-ana.sh` where the docs don't settle a command; listings stay outside the repository.

## What to write
`docs/reports/cat-parity.md`, at most 50 lines: a table of every command the stock answers (code, what it does, ours: same, different (how), or missing, with file:line), then the gaps ranked by what a user notices first (hamlib and logging programs, the stock's PC programs, the radio's settings from a laptop), each with the size of the fix. Commands ours added that the stock lacks: listed apart. Note any command that can key the radio or change TX limits and say whether ours puts it through every TX rule.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/catp-*`.

## Report
Commit and push branch `cat-parity`. Hand back at most 4 lines: the gaps a user notices first.
