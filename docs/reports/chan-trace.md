# chan-trace: the stock channel record, field by field, and the channel mode

Brief: `docs/briefs/chan-trace.md`. Static reading of the V3.7.2 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small scripts in the job's analysis folder (`~/Work/pmr171-ana/chan-trace`, local) (corrected 23 Dec 2026: the backup is V3.7.2). No device, no fork build, nothing read from the sector-14 values. Written 29 Nov 2026 UTC.

## Commits
- d2de5d7 docs: `docs/stock-firmware.md` § Channel record (the table) and a channel-mode line beside the Channels line.
- ecd1ae2 `firmware/channel/channel_manager.h`: one comment block naming the fields; no layout, size or codec change.

## 1. The record (table in `docs/stock-firmware.md` § Channel record)
- Anchors: the store-VFO routine `0x08050df0` (copies each live setting into the record), CAT 0x40 `0x08055d3c` (dispatch case 64), 0x41 `0x0804e050` (case 65), UHSDR's own field names for the tone selects.
- High: 0x02 DMR flag, 0x03 name (12 bytes), 0x18/0x1C RX/TX Hz, 0x20 demodulator mode, 0x21/0x22 RX/TX CAT modes, 0x24 flags (bit 7 split), 0x34 TX CTCSS, 0x38 RX CTCSS, 0x4B band.
- Medium: 0x00 the record's number, DSP mode, RIT/XIT on and offsets, filter path, tone burst, RF gain, FM squelch, mic, compression, bass, treble, the DMR overlay of the name area, the DMR-defaults copy at 0x4C-0x65 (two u32 ids at 0x50, 0x54).
- Low or unknown: 0x0F-0x17, 0x23, 0x2E-0x30, 0x3E (DCS a guess), 0x41, 0x43-0x46, 0x66-0x73; which DMR id is own and which call; colour codes, slot, call format, group, encryption flag and key index inside the DMR bytes.
- Not in the record: power, step, shift or offset (only TX minus RX), TX off or busy lock, a skip bit, the CW side. Where keys live: not traced.
- Records 0-1000 channels, 1001 the work copy; current channel number at block 0x20 (0x40 reads it).

## 2. Channel mode (medium)
Store-VFO writes RAM only; 0x40 sets the number, frequencies, modes, both tones and the name or DMR fields, derives split and band, and recalls when it is the current channel; flash only at the next whole-block save. 0x41 sends modes, frequencies, both tones, name. 0x44's unnamed bytes: 15-16 RX and TX CAT modes, 17 unknown, 18-21 flags; 22-23 DSP mode and RIT/XIT on; 24-25 the XIT offset (+60). Not traced: rename, delete, the recall's steps, the PC software's fields beyond what 0x40 writes.

## 3. Findings for the coordinator (not changed: the brief allows comments only)
- `channel_manager.h` counts offsets from the block, not the record (record offset = struct offset - 0x24). Its name at 0x20 is 7 bytes early: the stock copies the name from 0x27. Its `rx_ctcss` (0x58) holds the stock's TX tone and `tx_ctcss` (0x5C) the RX tone. An importer from sector 14 must use the record offsets.
- `calib.h`'s guesses: tone_tx 0x34 and tone_rx 0x38 confirmed; squelch 0x42 confirmed (FM squelch threshold).

## Answers to scan-memories' guesses
- Tone order: wrong past index 24. The stock indexes UHSDR's table: 0 off, 55 tones, the 50 standard plus 150.0 (25), 213.8 (45), 221.3 (47), 237.1 (51), 245.5 (53). `memmap` maps 1-50 to the standard list (high).
- CWL and CWR: the record keeps one CW mode (0x20 = 2) and the save stores no CW-side setting; the CAT mode bytes 0x21/0x22 come from a converter (`0x0804ed4c`) not traced, so whether they keep the side is open (low).

## Device run would confirm
A channel written by the stock PC software with each field set to a distinct value (made-up name, odd tones, DMR ids), then read back field by field over 0x41 and 0x44; and a stock channel save with DSP, RIT and a non-standard tone set.

## Checks
`make -C firmware check test` on ecd1ae2: exit 0, every suite ok, flash store skipped (no `uhsdr/` in a worktree).

Next: coordinator merges; then fix `channel_manager.h`'s name offset and tone names and `memmap`'s tone table (a code job), trace 0x804ed4c and the DMR payload order of 0x40, then `channels-proto`.
