# ptt-pa9: an HF key-up from the mic's PTT no longer raises PA9 (copy the stock V3.7.7)

Agent: pmr171-dev, Opus high (TX code). Call budget 45, hard: 10 for reading, 15 for the code and host tests, 12 for the build and checks, 8 for docs and the report. Run times on this busy machine: a build 3-6 min, `make -C firmware check test` 30-45 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
A tester's radio on ours, keyed by the mic's PTT on HF: the supply current rose by about 2.6 A and an outside wattmeter read 0 W; the stock V3.7.7 on the same radio gave 20 W. Two static reports point at the same place:
- `docs/reports/stock-377.md` (this branch) § PA9: V3.7.2 raised PA9 (the V/UHF line) at the mic's PTT press (`0x0809529c`); V3.7.7 (and V3.7.6) no longer does (`0x08095d22`-`0x08095d2a`): PA9 goes high only in the band switch's V/UHF branch (`0x0806e290`).
- `docs/reports/tx-current.md` (branch `tx-current`: `git show origin/tx-current:docs/reports/tx-current.md`) ranks it first: ours raises PA9 with PB1 on a line key-up (`firmware/txswitch/txswitch.c:163-165`, the model row's `hf_vu_pin`).

## Start
Worktree `/home/user/Work/pmr171-wt/ptt-pa9`, branch `ptt-pa9` (main based on `stock-377`; the fork only if it must change). Read by search: `firmware/txswitch/txswitch.c` (the rows, `hf_vu_pin`, the key-up and unkey ops), its host test (`firmware/test/test_txswitch*.c` or the like), and where docs describe the PA9 press (`grep -rn 0x0809529c docs/`).

## What to do
1. **The change**: on an HF key-up from any source, ours no longer raises PA9; PA9 stays as V3.7.7 has it, high only for a V/UHF key-up. Everything else on the HF key-up stays as it is (PB1, exp 2 bit 3, the BK4819's PA words, the DAC rules: V3.7.7 left them unchanged, stock-377 § 17). Keep it a per-model row in the table (the TBR-119 and Q900 must stay possible): the PMR-171 rows take V3.7.7's rule with its source in the comment; any other row's value stays as it is, marked not known. If the field has no use left, say so in the report; don't remove it.
2. **Host tests**: an HF key-up by the mic (line source) gives PB1 high and no PA9 high; a V/UHF key-up still gives PA9 high; the unkey still drives PA9 low. Each fails with the change taken out.
3. **Docs**: where docs say the stock raises PA9 at the press (`hardware-reference.md:515`, `hardware-unknowns.md` row 1, `tx-static.md`, `tx-cal.md`), add that V3.7.7 dropped it, with the address. One line each.

## Leave alone
No device, no `openocd`, no flash, no key-up. Every other TX rule, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No unit calibration, DAC, EEPROM or TX IF values. Scratch under `$CLAUDE_JOB_DIR/tmp/pa9-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout, pins and legacy guard ok) and `make -s -C firmware check test FLASH_SRC=/nonexistent` (rc 0 with counts). Commit and push after each item. Report `docs/reports/ptt-pa9.md`, at most 20 lines: the change (file:line), the tests and which failed with the change out, the checks with counts, the ELF's path. Hand back at most 4 lines.
