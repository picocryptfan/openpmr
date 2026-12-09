# dmr-static-2: the stock's DMR fields, call flow, boot block forms, key-up and audio (DMR job 2), and the DMR docs brought up to date

Agent: pmr171-dev, Opus high (static reading of the stock; the TX path). Call budget 70, hard: 50 for the trace, 20 for the docs and the report. Read only for code: no code changes, no builds, no device, no `openocd`, no USB serial port. Never guess (a hard rule since 8 Dec 2026). Written 9 Dec 2026 by the coordinator, after 11:38 UTC.

## Why
The owner, 9 Dec 2026: "get started on dmr preliminary work". `docs/dmr-design.md` (read it whole) job 2, and the docs `dmr-1` left out of date.

## Start
Worktree `/home/user/Work/pmr171-wt/dmr-static-2`, branch `dmr-static-2` (main from branch `dmr` 93bbdd09). Read `docs/reports/dmr-1.md`. Stock by `tools/stock-ana.sh` with `STOCK_ANA_DIR=$CLAUDE_JOB_DIR/tmp/dmrs2-ana`. The SCT3258/CT3258 documents are in `$CLAUDE_JOB_DIR/tmp/dmr-docs/` (third-party: never commit or quote them).

## What to find
1. The stock's field wrappers (`0x0807E45C`-`0x0807E5A0`) and the order of packets it sends at boot, on a channel change, at a call and at unkey: a table with each packet's fields and where each value comes from (settings offset, channel record field).
2. The boot block's four forms (as the design names them): where each sits in the stock image and which one the stock loads when; only offsets, lengths and SHA-256 hashes in the repository, never the bytes.
3. Who sets the module's RF frequency and TX power (the main MCU through the chip, the module's BK4819 on its own bus, or the main board's chain), the DMR key-up on the main board (expander bits, GPIOs, `P3` to the PA, the TX range and watt checks the stock applies), and the audio switching (PB9/PB12, the speaker, the mic).
4. The stock's DMR settings and records in sector 14 (offsets, sizes, fields), for the import.

## Write (own words)
- `docs/dmr-design.md`: update the packet, key-up and audio sections and the job list with what you found.
- `docs/hardware-unknowns.md`: rows 10, 38, 56, 57 and any new; renumber the second row 46 (two rows have that number) and fix references to it.
- Bring up to date what dmr-1 found stale: `docs/hardware-reference.md` DMR and bus lines, `docs/pin-map.md` rows for the HPI pins (PH9-12, PC9-12, PH15, PI0, PG11), and a dated correction note at the top of `docs/reports/dmr-trace.md` and `docs/reports/apps-trace.md` (the UART claim), without rewriting their history.
No legal commentary. Canadian spelling.

## Leave alone
Code, `firmware/dmr/` (`dmr-proto` writes it in parallel), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `uhsdr/`, `vendor/`, `swd/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dmrs2-*`.

## Report
Commit each doc and push the branch. `docs/reports/dmr-static-2.md`, at most 30 lines: findings with confidence, the docs changed, what still needs the sitting (job 4), Next. Hand back at most 4 lines.
