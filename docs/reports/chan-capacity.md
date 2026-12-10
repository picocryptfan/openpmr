# chan-capacity: 1000 channels, each keeping its power step, level and DCS

Job of 10 Dec 2026 (brief `docs/briefs/chan-capacity.md`). Branch `chan-capacity` in both repositories.

## Findings
- The room: 1000 channel entries take 4001 of a sector's 4096 words (`chanstore.h`), so a 1-word ext entry each (1000 more) can't fit by any packing of separate entries: 95 words are left. But a channel entry holds 4 + 116 + 4 bytes of its 128: 4 bytes free. chanui's ext uses bytes 0 (version 1), 2 (power), 3 (DCS), 4 (DCS inversion), 5 (step); byte 1 and 6-15 are 0 (`chanui.h:38-43`). Bytes 2-5 fit the 4 free bytes.
- Half-stored answers had two paths, not one: memmap's CHAN_SET (`memmap.c:294-299` at the base) and the radio's own save, `chanui_store_vfo` (record, then ext).

## Done (commit 663a32d4 here, 34fb1a50 in the fork)
1. No half-stored answers: all or nothing. A CHAN_SET or panel save that changes the ext stores the record and ext together (`chan_write_record_ext`, backend `store_both`, glue `c_store_both`, `chanstore_put_both`) or answers NOT_STORED with both as they were. Why: the client then knows the channel is as before and can resend the same set; a "stored but not the ext" answer leaves it to work out what the radio holds. `docs/protocol.md` ERROR 10 says so. During TX a combined save that needs a copy, or one for a channel with a queued save, is refused, not queued (as ext saves already were).
2. More room, no new sectors: layout 3. A new entry type, chan+ext (A5 03, 4 words), carries the record and the ext's bytes 2-5 in the 4 free bytes; one CRC, so a power cut keeps both or neither. Every copy writes layout 3 and folds each inline ext into its channel's entry; other exts keep a word each and the 40-word reserve. Layout 2 stores (all radios today) open read-write as before, take no chan+ext entry until their next copy, and move at that copy. A build that knows only layout 2 opens a layout 3 store read only (header byte 14), so a downgrade shows no channels but erases and loses nothing. Sectors 12-13 only; power-cut rules (header last, entries word by word with CRC) unchanged.
3. Host tests (test_chanstore): t_capacity (1000 channels each with an inline ext; all 1000 saved again with put_both; a record alone keeps its ext; non-inline exts still stop at the reserve and a refused put_both writes nothing), t_cut_both (cuts, both torn kinds, through the erase, copy and entry of a put_both on a full store), t_old_store (a layout 2 store with 55 exts opens, a put_both without erase is BUSY and writes nothing, it fills and moves to layout 3 without loss). test_memmap t_whole: CHAN_SET and `chanui_store_vfo` with a refusing store_both store nothing.

## Test changed
- test_chanstore's full-store check asserted the old limit (55 exts with ext {1}). That ext is now inline, so the check uses {2} (an ext of another form, which still takes a word): the reserve is still checked; the 1000-ext case is t_capacity.

## Checks (code 663a32d4 here, 34fb1a50 in the fork; docs a2f551a7)
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, warnings 36, errors 0, flash guard 59/59, layout, eeprom and nor ok; bank 1 69248 B free. `firmware-pmr171-rx`: rc 0, warnings 36, errors 0, layout, eeprom and pins ok; bank 1 143712 B free.
- Host tests under `tools/capped.sh`: chanstore ok (0 failed, about 40 s), chan glue 2/2, memmap ok, chanui 0 failed; chansets (1294 checks) and cat passed on 663a32d4 too. No mutant runs exist for these tests in the Makefile or tools. Full `make check test` and panelsim: the coordinator's.
- No dependency, permission or sector change. New public calls: `chanstore_put_both`, `chanstore_ext_inline`, `chan_write_record_ext`, `chanui_ext_next`; `chanstore_get_ext` now copies out. No new fork call reachable from the panel.
- Not done: a 5-byte or larger ext (a future version) still takes a word and stops at the reserve, as before.
- Docs made out of date: `docs/reports/chan-steps-review.md` note 5 (fixed here). `docs/flash-design.md:29` cites the channel store's A/B scheme only, which holds.
- Downgrade: a build before this one shows an empty channel list on a store that has been copied to layout 3 (read only, nothing lost); going back to this build shows them again.
