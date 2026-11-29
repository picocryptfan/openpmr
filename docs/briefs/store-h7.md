# store-h7: the settings store in flash sectors 10-11, made safe on the H7

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 12 to check the claims, 12 for the fix, 15 for the host harness and its tests, 4 for the docs, the last 8 for the checks and the report. Written 29 Nov 2026 17:09 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Release 0.2 (receive): settings that save.

## Why

Our only settings store is UHSDR's flash emulation in sectors 10-11 (the serial EEPROM holds the unit's calibration and is never written). Upstream boards keep settings in an I2C EEPROM, so the H7 flash path in `misc/v_eprom/uhsdr_flash.c` has likely seen little use. Reading it in passing, the coordinator found the following. These are the coordinator's claims until you check them:

- `Flash_Program` on the H7: `startaddr = toAddress & ~0xFFFFFFE0` keeps the low 5 bits instead of clearing them, so the other 7 words of the flash word are read from addresses 0x00-0x1F. It then passes the unaligned `toAddress` to `HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD, ...)`, which writes 32 bytes starting there, so a variable can land in the wrong place or span two flash words.
- It programs the same 32-byte flash word again each time a variable in it is added. On the H7 a flash word carries ECC, and programming a word that is not erased may be refused or leave an ECC error. A double ECC error on a read may fault. A stick reinstall of our image erases only sectors 1-5, so a fault on reading sectors 10-11 at boot would survive it.
- `Flash_InitA` judges a page by its first halfword alone. Going from stock to ours by stick leaves stock code in sectors 10-11 if the stock file reached them. Stock V3.7.7 is about 1.37 MB and reaches sector 11 (`docs/reports/stock-features.md`); the local V3.7.6 files are 1,134,380 bytes and end in sector 9. Stock code whose halfword at a page base happens to be `0x0000` or `0xEEEE` would be taken as a valid or receiving page. Garbage or blank headers are formatted (`retval` stays `0x80`, so `Flash_Format` runs).

## Read only

- Fork, branch `pmr171`: `misc/v_eprom/uhsdr_flash.[ch]` (all of it), `misc/config_storage.c` (open by function: the flash path, `ts.ee_init_stat`), the H7 HAL's `stm32h7xx_hal_flash.c` and `_ex.c` (`HAL_FLASH_Program`, the erase, the error flags).
- `docs/reports/bsp-flash.md` (the guard), `docs/reports/eeprom-guard.md`, `docs/install.md` § What each way keeps.

## What to change

Worktree `~/Work/pmr171-wt/store-h7`, branch `store-h7` here, the fork at its `uhsdr/` on branch `store-h7` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. Check each claim above against the code and the HAL, with evidence and confidence. Say what the H7 does when a programmed flash word is programmed again (the HAL's comments and error flags; if nothing local settles it, say so), and what our store does on first boot over blank sectors and over stock leftovers.
2. Fork, under `PMR171_BOARD`: each 32-byte flash word is programmed once between erases, aligned. One variable per flash word is enough: 4,095 slots a page against `NB_OF_VAR` (511). The read path, the page search and the transfer step to match. A page counts as valid or receiving only if its whole header word is exactly what the store writes, and anything else is formatted. The write guard (`pmr171_flash_writable`, sectors 10-13) stays as it is, never loosened. The plain `firmware` build stays as upstream.
3. Host harness: build the fork's `uhsdr_flash.c` on the host against a stub HAL that models the H7's rules. An erase sets 0xFF; a program must be one aligned 32-byte word that is still erased, or it fails; every write outside sectors 10-13 is refused. Put it beside the other host tests (`firmware/test/` or `tools/`) and run it under `make -C firmware test`. Cases: first boot on blank sectors; stock leftovers with each header (`0x0000`, `0xEEEE`, other, `0xFFFF` over data); writing and reading back every variable; a page transfer; a power loss at each step of a transfer (the receive-data states); the old code failing at least one case.
4. `docs/hardware-reference.md` (the config store) and `docs/install.md` § What each way keeps (both stock sizes), in our own words.

## Leave alone

No device, no `openocd`, no flashing. Sectors 0, 14 and 15 and the serial EEPROM are never erased or written, and the guard must still refuse them. The config's value ids and defaults; TX keying and every TX-side bit. `pmr171/`; `tools/panelsim/` must still pass. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new harness included; `tools/pinmap/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings). `firmware-pmr171` passes the layout (the flash guard), EEPROM and full pin checks with no more than 37 warnings, every exception seen. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4 and still links no flash writer. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin store-h7` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/store-h7.md` at your first commit and keep it current (findings with evidence and confidence, items done with their commits, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/store-h7.md` (at most 50 lines): commits in both repositories, each claim with its verdict and confidence, the fix, the harness cases and which ones the old code fails, what a device run would confirm (read-only first), Next.

## After

The coordinator merges `store-h7`, then the next item in `STATUS.md` § Pick up here.
