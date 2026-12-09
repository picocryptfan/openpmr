# tx-power-b: the TX level path in both firmwares, by mode; the stock's PA bias; the V/UHF key path

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 80, hard: 55 for reading and tracing, 15 for writing, 10 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every address and claim with its source (file:line, or a stock address and how it was found); what isn't known is said so. Written 9 Dec 2026 by the coordinator.

## Why
`docs/tx-power-plan.md` (this branch) avenues 3, 14, 16 and 17. Job A (`docs/reports/tx-power-a.md`, this branch, read it whole) found that at half drive in FM by CAT on 40 m the two firmwares read the same (raw forward +343 and +325 over receive, 0.1 and 0.12-0.16 W), so on like-for-like key-ups ours and the stock agree, and the stock's 1 W at half and 21 W at full (8 Dec) were SSB by the mic on the owner's meter. So the question is now what sets the I/Q level the codec gets, mode by mode, in both firmwares, and whether FM by CAT is simply a lower level than SSB.

## Start
Worktree `/home/user/Work/pmr171-wt/tx-power-b`, branch `tx-power-b` (main), fork at `uhsdr/` (097bd2ea, read only). Read by search and ranges: the plan (§ 1, § 2 rows 3, 14, 16-18); `git show rf-pa:docs/reports/rf-pa.md` § 2 and § 4; `docs/reports/tx-path.md`, `tx-drive.md`, `tx-carrier.md`, `hf-power.md`; `git show stock-sit:docs/stock-sitting.md` § 1. Ours: the fork's `audio_driver.c` TX side, `tx_processor.c` (or wherever the TX I/Q is made), the FM and SSB modulators, the codec and SAI set-up, `ts.tx_power_factor`'s users. The stock: the SWD backup's app through `tools/stock-ana.sh` (see `docs/reports/stock-sit.md` for how it was used); listings stay outside the repository.

## What to do
1. **Per mode, both firmwares**: FM (CAT key), USB with the PC's tone over USB audio, USB with the mic, CW and TUNE or carrier if there is one, AM: every step from the drive factor (`ts+0x44` on the stock, `ts.tx_power_factor` in ours) to the SAI DMA buffer: each scale, gain, compression or ALC, clip, integer conversion and slot shift, and the codec's own output level. The result per mode: the peak I/Q amplitude at FULL's factor as a fraction of the codec's full scale, ours against the stock's, and where they differ (file:line, stock address). Say which mode reaches the highest level, and by how many dB over FM.
2. **Avenue 14**: does the stock's "PA Bias" `ts+0x22` reach any output (DAC, expander, pin)? Its readers, traced.
3. **V/UHF** (avenues 16, 17's path): the stock's key path on 2 m and 70 cm, what writes DAC1's two channels and the PA word there, and which stored values would give zero drive.
4. **The read list for sitting 1**: for each avenue in the plan's sitting 1 (2-7, 16), the exact SWD reads for both firmwares (address, width, what it settles), in receive and keyed at a quarter. Ours' addresses from `/home/user/Work/rc/1.0-beta1-test.9/fw.1.elf` (the radio runs it).

No unit calibration, DAC, EEPROM or TX IF values in anything committed: addresses, ratios and fractions only. Docs describe the stock in our own words, no copied listings.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. Scratch under `$CLAUDE_JOB_DIR/tmp/txpb-*`.

## Report
`docs/reports/tx-power-b.md`, at most 60 lines: items 1-3 with sources, the read list as a table, what's left. Commit and push branch `tx-power-b`. Hand back at most 4 lines: item 1's answer first.
