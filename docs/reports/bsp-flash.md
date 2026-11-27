# bsp-flash: the PMR-171 flash layout for the UHSDR fork

Job: `docs/briefs/bsp-flash.md`. Done 27 Nov 2026 by pmr171-dev (Opus high). No device used.

## Commits

Fork (`uhsdr/`, branch `bsp-flash`, pushed):
- `bf806c85` Board flag `PMR171_BOARD`: Makefile block (H7 only, `$(error)` otherwise) selects `linker/arm-gcc-link_h7_pmr171.ld`, a copy of the H7 script with `rom` at `0x08020000`, 1152 KB (sectors 1-9), and `KEEP(*(.pmr171_layout))`.
- `327fcd68` Config store in sectors 10-13; the flash guard (`misc/v_eprom/pmr171_flash_guard.h`) and its host test (`pmr171_flash_guard_test.c`); bootloader version scan bounded to sector 0.

This repo (branch `bsp-flash`, pushed):
- `b0254a2` `tools/check-pmr171-layout.sh`; `tools/build-uhsdr.sh firmware-pmr171` adds `-DPMR171_BOARD`, runs the guard's host test, builds, runs the check.
- This report, in its own commit.

## Final memory map (flag on; 128 KB sectors, bank 1 = 0-7, bank 2 = 8-15)

| Sectors | Address | Use | Firmware may write |
|---|---|---|---|
| 0 | `0x08000000` | stock bootloader | no |
| 1-9 | `0x08020000`-`0x0813FFFF` | app: vectors at `0x08020000`, 562,252 B text | no |
| 10-11 | `0x08140000`-`0x0817FFFF` | UHSDR config store, page 0 and page 1 | yes |
| 12-13 | `0x08180000`-`0x081BFFFF` | spare (stays erased) | yes (guard window) |
| 14-15 | `0x081C0000` on | the unit's config and calibration | no |

RAM unchanged from upstream: `0x24000000` 512 KB, `0x30000000` 128 KB; sp `0x2407fff8`, reset `0x080202e9`.
VTOR: upstream H7 `SystemInit` already sets `SCB->VTOR = &_linker_isr_loc`, which the new script puts at `0x08020000`; no code change needed. The check reads the symbol.

## Config store and guard

- `uhsdr_flash.h`, `STM32H7 && PMR171_BOARD` block: `EEPROM_START_ADDRESS 0x08140000`, `PAGE0_ID 10`, `PAGE1_ID 11` (sector ids counted across both banks).
- Guard: `pmr171_flash_writable(addr, len)` is true only if the whole range lies in `0x08140000`-`0x081BFFFF`; `pmr171_flash_sector_writable(s)` only for s = 10-13 (bounds-checked before the multiply). Plain C, no HAL.
- It sits in the firmware's only two flash writers, `Flash_Erase` and `Flash_Program` (`misc/v_eprom/uhsdr_flash.c`; a grep finds no other `HAL_FLASH_Program`, `HAL_FLASHEx_Erase` or `FLASH->CR`/`KEYR` use outside the bootloader). Refused calls return `HAL_ERROR` before the HAL is touched.
- `Flash_Erase` maps sector ids to bank and sector (10 = bank 2 sector 2), and also refuses every erase while `FLASH->OPTCR` shows the banks swapped (bank 2's sectors would then sit at bank 1's addresses).
- `Flash_Program` checks the whole 32-byte flash word it writes (`toAddress & ~0x1F`, 32 bytes).
- `pmr171_flash_layout[4]` (store start/end, guard start/end) lives in `.pmr171_layout`, kept through `--gc-sections`, so the check reads the compiled values.

## Defaults I chose

- A whitelist (only 10-13), stricter than the brief's "refuse 0, 14, 15": the firmware can't write its own sectors 1-9 either.
- Store in 10-11 with 12-13 spare, as upstream uses two 128 KB pages.
- `BOOTLOADER_SCAN_END` (`0x08020000` with the flag, `EEPROM_START_ADDRESS` without): `Board_BootloaderVersion` and `Main_DetectSpecialBootloader` scan from `0x08000000` up to the store; with the store moved they would have scanned the app and matched its own `"Version: "` literal.

## Checks (fork `327fcd68`, this repo `b0254a2`)

- `tools/build-uhsdr.sh both`: bootloader rc=0, 5 warnings; firmware rc=0, 40 warnings. Firmware text 560,124 in that run; a rerun on the same commit gave 560,132, the same as a build of the base `b5cfb621` here, and every symbol size matched the base. So the 8 bytes are run-to-run noise, not the change.
- `tools/build-uhsdr.sh firmware-pmr171`: guard test 59 checks, 0 failed; rc=0, 40 warnings (none from changed files); 562,252 / 3,224 / 138,656; `layout ok: 3 sections in 0x08020000-0x0813ffff, reset 0x080202e9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff`.
- Negative: the check on upstream `fw-i40h7.elf` exits 1 (lowest load address `0x08060000`, no vector table at `0x08020000`, `_linker_isr_loc` `0x08060000`, no layout table). Upstream's sections alone fit the window (563 KB from `0x08060000`), so the vector-table and table checks are what catch it.
- Guard test against a broken guard (always true): 25 of 59 failed.
- `make -C firmware check test`: cores compile clean, all self-tests passed.

## Known gaps and notes

- Whether the stock bootloader checks the app (CRC, signature, size) before jumping to `0x08020000` is unknown; not solved here.
- LTO inlines the guard into its callers, so I didn't find it in the disassembly by name. It is there by code size (+96 B text over `PMR171_CAT` alone, 16 B of that the table) and through its host test.
- A future flash writer that calls the HAL directly would bypass the guard. A guard inside the HAL (or `-Wl,--wrap` on the HAL calls) would close that; not done.
- Upstream bug, left alone: `Flash_TransferFullPage` compares `toPage` (a sector id) with `PAGE0` (0), so it always picks page 1's base. It stays inside the store, so the guard isn't affected.
- With the flag on, the option-byte write in `Flash_InitA` is F7-only (`FLASH_OPTCR_nDBANK`) and not compiled for H7.
- Dependencies: none added; the guard test needs a host `cc`. No permission changes. Device steps: none.
- Docs now out of date: `docs/reports/cat-glue.md` gives the old reset vector `0x080602d9` for firmware-pmr171 (historical).

## Next

1. Coordinator: merge `bsp-flash` into `master` here and into `pmr171` in the fork.
2. The pin-map job.
3. Before any flash: find out whether the stock bootloader checks the app, and plan the restore from the stock backup.
