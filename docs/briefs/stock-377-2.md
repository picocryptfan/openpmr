# stock-377-2: the rest of the stock V3.7.7's TX reads (static)

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 60, hard: 45 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377.md` (read it whole) found V3.7.7 dropped PA9 at the mic's press (ours now copies that: `docs/reports/ptt-pa9.md`), and left these unread: the exp 2 switch case (bit 3 on 70 cm), the keying routine `0x0804781c`, the key-ups by CAT and by TUNE, the meter averaging, the V/UHF refusals, "Mic/Line Select", the first-start writes, and the BK4819 frequency word's calibration read. A tester's radio on ours drew current on HF with no power out, where V3.7.7 gave 20 W; `docs/reports/tx-current.md` ranks the causes.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-2`, branch `stock-377-2` (main only). The images: V3.7.7 `~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin` and V3.7.2 the backup's app, through `tools/stock-ana.sh` as stock-377 did (its § How); listings stay outside the repository and are deleted at the end.

## What to read, in this order
1. **First-start writes**: does V3.7.7 write the serial EEPROM or the flash on its first start or on any start (a version check, a settings move, a calibration rewrite)? A tester flashing it must know whether the calibration can change.
2. **The keying routine `0x0804781c`** and **the CAT and TUNE key-ups**, against V3.7.2 and against ours (`firmware/txswitch/`, `firmware/txcarrier/`, the fork's CAT glue): pins, expander bits, DAC rules, the BK4819 words, the order and the waits.
3. **Exp 2 bit 3 on 70 cm**, the **V/UHF refusals**, **"Mic/Line Select"**, the **meter averaging**, the **BK4819 frequency word's calibration read**: what each does, and whether ours matches.
For each difference that bears on HF power or current: what ours does (file:line), what V3.7.7 does (address), and the change or test that settles it.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values: ratios and fractions only. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3772-*`.

## Report
`docs/reports/stock-377-2.md`, at most 45 lines: item 1's answer first, then the differences ranked by how much they could bear on HF power, each with its sources and the test that settles it, then what's left. Commit and push branch `stock-377-2`. Hand back at most 4 lines.
