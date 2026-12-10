# gate-tidy: the drive-steps gate says what it does (VHF/UHF only, or gone)

Agent: pmr171-dev, Opus high (TX code). Call budget 30, hard: 5 for reading, 13 for the code and host tests, 8 for builds, 4 for the report. Run only the suites you change; the full `make check test` and panelsim are the coordinator's. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/drive-gate.md` (this branch; read it whole): `PMR171_DRIVE_STEPS` changes no HF write (`txsw_drive_cal` ignores the step, `txswitch.c:381`), and on VHF/UHF `PMR171_VU_CONFIRM 0` already refuses; the comments at `txswitch.c:42`, the glue's `:49-53` and `docs/reports/tx-power.md:14` say otherwise.

## Start
Worktree `/home/user/Work/pmr171-wt/gate-tidy`, branch `gate-tidy` in both repositories (main based on `drive-gate`).

## What to do
Limit the gate to what it can gate (VHF/UHF's drive by step, if that's where it acts) or retire it where it gates nothing; no change to any value written on a key-up. Fix the three wordings to say what the code does. Host tests: every HF and VHF/UHF key-up writes the same as before (a table of steps and bands, before and after); each fails with a value changed.

## Leave alone
No device, no key-up. The calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. Scratch under `$CLAUDE_JOB_DIR/tmp/gt-*`.

## Checks and report
`tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok), the suites you changed. Commit and push in both repositories where both change. Add `## gate-tidy` to `docs/reports/drive-gate.md`, at most 8 lines. Hand back at most 3 lines.
