# spkamp-tx: the speaker amp off while keyed, as the stock does it

Agent: pmr171-dev, Opus high (TX key-up code). Call budget 45, hard: 8 for reading, 20 for the code and host tests, 9 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-7.md` § 1 (on branch `stock-377-7`, 74ed992f: `git show 74ed992f:docs/reports/stock-377-7.md`) settled from V3.7.2: the stock turns the speaker amp (exp 0 bit 3) off on the first TX tick in every mode except CW (mode 2) and DIGI (mode 6), and back on at the first receive tick (`0x08051880`, `0x08051ad2`-`0x08051b5a`, `0x080518bc`); the key source plays no part. Sitting 1's FM-by-CAT reading agrees (`docs/reports/exp-decode.md` § 3). Ours keeps it on keyed; the report names `pmr171_txswitch_glue.c:84` (key-up) and `:116` (unkey) as the places.

## Start
Worktree `/home/user/Work/pmr171-wt/spkamp-tx`, branch `spkamp-tx` in both repositories. Read by search: stock-377-7 § 1, the fork's `pmr171_txswitch_glue.c` around `:84` and `:116`, `firmware/expander/` (exp 0 bit 3, "speaker amp", `expander.c:18`), the key-up and unkey ops in `firmware/txswitch/`, ours' mode numbers for CW and DIGI against the stock's 2 and 6, and anything else of ours that writes exp 0 bit 3 (mute, volume, sleep: by search) so they don't fight.

## What to do
1. At a key-up in every mode but CW and DIGI, exp 0 bit 3 goes low; at the unkey it goes back to what it was (or to what ours' audio state wants then: say which and why). CW sidetone and DIGI monitoring keep the amp as now. Nothing else on any key-up changes: no DAC, drive, PTT pin, TX range, TX lock, SWR trip or protection.
2. Host tests: per mode (USB, LSB, AM, FM, CW, DIGI) and key source, the bit at key-up, keyed and unkey; the other writers of exp 0 bit 3 during TX don't turn it back on. Each fails with its line taken out. The existing key-up tests still pass, or each changed expectation is named with the stock address behind it.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/spk-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/spkamp-tx.md`, at most 20 lines, with the keyed read that confirms it on the radio. Hand back at most 3 lines.
