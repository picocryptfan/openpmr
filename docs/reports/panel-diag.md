# panel-diag report

Brief: `docs/briefs/panel-diag.md` (budget 38, used up). Fork branch `panel-diag` from pmr171 924b1ba2; main branch `panel-diag` from master 164fa2b. Coordinator change applied to item 6: `eeprom-cache` before the first flash and after the restore, SHA-256s compared, no settings check by hand.

## Items

1. Boot test: built on the fork's base 924b1ba2 before any change (warnings 4, layout and pin checks ok), copied to `build/flash/boot-924b1ba2.elf`; `run.py flash-boot-test ... --dry-run` takes it (guards, reads, write, verify, readback). It has no `pmr171_diag`, so the plan reads it with `heartbeat`.
2. Command log and counts: fork b9bfe69c. New struct `pmr171_lcdlog` (232 words, `pmr171_power_glue.h`): magic 0x4C434C47, commands, of those through WriteIndexSpi, RDDID raw, RDDST raw, RDDST byte 4 / RDDPM / read done / failures, re-start tick, commands at the re-start, 48 entries (byte | path << 8 | data bytes << 10; tick), 256 saturating 16-bit counts. Paths: 0 BusWrite, 1 WriteIndexSpi, 2 read-back. Data bytes are counted in `UiLcdHy28_SpiSendByte` while D/C (PI8) is high. Runner: main bf04a48, `diag` reads the struct when the ELF has the symbol (older images unchanged), prints counts by ST7789 name, the read-back, the re-start, then the log. Host tests: 3 new (decode with a made-up read, idle-level and not-run lines, short symbol refused).
3. Panel read-back: fork b9bfe69c. After `St7789_Init`: RDDID (4 bytes clocked), RDDST (5), RDDPM (2), select low across command and reply, D/C low for 0x00 + command, high for the 0x00 clocks, reply from MISO PI2. Raw bytes kept; the decoder applies the datasheet's one-clock dummy to the 24- and 32-bit replies. All bytes alike are reported as the line's idle level (MISO may not reach the panel).
4. Re-start at 5 s: fork 51fe841f, fix attempt a9c8d0ff; last on the branch, not for merging. From `STATE_HANDLE_POWERSUPPLY` in the main loop, once, with the select high; `Pmr171_BootScreen_Draw` already runs `St7789_Init` first, so it is called alone (brief said both). `pmr171_boot_put_u32` made `static inline` (unused in ui_lcd_hy28.c).
5. Not done: `firmware-pmr171` and `-rx` fail to build on a9c8d0ff (see Next). Builds on b9bfe69c (items 2-3) passed: warnings 37 and 37, layout, EEPROM, pin and bool-order checks ok.
6. Plan: `docs/device-runs.md`, "Plan: the boot test's pins, and what the full image sends the panel (panel-diag)". The rx image name is left as `rx-<fork sha>-diag.elf` until it builds.

Also changed: the runner wrote only the capped summary to the record, so lines past "... (more in the record)" were lost; it now writes every line (bf04a48). Tests that read stdout are unchanged.

## Checks

- `pytest -q tools/swd`: 168 passed on bf04a48 (before the report commits; no code change since).
- `make -C firmware check test`: not run to the end (stopped by its 250 s timeout); run it again.
- Builds on a9c8d0ff: boot ok (4 warnings); full and rx: `pmr171_boot_screen.h:38: 'GL_Font16x24' undeclared`.

## Next

1. In `uhsdr/mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28.c`, move the two lines `#define PMR171_BOOT_SCREEN_FONTS_DECLARED` / `#include "pmr171_boot_screen.h"` from the PMR171 include block (about line 51) to just after the `extern sFONT GL_Font16x24;` line (about 121), so the fonts are declared before the header's inline functions use them. Commit on the fork's `panel-diag`.
2. Build `firmware-pmr171-boot`, `firmware-pmr171`, `firmware-pmr171-rx` (warnings 4, 37, 37), copy `build/uhsdr/fw-i40h7-pmr171-rx.elf` to `build/flash/rx-<fork short sha>-diag.elf`, fill that name in the plan, run `make -C firmware check test`.
