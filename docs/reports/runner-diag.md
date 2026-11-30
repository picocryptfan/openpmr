# runner-diag: writes that prove they landed, restore-all, the diag read

Brief `docs/briefs/runner-diag.md`. Branch `runner-diag` from master `cd37f32`. No device calls.

## Items
1. Writes prove they landed (`5dbe9c3`): after a write session, each part needs openocd's `wrote N bytes from file F` with N its size; a missing line, 0 or a short count exits 3 with "write did not land", the sectors and the restore to run, before the readback check. Tests: `test_write_must_land` (0 bytes, short, no line, each with the flash already matching so verify and readback pass), `test_write_lands_when_flash_already_matches` (good case), `test_landed_matches_each_chunk_by_file`. Stand-in: `STANDIN_WROTE` zero, short or none.
2. `restore-all --write` (`5dbe9c3`): one session, `reset halt`, sectors 10-13, then 1-9 (two bank parts), readbacks, `reset run`; same guards as the other write rows (sectors 1-13 only, backup hash, `--write`, the read session, IWDG1RSTF). A failure names `restore-all --write` again. Tests: `test_restore_all_one_session_stores_first`, `test_restore_all_needs_write_and_names_itself`. Docs: rx-boot plan steps 6 and 8 use it (`ed78152`).
3. `diag ELF` (`5dbe9c3`): `arm-none-eabi-nm -S` finds `pmr171_diag` (refused without it, if under 32 bytes, or outside word-aligned RAM; no openocd call then); `init`, `mdw A 8`, `sleep 1000`, `mdw A 8`, `shutdown`, no halt. Lines: magic, RSR bits named, `dim_ticks` moving and its count in 1 s, backlight, display (0x7789 ST7789V), power key (pressed, seen released, held ms, polls), LEDs. RSR names: bit positions from the fork's CMSIS header `stm32h743xx.h` (`RCC_RSR_*_Pos`), so none is a guess; this settles the rx-power report's "guess from RM0433". Tests: `test_diag_decodes_two_reads`, `test_diag_stopped_and_no_magic`, `test_diag_refused_without_the_symbol` (3 cases), `test_diag_needs_an_elf`, `test_diag_symbol_in_the_rx_power_elf` (real nm on the rx-power ELF: `0x2400219c`; skipped where that ELF or nm is missing).
4. Plan (`ed78152`): `docs/device-runs.md` § Plan: the next receive-only run (rx-power), 10 steps, Power held only in step 8, last before the restore.

## Defaults chosen
- `diag` exits 3 only when the magic is missing; `dim_ticks` not moving is a line, exit 0 (it is a finding about the image, not a failed read).
- A landing failure says to check the bank setup (`DUAL_BANK`), then names the restores as a readback failure does.
- Stand-in nm in the tests: a script on the rig's PATH, so the tests need no toolchain.

## Test changes to note
- `test_readback_differs_names_the_restore_by_sectors`: its openocd stub printed nothing; it now prints a "wrote" line per part, so the run reaches the readback check it tests. Assertion unchanged.
- Two tests expected "only flash-boot-test and core-state take a file"; the message now names diag too.

## Checks
`python3 -I -m pytest -q tools/swd` on `7d9c27b` (code at `5dbe9c3`): 156 passed (142 before, 14 new), none skipped.

## Plan gaps
- The rx-power report's "Power held at start for 10 s" needs Power held through a start, a second Power step; the plan leaves it for a later run (step 8 says so).
- The plan assumes the rx-power image's review passes first.

## Next
Coordinator: read this diff (`5dbe9c3`) before the rx-power device run, as the plan asks.
