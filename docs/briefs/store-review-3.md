# store-review-3: is store-12's re-issue safe, and the MPU regions the bootloader may leave

Agent: pmr171-dev, Opus xhigh (a review of code that writes flash, and one small fix). Call budget 24, hard: about 8 for reading, 8 for the review, 4 for the MPU change and its check, the last 4 for the report. Written 1 Dec 2026 22:32 UTC by the coordinator. Both repositories, no ARM builds, no device calls.

## Why

`store-12` (report `docs/reports/store-12.md`, fork branch `store-12` 0fad7371, `misc/v_eprom/uhsdr_flash.c`): on image N every second flash program was dropped with no error bit, and the cause is still open. Its fix programs a word once more when it still reads erased after the read-back's reads. This goes on the radio tonight (image O) while the owner is away, so it needs a second look first.

Also, fork `basesw/ovi40-h7/Src/main.c` `MPU_Config` (about line 357) sets regions 0, 1 and 2 only. The stock bootloader in sector 0 runs first. Any region 3 to 15 it left enabled stays enabled and outranks region 2 (bank 2: not cacheable, not bufferable). Nobody has checked this.

## What to do

1. **Review the re-issue:**
   - Can it program a 256-bit flash word that had in fact landed? (On the H7 a second program of a word that isn't erased breaks its ECC.) Check the reads before it and the probe around them.
   - Is it ever outside sectors 10-13, or past the guard? Can it loop?
   - Does a failure stay visible to `diag`?
   - Give each finding a file and line. Fix a real fault only if the fix is small and clear; otherwise say what's needed.
2. **The MPU:** under `PMR171_BOARD`, in `MPU_Config` before our regions are set:
   - record each enabled region from 3 to the count in `MPU->TYPE` (its RBAR and RASR) into a RAM word `diag` can read (with `run.py`'s decode and its host test);
   - then disable those regions.
   Other boards are unchanged.
3. **Plan** in `docs/device-runs.md` under "Plan: store-12": the read of the new MPU record after the next flash.

## Leave alone

The UI files. Never the serial EEPROM or flash sectors 0, 14 or 15; the guard stays. Commit nothing from `vendor/` or `swd/`. No stock disassembly in any committed file.

## Checks

Use the same tools as store-12:
- the changed fork files with `arm-none-eabi-gcc -fsyntax-only -Wall -Wextra`;
- the `tools/swd` tests if `run.py` changed;
- `make check test` detached, if `firmware/` changed.

## Report

`docs/reports/store-review-3.md`, at most 25 lines: a verdict on the re-issue (safe to flash tonight, or not and why), each finding, the MPU change's commits and tests. Branch `store-review-3` pushed in both repositories. Hand back at most 5 lines, starting with the verdict.
