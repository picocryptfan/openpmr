# Device runs over SWD

Every SWD session on the radio goes through `tools/swd/run.py`, one test row per call, so nobody types `openocd` commands by hand near the radio. Run it as:

```
python3 -I tools/swd/run.py <row> [elf] [--label NAME] [--write] [--dry-run] [--backup FILE] [--runs-dir DIR]
```

It prints a summary of at most 20 lines and writes the full record (every `openocd` command, its output and the decoded values) to `~/Work/pmr171-re/swd/runs/<UTC time>-<row>[-label].txt`, local only. `--dry-run` prints the `openocd` commands a row would send and sends nothing.

Exit codes: 0 the row ran and its checks passed; 1 `openocd` couldn't run or its output made no sense; 2 refused, by a guard or an argument check; 3 the row ran and a check failed.

No run happens without the owner's OK in the thread and agreed device hours (`CLAUDE.md`, Device line).

## Before the first session (by hand)

1. The radio on its own battery, powered on, running the stock firmware.
2. ST-Link V2 on header `P6`: `SWDIO` pin 3, `SWCLK` pin 4, `GND` pin 5, `NRST` and `3V3` on pins 1/2. The probe's `3V3` wire goes to the board's `3V3` pin only as a sense line; the probe's own 3.3 V output stays unconnected, so the probe never powers the radio.
3. Nothing else using the probe.

## Guards (every row, before anything else)

The guards run in their own `openocd` session (`init`, then reads of `CPUID`, `DBGMCU_IDC` and `FLASH_OPTSR_CUR`, then `shutdown`; no halt). Any failure ends the call with exit 2 and its reason.

| Guard | Passes when |
|---|---|
| No other `openocd` | no process named `openocd` is running (checked again before the row's own session) |
| Probe answers | `openocd` opened the ST-Link and reported it |
| Target voltage | 3.0 to 3.4 V |
| Core | `CPUID` (`0xE000ED00`) is an Arm Cortex-M7 (part `0xC27`) |
| Device | `DBGMCU_IDC` (`0x5C001000`) device ID `0x450`: STM32H742/743/753/750 |
| Readout protection | `FLASH_OPTSR_CUR` (`0x5200201C`) bits 15:8 read and printed: `0xAA` level 0, `0xCC` level 2, anything else level 1 |

The voltage bound: the ST-Link reads the board's own 3.3 V rail through the sense pin. This unit read 3.19 to 3.21 V on its battery (27 Nov 2026). Below 3.0 V the radio is off, the battery is flat or the sense wire is not on the board; above 3.4 V it isn't this board's rail (the MCU's limit is 3.6 V). A reading in the window can't prove the probe isn't powering the board: that is step 2 above.

Rows that read or write flash (`verify-app`, `restore-app`, `flash-boot-test`) also need level 0. Nothing in the runner lowers the level: going from level 1 to 0 erases the whole flash, sectors 0, 14 and 15 included.

Every `openocd` session also turns off its GDB, Tcl and telnet ports, and the runner checks each row's commands against the row's allowed list before sending.

## Rows

Read rows never halt the core: their sessions use only `init`, `mdw`, `mdb`, `sleep`, `dump_image` and `shutdown`.

| Row | Reads or writes | Checks |
|---|---|---|
| `probe` | the guards only | the guards |
| `gpio --label NAME` | `MODER`, `IDR`, `ODR`, `AFRL`, `AFRH` of GPIOA to GPIOK (`0x58020000 + 0x400 * n`, 10 words each), `RCC_AHB4ENR` (port clocks), `EXTI_CPUPR1` (pending lines). The label (rx, tx, a key name) goes in the record's name | the record has a per-pin table (mode, alternate function, ODR, IDR) to compare between labels |
| `stock-ram` | expander output cache `0x24000B20` (8 words), SPI4 table `0x24000CA4` (8 entries of 24 bytes), SPI2 `CR1`, `CR2`, `CFG1`, `CFG2` (`0x40003800`), the bytes `0x2405D3A0 + 0x5CF`, `+0x5A2`, `+0x5BD`, `0x2405E1EC`, `0x24016F8C` | `CFG1` decoded: clock divider and word size |
| `eeprom-cache` | the stock's config store byte `0x2405D3A0 + 0x24E` (before and after) and its RAM copy of the serial EEPROM, `0x49A` bytes at `0x2405D994`, read twice | the store byte must read `0xAA` both times (the stock runs from the copy) and the two reads must match; else nothing is saved (exit 2 for the store byte, 3 for a change). Saves the copy as `<UTC time>-eeprom-cache.bin` next to its record (mode 600) and prints only its size, its SHA-256 and the store byte, never the values |
| `heartbeat` | our boot-test words at `0x20000000` (10 words), read twice a second apart | magic `0x31373150`, stage (1 to 6, or failed at stage n), loop counter moving, fault record (`0xFA17FA17` with stacked PC, LR, `CFSR`, `HFSR`, `BFAR`). Exit 0 only for stage 6, counter moving, no fault |
| `verify-app` | sectors 1-9 (`0x08020000`-`0x0813FFFF`) read back, nothing written | SHA-256 of each sector against the stock backup. The first read of the backup records its hash in `runs/backup.sha256` |
| `restore-app --write` | writes sectors 1-9 from the backup, one write per flash bank | see write rows |
| `flash-boot-test ELF --write` | writes the ELF's loadable bytes (as one span, gaps filled with `0xFF`), only the sectors that span covers; the image must start at `0x08020000`, where the stock bootloader jumps | see write rows |

Write rows, before any `openocd` call:

- refuse without `--write`;
- refuse any write outside sectors 1-13 (`0x08020000`-`0x081BFFFF`), so sectors 0, 14 and 15 are never erased or written;
- refuse unless the backup is 2 MiB and its hash matches the one recorded at its first read (so `verify-app` has to have run once).

Then one session: `reset halt`, for each bank's part `flash write_image erase` and `verify_image`, a read-back of each part compared with what was written, `reset run`. If `openocd` stops partway the core may be left halted with a part-written image: run `restore-app --write`.

## Order for the first session

1. `probe`
2. `gpio --label rx`, radio in RX
3. `stock-ram`
4. `eeprom-cache`, before any write row: it saves the only copy of the calibration we can take without code on the target
5. `verify-app` (also records the backup's hash)
6. Only with the owner's OK for each write: `restore-app --write` (the restore drill, roadmap 5), then `flash-boot-test build/uhsdr/fw-i40h7-pmr171-boot.elf --write`, `heartbeat`, `restore-app --write`.

The TX and key reads from `docs/reports/pin-map.md` and `docs/reports/board-io.md` (`gpio --label tx`, `gpio --label <key>`) come after, each with its own OK.

## The calibration is not in the flash backup

The unit's factory calibration (frequency, S-meter, voltmeter, PA bias, IQ, power per band, SWR coupling) is in the stock's config store on an I2C serial EEPROM, not in flash (`docs/reports/calib-format.md`, `docs/reports/eeprom-guard.md`), so `flash_2M.bin` doesn't hold it. `eeprom-cache` saves the stock's RAM copy of the chip's first `0x49A` bytes, which is what the stock reads at boot; the chip may hold more than that. A read of the whole chip needs code running on the target, which is a later job, with the owner's OK. Our firmware never writes the chip (`tools/check-pmr171-eeprom.sh`).

## Known limits

- A debug read of RAM goes around the core's data cache: with the D-cache on, a value the core has just written to AXI SRAM (`0x24000000` on) can lag in the read. DTCM (`0x20000000`, the heartbeat) is not cached.
- The same goes for `eeprom-cache`: the copy is written once at boot, so a line still dirty in the D-cache would read stale in both reads alike. Check the saved copy against what the stock shows before relying on it.
- The register reads are a snapshot: two reads in one row are a few milliseconds apart, and `IDR` changes with the inputs.
- The expanders' own input registers are inside the chips, not in memory; SWD sees only the stock firmware's RAM copies.
- `openocd`'s `stm32h7x.cfg` writes `DBGMCU_CR` when it attaches (debug in low-power modes, watchdogs frozen while halted). That is a debug-unit write, not a halt, and it stays until the next power cycle.
- The voltage window can't tell a probe-powered board from a battery-powered one; the wiring check does.
- Tested only against the stand-in `openocd` in `tools/swd/test_run.py` (`python3 -I -m pytest -q tools/swd`); the output formats come from the 27 Nov 2026 probe log of `openocd` 0.12 with this ST-Link.
