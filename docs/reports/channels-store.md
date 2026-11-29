# channels-store: channels that survive power-off, in sectors 12-13

Job of 29 Nov 2026, brief `docs/briefs/channels-store.md`. Running record; final at the end.

## Commits
- here: `2eff51a` chanstore and chanimport, host test `test_chanstore` (merged master at `43c3ece` first: a fast-forward, no conflicts)

## 1. Store (`firmware/chanstore/chanstore.[ch]`)
- Log of 32-byte flash words per sector, each programmed once between erases. Word 0: header (magic `CHS1`, generation, channel count, record size, model, ext size, record layout 1, CRC32), written last when a sector is filled by a copy. Entries: channel 4 words (A5 01, channel u16, the 116 bytes opaque, CRC32); ext 1 word (A5 02, channel u16, 16 bytes, CRC32). Last good entry wins; a torn or bad entry is skipped, and the append point is after the last word that isn't blank.
- Model table keyed by model id (`CHANSTORE_MODEL_PMR171`: 1000 channels, 116 bytes). RAM: index of 2 x 1000 u16 = 4 KB plus 24 B.
- Copy: when a sector is full, live entries go to the other sector (erased first only if it waits for an erase and the caller allows it, else `CHS_BUSY`), header last; the full sector is then marked to be erased later (`chanstore_service`). Sectors 12 and 13 only; any other (10 and 11 included) gives `CHS_ERR_SECTOR` before any flash call.
- Ext (for the coordinator's request): 16 bytes per channel, byte 0 the version, the rest ours to define (planned: flags with skip, TX off and busy lock; power; step; offset). The store keeps it opaque. A new ext entry is refused (`CHS_ERR_FULL`) when fewer than 32 words would stay free, so channel edits always fit. Physical limit: 1000 channels x 4 words use 4000 of 4095 words, so with all 1000 in use only 63 channels can have an ext; with 819 or fewer in use, all can.
- Tests (`test_chanstore`, 0 failed): blank store; put and read back across a boot; ext; sectors 0-11 and 14-15 refused with no flash call; a cut at each of the 4 steps of a save, with half a word programmed and with garbage bits, then a boot, a check of all 10 channels and another save; a cut at each of the 406 steps of a copy of 100 channels (erase, 400 programs, header, the new entry), half a sector erased for the erase step; both sectors with good headers (newer wins, older waits for an erase); a bad CRC skipped (the older copy read); busy without erase leave; full. Mutants: no CRC check 5 failures; header first 11.

## Wear (measured by the test, edits of one channel)
| Channels in use | Edits per erase | Erases per sector, 10 years at 50 edits a day |
|---|---|---|
| 100 | 1000 | 91 |
| 500 | 541 | 169 |
| 1000 | 23 | 3962 |
All under the H7's 10,000 cycles; the worst case uses 40 %.

## 2. First-boot import (`firmware/chanstore/chanimport.[ch]`)
- `chanimport_valid` (calib_parse: magic 1, not erased) and `chanimport_src`: records 0-999 copied as they are (116 bytes, stock layout) when the first frequency (+0x18) is neither 0 nor blank. Through `chanstore_rebuild`: into the other sector, header last, so a cut leaves a blank store and the import runs again. Tests: a made-up block with 3 channels; record 1000 not taken; the block unchanged after; a cut at each of the first 4 steps; an import on purpose replaces what was stored.

## Next
Glue in the fork (item 3), USB MEM (item 4), docs (item 5), builds and checks.
