# store-12: image N's store fails at its first start (a word in sector 12 never lands)

Agent: pmr171-dev, Opus high (the flash store: code that writes flash). Call budget 32, hard: about 8 for reading, 4 for device reads, 12 for the fix and host tests, 3 for the checks, the last 5 for the report. Written 1 Dec 2026 21:58 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image). `ui-fix-modes` and `ui-fix-apps` run beside you on the UI: leave the UI files alone.

## Why

Image N (master `58d241a`, fork `9b6675ef`) was flashed at 21:52 UTC after `restore-all --write` (sectors 10-13 from the backup, `verify-store` all match). `diag` about 35 s after the start:

- `store state 0x00030001 0x0000ffff: flash start failed, code 0x0001; before the unlock bank 1 locked, bank 2 locked; bank 2 unlocked after; last save none yet`
- `store failure 0x10200208 0xffffffff: read back differs after 4 reads, flash word 8194 from sector 10 (0x08180040); first read word 0 read 0xffffffff`
- `rx store 0x05020c80: store error, no store, no record of ours: every setting at its default`

`verify-store` right after: sector 10 differs (page 0 written), sectors 11, 12 and 13 match the backup. So the word at 0x08180040 (sector 12, the channel store) never landed, unlike image K, where the word landed and only the first read was bad (`docs/reports/rx-readback.md`). The plan (`docs/device-runs.md`, rx-readback step 2) says stop there. The radio runs otherwise (panel DMA, no SPI failures).

Records (read the summary part, from `== summary`): `~/Work/pmr171-re/swd/runs/20261201T215256Z-diag-image-n.txt` (2 s after reset), `20261201T215331Z-diag-image-n-2.txt` (35 s).

## Read only

`docs/reports/rx-readback.md`, `chanstore-reread.md` (its "Chip facts" and "Device checks"), `store-h7.md`. In the fork, by function: `uhsdr_flash.c` (`Flash_Init`, `pmr171_readback`, `Pmr171Flash_ChanProgram`, `pmr171_flash_fail`), `pmr171_chan_glue.c` (`Pmr171Chan_Init`), `firmware/chanstore/`. In `tools/swd/run.py`: how `diag` decodes the store words, and `watch`.

## What to do

1. **From the code:** which path programs flash word 8194 at the first start, and every way it can read 0xffffffff four times: the program never issued, refused by the chip (WRPERR, PGSERR, STRBERR, INCERR, OPERR, bank 2 locked), a wrong address or sector, an erase after it, or a read of another address. Why `Flash_Init` reports the failure when the word is in the channel store's sector. Whether the diag's "from sector 10" label is wrong (word 8194 from sector 10's start lies in sector 12); fix the label if so.
2. **Device reads to settle it**, read rows only: `diag`, `watch` (add words if needed), `verify-store`, or a new read row in `run.py` with a host test, for FLASH_SR2, CR2, WPSN_CUR2, PRAR_CUR2, SCAR_CUR2, OPTSR_CUR, ECC_FA2, sector 12's first 0x80 bytes and `pmr171_store_state` in full. Name the cause, or the two left and the read that splits them.
3. **The fix**, with host cases for this start's state (sector 10 page 0 fresh, sectors 11-13 as the backup). A failure stays visible to `diag`.
4. **Plan** in `docs/device-runs.md`: the reads after the next flash that show the fix worked.

## Leave alone

No write, reset or restore rows: no `--write`, no `--reset`, nothing from `WRITE_ROWS` or `RESET_ROWS`. The owner is away: no key presses, no TX. Never the serial EEPROM or flash sectors 0, 14 or 15; the guard stays. The UI files. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits: the changed fork files with `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra` as earlier store jobs did; `tools/swd` tests if you changed `run.py`; and detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/store12-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/store12-checks.log` (the store test alone takes about 6 minutes).

## Report

`docs/reports/store-12.md`, at most 30 lines: the cause with file and line, the device reads, each item's commits and tests, Next. Branch `store-12` pushed in both repositories. Hand back at most 5 lines.
