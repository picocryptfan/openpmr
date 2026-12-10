# stock-377: what the stock V3.7.7 changed from V3.7.2, TX first

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 80, hard: 55 for reading and tracing, 15 for writing, 10 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (an address in each image and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
A tester on V3.7.7 gets 20 W on 40 m and 10 W FM on 2 m; ours gives nothing they can measure, with 2.9 A drawn keyed by the mic's PTT (`docs/reports/tx-current.md` on branch `tx-current`, read it whole, with its addendum). Users report V/UHF TX trouble on the latest stock. Our stock work so far reads V3.7.2 (this radio's SWD backup). The owner supplied V3.7.7's file on 10 Dec 2026: `/home/user/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin` (1,369,200 bytes, SHA-256 starting f5886b47fd371b2e). It stays there, never copied into a repository.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377`, branch `stock-377` (main only). Read by search: `docs/reports/tx-current.md` (branch tx-current), `tx-power-b.md`, `tx-carrier.md`, `tx-path.md`, `hf-power.md`, `pa-study.md`; `docs/stock-firmware.md` (TX, settings storage); how `tools/stock-ana.sh` loads an image (V3.7.7 is linked at the same base as V3.7.2: check its vector table). Listings stay in scratch.

## What to do
1. **Match the two images** by function (strings, call graphs, constants), enough to find each routine tx-current and tx-power-b name in V3.7.7, with both addresses.
2. **TX, what changed**: the key-up by the mic's PTT, by CAT and by TUNE (PA9, PB1, expander rows 0, 1, 2, 5 and 6 and their strobes, the BK4819's transmit and PA word on an HF key-up), the HF drive rule and its ranges, DAC1's two channels, the meter and its trims, the protections. Say for each: unchanged, changed (how), or new.
3. **V/UHF**: the key path and drive on 2 m and 70 cm, against V3.7.2 (tx-power-b § 3), and whether anything would stop TX there.
4. **Settings and calibration**: new or retired setting ids, and anything V3.7.7 writes to the serial EEPROM or flash at its first start that V3.7.2 didn't.
5. **For ours**: which differences bear on tx-current's ranked causes, and what ours should copy.

No unit calibration, DAC, EEPROM or TX IF values; describe the stock in our own words, no copied listings. Nothing about TX outside the ham bands.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. Scratch under `$CLAUDE_JOB_DIR/tmp/s377-*`.

## Report
`docs/reports/stock-377.md`, at most 60 lines: items 1-5 with sources, what's left. Commit and push branch `stock-377`. Hand back at most 4 lines: the TX changes that bear on ours first.
