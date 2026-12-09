# apps-fix: MUSIC joined, the panelsim scenes, the checks (report)

Brief `docs/briefs/apps-fix.md`. Base main 0c633a4c, fork 1942d228. Branch `apps-fix` in both. Code: main 27d1c67c, fork 354fc286.

## Joins (`origin/music`: main d29c3f81, fork c3a74a79)
- Main, 5 files: `uiapps.c:106-108` both open cases kept, MUSIC's tile line added (its doubled comment cut to one); `check.py:37` and `sim_main.c:221` scene lists: "music" after "acallrun"; `sim_main.c:943` music's case after RADIO's; `stubs.c:554`, `:568` both stub blocks; `mainbuild.py:27` "musicapp" added to acall-2's list.
- Fork, 1 file: `pmr171_uiapps_glue.c:2573` acall-2's A-CALL case (closing the entry) and music's MUSIC case both kept.

## Scenes (panelsim on the merge: 108 of 116; `music` passed there)
- `acallrun`, `radiopre`: the body redraw, `banded(16, 212, ...)`, ran to row 227 and covered the key line (rows 224-239). Fix (fork 354fc286): `acall_body` and `fm_body` fill 16-223 (`pmr171_uiapps_glue.c:1580`, `:1628`), their redraws `banded(16, 208, ...)` (`:2573`, `:2603`, `:2691`, `:2702`).
- `setfm`: fmapp (08b52522) moved Broadcast FM from Sound to its own group, as its report says; the scene still turned 13 rows in Sound. Scene out of date: it now opens the Broadcast FM group (`sim_main.c:979`).
- `fuapps`, `fuappsref`, `fuappsout`: the scene took System to be the last group (`ST_GROUPS - 1`); acall (7ee8511b) and fmapp added A-CALL and Broadcast FM after it, so the scene opened Broadcast FM. Scene out of date: `sim_group("System")` finds the group by name (`sim_main.c:726`, `:743`).

## Checks
On main 27d1c67c, fork 354fc286 (logs `$CLAUDE_JOB_DIR/tmp/af-2`):
- `firmware-pmr171`: rc 0, 36 warnings, layout ok, pins ok (57), eeprom, nor and flash guard ok; bank 1 73,684 B free (floor 65,536 met). ELF `/home/user/Work/pmr171-open-source/build/flash/apps-fix-354fc286.elf`, 9,497,612 B, checked to exist.
- `firmware-pmr171-rx`: rc 0, 36 warnings, layout ok, pins ok (53); bank 1 139,448 B free.
- panelsim: rc 0, 116 of 116 scenes pass, 0 new warnings (`music` included).
- `node --test web/test/`: 266 of 266.
- `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0, 00:18 UTC; every test 0 failed (`test_uiapps` 59,013 checks, `test_acall_glue` 83, `test_musicapp` ok, `test_txswitch` all passed). But `tools/settings-rows-check.py` fails (rc 1, 2 failing): store fields `EEPROM_PMR171_FM_PRESET_9` (814) and `_10` (815) have no row and are not on the internal list. `firmware/Makefile:577` pipes it through `| tail -1`, so make does not see its exit. Not fixed here; which commit added 814-815 is not checked.

## Next
- Rows check: give FM presets 9-10 (814, 815) a row or put them on the internal list; let `firmware/Makefile:577` fail when the check fails (keep its exit, not `tail`'s).
- MUSIC, GPS, APRS and HFSS redraws have the same `banded(16, 212, ...)` over the key line (`pmr171_uiapps_glue.c:2589`, `:2609`, `:2681`, `:2688`, `:2697`, `:2707`); no scene catches them yet. Not changed here (the brief named A-CALL and RADIO).
