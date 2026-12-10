# usb-control-2: finish usb-control's checks and device rows

Agent: pmr171-dev, Sonnet (scripted device rows and checks on finished code). Call budget 45, hard: 5 for reading, 30 for checks and device rows, 10 for the report. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator. No code changes: if a row fails, record it with its evidence and stop that row.

## Start
Worktree `/home/user/Work/pmr171-wt/usb-control`, branch `usb-control` (main `ef289408` or later, fork `3929cc77`). Read `docs/reports/usb-control.md` whole (25 lines) and `docs/briefs/usb-control.md` (the owner's rules: USB control on Allow, kept through a restart, control back with no prompt; receive only). The radio runs this branch's build, "USB control" on Allow. Its link is `/dev/ttyACM0` (check `fuser` first).

## What to do
1. **The checks**: `make -s -C firmware check test FLASH_SRC=/nonexistent` is running as pid 1455419 (summary `/home/user/.claude/jobs/8d7d82b5/tmp/usbc-1/checks.sum`): wait for it in calls of at most 280 s (`timeout 280 tail --pid=1455419 -f /dev/null`), then record rc and counts. Then panelsim (`tools/panelsim/check.py`, 15-25 min, detached with a summary file, waited on the same way).
2. **The restart row**: a client (`tools/rx-trial.py` or the link code) holds control; `reset run` by openocd through `tools/capped.sh` (core running after, the store untouched); show "USB control" still reads Allow and the client holds control again within about 10 s, no prompt.
3. **The decoder rows** (report § Next item 2): a fresh `rx-trial.py menu` read, then RTTY and PSK31 on 40 m if a signal is found (3 minutes each, else "none found"), APRS on 2 m at the region's APRS frequency (10 minutes), NAVTEX at 518 kHz (5 minutes, receive only), FT8 on 40 m (8 slots) through control. Receive only, no key-up of any kind, at most 40 minutes of radio time. Privacy as before: counts only in anything committed, raw logs in `$CLAUDE_JOB_DIR/tmp/usbc2-*`.
Leave the radio on this build, "USB control" on Allow.

## Report
Add `## usb-control-2` to `docs/reports/usb-control.md`, at most 15 lines: checks with counts, each row's result. Commit and push. Hand back at most 4 lines.
