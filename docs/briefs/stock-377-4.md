# stock-377-4: stock-377-3's unread conditions (the V/UHF and PA9 setters) and its item 4 (static)

Agent: pmr171-dev, Opus xhigh (the TX power deep dive, the owner's most important feature). Call budget 60, hard: 45 for reading and tracing, 8 for writing, 7 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, or a stock address and how it was found); inferences marked; what isn't known said so. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/stock-377-3.md` (this branch: read it whole) left the conditions of its § 3 table unread. Two bear on what ours does now: test.10 drops PA9 on an HF key-up because V3.7.7 did (`docs/reports/ptt-pa9.md`), but V3.7.7's PA9 write sits behind a test not read (row 3), so it may still raise PA9 on HF in some case; and on a V/UHF key-up ours sets no expander 2 bit where V3.7.7 has four setters (rows 4-5), the leading lead for V/UHF drive, which ours refuses until it is confirmed (`PMR171_VU_CONFIRM`, `firmware/txswitch/txswitch.c`).

## Start
Worktree `/home/user/Work/pmr171-wt/stock-377-4`, branch `stock-377-4` (main only; the fork is read only). The images and the method as stock-377-2's brief (`docs/briefs/stock-377-2.md` § Start); listings stay outside the repository and are deleted at the end.

## What to read, in this order
1. **Row 3, PA9**: the test at `0x0806e284`-`0x0806e290`: on which band, mode or key source V3.7.7 raises PA9, and whether that matches test.10's ours (`hf_vu_pin`, `txswitch.c`). If V3.7.7 raises PA9 on any HF key-up, say which, with its address, first in the report.
2. **Rows 4-5, expander 2 and 3**: the branches before each setter (`0x0806e0c0`-`0x0806e1c4`, `0x0806e176`-`0x0806e1ba`): which band, mode or power sets which bit to what; then row 2 (PB1's `0x0804f3d0`) and row 7 (the frequency set's five writes per argument), and which address the keying routine uses to reach `0x0806e274`. Give the result as a table, one row per key-up case (HF by band group, 2 m, 70 cm), the bits V3.7.7 sets and the bits ours sets (file:line), so the V/UHF sitting can check one row at a time.
3. **Row 1**: whether V3.7.7's expander objects start at `0x24000b24` (static evidence), and what `tools/rfswitch` and `tools/swd/test_run.py` would read wrongly on V3.7.7 (say it; no code change).
4. **Item 4** of stock-377-3's brief: V3.7.2's menu call of the TX/RX switch (`0x08040260`/`0x0804027a`), "Mic/Line Select"'s byte, readers and whether ours has the same choice, the stock loader's range rule.
5. **Out-of-date docs** stock-377-3 named: stock-377-2 § 3 (the 5 → 3), setup-trace (the second pad), settings-trace-4 § 3: fix each in a line, pointing to stock-377-3.

## Leave alone
Code, `uhsdr/` (read only), `tools/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no `openocd`, no serial port, no build. No unit calibration, DAC, EEPROM or TX IF values: ratios and fractions only. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/s3774-*`.

## Report
`docs/reports/stock-377-4.md`, at most 45 lines: item 1's answer first, then item 2's table, then the rest, each with its sources and the test that settles it, then what's left. Commit and push branch `stock-377-4`. Hand back at most 4 lines.
