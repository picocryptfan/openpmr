# channels-store: channels that survive power-off, in sectors 12-13

Job of 29 Nov 2026, brief `docs/briefs/channels-store.md`. Master taken up to `43c3ece` first (chan-trace merged): a fast-forward before any commit of mine, no conflicts.

## Commits
- Here (`channels-store`): `2eff51a` store, import, `test_chanstore`; `c354822` docs (item 5); this report.
- Fork (`channels-store`): `40e56d3c` glue, flash writers, MEM, menu; `85e57215` the glue's header without `<stdbool.h>` (it broke `ui_menu.c`'s `bool`, 7 errors); `39f88244` UHSDR's headers first in the glue (fixed a new `-Wlto-type-mismatch` on `ts`).

## 1. Store (`firmware/chanstore/chanstore.[ch]`)
- Each sector is a log of 32-byte flash words, each programmed once between erases. Word 0 is the header (magic `CHS1`, generation, channel count, record size, model, ext size, record layout 1, CRC32). Entries: channel, 4 words (A5 01, channel u16, the 116 stock bytes kept opaque, CRC32); ext, 1 word (A5 02, channel u16, 16 bytes, CRC32). The last good entry wins. A torn or bad entry is skipped, and new entries go after the last word that isn't blank.
- Model table keyed by model id: `CHANSTORE_MODEL_PMR171`, 1000 channels of 116 bytes. Records are read straight from flash. RAM: a 4 KB index (2 x 1000 u16).
- Copy: a full sector's live entries go to the other sector, header last. That sector is erased first only if it still waits for an erase and the caller allows one, else `CHS_BUSY`. The full sector is then only marked; `chanstore_service` erases it. Sectors other than 12 and 13 (10 and 11 included) give `CHS_ERR_SECTOR` before any flash call.
- Ext, as the coordinator asked: 16 bytes per channel, byte 0 the version (planned: flags with skip, TX off and busy lock; power; step; offset). The store keeps it opaque. A new ext entry is refused if under 32 words would stay free, so channel edits always fit. With all 1000 channels in use (4000 of 4095 words), only 63 can have an ext; with 819 or fewer, all can.
- Tests (`test_chanstore`, 0 failed): blank store; save and read back across a boot; ext; sectors 0-11 and 14-15 refused with no flash call; a cut at each of a save's 4 steps, with half a word programmed and with garbage bits, then boot, all checked, save again; a cut at each of the 406 steps of copying 100 channels (erase, 400 programs, header, new entry; half a sector erased for the erase), then boot, check, erase, save; both headers good (newer wins, older waits); a bad CRC skipped (older copy read); busy; full. Mutants: CRC check removed 5 failures, header first 11.

## Wear (measured by the test: one channel edited 20,000 times)
| Channels in use | Edits per erase | Erases per sector after 10 years at 50 edits a day |
|---|---|---|
| 100 | 1000 | 91 |
| 500 | 541 | 169 |
| 1000 | 23 | 3962 |
| 1000 and 55 exts (the most `CHANSTORE_EXT_RESERVE` 40 allows) | 10 | 9121 |
All are under the H7's 10,000 cycles (unchecked); the worst case uses 91 % (`docs/reports/chanstore-fix.md`).

## 2. First-boot import (`firmware/chanstore/chanimport.[ch]`, the glue)
- If our store is blank and `calib_parse` accepts sector 14, records 0-999 are copied as they are when the first frequency (+0x18) is not 0 or blank. Record 1000 and the work copy are skipped. The copy goes through `chanstore_rebuild` (other sector, header last), so a cut leaves the store blank and the import runs again at the next boot. Sector 14 is only read.
- Menu: CONF "Import Channels" shows "press DEFLT" and runs only on DEFLT (UHSDR's EEPROM-reset pattern). It replaces every channel and is refused during TX.
- Tests: a made-up block with 3 channels; record 1000 not taken; the block unchanged after; a cut at each of the first 4 steps; an import on purpose replaces what was stored; an erased block refused.

## 3. Glue (fork: `pmr171_chan_glue.[ch]`, `pmr171_cat_glue.c`, `uhsdr_flash.[ch]`)
- On the board, `chan_backend` load and store go to the store, so 0x40, 0x41, 0x44 and MEM use it. Off the board the RAM table stays. New `Pmr171Flash_ChanProgram` and `Pmr171Flash_ChanErase` accept sectors 12-13 only. They go through the existing `Flash_Program` (guard, blank check, read-back) and `Flash_Erase` (guard, swap check), unlock and lock around the call, and invalidate the D-cache. The config store's code is unchanged.
- Stall (from memory of the H743 datasheet, not checked: no PDF here): a word program about 16 µs, up to about 100 µs; a 128 KB sector erase 1-2 s, up to about 4 s. Code fetched from bank 2 (app sectors 8-9) waits that long. A save is 4 programs (under 0.5 ms). A copy is up to 4000 programs (about 64 ms, up to 0.4 s).
- Erases: never during TX (`ts.txrx_mode`). They can't hurt the audio at power-off (`UiDriver_PowerDownCleanup`, DAC already muted, before its 3 s wait) or at boot. In RX they run only when a save needs one: the second copy in a session. A save that meets TX waits (up to 8, newest kept per channel) and is written after TX or at power-off.
- Gaps: a save the store refuses (full, flash error), or a ninth waiting save, is dropped silently: `chan_backend.store` returns nothing. `channel_manager.h`'s offsets are 0x24 off the stock record (chan-trace), so imported channels read wrong over 0x41 and MEM until channels-proto fixes the header. Channels written over 0x40 before that fix are laid out by the old header; bump `CHANSTORE_REC_LAYOUT` with the fix. Risk for the review: on the H7, reading a word torn by a power cut may raise an ECC double-error fault (the boot scan reads every word). The config store has the same exposure.
## 4. USB
MEM_GET and MEM_SET in `pmr171_oproto_glue.c`, through `memmap` with `Pmr171Tune_Limits()`. Capability bit 6 is set (caps 0x4F). MEM_SET needs control (the link's gate). Channel messages (bit 9) skipped: channels-proto has not started.
## 5. Docs
`docs/hardware-reference.md` flash map: one line. `docs/install.md` § What each way keeps: a row for our channels, and the sector-14 row updated.
## Checks
- `make -C firmware check test` exit 0 (all suites pass, chanstore 0 failed, flash store 10/10). `hamlib` 33/33 (6 differ, as before). pytest 30 passed. panelsim 5/5 on fork `39f88244`. pinmap 84/85 pass, IDR 4/4.
- Fork `39f88244`: `firmware-pmr171` rc 0, 37 warnings (37 in the main checkout's last build, same list); layout ok, EEPROM ok, pins 44/44, saicheck 15/15, flash guard 59/59. `firmware-pmr171-negtest` 5 pin problems. On `85e57215`: `both` 5 and 38, `firmware-pmr171-boot` 4 warnings, 11/11 pins. Neither image builds the glue, the only file changed after. No tracked file deleted.
- Size against the main checkout's last `firmware-pmr171`: text 598,004 to 602,564 (+4.5 KB). bss 149,856 to 122,832 (-27 KB: the 36 KB RAM table is gone; the index and waiting saves add 5 KB).
## A device run would confirm
1. The stock PC software writes a channel; a power cycle keeps it.
2. The stock's channels show after our first boot (once channels-proto fixes the record offsets).
3. Sector 14's checksum is unchanged after the import and after many edits.
4. The audio gap of an erase in RX, and the copy's stall, timed.
5. A power cut during a save: the boot scan doesn't fault on a torn word.

## Next
Coordinator: merge the fork first, then the Opus xhigh review of the store's flash writes, then channels-proto (record offsets, layout bump, bit 9) and channels-ui.
