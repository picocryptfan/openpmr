# chanimport-off: channels imported from the stock were read 0x24 bytes off

Brief: `docs/briefs/chanimport-off.md`. Branch `chanimport-off` (firmware only; the fork is unchanged).

## Settled: wrong (high)
- The stock record starts at block +0x24 + 0x74 n (`firmware/calib/calib.h`: `CALIB_CHANNEL_BASE` 0x24; `docs/stock-firmware.md` § Channel record, offsets from the record's start: RX Hz +0x18, TX +0x1C, CAT modes +0x21/+0x22, flags +0x24, filter path +0x32, tones +0x34/+0x38, band +0x4B).
- `chan_record_t` counts from the block (`firmware/channel/channel_manager.h`: rx_hz 0x3C "is the record's 0x18", name 0x27 = record +0x03).
- `chanimport_src` did `memcpy(rec, p, 0x74)` with p the record's start, so every field landed 0x24 early: rx_hz read the record's +0x3C-0x3F (tone burst byte and the u16 beside it), tx_hz its RF gain, squelch and settings bytes (+0x40-0x43), the name its DSP, RIT and filter bytes (+0x27-0x32), and modes, tones and band likewise. Its own mode check (`p[0x21]`, `p[0x22]`) already used record offsets, so it was right.
- No shift anywhere between: `chanstore_rebuild` stores the src's 116 bytes as given, and the fork's `c_load` (`pmr171_chan_glue.c`) copies them straight into `chan_record_t`.
- The host test assumed the same: `t_import` filled the fixture by record offsets and checked the stored bytes equal the record byte for byte, so it passed on the shifted layout; nothing read a field back.

## What changed (fbc325f6)
- `chanimport_src`: the record's bytes 0x00-0x4F go to `chan_record_t` 0x24-0x73; its last 0x24 bytes (+0x50-0x73: the rest of the DMR copy, own/call ids at +0x50/+0x54, then 14 unknown) have no field there and go to the reserved 0x00-0x23, so nothing is lost. `CHANIMPORT_SHIFT` in `chanimport.h`. Default chosen: keep the tail there rather than drop it. Nothing of ours reads 0x00-0x23 (only `_pre[0x24]`, `_pre[0x26]` are used); memmap's raw tag carries them to the app.
- `test_chanstore`: new `t_import_fields` builds one record from the stock layout as documented and reads it back through `chan_record_t` (number, DMR flag, name, RX/TX Hz, modes, flags, filter path, tones, band, a DMR id, last byte). `t_import`'s byte-for-byte check now compares against the record moved by 0x24 (it asserted the bug).
- Mutants (each through the new tests): 1 the old `memcpy(rec, p, 0x74)`: 10 FAIL lines; 2 the tail zeroed instead of kept: 4; 3 the head copied to 0x20 instead of 0x24: 9.

## Other readers of stock records
None. Only `chanimport_src` reads sector 14's records (`grep CALIB_CHANNEL_BASE`, `calib_channel`: calib.c, chanimport.c, tests). CAT 0x44 (`channel_manager.c`) sends zeros for the DMR fields, chansets and memmap work on `chan_record_t` in our layout. No export to the stock layout exists.

## Channels already imported
Not changed: the store's layout (2) and stored records stay as they are, so a store filled by an earlier import still reads shifted. Sector 14 is never written by our firmware, so the stock's channels are still there: Settings, "Import channels" (`Pmr171Chan_ImportStock`) imports them again and replaces the store, edits made since included.

## Checks (on fbc325f6)
- `test_chanstore`: ok (0 failed).
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, 159 s, warnings 36, errors 0; flash guard 59/0 failed; layout, eeprom, nor ok; bank 1 72576 B free.
- `firmware-pmr171-rx`: rc 0, 136 s, warnings 36, errors 0; flash guard 59/0 failed; layout, eeprom, pins ok; bank 1 146780 B free.
- Full `make check test` and panelsim: the coordinator's.
