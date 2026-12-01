# swd-reads: every SWD read the reports ask for, as runner rows and one checklist

Running record. Brief: `docs/briefs/swd-reads.md`. Branch `swd-reads` from `master` `760f7f8`. No device, no `openocd`, no fork change, no build.

## Commits

- `6e76a24` rows and tests (`tools/swd/run.py`, `tools/swd/test_run.py`)
- `0064725` `docs/device-runs.md`: the four rows, the plain-form check, the first session's checklist
- this report (docs only)

## Reads asked for (merged; RX unless marked)

| # | Asked by | Read | Radio's state | Settles | Row |
|---|---|---|---|---|---|
| 1 | pin-map 1, board-chips 2, rf-switch 2, full-pins | GPIO `MODER`, `AFR`, `ODR`, `IDR`, all ports | receive | TX-side pins' setup in RX | `gpio --label rx` (already there) |
| 2 | board-io 2, hardware-reference keys, keys | key map word `0x2405d988`, `IDR` of B C D E G H I, `EXTI_CPUPR1`, expanders 0, 3 copies | each key held | key codes, unnamed bits 2, 5, 9, 11, 12, 14, 16, 29, 30, the encoder push, power on PC8 | `keys --label KEY` (new) |
| 3 | encoder, board-io 2 | PD4/PD5 sampled while turning | one detent cw, ccw | edges per detent, the stock's sign for clockwise | `encoder --label cw/ccw` (new) |
| 4 | bk4819 3, exp4-range, spi4-pll 2, rx-switch 2, rf-switch 2, board-chips 2, synth 1, synth-match | expander cache `0x24000b20`, PLL obj `0x2405d208` (+0x04-+0x1c, +0x20, +0x23), settings `+0x1d`, `+0x4c`, `+0x1f8`, `+0x5cf`, `+0x5a2`, `+0x5bd`, flags `0x2405e1ec[0,1]`, `0x24016f8c`, `0x2400dd04[0,8,0x14]`, SPI4 `CR1`-`CFG2` | receive at 7.1, 70, 145, 435, 1296 MHz | exp 4 pins 9-12, 15, 7, 8 per range; exp 3 relay and strobe; PLL words against ours; gain; TX IF default; flags | `tune --label F` (new) |
| 5 | exp4-setting, hardware-reference | A/B live `0x2405d3bf` (`+0x1f`), saved `0x30000fdd` | receive, A and B | the setting byte and its copy | `tune --label F-b` (new) |
| 6 | rx-switch 3 | mode bytes `+0xb3`, `+0x1e6` | FM on VHF | the wide overrides | `tune --label 145-fm` (new) |
| 7 | audio-sai 2 | SAI2 A/B `CR1`, `CR2`, `FRCR`, `SLOTR`; DMA2 S2/S6 `CR`, `NDTR`, `PAR`, `M0AR`; DMAMUX1 ch 10, 14 | receive, audio on | SAI2 set-up against the table, slots, request ids | `audio --label rx` (new) |
| 8 | board-io 3 | SPI2 `CFG1` | any | 16 or 8 MHz | `stock-ram` (already there) |
| 9 | rf-switch 3, spi4-pll | SPI4 table `0x24000ca4` | any | per-range entries | `stock-ram` (already there) |
| 10 | rx-switch 1 | `+0x5cf`, `+0x5a2`, `+0x5bd`, `0x2405e1ec` after start-up | as found | variant and model value (Waiting on me 3) | `stock-ram` (already there) |
| 11 | calib-format, eeprom-guard, eeprom-import | store byte, 0x49A-byte cache | any | id layout, type byte | `eeprom-cache` (already there) |
| 12 | hardware-reference (rev line) | `DBGMCU_IDC` | any | rev V or Y | `probe` guards (already there) |
| T | pin-map 2, rf-switch 2, board-chips 2, synth 1, synth-match, audio-sai 2 (mute), full-pins (PB1, PA9, PA4/PA5, PF0-PF2), exp4-setting (TX) | rows 1, 4, 5, 7 keyed | TX into a dummy load, HF, VHF, UHF | TX-side pins, TX expander bits, TX IF in use | later session: `gpio --label tx-F`, `tune --label F-tx`, `audio --label tx` (Waiting on me 5) |
| N | synth, synth-match (Si5351 regs 3, 16-18, 26-65), expander-bus and rx-switch 1 (expanders' own registers, exp 6 input; the variant read is row 0's, expander-audit), expander-bus (EEPROM at 0x54, PH7/PH8 pull-ups, delay unit), bk4819 2 (0x30 state), tx-policy (PA limits) | not in memory | - | need code on the target, a scope or photos; no read-only row can settle them | none |
| O | eeprom-import | `pmr171_eepromcal_result`, `_flagged` | our image running | the import's result | later, after `flash-boot-test`, from its map file |

## New rows (read-only, no halt, `mdw`/`mdb`/`sleep` only)

`tune`, `keys`, `encoder`, `audio`, each needing `--label` (the record's name keeps it); each prints `set:` and what to set before the guards. `encoder` prints "turn now" just before its session and takes 1500 back-to-back reads of `GPIOD_IDR`. `audio` never reads SAI `DR` (a read pops the FIFO).

Defaults chosen: settings block taken as `0x2405d3a0` (the base `stock-ram` already uses; synth-match calls it medium for `+0x4c`). An expander object's output is the half that isn't its address byte `0x40 + 2n` (a guess; the raw words are printed too). Encoder sampling rate over the ST-Link is unknown: "about 2 s" is a guess; the row fails (exit 3) on a skipped state, so a fast turn is caught. The stock's encoder count address isn't traced, so the count is computed from the pins by the stock's rule.

## Finding: the read rows' command check let a second command through

`check_ops` checked only each command's prefix, so `mdw 0x24000b20; halt`, `mdw ... [mww ...]`, `sleep 10; reset` and `init; halt` passed for a read row (checked against `760f7f8`'s `run.py`: 4 of 4 let through). The commands are built inside the runner, so nothing sent one, but `openocd` would run them as Tcl. Read rows now must match a plain form whole (`READ_FORMS`); write rows unchanged. Test: `test_new_rows_refuse_writes_and_halts` (21 forms, 7 rows), which fails on the old check. Confidence high.

## Checklist

`docs/device-runs.md` § Order for the first session: 39 steps, about 40 calls and 50 to 60 minutes, in state order: as found (probe, stock-ram, eeprom-cache, verify-app, gpio rx), audio, five frequencies plus FM and B, keys one at a time, encoder both ways, power key last (it may turn the radio off). Write rows unchanged, each with the owner's OK; the TX reads listed for the dummy-load session.

## Checks (on `8a77002`)

- `pytest -q tools/swd/test_run.py`: 47 passed (37 before; new: 4 rows in the dry-run and never-halt lists, 5 label checks, decodes of `tune`, `keys`, `encoder`, `audio`, the refusal test).
- `--dry-run`, exit 0: `probe`, `gpio`, `stock-ram`, `eeprom-cache`, `heartbeat`, `verify-app`, `tune`, `keys`, `encoder`, `audio`. `restore-app --dry-run` exits 2 on this PC: its guard wants the backup hash `verify-app` records (unchanged, as before this job; the tests' rig covers write-row dry runs).
- `make -C firmware check test`: exit 0, all suites passed.

## Next

Nothing left here. The coordinator merges `swd-reads`. Later: trace the stock's encoder count address in `0x0805ea84` and add it to `encoder`; the TX rows' labels for the dummy-load session.
