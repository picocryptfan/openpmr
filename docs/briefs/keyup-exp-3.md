# keyup-exp-3: VOX's source, exp 6 bit 12 around the tuner latch, and TUNE's and the paddle's source

Agent: pmr171-dev, Opus high (TX key-up code). Call budget 50, hard: 15 for reading (the stock reads included), 20 for the code and host tests, 8 for the builds, 7 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/keyup-exp.md` § keyup-exp-2 (this branch: read § 1-2 and § keyup-exp-2) left three things where ours still differs from the stock or isn't known: the stock's VOX key-up sets its PTT source byte to 2 (`0x0806bf82`), so it writes no exp 1 bits 8-10, while ours' VOX writes 1; the stock's tuner latch raises exp 6 bit 12 before and after (`0x0805cc0c`, `0x0805cc5c`), ours doesn't write it; and the stock's source byte on TUNE and on the paddle is not read, so ours writes 1 for both. The owner: the tuner copies the stock in every behaviour.

## Start
Worktree `/home/user/Work/pmr171-wt/keyup-exp-3`, branch `keyup-exp-3` in both repositories (based on keyup-exp-2). Read by search: keyup-exp-2's changes (`git log -p` on the branch's code commits 57f38a8e, c860b32b and the fork's d937719f), `txsw_source`, the tuner latch op in `firmware/txswitch/` and the tuner's own latch writes (`firmware/tuner/` or wherever ours pulses exp 6), `docs/hardware-reference.md` on exp 6 bit 12. The stock: `tools/stock-ana.sh` (the V3.7.2 backup), and V3.7.7 as stock-377-4 did; listings stay outside the repository.

## What to do
1. **VOX**: ours' VOX key-up gives the stock's source 2 (no exp 1 bits 8-10 write), as CAT does now. Host test; fails with its line taken out.
2. **Exp 6 bit 12**: read what the stock's latch `0x0805cc00` does with exp 6 bit 12 (before the code, after the strobe; any other writer at key-up and unkey), then do the same in ours' key-up and unkey latch, and in the tuner's own latch writes if they share the stock's routine (say which). Host tests on the order.
3. **TUNE and the paddle**: trace the stock's `ts+0x1c` writers (keyup-exp § 2) back to a TUNE key-up and a paddle key-up; if settled (high), make ours' tune and paddle give the same; if not, keep ours' 1 and say what's left.
No change to DAC, drive, PTT pins, the TX range, TX lock, the SWR trip or any protection; nothing on any key-up changes but these bits.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/kx3-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), and the host tests you touched with their mutants (test_txswitch, test_txswitch_fill, test_keyup_ops, the tuner's tests if touched). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report: add `## keyup-exp-3` to `docs/reports/keyup-exp.md`, at most 20 lines. Hand back at most 4 lines.
