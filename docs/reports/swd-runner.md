# swd-runner: report

Brief: `docs/briefs/swd-runner.md`. Branch `swd-runner`, this repository only. No device, probe or real `openocd` connection was used.

## Result

`tools/swd/run.py` runs one SWD test row per call, guards first, read rows without halting, write rows bounded to sectors 1-13, a summary of at most 20 lines and a full record per call. `tools/swd/standin_openocd.py` stands in for `openocd` in the tests; `tools/swd/test_run.py` has 32 tests. `docs/device-runs.md` lists every row, its guards, the first-session order and the known limits.

## Commits

- `46b3d69` Ignore rules: `!tools/swd/` after `swd/`. The brief and the code disagreed: the `swd/` rule (meant for the dumps) also matched `tools/swd/`, so the runner couldn't be committed. `*.bin` and `*.elf` stay ignored inside it.
- `568fc79` The runner, the stand-in and the tests.
- `f67b55d` `docs/device-runs.md`.
- This report, in its own commit.

## Rows

- `probe`: the guards only.
- `gpio --label NAME`: MODER, IDR, ODR, AFRL, AFRH of GPIOA-K (10 words per port), RCC_AHB4ENR, EXTI_CPUPR1; a per-pin table in the record.
- `stock-ram`: expander cache `0x24000B20` (8 words), SPI4 table `0x24000CA4` (8 entries), SPI2 CR1/CR2/CFG1/CFG2 (CFG1 decoded), the five bytes from `rf-switch.md`.
- `heartbeat`: `0x20000000`, 10 words, read twice with `sleep 1000` between, in one session; magic, stage, counter, tick, fault record decoded.
- `verify-app`: sectors 1-9 read back with `dump_image`, SHA-256 per sector against the backup; nothing written.
- `restore-app --write`: sectors 1-9 from the backup, one write per bank (`0x08020000` +0xE0000, `0x08100000` +0x40000).
- `flash-boot-test ELF --write`: the ELF's PT_LOAD bytes with file size as one span (gaps `0xFF`), split at the bank boundary.
- Write sessions: `reset halt`, `flash write_image erase` + `verify_image` per part, `dump_image` read-back compared in Python, `reset run`.

## Guards and their bounds

1. No process named `openocd` (from `/proc/*/comm`), checked before the guard session and again before the row's session.
2. Probe answers: `openocd` printed the ST-Link line or the target voltage, and no `open failed`.
3. Target voltage 3.0-3.4 V. Why: P6 `3V3` is a sense line on the board's own rail; this unit read 3.19-3.21 V on battery (27 Nov 2026 probe log). Below 3.0 V means off, flat or sense wire off the board; above 3.4 V is not this rail. Voltage can't show who powers the board, so the wiring stays a manual step in `docs/device-runs.md`.
4. Core: CPUID implementer `0x41`, part `0xC27` (Cortex-M7). Device: DBGMCU_IDC device ID `0x450`.
5. RDP: OPTSR_CUR bits 15:8 printed as a level. Flash rows also refuse unless level 0 (default I chose: nothing may try to lower it, since that erases all flash).

## Defaults chosen

- Exit codes 0 ok, 1 run error, 2 refused, 3 check failed.
- Write rows refuse with no recorded backup hash: `verify-app` records it (`runs/backup.sha256`) at the backup's first read, so a hash exists before any write.
- `flash-boot-test` refuses an image that does not start at `0x08020000`, where the stock bootloader jumps.
- `--dry-run` skips `--write` but still runs every local check (sector bound, backup hash, label) and prints the commands.
- Each session disables the GDB, Tcl and telnet ports; each row's commands are checked against its allow-list before sending.
- A refused call still writes a record; a dry run writes nothing.
- SPI4 table size: 8 entries, a guess; the real count is unknown.

## Dependencies, permissions

None added (stdlib only). No permission changes.

## Checks

- `python3 -I -m pytest -q tools/swd`: 32 passed on `f67b55d`.
- `make -C firmware check test`: exit 0, "all firmware/cat + channel_manager self-tests passed", on `568fc79` (`firmware/` unchanged since).
- Tests cover: each row's command list (dry run), read rows' commands free of halt/reset/write/erase, every guard's refusal (other `openocd`, no probe, voltage 0.02/2.95/3.61 V, no target, wrong core, wrong device), RDP levels 0/1/2 printed and level 1 refusing `verify-app`, `--write` required, six sector-bound cases refused before any `openocd` call (sector 0, 14, 15, RAM, a span crossing into 14, a wrong start), the backup hash missing, changed and wrong-sized, restore leaving sectors 0 and 10-15 untouched, a failed verify, a boot-test write touching sector 1 only, heartbeat running/fault/failed stage/no magic, gpio and stock-ram decoding, and every summary at most 20 lines.

## What can't be tested without the radio

- The real `openocd` output: formats come from the 27 Nov 2026 probe log (voltage, `mdw` lines); `mdb`, `dump_image`, `verify_image` and error texts on a real failure are assumed from `openocd` 0.12.
- Whether `init` alone attaches without halting under `hla` (the stock `stm32h7x.cfg` does no halt on examine; its `DBGMCU_CR` write is noted in the doc).
- Timing: a 1.1 MB `dump_image` at 1800 kHz, the 180 s and 600 s timeouts.
- Flash writes across both banks, and the stock bootloader's jump after `reset run`.
- Cached AXI SRAM reads lagging the core.

## Docs now out of date

- `docs/roadmap.md` item 9: runner written, untested on the radio.
- `STATUS.md`: swd-runner done; the first device session's order is in `docs/device-runs.md`.

## Device steps

None run. The first session's order is in `docs/device-runs.md` § Order for the first session, each step one runner call, only with the owner's OK and hours.

## Next

1. Coordinator merges `swd-runner` into `master`.
2. Owner: device hours and an OK for the read-only rows (`probe`, `gpio --label rx`, `stock-ram`, `verify-app`).
3. After that run: fix any output-format mismatch the records show, then the restore drill (`restore-app --write`) with its own OK.
