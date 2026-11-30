# aprs-fix: APRS receive finished: no stuck queue, Mic-E, a station list

Brief `docs/briefs/aprs-fix.md`; Opus high, budget 40 calls. Receive only: nothing here keys TX. Running record.

## Items
1. No stuck queue (`8eafe0e`, fork `c34e9050`): `oproto_link_offer` tells sent, not sent and too big. A message the client's max payload can't hold is counted in `too_big` on its `struct oproto_link` (beside the decoder's own counters; readable over SWD, no message reads it yet) and the caller moves on; `oproto_link_send` keeps its meaning. Fork: `Pmr171Oproto_PushDecode` has its own loop, no longer `PushFt8`'s: a full link still waits, a too-big record counts as taken for that client. Test `test_oproto` `t_too_big`: a 64-byte client, a 200-byte PACKET then a 20-byte one: 2 passes, the short one on the wire, `too_big` 1; a message the encoder refuses isn't counted; a 1024-byte client gets the big one. `docs/protocol.md` §5 says so (in the code commit, not one of its own: a slip).
2. Mic-E (`dc379c5`): `micE(dest, info)` in `web/decoders.js` reads the info field's bytes, not the printable copy (speed bytes are below 0x20). Latitude, message (standard, custom, Emergency, Unknown when mixed), N/S, +100, E/W from the destination; longitude with the 0-9 and 100-109 degree rules, minutes 60-69, speed (knots, 800 wrap), course (400 wrap), symbol, `current` (type byte backtick) or old fix ('), altitude (`xxx}`), 17 common radios by prefix and suffix, the comment. Ambiguity from the destination's spaces also blanks the longitude's last digits. Tests (`web/test/aprs.test.js`, 3 new): frames built by hand from the spec's tables: north-west, a standard message, 25 kn at 251, a TM-D710; south-west, Custom-2, two ambiguity digits, old fix, TinyTrack3; north-east past 100 degrees with both wraps, 61 m, FT1D; a 0-9 degree longitude; mixed bits; a bad destination; a short info field.
3. Station list (`dc379c5`, view `3f45457`): `Stations` (one row per callsign-SSID: last heard, count, last position, last comment, last path, symbol and radio from Mic-E; newest first; 200 kept), `gridLatLon` (4, 6 or 8 characters, the square's middle), `distBearing` (great circle, km and degrees true). The web app does not read config ids 525-532, so the grid is a field in the decoder view, kept in this browser (`aprs-grid`); the browser's location is never asked for. Clear stations button. Packets from Mic-E stations gain a line: message, speed in kn and km/h, course, altitude, radio, old fix, ambiguity. Test: 1 new (grid centres, distance and bearing, rows, sort, counts, clear).
4. KISS, not built. Three ways: a second CDC interface on the USB port (a composite device: a second serial port that speaks plain KISS, so Xastir, YAAC or Direwolf-style clients see a TNC with no driver); a KISS mode on the one CDC port (breaks our own link while on); or the web app forwarding PACKET to a local TCP port (needs a helper program, which the goal rules out). Pick: the second CDC interface: no other software, our link stays up, and TX frames from it would go through the TX check like any key-up.

## Defaults
- 200 stations kept, oldest dropped; the radio list is aprs.org's Mic-E types as remembered, not checked against the file.
- Mic-E's ambiguity rounds down to the digit kept, as the plain parser's spaces read as 0.

## A device run would confirm
1. A 64-byte client (a test script's HELLO) with APRS on: long frames skipped, short ones arrive, `too_big` counts (SWD read of the link).
2. A Kenwood or Yaesu handheld beaconing Mic-E: its position, speed and radio in the web app; the station list filling.

## Checks
- Final run on `3f45457`, fork `c34e9050` (12:50 UTC): `make -C firmware check test` rc 0, 0 FAIL lines (`test_oproto` 0 failed, with `t_too_big`); hamlib 33 of 33; pytest 33 passed; web 52 pass, 0 fail (48 before, 4 new); `build-uhsdr.sh firmware-pmr171` rc 0, 37 warnings (the baseline), layout, pins, EEPROM and saicheck ok.

## Next
- Merge; then beacon TX through the TX check (a later job with a review), and a message that reads `too_big`.
