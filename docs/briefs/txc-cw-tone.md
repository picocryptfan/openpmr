# txc-cw-tone: CW and FM with a sub-tone transmit (the two refusals the stock's code wasn't decoded for)

Agent: pmr171-dev, Opus high (TX code). Call budget 80, hard: 30 for reading and the stock traces, 30 for the code and host tests, 12 for builds, 8 for the report. Run times on this busy machine: a build 3-6 min. The full `make check test` and panelsim are the coordinator's: run only the suites you change and add. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every stock rule you copy with its address and how it was found; inferences marked. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/keep-audit.md` items 2 and 3: every CW key-up is refused (`TXC_NK_CW`, `firmware/txcarrier/txcarrier.c:65-67`: the stock's CW offset `0x080454a8` reads `ts+0x1f4`, `+0x1f5`, `+0x142`, not mapped to ours), and FM with a sub-tone from 17 MHz is refused (`TXC_NK_TONE`: the tone word table not decoded). The owner wants every stock feature working. `docs/reports/stock-377.md` found V3.7.7 sends FM straight from the BK4819 only from 28 MHz (V3.7.2: 17), with a 200 ms wait (150).

## Start
Worktree `/home/user/Work/pmr171-wt/txc-cw-tone`, branch `txc-cw-tone` in both repositories. Read by search: `firmware/txcarrier/` (`txc_refused`, the offsets, `TXC_NK_*`), `firmware/test/test_txcarrier.c`, `docs/reports/tx-carrier.md`, `cw-glue.md`, `review-cw.md`, `stock-377.md`, `stock-377-2.md`, the fork's CW keyer path to a key-up and its FM tone settings (the CTCSS panel from dead-keys). The stock: V3.7.2 (the backup's app) and V3.7.7 (`~/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin`) through `tools/stock-ana.sh`; listings outside the repository.

## What to do
1. **CW**: decode `0x080454a8` (what `ts+0x1f4`, `+0x1f5`, `+0x142` are: the CW pitch, the sideband, the keyer mode or the like) and map each to ours' setting; compute the CW carrier offset as the stock does; drop `TXC_NK_CW`. The keyer, break-in and every TX rule stay as they are. Host tests on the offset for known settings, including both sidebands; each fails with its line taken out.
2. **FM sub-tone**: decode the tone word table (where it is in each stock version, its form) and write the BK4819's tone words for every CTCSS tone ours offers (and DCS if the stock has it); drop `TXC_NK_TONE`. Host tests per tone on known words.
3. **17 or 28 MHz**: compare V3.7.2's and V3.7.7's FM path rule and wait; follow V3.7.7 where they differ, with sources, and say what changes on the radio.
4. What's still refused after this (`TXC_NK_MODE`, `TXC_NK_FM_PA`, `TXC_NK_FM_BW`), with what each needs.

## Leave alone
No device, no `openocd`, no key-up: the coordinator keys at the lowest power afterwards. `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No unit calibration, DAC, EEPROM or TX IF values in anything committed. No stock text copied. Scratch under `$CLAUDE_JOB_DIR/tmp/cwt-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh both`, `firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most the baseline, guards ok, bank 1 free stated), the suites you changed. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Commit and push after each item, in both repositories where both change. Report `docs/reports/txc-cw-tone.md`, at most 30 lines, with a key-up plan for the coordinator: CW and FM with a tone on 40 m and 2 m at the lowest power, what to read. Hand back at most 4 lines.
