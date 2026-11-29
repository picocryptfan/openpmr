# channels-proto: every channel field over the open protocol, and the web app's channel editor

Job report, running record. Brief `docs/briefs/channels-proto.md`. Branch `channels-proto`.

## Done
- Item 0, chan-trace's corrections: `channel_manager.h` name at 0x27 (record 0x03), `tx_ctcss` at 0x58 and `rx_ctcss` at 0x5C (the names were swapped; the CAT 0x40/0x41 code keeps its wire order, so it now writes the RX tone to 0x5C); `memmap`'s tone table is UHSDR's 55 (150.0, 213.8, 221.3, 237.1, 245.5 Hz added at 25, 45, 47, 51, 53). Tests: `test_memmap.c` `t_layout` (offsets, a CAT 0x40 write read back byte by byte) and `t_tables` (tones 24-26, 45, 47, 51, 53, 55, 56). The old `t_tables` asserted the wrong table (tone 50 = 254.1 Hz): changed to the corrected one.

## Next
Item 1, protocol 1.1 (`docs/protocol.md` §2, §3, §7 only; §5 and §6 are oproto-fix's).
