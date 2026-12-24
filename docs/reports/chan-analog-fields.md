# chan-analog-fields: the analog channel record, from the CAT 0x40/0x41 handlers (static)

Code addresses here are running addresses of the V3.7.6 image, which is written at `0x08020000`. Before 23 Dec 2026 this report gave them 0x20000 lower (file offset + `0x08000000`); RAM addresses were right.

Independent static RE of a stock PMR-171 image (UHSDR ForQ900-H7-V6-171,
version string **V3.7.6** - the same image family as `docs/reports/chan-trace.md`),
contributed from outside the project. It confirms several fields that
`firmware/calib/calib.h` still marked "guess" and resolves one record range that
`docs/stock-firmware.md` had as "unknown". Offsets below are **record-relative**
(record start = sector-14 block + 0x24 + 0x74 n), matching `stock-firmware.md`.

Handlers read: analog `CHANNEL_WRITE` 0x40 `0x08056574`, `CHANNEL_READ` 0x41
`0x0804e830`, `CHANNEL_MODE` 0x42 `0x080564a0`. (Dispatcher `0x08058380`; this
image's `ts` = `0x2403e784`, so addresses differ from the V3.7.2 backup in
`cat-unknown.md`.) Big-endian u32 read/writer helpers `0x0803c358` / `0x0803c380`.

## Confirmed (were "guess" in calib.h)
- **0x18 = RX frequency**, **0x1C = TX frequency** (Hz, u32). 0x40 writes VFO A -> 0x18,
  VFO B -> 0x1C; so RX is VFO A, TX is VFO B. The split/duplex flag at 0x24 bit 7 is
  **derived** (set when 0x18 != 0x1C), not a payload byte - to program a repeater,
  send RX in VFO A and TX in VFO B.
- **0x34 = TX sub-tone index**, **0x38 = RX sub-tone index**, in the UHSDR CTCSS
  table order. On the wire these are one byte each (0x40 d14 TX, d15 RX); the
  record widens them to u32 but only the low byte carries the index, and 0x41
  reads back one byte each. Range: 0x40 stores the byte as sent, without a clamp;
  the stock's other tone setter, `0x26`, clamps the index to 0-56. In the UHSDR
  table (57 entries) 0 is off, 1-55 are the 55 tones (67.0-254.1 Hz) and 56 is a
  0.0 Hz entry, so 0-56 is the settable range and 1-55 the real tones. This
  matches the 0-56 in `docs/reports/cat-param-report.md`.

## Resolved (was "unknown" in stock-firmware.md)
- **0x0F-0x16 = the tail of the name field.** The name is a 20-byte ASCII field at
  record 0x03-0x16. 0x40 clears 0x03-0x16, then copies up to 20 name bytes
  (payload length - 16). 0x41 reads back only the first 12 (its reply length byte
  is 0x1D). So a name over 12 chars is stored but not echoed; 12 is the safe,
  round-tripping length. 0x17 (one byte past the field) stays unmapped.

## Not resolvable from the 0x40/0x41 path (left for a deeper trace)
0x40 writes only the fields above plus the channel number (0x00), mode bytes
(0x21 RX, 0x22 TX) and the band index (0x4B, recomputed from the frequency). It
does **not** touch 0x23, 0x3E (the "DCS" guess), 0x41/0x43-0x46, the DMR-defaults
copy 0x4C-0x65 (own-vs-call id order), or 0x66-0x73. Those are written by the
store-VFO routine `0x08051604`, not this CAT path, so settling them needs that
routine traced - out of scope here.

## Cross-references
- `firmware/calib/calib.h` `calib_channel_rec` (comments updated to match).
- `docs/stock-firmware.md` channel-record table (0x0F-0x16 row updated).
- `docs/reports/chan-trace.md` (the project's own V3.7.6 trace this agrees with).
