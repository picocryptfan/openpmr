# merge2-fix report

1. Generic UHSDR image, `spkvol.h` not found: `ui_configuration.c` included `spkvol.h` outside `#ifdef PMR171_BOARD` (line 16, from the merge); the same include already sits inside `PMR171_BOARD` (line 41), and every use (the HVOL mark row, `spkvol_hvol_load`) is inside `PMR171_BOARD`. The stray include is gone. Fork commit: see below.
2. Panelsim `set` row 25 (`ST_R_HVOL`): dead-settings made the HVOL setter call `Codec_VolumeLineOut` (codec register 3, the handset, applied at once, as the dead-settings report says). The new behaviour is right, so the scene now expects one `Codec_VolumeLineOut` a write for HVOL as for LINEOUT.
3. `make check test`: being found with `-k`.

Next: run `make -k -s -C firmware check test FLASH_SRC=/nonexistent`, find the failing suite.
