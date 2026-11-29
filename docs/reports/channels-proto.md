# Report: channels-proto

Brief `docs/briefs/channels-proto.md`, branch `channels-proto`, Opus high, 55 calls. Host only: no fork, build or device.

## Items
- 0, chan-trace's corrections, `6533a9d`: name at block 0x27 (12 bytes), `tx_ctcss` 0x58 and `rx_ctcss` 0x5C named back, the 55-tone table in `memmap`. Tests: `t_tables` (the old asserts held the 50-tone table and fail on the fix; corrected), `t_layout` (offsets, a CAT 0x40 write read back byte by byte).
- 1, protocol 1.1, `00b45bc` codecs (C, Python, JS), `d3be7de` `docs/protocol.md` (§1-3, §7; §5 and §6 untouched). Vectors: 37 good, 12 bad (8 new bad payloads), read by all three test suites.
- 2, the memmap mapping both ways, `c8f1610`: `memmap_chan_info/get/set/range`. Fields not sent are kept; a bad value refuses the whole set (ERROR 3); `t_chan` has the raw round trip (`memcmp` equal), partial set, offset, new channel, 7 refusals, DMR, RX 0 clears, range.
- 3, web app, part done, `e49a127`: `web/channels.js` (range read, MEM fallback for 1.0, bulk set, move, insert, copy, clear, sort and filter, write back only what changed, our CSV, CHIRP generic CSV both ways with what it can't hold named, JSON backup with model and CRC-32, restore with its change list). `link.js` collects a CHAN run up to CHAN_END; the demo speaks CHAN_INFO, CHAN_READ and CHAN_SET with `Cap.CHANNELS`. Tests: `web/test/channels.test.js`, 7. Not done: the Channels view in `app.js` and `index.html`, and the smoke check.
- 4, pointers in `docs/roadmap.md` 17, 47, 49 and the coverage backup row: this commit.
- Merge: origin/master into the branch, `f3060a4`, 9 commits, 0 conflicts (needed the store's code).
- `44cf575`: `CHANSTORE_REC_LAYOUT` 1 to 2. A sector written with layout 1 fails `header_good` (`chanstore.c`) and is not read, so the store starts as if blank; no image with the store has run on a radio.

## Message ids and tags
- 0x63 CHAN_INFO_GET, 0x64 CHAN_INFO, 0x65 CHAN_READ (first, count), 0x66 CHAN (index, tags), 0x67 CHAN_END (next), 0x6C CHAN_SET (needs control). Capability bit 9. Minor 1.
- Tags (u8 tag, u8 length, value, in tag order; unknown kept and sent back): 01 RX Hz, 02 TX Hz, 03 mode, 04/05 RX/TX tone index, 06/07 RX/TX DCS, 08 name, 09 power, 0A step, 0B offset s32, 0C flags (skip 1, TX off 2), 10 DMR own id, 11 call id, 12 call type, 13 colour code, 14 slot, 7F raw.

## Sizes
- `oproto.o`, M7 -Os: 6370 bytes text, 4376 before (+1994, 318 of it tables). `memmap.o`: 2001.
- `web/channels.js`: 17359 bytes; the page itself is unchanged until the view is wired.

## Defaults and findings
- The PMR-171's field bits leave out DCS, power, step and TX off: the record has no known place for them until the store's extension is wired. The demo holds them all.
- Skip stays in the record's flags word (`CHAN_FLAG_SKIP`): the store's 16-byte extension has no accessor yet. Confidence high.
- DMR overlay offsets in `memmap` (call id, own id, colour code, slot, call type after the name start) are a guess. Confidence low: check against a stock DMR channel.
- channels-store § Gaps: `channel_manager.h` is 0x24 off the stock record as a whole; this job moved only the name and tones, as briefed. Still open.

## Fork glue needs
- CHAN_INFO_GET: `memmap_chan_info` with the model's limits (ranges from the filter table, keyed by model and variant).
- CHAN_READ: `memmap_chan_range`, then `memmap_chan_get` per index with cap = client max - 2, then CHAN_END with the next index.
- CHAN_SET: `memmap_chan_set` with the same limits; set capability bit 9.

## What the owner can try
- Nothing new on the page yet: the demo answers the channel messages, seen through `node --test web/test/`.

## Final checks
- On `317e6a5`: `make -C firmware check test` exit 0, 0 failures; hamlib 33 of 33 (6 answers differ from the radio, as before); pytest 32 passed; node 25 passed, 0 failed; web smoke all passed (no channels check yet).

## Next
- Wire the Channels view: replace the memories section of `web/index.html` and `web/app.js` (ids `mem-*`, `mf-*`) with a table over `OprotoChan.readAll`, in-place edit, bulk set, move, insert, copy, clear, sort, filter, CSV and CHIRP buttons, backup and restore with its plan; add a channels check to `tools/web-smoke.js` beside line 60, blurring focus after its clicks.
