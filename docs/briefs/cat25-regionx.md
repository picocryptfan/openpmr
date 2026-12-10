# cat25-regionx: CAT 0x25 (spectrum type) on ours, and branch X's region from ours' plan

Agent: pmr171-dev, Opus high (CAT and TX key-up code). Call budget 55, hard: 10 for reading, 27 for the code and host tests, 10 for the builds, 8 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-5.md` (on branch `stock-377-5`, fea99579: read it with `git show fea99579:docs/reports/stock-377-5.md`) settled two things:
1. The stock's region byte (`ts+0x5b9` in V3.7.7) is 0 ALL, 1 ITU_R1, 2 ITU_R2, 3 ITU_R3, 4 AIR, forced to ALL for model ids 3 and 5; ours' plan numbers 0-3 match, so branch X of the key-up's exp 2 rule can take its region from `Pmr171EepromCal_Plan()`. Today ours refuses branch X's band index 14-15 for want of it (`docs/reports/vu-exp2.md`, `firmware/txswitch/txswitch.c` `txsw_exp2_stock`).
2. CAT 0x25 is the stock's Spectrum Type (0 both, 1 scope, 2 waterfall, 3 off); ours only echoes it (`docs/reports/cat-unknown.md`, which wrongly says 3 does nothing).

## Start
Worktree `/home/user/Work/pmr171-wt/cat25-regionx`, branch `cat25-regionx` in both repositories. Read by search: the two reports above (stock-377-5 § 1 and § 3), `txsw_exp2_stock` and its tests, `Pmr171EepromCal_Plan` and the fork glue that calls the key-up rule, `firmware/cat/` and the fork's `pmr171_cat_glue.c` (how 0x42 was added: follow it), ours' spectrum and waterfall display setting (by search: scope, waterfall, spectrum type).

## What to do
1. **Branch X's region**: `txsw_exp2_stock` takes the region from ours' plan as the stock does (model ids 3 and 5 forced to ALL, AIR has no plan in ours: say what happens then), so band index 14-15 is decided, not refused. Host tests: branch X at each region and band index, the forced models; each fails with its line taken out. No other key-up value changes; V/UHF stays refused while `PMR171_VU_CONFIRM` is 0.
2. **CAT 0x25**: d0 0-3 sets ours' display to both, scope only, waterfall only or off, through ours' existing setting, where ours has each; a choice ours lacks is said, and answered as the stock answers (echo). Correct cat-unknown.md's 0x25 row and `docs/stock-firmware.md`'s line. Host tests.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/c25-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), and the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them). The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/cat25-regionx.md`, at most 25 lines. Hand back at most 4 lines.
