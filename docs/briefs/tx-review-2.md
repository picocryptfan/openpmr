# tx-review-2: the whole TX path before the first key-up on our build

Agent: pmr171-dev, Opus xhigh (the PA, the owner's radio, a key-up into a real antenna: there is no dummy load). Call budget 60, hard: 50 for the review, 10 for the report. Review only: no code changes; fixes go to a fix job. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 8 Dec 2026 16:55 UTC by the coordinator.

## Why

No OpenPMR build has transmitted yet. Three jobs built the path on 8 Dec: `tx-indicator` (on master: the TX mark, the refusal table), `tx-path` (the PG10 PTT, the stock's TX steps by band), `tx-drive` (DAC1 started, the fill table). Their reports: `docs/reports/tx-indicator.md`, `tx-path.md`, `tx-drive.md`; the stock's sequence: `docs/reports/tx-static.md`; the 7 Dec review of the TX checks: `docs/reports/tx-review.md` (its findings' state, briefly). The values that let it key come from a stock sitting with the owner; once filled, the first key-up goes into a real antenna. GUIDE §5: before a device test, the path is traced end to end with file:line.

## Read

Worktree `/home/user/Work/pmr171-wt/tx-drive`, branch `tx-drive` (main e0ec22c1, fork b61b4eb4), read only. The band split is being changed beside you in another worktree (`tx-split`): review the rest; for the split, only check that nothing keys while it's unfilled. Read by search and ranges, never whole long files.

## Review hardest

1. Trace a mic PTT press end to end (PG10 EXTI, the press route, every TX check, steps 1-11, the DAC writes, the TX mark) and a release, with file:line at each hop; then the CAT, link (PTT 0x30 with keep-alive) and CW key paths into the same steps.
2. Every end of TX unkeys fully, in the stock's order, DACs to 0 first: PTT release, keep-alive lapse, link close, another source, the TX timer, the SWR trip, the battery and temperature trips, a mode or band change while keyed, a refused key-up halfway. Nothing switches before every check passes (the stock sets PA9 before its checks: ours must not).
3. DAC1: never above 0 outside TX, at reset, start-up, a fault handler, a watchdog reset, the RX image; who else can write it; the 8-bit writes against RM0433 (`~/Work/pmr171-docs/rm0433.pdf`, `pdftotext -f N -l M` ranges only).
4. The not-known gate: no key-up while any needed entry is unfilled, on every path; a filled table can't key a band whose own values are missing.
5. The pin check's new rules (`tools/check-pmr171-pins.py`): narrow, with their negative tests, and they still stop TX-side pins being driven elsewhere.
6. The three Makefile conflicts joined by hand in `47e5e736` (main) and `04dd0d78` (fork): nothing lost.
7. TX Lock's default and the TX range's default unchanged.

## Report

`docs/reports/tx-review-2.md`, at most 40 lines: findings ranked by harm, each with file:line, the failure in concrete steps and the fix; the traced paths in short; a verdict (key-up safe once filled, fix first, or redesign). Commit it on `tx-drive` and push. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`, no builds. Hand back at most 4 lines.
