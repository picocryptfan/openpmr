# room: report (9 Dec 2026, from 05:10 UTC)

Branch `room`: main 186f81b7 (code), fork 99fb457c. Bank 1 free on `firmware-pmr171`: 60,820 B before (main eceeb693, fork 8f9e7c7d), 79,248 B after. Sectors 8-9 free: 21,554 B before, 4,721 B after. Receive-only image: 150,140 B free in bank 1, 26,281 B in sectors 8-9.
- Moves, by section attribute or by a no-LTO build of the file with its `.rodata*` renamed into `.bank2_ro` (the st-pack way). Step 1 (main 3203c691, fork da9d741f), +6,528 B in bank 1: `t9_words` 1,073; `um_dial_rows` 992; JS8's `js8_nm` 609, `js8_mn` 522, `js8_cmds` 456, `js8_basecalls` 432, `js8_nm_n` 87, `js8_costas` 42 (the generator's `JS8_BANK2`); ft8_lib's `constants.c`: `kFTX_LDPC_generator` 996, `kFTX_LDPC_Nm` 581, `kFTX_LDPC_Mn` 522 and its small tables (sizes from `nm` on the base build).
- Step 2 (fork 28bd62bd), +7,108 B: the text and tables of `uiapps`, `keyscreen`, `chanui`, `chansets`, `fmapp`, `musicapp`, `aprsapp`. Step 3 (fork 99fb457c), +4,792 B: `uikeys`, `btmod`. Bank-1 gain per file not measured, only per step (the no-LTO build changes code size too).
- Not moved: FreeDV's tables (`gt_alpha5_root`, `hanning`, the codebooks): `PendSV_Handler` calls `UiDriver_TaskHandler_HighPrioTasks`, which runs FreeDV. Filter tables read through `ts.filters_p` from the audio interrupt, which check 5 can't see. TX policy, calibration import (`eepromcal_table`, `stock_plans`) and store left alone.
- gpscompass: the scene was wrong, not the code. "Compass P+3 R-1" in `P171_FONT_14` is wider than the rose (2 * GP_R + 8 = 116 px), so the GPS glue draws the tilt alone, centred; the scene looked for the full caption's left edge (box at x 199, 0 pixels). Its box now comes from "P+3 R-1" (main 186f81b7); gpscompass and gps pass.

## Checks
- `firmware-pmr171`: rc 0, 36 warnings, layout ok (check 5 passes), pins ok, 79,248 B free. `firmware-pmr171-rx`: rc 0, 36 warnings, layout ok, pins ok. Both ran on fork 28bd62bd plus the one-line `ROOM_B2` change committed as 99fb457c right after (same tree), main 186f81b7.
- ELF: `/home/user/Work/pmr171-open-source/build/flash/room-99fb457c.elf`.
- Panelsim: only gpscompass and gps run (ok), through `tools/panelsim/check.py`'s own functions. Full panelsim, `node --test web/test/` and `make -s -C firmware check test FLASH_SRC=/nonexistent`: not run (call budget).
- Sectors 8-9 have 4,721 B left: the next table to move there needs room made first.

## Next
Run the full checks on main 186f81b7 (after this report's commit) / fork 99fb457c: full panelsim, node tests, `make check test` (it regenerates js8_tables.c and checks t9's table: `T9_BANK2` sits before `t9_words[] =`, which gen_table.py looks for).
