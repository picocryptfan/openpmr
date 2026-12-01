# store-review-3: store-12's re-issue and the MPU regions the bootloader may leave

**Verdict: safe to flash tonight (image O).** No path writes outside sectors 10-13 or loops; a re-issue happens only on a word that reads erased and readable. Two diagnostic gaps, not fixed (keep tonight's image as reviewed).

Re-issue findings, fork 0fad7371 `mchf-eclipse/misc/v_eprom/uhsdr_flash.c`:
1. Programming a landed word: needs all 4 read-back reads to fail (`pmr171_readback`, l. 456) and the next probe read to see readable all-0xFF (`pmr171_fw_blank`, l. 424, called at l. 553). Reads go through the probe on non-cacheable bank 2, each after a wait on BSY, WBNE and QW (l. 168, 174), so a landed word reads erased only if a read can lag the flash. rx-readback's image K case (landed, read-back failed, evidence didn't say how) is the one sign that may happen. Then the second program drives the same 256 bits: cells only go 1 to 0 and only the target's 0 bits (data and ECC) are driven, so the word ends at the target with its own ECC. This is reasoning (medium confidence), not tested; RM0433 forbids a second program of a non-virgin word in general. Worst case: one store word unreadable, which the probe reads without a fault.
2. Window and loop: the same address as the first issue, after the guard, swap and alignment checks (l. 510-515), with `pmr171_flash_ready` again before it (l. 554). `PMR171_ISSUES` 2 caps the loop (l. 553). Never outside sectors 10-13 or past the guard.
3. Gap: if the second issue's program step fails, `return retval` (l. 540) leaves [2] with `pmr171_flash_fail`'s plain program failure: no bit 31, and the first read-back's evidence is lost. The failure stays visible; the re-issue doesn't. Fix later: keep f1 with bit 31 on that path.
4. Gap: a passed re-issue (bits 30 and 31) counts as a note, so `pmr171_keep` (l. 191-198) lets a later note or failure replace it, and the plan's "passed after one re-issue" line can be lost to a later re-read note. Fix later: a note without bit 31 doesn't cover one with it.
5. Failures stay visible: a re-issue that still fails is kept without bit 30, and nothing covers a failure (l. 194).
6. Guess, not checked: a cacheable region over bank 2 would make a dropped program pass the read-back (the store updates the cached line), not read erased, so a left-over region is unlikely to explain N's drops.

MPU change:
- Fork 69ff47d8, `basesw/ovi40-h7/Src/main.c` `MPU_Config`, `PMR171_BOARD` only, with the MPU off: each region from 3 to MPU_TYPE's count (at most 15) that is on gets its RBAR and RASR stored in `pmr171_mpu_left[27]`, then RASR 0. Layout I chose: [0] 0x4D << 24 | count << 16 | bit r per region found on (0x4D tells "not run" apart); [1 + 2(r-3)] RBAR, [2 + 2(r-3)] RASR.
- Main 63ae369 and 82543b2, `tools/swd/run.py`: diag reads the symbol when the ELF has it and prints an `mpu left` line, plus one line per region (base, size, TEX/C/B/S, cached, AP, XN, subregions, `covers bank 2`). Test `test_mpu_left_names_each_region`. 63ae369 broke 36 tests (my `BANK2` name shadowed run.py's own); 82543b2 renames it.
- Plan: `docs/device-runs.md`, "Plan: store-12" item 5.

Checks: `test_run.py` on 82543b2: 189 passed in 232.82s (0:03:52). `main.c` with `-fsyntax-only -Wall -Wextra`, the build's include dirs and the H7/CM7 defines, on 69ff47d8: the same 4 diagnostics as its base 0fad7371 (gcc's default C23 rejects `uhsdr_types.h`'s `bool` typedef; `file` unused at l. 450), none in the changed lines. No `-std` flag was passed. No ARM build, no `firmware/` change.
