# store-15: the store's read-back hits a stale D-cache line

Agent: pmr171-dev, Opus high (flash code; the store holds every setting). Call budget 30, hard: about 4 for reading, 14 for the code and tests, 6 for the checks, the last 6 for the report. Written 2 Dec 2026 17:33 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/store-15`, branch `store-15` in main and in the fork (`uhsdr/`). Read `docs/reports/store-14.md` (40 lines) and, in the fork's `mchf-eclipse/misc/v_eprom/uhsdr_flash.c`, `pmr171_fw_read_n` (about line 368), `pmr171_readback` (about 486) and `Flash_Program`'s read-back and re-issue (about 560-615). Search, don't read the file whole.

## The finding (image Y, start A, 2 Dec 2026 17:30 UTC, no SWD read in the first 35 s)

- `diag`: Flash_Init 0x0001, store failure step 10, "read back blank after 16384 or more reads though the HAL saw the program end (EOP)", sector 10 word 0.
- `flash-state` twice, 1 s apart: sector 10 word 0 holds the whole mark over SWD both times; SR2 0 (idle), CR2 0x31 (locked), ECC_FA2 0. So the program landed and only the core's reads were wrong.
- Read over SWD on the running core at 17:31: SCB_CCR 0x00070200 (D-cache and I-cache on; `main.c` line 127 `SCB_EnableDCache`), MPU_CTRL 0x5 (ENABLE, PRIVDEFENA, **HFNMIENA 0**), region 2 0x08100000 1 MB, TEX 001 C 0 B 0 (normal, not cacheable).
- The cause, as the coordinator reads it (confirm or refute from the code and the ARMv7-M rules): every guarded load in `pmr171_fw_read_n` runs with FAULTMASK set. At execution priority -1 with HFNMIENA 0 the MPU is off for those loads, so the default memory map applies, where 0x08000000-0x1FFFFFFF is normal, write-through cacheable. The blank check before the program allocates the word's 32-byte line as all 0xFF; the program's writes (MPU on, not cacheable) don't touch the line; every read-back load then hits the stale line, 0x40000 times. The only invalidate (`Pmr171Flash_ChanProgram`) comes after the read-back, and the config store has none. R3's caches-off at the reset vector changed nothing because `main` turns the D-cache back on.

## What to do

1. **Fix:** make a guarded load always reach the flash. Prefer the local fix: invalidate the D-cache lines the load covers (`SCB_InvalidateDCache_by_Addr`, 32-byte aligned) right before the loads and again after them, inside the FAULTMASK section, with `__DSB`/`__ISB` as needed. Say in the report whether HFNMIENA 1 (`MPU_HFNMI_PRIVDEF`) should also be set, and what it would change for the HardFault and NMI handlers; don't set it unless you show it's needed.
2. Check every other FAULTMASK load of sectors 10-14 (scan, blank checks, erase checks, the channel store) goes through the same path, so no stale line can survive an erase or program.
3. **Record:** keep the read-back's first and last read in the store state as now; add nothing to the store's format.
4. Update the comments that say bank 2's loads can't be cached (they can, at FAULTMASK).

## Leave alone

Sectors 0, 14, 15 and the serial EEPROM (never written), the store's format and guard bounds, the screens, keys, TX path and PTT, `tools/swd/`. No device, no USB serial port. Scratch files under `$CLAUDE_JOB_DIR/tmp/s15-*`.

## Checks

Host tests by name for anything you touch, any time. One ARM build through `tools/build-uhsdr.sh` (it waits for the build lock: run it in the foreground with a `timeout` above its length; if the lock wait times out, don't wait again: commit, push and hand back with it listed as not run), then `tools/check-pmr171-layout.sh` on its ELF. `make -s -C firmware check test` once at the end, after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command; same rule if it times out. Commit and push after each item, the fork first.

## Report

`docs/reports/store-15.md`, at most 25 lines: the cause confirmed or not, with the rule and the code lines; the fix with commits (main and fork); tests by name with counts; the ARM build and layout; the device run that proves it (start A and start B: `diag` at 30 s or later shows Flash_Init 0 and no store failure; a band change survives a power-off). Branches pushed. Hand back at most 5 lines.
