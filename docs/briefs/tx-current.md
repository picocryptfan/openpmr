# tx-current: why ours can draw 2.9 A keyed with no RF out (a tester's report)

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 70, hard: 50 for reading and tracing, 12 for writing, 8 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
A tester's report, relayed by the owner on 10 Dec 2026 (about 01:25 UTC), on their own PMR-171 with a supply current meter and an external wattmeter:
- OpenPMR (version not known yet: asked), SSB, keyed by PTT: supply current from 0.3 A to 2.9 A, the external meter 0 W.
- The stock firmware 3.7.7 (newer than this project's backup, V3.7.2), same frequency: 0.2 A; 20 W on 40 m at 4 A.
- The stock, FM: 10 W at 144 MHz, 9 W at 145 MHz, 4.1 A, SWR fine.
So ours, keyed, spends about 2.6 A (about 35 W of heat at 13.8 V) with nothing at the HF output. On the owner's radio ours reads 1.2-1.3 W at FULL in FM on its own meter (never on an outside meter), and at 0.1 W and under ours and the stock are the same chain in FM by CAT (`docs/reports/tx-power-s1.md` § Results: same DMA level per drive, same DAC1 outputs, same forward watts). This is the plan's biggest lead yet (`docs/tx-power-plan.md`).

## Start
Worktree `/home/user/Work/pmr171-wt/tx-current`, branch `tx-current` in both repositories (fork read only). Read by search: `docs/reports/tx-power-s1.md` § Results, `tx-power-b.md` (items 1-3), `tx-carrier.md`, `tx-path.md`, `tx-drive.md`, `rf-switch.md`, `pa-study.md`, `power-trace.md`; `docs/hardware-reference.md` (the TX chain, the BK4819, the PA boards, by search); `firmware/test/test_txcarrier.c` (what ours writes to the BK4819 on an HF key-up) and the code it tests. The stock: the backup's app through `tools/stock-ana.sh`; listings stay outside the repository.

## What to do
Rank every way ours can draw about 2.6 A more than the stock while keyed with no RF at the HF output, mode by mode (SSB by the mic's PTT, SSB by CAT, FM, CW, TUNE). For each: what ours does (file:line), what the stock does (address), whether they differ, and the test that settles it. Candidates to start from, add others:
1. **The V/UHF side keyed on an HF key-up**: the BK4819's transmit and PA word (0x30, 0x36), the V/UHF PA's enable and supply lines, DAC1 ch2's role there; ours against the stock on HF.
2. **HF PA bias**: DAC1 ch1 and ch2 by mode and band, ours against the stock; anything that sets them differently in SSB than in FM.
3. **A signal the low-pass filter blocks**: SSB's TX LO, IF, translate and sideband in ours against the stock, so a signal far off the dial would be amplified and then reflected.
4. **Relays and switches in an SSB key-up**: band filter, T/R, antenna, tuner bypass, expander bits, against FM's.
5. **What the codec gets in SSB with a silent mic**: DC offset, a tone, noise, full scale; the mic boost and compressor (ours only, tx-power-b).
6. **The PA enable or mute lines** ours leaves analog that the stock drives (`tx-power-s1.md` § Results item 3).

## Tests to propose (not run)
For the coordinator on the owner's radio: SWD reads at a key-up of ours in USB with no audio at step 1 (no RF expected; the ST-Link rule's 0.3 W cap holds), the supply reading's resolution and what it can show. For the tester: short steps with their current meter and wattmeter (which version, which band, silent or speaking, the TUNE carrier, the V/UHF port's output while keying HF if they can measure it).

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. Never name the tester or quote their messages in anything committed. No unit calibration, DAC, EEPROM or TX IF values: ratios and fractions only. Scratch under `$CLAUDE_JOB_DIR/tmp/txc-*`.

## Report
`docs/reports/tx-current.md`, at most 50 lines: the ranked causes with sources, the tests for the coordinator and the tester, what's left. Commit and push branch `tx-current`. Hand back at most 4 lines: the top two causes first.
