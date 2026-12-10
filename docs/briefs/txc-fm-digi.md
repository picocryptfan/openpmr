# txc-fm-digi: FM from 28 MHz, DIGI and SAM transmit (the last carrier refusals)

Agent: pmr171-dev, Opus high (TX code). Call budget 80, hard: 35 for reading and the stock traces, 25 for the code and host tests, 12 for builds, 8 for the report. Run times on this busy machine: a build 3-6 min. Run only the suites you change and add; the full `make check test` and panelsim are the coordinator's. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every stock rule you copy with its address and how it was found; inferences marked. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/txc-cw-tone.md` item 4: still refused are `TXC_NK_FM_PA` (FM from 28 MHz: the BK4819's 0x36 from the stock's store `+0x2a8 + band` and `+0x2e0`, the unit's own values), `TXC_NK_FM_BW` (the 0x43 word from `0x0805f454(2)`, not decoded) and `TXC_NK_MODE` (DIGI and SAM: mode 6's branch of `0x0804552c` reads `ts+0xb3`). FM on 10 m and, once VHF/UHF TX is confirmed, on 2 m and 70 cm needs the first two.

## Start
Worktree `/home/user/Work/pmr171-wt/txc-fm-digi`, branch `txc-fm-digi` in both repositories. Read by search: `firmware/txcarrier/` and its tests, `docs/reports/txc-cw-tone.md`, `tx-carrier.md`, `tx-vu.md` to `tx-vu-4.md`, `stock-377.md`, `stock-377-2.md`, the calibration import (`firmware/eepromcal/`, `docs/reports/` on the serial EEPROM ids) and where the stock's store `+0x2a8` and `+0x2e0` are loaded from (the serial EEPROM by id, the flash store, or a default table). The stock V3.7.2 and V3.7.7 through `tools/stock-ana.sh`; listings outside the repository.

## What to do
1. **FM_PA**: find where `+0x2a8 + band` and `+0x2e0` come from. If from the serial EEPROM, import them as the other calibration is imported (read only; never written) and build 0x36 as the stock does; if from the stock's own store or a default table, say which and what ours should use. Drop `TXC_NK_FM_PA` only where the value is known at run time; else keep the refusal with a clearer reason.
2. **FM_BW**: decode `0x0805f454(2)`'s 0x43 word (narrow and wide FM, as the stock picks) and write it; host tests on known words.
3. **NK_MODE**: decode mode 6's branch (`ts+0xb3`: DIGI's sideband, SAM or the like) and give DIGI and SAM their carrier rule; host tests.
4. Every TX rule stays as it is; no new key-up path.

## Leave alone
No device, no `openocd`, no key-up. `firmware/txswitch/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. The calibration code only gains reads; it never writes. No unit calibration, DAC, EEPROM or TX IF values in anything committed. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/tfd-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171`, `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok, bank 1 free stated), the suites you changed. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push after each item, in both repositories where both change. Report `docs/reports/txc-fm-digi.md`, at most 30 lines, with what's still refused and a key-up plan for the coordinator (10 m FM, DIGI on 40 m, at the lowest power). Hand back at most 4 lines.
