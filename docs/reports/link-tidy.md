# link-tidy: one protocol version, the station at connect, drop counts a client can read

Brief `docs/briefs/link-tidy.md`; Opus high, budget 40 calls. No device calls. Running record.

## Items
1. One version, 1.2: `OPROTO_MINOR` 2, Python `MINOR` 2 (was 1.0), `web/oproto.js` 1.2 (its header said 1.0), the doc's title and §7 list what 1.2 added (FT8 and FT4, DECODE, PACKET, GPS, ERROR 14, PONG's counts). The per-row labels (1.1), (1.4) are gone (20 lines); the caps line gains bits 13 and 14, which it lacked. Test `test_one_version` in `pmr171/tests/test_oproto.py` reads the title, `oproto.h` and `oproto.js`.
2. Wrong side: the code already answered 8 for 0x97 and every other radio-to-link type in both images (`link_frame` checks the side before `on_msg`, and the receive-only image shares `oproto.c`), so the brief and the code disagree; I added the host test only. `test_oproto` sends ten radio-side types (HELLO_ACK, STATE, SPECTRUM, SETTING, FT8_LIST, FT8_STATE, DECODE, FT8_TX, PACKET, GPS) to the radio and expects ERROR 8 for each. The fork needed no change.
3. The station at connect: `ft8.js` `readStation(session)` asks for the FT8 STATION setting (SET_GET item 539, `CONFIG_PMR171_FT8_STATION`, which shows ids 525-532), once a session, and `stationFromSetting` parses it. NONE reads as empty. A reply for another item, or text that isn't a call plus an optional grid, gives null. `ft8-ui.js` fills the call and grid fields, and `decoders-ui.js` fills the APRS grid. When the read fails, the page's own fields stay. Test: `web/test/ft8.test.js` "the station at connect".
4. Drop counts: PONG gains a 16-byte tail (u32 too_big, bad_crc, bad_len, idle_drops), sent only to a client that sent minor 2 or more in HELLO. A client polls with PING every 2 s, so it gets them with no new type. Codecs in C, Python and JS read all four or none (a partial tail is BAD_LENGTH). Vectors `pong_counts` and `pong_counts_short` (71 good, 47 bad; the web test counts 71 and 43). C link test "PONG counts read back".
5. `web/README.md`: a Files section, one line for each of the 15 `web/*.js` files and `index.html`, and the step that named seven files now names them all.

## Defaults chosen
- Counts ride in PONG, not a new type: an existing reply that fits, and a client already polls with PING.
- The station's item id 539 is fixed in `ft8.js`, as `decoders.js` fixes 540; the item check and the parse keep a wrong id from filling anything.

## Warnings
- Untested on the radio: the menu's exact FT8 STATION text ("CALL GRID" is assumed from `ft8-tx.md`). If it differs, the read gives null and the page fields stay.

## Checks
- On `ce58e59`, fork `31519d48` (unchanged): `make -C firmware check test` rc 0, 0 FAIL lines, `oproto vectors: 71 good, 47 bad`; hamlib 33 of 33; pytest 34 passed (33 before, plus `test_one_version`); web 56 pass, 0 fail; `build-uhsdr.sh firmware-pmr171` rc 0, 37 warnings (the baseline), 0 errors, the flash guard, saicheck and EEPROM checks pass.
- `make -C firmware hamlib`, run in this worktree, ended with make leaving `~/Work/pmr171-open-source/firmware`, so it may have built the simulator from the main checkout. Its 33 CAT tests don't touch oproto.

## Next
- Merge both branches (the fork's `link-tidy` has no commits of its own). Then show the drop counts in the web app (link.js could keep the last PONG's counts), and check the FT8 STATION text on the radio.
- Find out why `make hamlib` leaves the main checkout's `firmware` folder from a worktree.
