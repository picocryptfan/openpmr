# stock-377-3: stock-377-2's leftovers (static)

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 60, hard: 45 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-2.md` (read it whole) left these unread (§ Left): the boot dispatcher `0x08056844`, the tail of `0x08047670` (5 → 3), register 0x50 in V3.7.2, the V/UHF bit setters, V3.7.2's menu call of the TX/RX switch, "Mic/Line Select"'s byte and readers, the stock loader's range rule. HF power on ours is still short of the stock's, and V/UHF TX on ours stays refused until its drive is confirmed (`Pmr171TxSwitch_VuRefused`, `PMR171_VU_CONFIRM` in `firmware/txswitch/txswitch.c`). Which CAT command keys the radio is not yours: another job (cat-unknown) has the CAT commands.

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-3`, branch `stock-377-3` (main only; the fork is read only). The images and the method as stock-377-2's brief (`docs/briefs/stock-377-2.md` § Start) and stock-377's § How; listings stay outside the repository and are deleted at the end.

## What to read, in this order
1. **The boot dispatcher `0x08056844`** in both versions: does any start (first or later) reach a save of the settings, the calibration or the serial EEPROM, and on what condition? A tester flashing the stock must know whether the calibration can change.
2. **Frequency set with TX**: the tail of `0x08047670` (the two 5 → 3), and register 0x50 of the BK4819 in V3.7.2 against V3.7.7 (`0x0805f61e`/`0x0805f62c`): what each value means, and whether ours (`firmware/txswitch/`, `firmware/txcarrier/`) matches V3.7.7.
3. **The V/UHF bit setters**: every write of the V/UHF PA's enable, supply and switch bits (expander and GPIO) in a V/UHF key-up and an HF key-up, V3.7.7 against ours, as a table the V/UHF confirmation sitting can check one row at a time.
4. **The rest**: V3.7.2's menu call of the TX/RX switch, "Mic/Line Select"'s byte and readers (and whether ours has the same choice), the stock loader's range rule.
For each difference that bears on HF power, current or V/UHF drive: what ours does (file:line), what V3.7.7 does (address), and the change or test that settles it.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values: ratios and fractions only. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3773-*`.

## Report
`docs/reports/stock-377-3.md`, at most 45 lines: item 1's answer first, then the differences ranked by how much they could bear on HF power and V/UHF drive, each with its sources and the test that settles it, then what's left. Commit and push branch `stock-377-3`. Hand back at most 4 lines.
