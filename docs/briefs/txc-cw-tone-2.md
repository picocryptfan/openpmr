# txc-cw-tone-2: the TX range check sees the CW carrier, not the dial

Agent: pmr171-dev, Opus high (TX rules). Call budget 30, hard: 5 for reading, 15 for the code and host tests, 6 for builds, 4 for the report. Run only the suites you change; the full `make check test` and panelsim are the coordinator's. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/txc-cw-tone.md` line 29: the TX range check uses the dial; in CW the carrier is a sidetone away, so at a band edge it could be outside the user's TX range by up to the sidetone. Which side it lands on is an inference until the coordinator's key-up (the report's plan, row 1). The user's TX range must hold for what is actually sent, as it does for XIT (`docs/reports/dead-keys.md`).

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/txc-cw-tone`, `txc-cw-tone` in both repositories. Read by search: `txc_cw_offset`, where the TX range check takes its frequency (`txp_tx_hz`, `Pmr171TxPolicy_Check` and their callers on a key-up and on a retune while keyed, as dead-keys did for XIT).

## What to do
In CW, the TX range check passes only when the carrier is inside the range. Until the key-up settles the side, check both candidates (dial plus and minus the sidetone, XIT included), with a comment naming the report row that will narrow it to one. Every key-up path (keys, paddle, CAT, A-CALL, a retune while keyed) uses the same rule. Host tests: a CW key-up at the bottom edge with the dial inside but a candidate carrier outside is refused; one well inside is allowed; the same at the top edge; each fails with its line taken out. Other modes unchanged.

## Leave alone
No device, no key-up. `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/cwt2-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok), the suites you changed. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push in both repositories where both change. Add `## txc-cw-tone-2` to `docs/reports/txc-cw-tone.md`, at most 10 lines. Hand back at most 4 lines.
