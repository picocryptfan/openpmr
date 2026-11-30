# aprs-rx: APRS and AX.25 packets received on the radio, on its screen and on the link

Brief `docs/briefs/aprs-rx.md`; Opus high, budget 45 calls. Receive only: nothing here keys TX. Running record.

## Items
1. Receive, pure part: `firmware/decrx` mode 5 APRS (after HELL), AFSK 1200 at 12 kHz (the 48 kHz FM tap through both half-band stages; `aprs-modem`'s table found 12 and 48 kHz equal, 12 is a quarter of the cycles). Each good frame: one PACKET record (port 0, flags 0, the frame) and one screen line `SRC>DEST,PATH:info`, cut to 64 characters, unprintable bytes as dots. Test `test_decrx` `t_aprs`: a frame rendered at 48 kHz with 6 dB of de-emphasis twist, twice, through the ring and the half-bands: 2 records, PACKET both ways, the two lines; the cut; the PACKET checks.
   - `test_decrx`'s rate check held `!decrx_rate_ok(5, 12000)` (mode 5 unknown); 5 is now APRS as the brief asks, so it reads `DECRX_MODE_MAX + 1`: the same check, one past the new end.
2. Link: 0x98 PACKET in C (`oproto_packet_check`), Python, web codecs and `docs/protocol.md`; cap bit 15. Vectors: 2 good (plain and compressed position, a used digipeater), 4 bad (short, long, port, flags): C 68 good, 44 bad; web test counts 68 and 40.

## Next
Fork glue, web packet list, builds.
