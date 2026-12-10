# merge2-fix report

1. Generic UHSDR image, `spkvol.h` not found: `ui_configuration.c` included `spkvol.h` outside `#ifdef PMR171_BOARD` (line 16, from the merge); the same include already sits inside `PMR171_BOARD` (line 41), and every use (the HVOL mark row, `spkvol_hvol_load`) is inside `PMR171_BOARD`. The stray include is gone. Fork 26eb1513. Check: `tools/build-uhsdr.sh both` rc 0, 38 warnings (baseline 38); before, the merge check failed on the include.
2. Panelsim `set` row 25 (`ST_R_HVOL`): dead-settings made the HVOL setter call `Codec_VolumeLineOut` (codec register 3, the handset, applied at once, as the dead-settings report says). The new behaviour is right, so the scene now expects one `Codec_VolumeLineOut` a write for HVOL as for LINEOUT. Main 441db9a6.
3. `make -k check test`: the one failure was `build/test_txchain`, a build error: dead-settings added `pmr171_cw_practice` (TRAINING refuses TX, `TXR_PRACTICE`) to the key-up chain in `radio_management.c`, and `test_txchain.c`, which compiles that chain cut out of the file, had no such name. The chain is right, so the test's model gains a CW practice stage after the policy (refuses, PTT kept, protection asked): 15 checks alone, 102 pairs, 0 failed. Main 6386d5be.

Checks (no device):
- Builds at main f8da031a, fork 26eb1513: `both` rc 0, 38 warnings (baseline 38); `firmware-pmr171` rc 0, 36 (baseline 37); `firmware-pmr171-rx` rc 0, 36 (baseline 37); flash guard 59 of 59, layout, legacy, EEPROM ok.
- Panelsim, same commits: rc 0, 127/127 scenes pass, 0 new warnings. The only main change after it is `test_txchain.c`, which panelsim and the builds don't compile.
- `make -k -s -C firmware check test FLASH_SRC=/nonexistent` at main 6386d5be, fork 26eb1513: rc 0, 162 summary lines, none failing (the rows check's negative cases fail as meant; flash store skipped, no `/nonexistent`).
- A first host run on f8da031a was stopped once it had shown the txchain build error (its log `host-1.log`).

Next: the coordinator merges `merge2-fix` (both repositories) and runs `tools/merge-check.sh`.
