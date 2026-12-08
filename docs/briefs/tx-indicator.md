# tx-indicator: the screen always says when the radio transmits, and why it won't

Agent: pmr171-dev, Opus high (TX path and UI). Call budget 50, hard: 6 for reading, 32 for the code and tests, 12 for the builds and the report. No device, no `openocd`, no USB serial port, no key-up. Never guess (a hard rule since 8 Dec 2026). Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner at the radio (8 Dec 2026): "Nothing visual is telling me I am transmitting or not". `docs/reports/ptt-trace.md` (on branch `ptt-trace`, 5c7574c5; read it with `git show origin/ptt-trace:docs/reports/ptt-trace.md`): the TX policy and protection refusal at `radio_management.c:1170-1174` shows nothing and doesn't tell the app; the main view never shows TX; its finding 3 lists the silent refusals.

## Start

Worktree `/home/user/Work/pmr171-wt/tx-indicator`, branch `tx-indicator` in both repositories (main and fork from `tools/wt-new.sh`). Read the ptt-trace report, the main view's status line and meter drawing, `RadioManagement_Request_TxOn` and `RadioManagement_SwitchTxRx`, the TX policy and protection glue, the oproto glue's PTT_STATE path, and `docs/protocol.md` §6.

## What to do

1. **A TX indicator** on the main screen, drawn by the main view (never UHSDR's draw code): a clear red "TX" mark while the radio is in TX, gone in receive; the meter's TX colour as now. A panelsim scene for RX and TX with a box manifest.
2. **Every refusal says why**: each place a key-up request is refused (the ptt-trace list, plus any you find: TX lock, TX range, model answer, calibration, protection, mode, the TX timer, FM broadcast open, the meters' unknown reading) shows a short message on the screen ("TX off: outside your TX range", "TX lock is on", and so on, plain words) and, when a link asked, PTT_STATE carries the reason (already in the protocol); a key-up from the radio's own keys that's refused also pushes PTT_STATE to listening links. One table of reasons and texts, host-tested: each reason has a text, each refusal path sets one. A host test or panelsim check per path, failing before.
3. **Nothing about TX switching itself**: `Board_EnableTXSignalPath` and the PTT pin stay as they are (other jobs, after the stock TX sitting).

TX Lock's default and the TX range's default stay; every protection holds. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/txi-*`. Every run through `tools/capped.sh`. Checks: `tools/build-uhsdr.sh firmware-pmr171` and `tools/build-uhsdr.sh firmware-pmr171-rx` (rc 0, warnings at most 36 each, layout, legacy and pin checks ok, bank 1 and sectors 8-9 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/tx-indicator-<fork hash>.elf`, checked to exist), your tests, the panelsim scenes you add or change, `node --test web/test/` if the web app shows the reasons. The coordinator runs the whole panelsim and `make check test`. Commit and push after each step, in both repositories where both change. Report `docs/reports/tx-indicator.md`, at most 20 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
