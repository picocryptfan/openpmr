# txc-fm-digi-2: the power step on FM from 28 MHz (the stock's power loop), before FM there keys

Agent: pmr171-dev, Opus high (TX power control). Call budget 70, hard: 20 for reading and the stock trace, 30 for the code and host tests, 12 for builds, 8 for the report. Run only the suites you change and add; the full `make check test` and panelsim are the coordinator's. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every stock rule you copy with its address; inferences marked. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/txc-fm-digi.md` items 1 and 18: on FM from 28 MHz the BK4819's PA level is the band's level x P / 100, where P is the stock's power loop value (`0x08048558`: 100 in receive, trimmed by 1 or 2 while keyed from measured against target power, clamped 0-100). This branch holds P at 100, so the user's power step does nothing there: every key-up on 10 m FM (and later 2 m and 70 cm) goes at the band's highest level, and the coordinator can't key it at the lowest power. That isn't merged until the step works.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/txc-fm-digi`, `txc-fm-digi` in both repositories. Read by search: `txc_fm_pa36`, `TXC_FM_PA_PCT`, where ours keeps the power step and the forward power reading (`firmware/meters/`, the watt limit), `docs/reports/tx-power-s1.md` § Results (the stock's setting is 1.25 of our steps), and the stock's loop `0x08048558`, `0x0804863e`, `0x0804883c`, `0x08048946`, `0x0804895e`, its target from the power setting, through `tools/stock-ana.sh` (listings outside the repository).

## What to do
1. **The loop**: copy the stock's loop for FM from 28 MHz: its target from ours' power step (mapped as the stock maps its setting), its step sizes and rate, its clamp. One improvement: P at key-up starts from the value the step calls for (the loop's own rule worked backwards, or the lowest level when that isn't known), never 100, so a low step never begins at the band's highest level; say how it's computed.
2. **Safety**: the loop only lowers P when the reading is missing, stale or over target; the watt limit, the SWR trip and every TX rule stay as they are. Host tests on made-up readings: it settles at the target, never passes the band's level, starts low at a low step, holds or lowers on a missing reading; each fails with its line taken out.
3. Until 1-2 pass, FM from 28 MHz stays refused (`TXC_NK_FM_PA`). The rest of this branch (DIGI, 0x43, the level import) is unchanged.

## Leave alone
No device, no key-up. `firmware/txswitch/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. The calibration code gains reads only. No unit values in anything committed. Scratch under `$CLAUDE_JOB_DIR/tmp/tfd2-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok, bank 1 free stated), the suites you changed. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push after each item. Add `## txc-fm-digi-2` to `docs/reports/txc-fm-digi.md`, at most 15 lines, with the key-up plan updated (10 m FM at step 1 first). Hand back at most 4 lines.
